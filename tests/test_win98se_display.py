"""Windows 98 SE display checks: setup file safety and GDI entry points.

The driver image is synthetic, so no compiler or Windows is needed.
"""
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from verify_win98se_inf import InfError, validate  # noqa: E402
from verify_win9x_drv import (DrvError, GDI_ENTRY_POINTS,  # noqa: E402
                              check_image)

NE = 0x40


def text(value):
    return bytes([len(value)]) + value.encode("ascii")


def driver(names=GDI_ENTRY_POINTS, module="DISPLAY", library="DIBENG",
           version=0x0400, flags=0x8001, segment=1, calls=1):
    """A minimal 16-bit library: one code segment, exports, one import."""
    body = bytearray()
    where = {}

    def put(label, data):
        where[label] = 0x40 + len(body)
        body.extend(data)

    put("segments", struct.pack("<HHHH", 0x100, 0x200, 0x0100, 0x200))
    put("resident", text(module) + b"\0\0" + b"\0")
    put("modules", struct.pack("<H", 1))
    put("imported", b"\0" + text(library))
    table, last = b"", 0
    for number in sorted(GDI_ENTRY_POINTS):
        gap = number - last - 1
        while gap:
            table += bytes([min(gap, 255), 0])
            gap -= min(gap, 255)
        table += bytes([1, segment, 1]) + struct.pack("<H", number % 0x200)
        last = number
    put("entries", table + b"\0")
    listed = text("DISPLAY : test") + b"\0\0"
    for number, name in names.items():
        listed += text(name) + struct.pack("<H", number)
    put("nonresident", listed + b"\0")
    data = bytearray(0x1000 + 0x200 + 2 + 8)
    data[:2] = b"MZ"
    struct.pack_into("<I", data, 0x3C, NE)
    data[NE:NE + 2] = b"NE"
    struct.pack_into("<H", data, NE + 0x04, where["entries"])
    struct.pack_into("<H", data, NE + 0x0C, flags)
    struct.pack_into("<HH", data, NE + 0x1C, 1, 1)
    struct.pack_into("<HHHHH", data, NE + 0x22, where["segments"], 0,
                     where["resident"], where["modules"], where["imported"])
    struct.pack_into("<I", data, NE + 0x2C, NE + where["nonresident"])
    struct.pack_into("<H", data, NE + 0x32, 4)
    data[NE + 0x36] = 2
    struct.pack_into("<H", data, NE + 0x3E, version)
    data[NE + 0x40:NE + 0x40 + len(body)] = body
    struct.pack_into("<HBBHHH", data, 0x1200, calls, 3, 1, 0, 1, 1)
    return bytes(data)


class GdiEntryPointTests(unittest.TestCase):
    def rejected(self, reason, data):
        with self.assertRaisesRegex(DrvError, reason):
            check_image(data)

    def test_complete_driver(self):
        found = check_image(driver())
        self.assertEqual(found["entries"], 38)
        self.assertEqual(found["dib_engine_calls"], 1)

    def test_each_missing_entry_point(self):
        for number in GDI_ENTRY_POINTS:
            names = {n: v for n, v in GDI_ENTRY_POINTS.items() if n != number}
            self.rejected(f"GDI entry {number} ", driver(names=names))

    def test_swapped_entry_points(self):
        names = dict(GDI_ENTRY_POINTS)
        names[1], names[27] = names[27], names[1]
        self.rejected("should be BITBLT", driver(names=names))

    def test_entry_outside_code(self):
        self.rejected("does not lead to code", driver(segment=2))

    def test_no_dib_engine(self):
        self.rejected("does not use the DIB Engine", driver(library="KERNEL"))
        self.rejected("never calls it", driver(calls=0))

    def test_wrong_kind_of_file(self):
        self.rejected("DISPLAY", driver(module="PRINTER"))
        self.rejected("version is not 4.0", driver(version=0x030A))
        self.rejected("not a library", driver(flags=0x0001))
        self.rejected("marked this file", driver(flags=0xA001))
        self.rejected("MZ", b"")
        for size in (0x50, 0x90, 0x200):
            with self.assertRaises(DrvError):
                check_image(driver()[:size])


class DisplayInfTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.sample = (ROOT / "packaging/win98se/WHPDISP.INF").read_text(encoding="ascii")

    def rejected(self, old, new):
        self.assertIn(old, self.sample)
        with self.assertRaises(InfError):
            validate(self.sample.replace(old, new, 1))

    def test_current_file(self):
        validate(self.sample)

    def test_radeon_stays_disabled(self):
        self.rejected("WHPDISP,PCI\\VEN_1234&DEV_1111",
                      "WHPDISP,PCI\\VEN_1002&DEV_9644")
        self.rejected("[WHPDISP]\n",
                      "%Radeon%=WHPDISP,PCI\\VEN_1002&DEV_9644\n\n[WHPDISP]\n")

    def test_not_every_vga_card(self):
        self.rejected("WHPDISP,PCI\\VEN_1234&DEV_1111", "WHPDISP,PCI\\CC_0300")

    def test_vga_fallback_stays(self):
        self.rejected('HKR,"MODES\\4\\640,480",drv,,vga.drv\n', "")

    def test_modes(self):
        self.rejected('HKR,"MODES\\8\\800,600"', 'HKR,"MODES\\24\\800,600"')
        self.rejected('HKR,"MODES\\8\\800,600"', 'HKR,"MODES\\8\\640,480"')
        self.rejected('HKR,"MODES\\16\\640,480"\n', "")

    def test_no_monitor_data_switch(self):
        self.rejected("HKR,DEFAULT,RefreshRate,,-1",
                      "HKR,DEFAULT,RefreshRate,,-1\nHKR,DEFAULT,DDC,,1")

    def test_page_flipping_starts_off(self):
        self.rejected("HWDoubleBuffer,,0", "HWDoubleBuffer,,1")

    def test_license_notice_stays(self):
        self.rejected("MIT License", "see")


if __name__ == "__main__":
    unittest.main()
