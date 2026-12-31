"""The WDM image checker must refuse files Windows 98 SE or NT would misload.

Uses a tiny synthetic driver image, so no compiler or Windows is needed.
"""
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from verify_wdm_sys import (SysError, allowed_imports, check_image,  # noqa: E402
                            pe_checksum)

OPT = 0x40 + 24
ALLOWED = {"IoCreateDevice"}


def image(align=32, raw_shift=0, name=b"IoCreateDevice", dll=b"ntoskrnl.exe",
          flags=0x0102, subsystem=1, checksum=True):
    """One .text section at 0x200 holding code, imports and relocations."""
    data = bytearray(0x300)
    data[:2] = b"MZ"
    struct.pack_into("<I", data, 0x3C, 0x40)
    data[0x40:0x44] = b"PE\0\0"
    struct.pack_into("<HHIIIHH", data, 0x44, 0x14C, 1, 0, 0, 0, 224, flags)
    struct.pack_into("<H", data, OPT, 0x10B)
    struct.pack_into("<I", data, OPT + 16, 0x200)
    struct.pack_into("<II", data, OPT + 32, align, 32)
    struct.pack_into("<H", data, OPT + 68, subsystem)
    struct.pack_into("<II", data, OPT + 96 + 8, 0x210, 40)
    struct.pack_into("<II", data, OPT + 96 + 40, 0x2F0, 12)
    section = OPT + 224
    data[section:section + 5] = b".text"
    struct.pack_into("<IIII", data, section + 8, 0x100, 0x200, 0x100,
                     0x200 + raw_shift)
    struct.pack_into("<I", data, section + 36, 0x60000020)
    data[0x200] = 0xC3
    struct.pack_into("<IIIII", data, 0x210, 0x240, 0, 0, 0x250, 0x248)
    struct.pack_into("<I", data, 0x240, 0x260)
    data[0x250:0x250 + len(dll) + 1] = dll + b"\0"
    data[0x262:0x262 + len(name) + 1] = name + b"\0"
    if checksum:
        struct.pack_into("<I", data, OPT + 64, pe_checksum(bytes(data), OPT + 64))
    return bytes(data)


class WdmSysTests(unittest.TestCase):
    def rejected(self, reason, data):
        with self.assertRaisesRegex(SysError, reason):
            check_image(data, ALLOWED)

    def test_good_image(self):
        self.assertEqual(check_image(image(), ALLOWED), ["IoCreateDevice"])

    def test_normal_page_alignment(self):
        self.rejected("alignment must match", image(align=4096))

    def test_section_moved_between_disk_and_memory(self):
        self.rejected("differs between disk and memory", image(raw_shift=32))

    def test_unlisted_kernel_routine(self):
        self.rejected("IoAllocateWorkItem", image(name=b"IoAllocateWorkItem"))

    def test_wrong_library(self):
        self.rejected("unexpected import library", image(dll=b"videoprt.sys"))

    def test_stripped_relocations(self):
        self.rejected("relocations stripped", image(flags=0x0103))

    def test_not_a_driver(self):
        self.rejected("not NATIVE", image(subsystem=3))

    def test_bad_checksum(self):
        self.rejected("checksum", image(checksum=False))

    def test_truncated(self):
        for size in (0, 2, 0x50, 0x120, 0x230):
            with self.assertRaises(SysError):
                check_image(image()[:size], ALLOWED)

    def test_allowlist_names(self):
        text = (ROOT / "drivers/wdm/skeleton/ntoskrnl.def").read_text(encoding="ascii")
        names = allowed_imports(text)
        self.assertIn("IofCallDriver", names)
        self.assertIn("memcpy", names)
        self.assertNotIn("IoAcquireRemoveLockEx", names)
        self.assertNotIn("LIBRARY ntoskrnl.exe", names)


if __name__ == "__main__":
    unittest.main()
