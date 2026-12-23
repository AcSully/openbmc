// SPDX-License-Identifier: GPL-2.0-only
/* Packed DISPI frame, BAR0 -> Hantro -> JPEG on stdout. */
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

static void check(int ok, const char *what)
{
	if (!ok) {
		fprintf(stderr, "atk-vga-jpeg: %s\n", what);
		exit(1);
	}
}

static int call(int fd, unsigned long op, void *arg, const char *name)
{
	int rc;
	do {
		rc = ioctl(fd, op, arg);
	} while (rc < 0 && errno == EINTR);
	if (rc < 0) {
		perror(name);
		exit(1);
	}
	return rc;
}
#define IO(fd, op, arg) call(fd, op, arg, #op)

static int open_path(const char *path, int flags)
{
	int fd = open(path, flags | O_CLOEXEC);
	if (fd < 0) {
		perror(path);
		exit(1);
	}
	return fd;
}

static uint32_t format(int fd, unsigned type, unsigned code, unsigned w,
		       unsigned h, unsigned stride)
{
	struct v4l2_format f = { .type = type };
	struct v4l2_pix_format_mplane *p = &f.fmt.pix_mp;
	p->width = w;
	p->height = h;
	p->pixelformat = code;
	p->field = V4L2_FIELD_NONE;
	p->colorspace = V4L2_COLORSPACE_JPEG;
	IO(fd, VIDIOC_S_FMT, &f);
	check(p->width == w && p->height == h && p->pixelformat == code &&
	      p->num_planes == 1 && (!stride ||
	      p->plane_fmt[0].bytesperline == stride), "incompatible VENC format");
	return p->plane_fmt[0].sizeimage;
}

static unsigned request(int fd, struct v4l2_buffer *b)
{
	struct v4l2_requestbuffers req = {
		.type = b->type, .memory = b->memory, .count = b->memory == V4L2_MEMORY_DMABUF ? 3 : 1,
	};
	IO(fd, VIDIOC_REQBUFS, &req);
	check(req.count, "no VENC buffers");
	return req.count;
}

