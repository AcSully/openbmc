// SPDX-License-Identifier: GPL-2.0-only
/* ATK lab endpoint: Bochs DISPI MMIO subset, no legacy VGA I/O or ROM. */
#include <linux/dma-buf.h>
#include <linux/dma-mapping.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/mm.h>
#include <linux/scatterlist.h>
#include <linux/module.h>
#include <linux/pci-epc.h>
#include <linux/pci-epf.h>
#include <linux/sizes.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <asm/unaligned.h>

#define VRAM_SIZE SZ_16M
#define MMIO_SIZE SZ_64K
#define DISPI 0x500

struct atk_display {
	struct pci_epf_header header;
	struct pci_epf_bar vram_alloc;
	struct miscdevice capture;
	struct dma_buf *dmabuf;
	struct bin_attribute pixels, registers;
	bool mapped;
};

/* Keep the original coherent allocation alive across EPF unbind. */
struct atk_buffer {
	struct dma_buf *parent;
	struct device *dev;
	struct pci_epf_bar alloc;
	size_t offset;
};

static struct sg_table *atk_map(struct dma_buf_attachment *att,
				enum dma_data_direction dir)
{
	struct atk_buffer *buf = att->dmabuf->priv;
	struct sg_table full, *sgt;
	int ret;

	if (dir != DMA_TO_DEVICE)
		return ERR_PTR(-EACCES);
	ret = dma_get_sgtable(buf->dev, &full, buf->alloc.addr,
			      buf->alloc.phys_addr, buf->alloc.size);
	if (ret)
		return ERR_PTR(ret);
	/* Export only the aligned BAR, never the surrounding CMA pages. */
	ret = -EOPNOTSUPP;
	if (full.orig_nents != 1 || full.sgl->offset ||
	    full.sgl->length < buf->offset + att->dmabuf->size)
		goto out;
	ret = -ENOMEM;
	sgt = kzalloc(sizeof(*sgt), GFP_KERNEL);
	if (!sgt)
		goto out;
	ret = sg_alloc_table(sgt, 1, GFP_KERNEL);
	if (ret)
		goto free;
	sg_set_page(sgt->sgl, nth_page(sg_page(full.sgl),
		    buf->offset >> PAGE_SHIFT), att->dmabuf->size, 0);
	ret = dma_map_sgtable(att->dev, sgt, dir, 0);
	if (!ret) {
		sg_free_table(&full);
		return sgt;
	}
	sg_free_table(sgt);
free:
	kfree(sgt);
out:
	sg_free_table(&full);
	return ERR_PTR(ret);
}

static void atk_unmap(struct dma_buf_attachment *att, struct sg_table *sgt,
		      enum dma_data_direction dir)
{
	dma_unmap_sgtable(att->dev, sgt, dir, 0);
	sg_free_table(sgt);
	kfree(sgt);
}

static void atk_release(struct dma_buf *db)
{
	struct atk_buffer *buf = db->priv;

	if (buf->parent) {
		dma_buf_put(buf->parent);
	} else {
		dma_free_coherent(buf->dev, buf->alloc.size, buf->alloc.addr,
				  buf->alloc.phys_addr);
		put_device(buf->dev);
	}
	kfree(buf);
}

static const struct dma_buf_ops atk_buf_ops = {
	.map_dma_buf = atk_map,
	.unmap_dma_buf = atk_unmap,
	.release = atk_release,
};

static int atk_open(struct inode *inode, struct file *file)
{
	struct atk_display *v = container_of(file->private_data,
					     struct atk_display, capture);

	get_dma_buf(v->dmabuf);
	file->private_data = v->dmabuf;
	return 0;
}

static int atk_close(struct inode *inode, struct file *file)
{
	dma_buf_put(file->private_data);
	return 0;
}

