"""Optional one-frame lab test on a Host without bochs DRM. No driver binding."""
import mmap
import struct
import sys
from pathlib import Path


def pattern(vram, regs):
    if struct.unpack_from('<H', regs, 0x500)[0] != 0xb0c5:
        raise RuntimeError('Unexpected DISPI version')
    if struct.unpack_from('<H', regs, 0x508)[0] & 1:
        raise RuntimeError('Display already active')
    colors = (0xffffff, 0xffff00, 0x00ffff, 0x00ff00,
              0xff00ff, 0xff0000, 0x0000ff, 0)
    row = b''.join(struct.pack('<I', c) * 128 for c in colors)
    # Only aligned accesses on the STM32 PCIe memory aperture.
    for y in range(768):
        vram[y * 4096:(y + 1) * 4096] = row
    for index, value in [(1, 1024), (2, 768), (3, 32), (6, 1024),
                         (7, 768), (8, 0), (9, 0), (4, 0x41)]:
        struct.pack_into('<H', regs, 0x500 + 2 * index, value)
    if struct.unpack_from('<H', regs, 0x508)[0] != 0x41:
        raise RuntimeError('Mode write failed')


def main():
    if len(sys.argv) != 2:
        raise SystemExit('Pass the PCI address of the unbound ATK test endpoint')
    base = Path('/sys/bus/pci/devices') / sys.argv[1]
    if (base.parent != Path('/sys/bus/pci/devices') or
            (base / 'driver').exists() or
            (base / 'vendor').read_text().strip() != '0x1234' or
            (base / 'device').read_text().strip() != '0x1111' or
            (base / 'class').read_text().strip() not in ('0x038000', '0x030000') or
            (base / 'resource0').stat().st_size != 16 << 20 or
            (base / 'resource2').stat().st_size != 65536):
        raise SystemExit('Expected an unbound ATK lab framebuffer')
    with (base / 'enable').open('w') as f:
        f.write('1')
    try:
        with (base / 'resource0').open('r+b', buffering=0) as fb, \
                (base / 'resource2').open('r+b', buffering=0) as mmio, \
                mmap.mmap(fb.fileno(), 1024 * 768 * 4) as vram, \
                mmap.mmap(mmio.fileno(), 65536) as regs:
            pattern(vram, regs)
    finally:
        with (base / 'enable').open('w') as f:
            f.write('0')


if __name__ == '__main__':
    main()