int main(int argc, char **argv)
{
	glob_t paths = {0};
	uint16_t mode[11], after[11];
	struct v4l2_plane in = {0}, out = {0};
	struct v4l2_buffer src = {
		.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,
		.memory = V4L2_MEMORY_DMABUF, .length = 1, .m.planes = &in,
	};
	struct v4l2_buffer dst = {
		.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
		.memory = V4L2_MEMORY_MMAP, .length = 1, .m.planes = &out,
	};
	int stream = argc == 3 && !strcmp(argv[2], "--stream");
	check(argc == 2 || stream, "usage: atk-vga-jpeg /dev/videoN [--stream]");
	if (stream && getchar() == EOF)
		return 0;
	int dev = open_path("/dev/atk-vga", O_RDONLY);
	check(!glob("/sys/bus/pci-epf/devices/pci_epf_atk_vga.*/dispi",
		    0, NULL, &paths) && paths.gl_pathc == 1, "missing DISPI");
	int regs = open_path(paths.gl_pathv[0], O_RDONLY);
	check(pread(regs, mode, sizeof(mode), 0x500) == sizeof(mode), "DISPI read");
	unsigned w = mode[1], h = mode[2], depth = mode[3];
	check((mode[4] & 1) && w && h && (depth == 32 || depth == 16) &&
	      (!mode[6] || mode[6] == w) && mode[8] < w,
	      "need enabled, packed RGB565 or BGRX");
	uint64_t base = ((uint64_t)mode[9] * w + mode[8]) * (depth / 8);
	/* Hantro needs full macroblock rows. BAR0 contains the trailing
	 * storage too, even for a 1080-line visible desktop. */
	unsigned coded_h = (h + 15U) & ~15U;
	check(base + (uint64_t)w * coded_h * (depth / 8) <= 16U << 20,
	      "padded frame exceeds BAR0");
	int fd = open_path(argv[1], O_RDWR | O_NONBLOCK);
	format(fd, dst.type, V4L2_PIX_FMT_JPEG, w, coded_h, 0);
	in.bytesused = format(fd, src.type, depth == 32 ?
		V4L2_PIX_FMT_XBGR32 : V4L2_PIX_FMT_RGB565, w, coded_h, w * (depth / 8));
	unsigned bytes = in.bytesused;
	check(bytes == w * coded_h * (depth / 8), "unexpected input padding");
	int views[3] = {-1, -1, -1}, streaming = 0, vram = -1;
	uint32_t offsets[3] = {UINT32_MAX, UINT32_MAX, UINT32_MAX};
	unsigned next = 0;
	void *ptr = NULL;
	if (base) {
		uint32_t offset = base;
		views[0] = ioctl(dev, _IOW('V', 0xe1, uint32_t), &offset);
		if (views[0] < 0) {
			check(errno == ENOTTY || errno == EINVAL, "DMA-BUF view failed");
			src.memory = V4L2_MEMORY_MMAP;
		} else {
			offsets[0] = offset;
			next = 1;
		}
	}
	request(fd, &dst);
	unsigned slots = request(fd, &src);
	if (slots > 3)
		slots = 3;
	if (src.memory == V4L2_MEMORY_MMAP) {
		/* Older EPF modules or a non-page-aligned scanout. */
		IO(fd, VIDIOC_QUERYBUF, &src);
		check(in.length >= bytes, "short VENC input");
		ptr = mmap(NULL, in.length, PROT_READ | PROT_WRITE,
				 MAP_SHARED, fd, in.m.mem_offset);
		check(ptr != MAP_FAILED, "input mmap");
		strcpy(strrchr(paths.gl_pathv[0], '/') + 1, "vram");
		vram = open_path(paths.gl_pathv[0], O_RDONLY);
	}
	globfree(&paths);
	IO(fd, VIDIOC_QUERYBUF, &dst);
	size_t capacity = out.length;
	unsigned char *jpeg = mmap(NULL, capacity, PROT_READ | PROT_WRITE,
				   MAP_SHARED, fd, out.m.mem_offset);
	check(jpeg != MAP_FAILED, "JPEG mmap");
	/* One request byte per frame, little-endian length then JPEG on stdout. */
	do {
		if (streaming) {
			if (getchar() == EOF)
				break;
			check(pread(regs, mode, sizeof(mode), 0x500) == sizeof(mode), "DISPI read");
			check((mode[4] & 1) && mode[1] == w && mode[2] == h && mode[3] == depth &&
			      (!mode[6] || mode[6] == w) && mode[8] < w, "mode changed");
			base = ((uint64_t)mode[9] * w + mode[8]) * (depth / 8);
			check(base + bytes <= 16U << 20, "viewport outside BAR0");
		}
		uint32_t offset = base;
		if (src.memory == V4L2_MEMORY_DMABUF) {
			unsigned slot = 0;
			while (slot < slots && offsets[slot] != offset)
				++slot;
			if (slot == slots) {
				slot = next++ % slots;
				if (views[slot] >= 0)
					close(views[slot]);
				views[slot] = offset ? IO(dev, _IOW('V', 0xe1, uint32_t), &offset)
						     : IO(dev, _IO('V', 0xe0), NULL);
				offsets[slot] = offset;
			}
			src.index = slot;
			in.m.fd = views[slot];
			in.length = (16U << 20) - offset;
		} else {
			for (unsigned done = 0; done < bytes;) {
				ssize_t n = pread(vram, (unsigned char *)ptr + done,
						  bytes - done, offset + done);
				if (n < 0 && errno == EINTR)
					continue;
				if (n < 0)
					perror("VRAM pread");
				check(n > 0, "short VRAM read");
				done += n;
			}
		}
		in.bytesused = bytes;
		in.data_offset = out.data_offset = out.bytesused = 0;
		src.flags = dst.flags = 0;
		IO(fd, VIDIOC_QBUF, &dst);
		IO(fd, VIDIOC_QBUF, &src);
		if (!streaming) {
			IO(fd, VIDIOC_STREAMON, &dst.type);
			IO(fd, VIDIOC_STREAMON, &src.type);
			streaming = 1;
		}
		struct pollfd wait = { .fd = fd, .events = POLLIN };
		check(poll(&wait, 1, 2000) == 1 && (wait.revents & POLLIN), "VENC timeout/error");
		IO(fd, VIDIOC_DQBUF, &dst);
		IO(fd, VIDIOC_DQBUF, &src);
		check(!((src.flags | dst.flags) & V4L2_BUF_FLAG_ERROR) &&
		      out.bytesused <= capacity && out.data_offset < out.bytesused,
		      "invalid JPEG buffer");
		check(pread(regs, after, sizeof(after), 0x500) == sizeof(after), "DISPI read");
		/* A page flip during encoding leaves a valid previous frame.
		 * A change of geometry requires a fresh V4L2 context. */
		check(!memcmp(mode, after, 8 * sizeof(*mode)) &&
		      (stream || !memcmp(mode, after, sizeof(mode))), "display mode changed");
		size_t len = out.bytesused - out.data_offset;
		if (coded_h != h) {
			/* Baseline 4:2:0 has 16-line MCUs. Changing the visible height
			 * within the last MCU row leaves the encoded block count intact. */
			unsigned char *p = jpeg + out.data_offset;
			size_t i = 2;
			check(len >= 2 && p[0] == 0xff && p[1] == 0xd8, "missing SOI");
			while (i + 4 <= len && p[i] == 0xff && p[i+1] != 0xc0) {
				unsigned n = (p[i+2] << 8) | p[i+3];
				check(p[i+1] != 0xda && n >= 2 && n <= len - i - 2,
				      "invalid JPEG marker");
				i += n + 2;
			}
			check(i + 19 <= len && p[i] == 0xff && p[i+1] == 0xc0 &&
			      p[i+2] == 0 && p[i+3] == 17 && p[i+9] == 3 &&
			      p[i+11] == 0x22 && p[i+14] == 0x11 && p[i+17] == 0x11 &&
			      ((unsigned)p[i+5] << 8 | p[i+6]) == coded_h,
			      "unexpected JPEG sampling or height");
			p[i+5] = h >> 8;
			p[i+6] = h & 255;
		}
		if (stream) {
			uint32_t length = len;
			check(fwrite(&length, sizeof(length), 1, stdout) == 1, "JPEG length");
		}
		check(fwrite(jpeg + out.data_offset, 1, len, stdout) == len &&
		      !fflush(stdout), "JPEG output failed");
	} while (stream);
	IO(fd, VIDIOC_STREAMOFF, &src.type);
	IO(fd, VIDIOC_STREAMOFF, &dst.type);
	return 0;
}