static long atk_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct dma_buf *db = file->private_data;
	int fd;

	if (cmd == _IOW('V', 0xe1, __u32)) {
		/* Hantro consumes the first DMA address, ignoring data_offset.
		 * Give each in-flight frame its own immutable BAR0 view. */
		DEFINE_DMA_BUF_EXPORT_INFO(info);
		struct atk_buffer *view;
		u32 offset;

		if (get_user(offset, (u32 __user *)arg))
			return -EFAULT;
		if (!PAGE_ALIGNED(offset) || offset >= db->size)
			return -EINVAL;
		view = kmemdup(db->priv, sizeof(*view), GFP_KERNEL);
		if (!view)
			return -ENOMEM;
		get_dma_buf(db);
		view->parent = db;
		view->offset += offset;
		info.ops = &atk_buf_ops;
		info.size = db->size - offset;
		info.flags = O_RDONLY;
		info.priv = view;
		db = dma_buf_export(&info);
		if (IS_ERR(db)) {
			dma_buf_put(view->parent);
			kfree(view);
			return PTR_ERR(db);
		}
	} else if (cmd == _IO('V', 0xe0)) {
		get_dma_buf(db);
	} else {
		return -ENOTTY;
	}
	fd = dma_buf_fd(db, O_CLOEXEC | O_RDONLY);
	if (fd < 0)
		dma_buf_put(db);
	return fd;
}

static const struct file_operations atk_fops = {
	.owner = THIS_MODULE,
	.open = atk_open,
	.release = atk_close,
	.unlocked_ioctl = atk_ioctl,
};

static int atk_capture_register(struct pci_epf *epf)
{
	struct atk_display *v = epf_get_drvdata(epf);
	DEFINE_DMA_BUF_EXPORT_INFO(info);
	struct atk_buffer *buf;
	struct dma_buf *db;

	buf = kzalloc(sizeof(*buf), GFP_KERNEL);
	if (!buf)
		return -ENOMEM;
	buf->dev = get_device(epf->epc->dev.parent);
	buf->alloc = v->vram_alloc;
	buf->offset = epf->bar[BAR_0].phys_addr - buf->alloc.phys_addr;
	info.ops = &atk_buf_ops;
	info.size = VRAM_SIZE;
	info.flags = O_RDONLY;
	info.priv = buf;
	db = dma_buf_export(&info);
	if (IS_ERR(db)) {
		put_device(buf->dev);
		kfree(buf);
		return PTR_ERR(db);
	}
	v->dmabuf = db;
	v->capture.minor = MISC_DYNAMIC_MINOR;
	v->capture.name = "atk-vga";
	v->capture.mode = 0400;
	v->capture.fops = &atk_fops;
	v->capture.parent = &epf->dev;
	return misc_register(&v->capture);
}

/* EDID 1.3: digital input, preferred 1024x768 at 60 Hz, no extensions. */
static const u8 atk_edid[128] = {
	0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00,
	0x06, 0x8b, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00,
	0x01, 0x22, 0x01, 0x03, 0x80, 0x22, 0x1a, 0x78,
	0x0a, 0xee, 0x91, 0xa3, 0x54, 0x4c, 0x99, 0x26,
	0x0f, 0x50, 0x54, 0x21, 0x08, 0x00, 0x01, 0x01,
	0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
	0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x64, 0x19,
	0x00, 0x40, 0x41, 0x00, 0x26, 0x30, 0x18, 0x88,
	0x36, 0x00, 0x50, 0x10, 0x11, 0x00, 0x00, 0x18,
	0x00, 0x00, 0x00, 0xfc, 0x00, 0x41, 0x54, 0x4b,
	0x20, 0x50, 0x43, 0x49, 0x65, 0x20, 0x4b, 0x56,
	0x4d, 0x0a, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x79,
};

static ssize_t atk_read(struct file *file, struct kobject *kobj,
			struct bin_attribute *attr, char *buf, loff_t off,
			size_t count)
{
	return memory_read_from_buffer(buf, count, &off, attr->private, attr->size);
}

