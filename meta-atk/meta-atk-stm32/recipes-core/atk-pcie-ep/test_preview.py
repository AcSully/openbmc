"""Offline checks for the ATK PCIe framebuffer preview."""
import runpy
import struct
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
snapshot = runpy.run_path(str(HERE / 'files' / 'atk-vga-preview'))['snapshot']


class TestPreview(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        (self.root / 'vram').write_bytes(bytes(range(128)))

    def mode(self, w, h, bpp, enabled, stride, x, y):
        regs = struct.pack('<11H', 0xb0c5, w, h, bpp, enabled, 0, stride, 0, x, y, 256)
        (self.root / 'dispi').write_bytes(bytes(0x500) + regs)

    def test_panning_and_stride(self):
        for bpp in (16, 32):
            with self.subTest(bpp=bpp):
                self.mode(2, 2, bpp, 0x41, 5, 1, 1)
                n = bpp // 8
                pixels = bytes(range(6*n, 8*n)) + bytes(range(11*n, 13*n))
                self.assertEqual(snapshot(self.root), struct.pack('<3H', 2, 2, bpp) + pixels)

    def test_invalid_or_incomplete_frame(self):
        for mode in [(1, 1, 32, 0, 1, 0, 0), (1, 1, 32, 1, 1, 1, 0),
                     (4096, 4096, 32, 1, 4096, 0, 0), (2, 2, 8, 1, 2, 0, 0),
                     (64, 64, 32, 1, 64, 0, 0)]:
            with self.subTest(mode=mode), self.assertRaises(ValueError):
                self.mode(*mode)
                snapshot(self.root)


if __name__ == '__main__':
    unittest.main()
