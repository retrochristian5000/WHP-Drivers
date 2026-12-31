"""Windows 98 SE display checks: setup file, GDI entry points, DirectDraw DLLs.

The driver images are synthetic, so no compiler or Windows is needed.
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
import verify_win9x_dll as dll  # noqa: E402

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


def library(name="vmhal9x.dll", base=0xB00B0000, attributes=0xF0000060,
            version=(4, 0), marks=0, flags=0x2102, exports=None, imports=None):
    """A minimal 32-bit DLL with one section and the wanted tables."""
    exports = sorted(dll.EXPORTS[name]) if exports is None else exports
    if imports is None:
        imports = {"KERNEL32.dll": ["GetTickCount"]}
    start, body = 0x1000, bytearray(0x400)

    def add(data):
        at = start + len(body)
        body.extend(data)
        return at

    names = [add(item.encode() + b"\0") for item in exports]
    struct.pack_into("<I", body, 24, len(names))
    struct.pack_into("<I", body, 32, add(struct.pack(f"<{len(names)}I", *names)))
    for number, (source, routines) in enumerate(imports.items()):
        hints = [r if isinstance(r, int) else add(b"\0\0" + r.encode() + b"\0")
                 for r in routines]
        lookup = add(struct.pack(f"<{len(hints) + 1}I", *hints, 0))
        struct.pack_into("<IIIII", body, 0x100 + 20 * number, lookup, 0, 0,
                         add(source.encode() + b"\0"), lookup)
    data = bytearray(0x200)
    data[:2] = b"MZ"
    struct.pack_into("<I", data, 0x3C, 0x40)
    data[0x40:0x44] = b"PE\0\0"
    struct.pack_into("<HHIIIHH", data, 0x44, 0x14C, 1, 0, 0, 0, 0xE0, flags)
    struct.pack_into("<H", data, 0x58, 0x10B)
    struct.pack_into("<I", data, 0x58 + 28, base)
    struct.pack_into("<HH", data, 0x58 + 48, *version)
    struct.pack_into("<H", data, 0x58 + 70, marks)
    struct.pack_into("<IIII", data, 0x58 + 96, start, 40, start + 0x100, 40)
    struct.pack_into("<IIII", data, 0x138 + 8, len(body), start, len(body), 0x200)
    struct.pack_into("<I", data, 0x138 + 36, attributes)
    return bytes(data + body)


class DirectDrawDllTests(unittest.TestCase):
    def rejected(self, reason, name="vmhal9x.dll", **changes):
        with self.assertRaisesRegex(dll.DllError, reason):
            dll.check_image(library(name=name, **changes), name)

    def test_good_files(self):
        found = dll.check_image(library(), "vmhal9x.dll")
        self.assertEqual(found, {"exports": 1, "imports": 1})
        dll.check_image(library(name="vmdisp9x.dll", base=0x32500000,
                                attributes=0x60000020), "vmdisp9x.dll")

    def test_shared_between_programs(self):
        self.rejected("area Windows 98 shares", base=0x10000000)
        self.rejected("not shared", attributes=0xE0000060)
        self.rejected("program area", name="vmdisp9x.dll")

    def test_too_new_for_windows_98(self):
        self.rejected("later than 98", version=(5, 1))
        self.rejected("no-execute", marks=0x0100)

    def test_unreviewed_imports(self):
        self.rejected("unreviewed library", imports={"d3d9.dll": ["Direct3DCreate9"]})
        self.rejected("unreviewed import", imports={"KERNEL32.dll": ["GetTickCount64"]})
        self.rejected("by number", imports={"KERNEL32.dll": [0x80000001]})

    def test_missing_startup_routine(self):
        self.rejected("missing exports: DriverInit", exports=["Other"])

    def test_wrong_kind_of_file(self):
        self.rejected("not a DLL", flags=0x0102)
        for size in (0, 0x50, 0x150, 0x300):
            with self.assertRaises(dll.DllError):
                dll.check_image(library()[:size], "vmhal9x.dll")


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

    def test_directdraw_half_ships(self):
        self.rejected("vxd\nvmdisp9x.dll\nvmhal9x.dll\n", "vxd\n")
        self.rejected("vmhal9x.dll=1\n", "")
        self.rejected("There is no Direct3D hardware support.", "")

    def test_page_flipping_starts_off(self):
        self.rejected("HWDoubleBuffer,,0", "HWDoubleBuffer,,1")

    def test_license_notice_stays(self):
        self.rejected("MIT License, see VMDISP9X.TXT", "see")
        self.rejected("MIT License, see VMHAL9X.TXT", "see")


if __name__ == "__main__":
    unittest.main()