static int atk_export(struct pci_epf *epf, struct bin_attribute *attr,
		      enum pci_barno bar, const char *name)
{
	sysfs_bin_attr_init(attr);
	attr->attr.name = name;
	attr->attr.mode = 0400;
	attr->read = atk_read;
	attr->size = epf->bar[bar].size;
	attr->private = epf->bar[bar].addr;
	return sysfs_create_bin_file(&epf->dev.kobj, attr);
}

static void atk_clear(struct pci_epf *epf)
{
	struct atk_display *v = epf_get_drvdata(epf);

	if (!v->mapped)
		return;
	pci_epc_clear_bar(epf->epc, epf->func_no, epf->vfunc_no, &epf->bar[BAR_2]);
	pci_epc_clear_bar(epf->epc, epf->func_no, epf->vfunc_no, &epf->bar[BAR_0]);
	v->mapped = false;
}

static int atk_init(struct pci_epf *epf)
{
	struct atk_display *v = epf_get_drvdata(epf);
	struct pci_epc *epc = epf->epc;
	u8 *regs = epf->bar[BAR_2].addr;
	int ret;

	/* STM32 can notify again on PERST# deassertion. */
	atk_clear(epf);
	memset(regs, 0, MMIO_SIZE);
	memcpy(regs, atk_edid, sizeof(atk_edid));
	put_unaligned_le16(0xb0c5, regs + DISPI);
	put_unaligned_le16(VRAM_SIZE / SZ_64K, regs + DISPI + 20);
	ret = pci_epc_write_header(epc, epf->func_no, epf->vfunc_no, epf->header);
	if (ret)
		return ret;
	ret = pci_epc_set_bar(epc, epf->func_no, epf->vfunc_no, &epf->bar[BAR_0]);
	if (ret)
		return ret;
	ret = pci_epc_set_bar(epc, epf->func_no, epf->vfunc_no, &epf->bar[BAR_2]);
	if (ret) {
		pci_epc_clear_bar(epc, epf->func_no, epf->vfunc_no, &epf->bar[BAR_0]);
		return ret;
	}
	v->mapped = true;
	return 0;
}

static void atk_free(struct pci_epf *epf, enum pci_barno bar)
{
	struct atk_display *v = epf_get_drvdata(epf);

	/* Free the original coherent allocation, never the aligned slice. */
	if (bar == BAR_0 && v->dmabuf) {
		memset(&epf->bar[bar], 0, sizeof(epf->bar[bar]));
		dma_buf_put(v->dmabuf);
		v->dmabuf = NULL;
		return;
	}
	if (bar == BAR_0)
		epf->bar[bar] = v->vram_alloc;
	pci_epf_free_space(epf, epf->bar[bar].addr, bar, PRIMARY_INTERFACE);
}

static int atk_bind(struct pci_epf *epf)
{
	struct atk_display *v = epf_get_drvdata(epf);
	const struct pci_epc_features *feat;
	struct pci_epf_bar *fb = &epf->bar[BAR_0];
	size_t offset;
	int ret = -ENOMEM;

	feat = pci_epc_get_features(epf->epc, epf->func_no, epf->vfunc_no);
	if (!feat || feat->align > MMIO_SIZE ||
	    (feat->reserved_bar & (BIT(BAR_0) | BIT(BAR_2))))
		return -EOPNOTSUPP;
	if (!pci_epf_alloc_space(epf, VRAM_SIZE, BAR_0, SZ_64K, PRIMARY_INTERFACE))
		return -ENOMEM;
	/* CMA can return a base aligned to less than the BAR size. BAR
	 * matching may mask low target bits, so never round down into RAM
	 * outside the allocation. Keep the advertised size at 16 MiB.
	 */
	if (!IS_ALIGNED(fb->phys_addr, VRAM_SIZE)) {
		pci_epf_free_space(epf, fb->addr, BAR_0, PRIMARY_INTERFACE);
		if (!pci_epf_alloc_space(epf, 2 * VRAM_SIZE, BAR_0, SZ_64K,
					 PRIMARY_INTERFACE))
			return -ENOMEM;
	}
	v->vram_alloc = *fb;
	offset = ALIGN(fb->phys_addr, VRAM_SIZE) - fb->phys_addr;
	fb->addr = (u8 *)fb->addr + offset;
	fb->phys_addr += offset;
	fb->size = VRAM_SIZE;
	dev_info(&epf->dev, "BAR0 DMA %pad, allocation %pad, offset %#zx\n",
		 &fb->phys_addr, &v->vram_alloc.phys_addr, offset);
	if (!pci_epf_alloc_space(epf, MMIO_SIZE, BAR_2, SZ_64K, PRIMARY_INTERFACE))
		goto free_pixels;
	memset(epf->bar[BAR_0].addr, 0, VRAM_SIZE);
	if (!feat->core_init_notifier || feat->force_core_init) {
		ret = atk_init(epf);
		if (ret)
			goto free_regs;
	}
	ret = atk_export(epf, &v->pixels, BAR_0, "vram");
	if (ret)
		goto clear;
	ret = atk_export(epf, &v->registers, BAR_2, "dispi");
	if (!ret) {
		ret = atk_capture_register(epf);
		if (ret)
			sysfs_remove_bin_file(&epf->dev.kobj, &v->registers);
	}
	if (!ret)
		return 0;
	sysfs_remove_bin_file(&epf->dev.kobj, &v->pixels);
clear:
	atk_clear(epf);
free_regs:
	atk_free(epf, BAR_2);
free_pixels:
	atk_free(epf, BAR_0);
	return ret;
}

static void atk_unbind(struct pci_epf *epf)
{
	struct atk_display *v = epf_get_drvdata(epf);

	misc_deregister(&v->capture);
	sysfs_remove_bin_file(&epf->dev.kobj, &v->registers);
	sysfs_remove_bin_file(&epf->dev.kobj, &v->pixels);
	atk_clear(epf);
	atk_free(epf, BAR_2);
	atk_free(epf, BAR_0);
}

static const struct pci_epc_event_ops atk_events = {
	.core_init = atk_init,
	.core_deinit = atk_clear,
};

static int atk_probe(struct pci_epf *epf, const struct pci_epf_device_id *id)
{
	struct atk_display *v = devm_kzalloc(&epf->dev, sizeof(*v), GFP_KERNEL);

	if (!v)
		return -ENOMEM;
	/* Lab compatibility ID used by the in-tree Bochs DRM driver. */
	v->header.vendorid = 0x1234;
	v->header.deviceid = 0x1111;
	v->header.baseclass_code = 0x03;
#ifdef ATK_LEGACY_VGA
	v->header.subclass_code = 0x00; /* VGA class only, no legacy I/O emulation */
#else
	v->header.subclass_code = 0x80; /* Display other */
#endif
	epf->header = &v->header;
	epf->event_ops = &atk_events;
	epf_set_drvdata(epf, v);
	return 0;
}

static const struct pci_epf_device_id atk_ids[] = {
	{ .name = "pci_epf_atk_vga" },
	{}
};

static struct pci_epf_ops atk_ops = {
	.bind = atk_bind,
	.unbind = atk_unbind,
};

static struct pci_epf_driver atk_driver = {
	.driver.name = "pci_epf_atk_vga",
	.probe = atk_probe,
	.id_table = atk_ids,
	.ops = &atk_ops,
	.owner = THIS_MODULE,
};
module_driver(atk_driver, pci_epf_register_driver, pci_epf_unregister_driver);

MODULE_DESCRIPTION("ATK PCIe linear framebuffer endpoint");
MODULE_LICENSE("GPL");
MODULE_IMPORT_NS(DMA_BUF);
