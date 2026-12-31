#!/usr/bin/env python3
"""Check that a Windows 9x display .DRV offers GDI everything it calls.

GDI finds display routines by number, so each number must lead to the right
name and to real code. Passing is not evidence that Windows loaded the file.

Numbers: Windows display driver interface, as listed by the DIB Engine
minidriver VMDisp9x (boxv9x.def) for Windows 95, 98 and Me.
"""
from __future__ import annotations

from pathlib import Path
import struct
import sys

GDI_ENTRY_POINTS = {
    1: "BITBLT", 2: "COLORINFO", 3: "CONTROL", 4: "DISABLE", 5: "ENABLE",
    6: "ENUMDFONTS", 7: "ENUMOBJ", 8: "OUTPUT", 9: "PIXEL",
    10: "REALIZEOBJECT", 11: "STRBLT", 12: "SCANLR", 13: "DEVICEMODE",
    14: "EXTTEXTOUT", 15: "GETCHARWIDTH", 16: "DEVICEBITMAP",
    17: "FASTBORDER", 18: "SETATTRIBUTE", 19: "DIBBLT",
    20: "CREATEDIBITMAP", 21: "DIBTODEVICE", 22: "SETPALETTE",
    23: "GETPALETTE", 24: "SETPALETTETRANSLATE", 25: "GETPALETTETRANSLATE",
    26: "UPDATECOLORS", 27: "STRETCHBLT", 28: "STRETCHDIBITS",
    29: "SELECTBITMAP", 30: "BITMAPBITS", 31: "REENABLE",
    101: "INQUIRE", 102: "SETCURSOR", 103: "MOVECURSOR", 104: "CHECKCURSOR",
    450: "GETDRIVERRESOURCEID", 500: "USERREPAINTDISABLE", 700: "VALIDATEMODE",
}


class DrvError(ValueError):
    """The display driver is malformed or incomplete."""


def check_image(data: bytes) -> dict:
    """Raise DrvError on the first problem; return a short summary."""
    try:
        return _check(data)
    except (struct.error, IndexError) as exc:
        raise DrvError(f"truncated or malformed image: {exc}") from exc


def _names(data: bytes, offset: int) -> list[tuple[str, int]]:
    """A New Executable name table: length, text, 16-bit number, repeated."""
    names = []
    while data[offset]:
        size = data[offset]
        text = data[offset + 1:offset + 1 + size].decode("ascii", "replace")
        names.append((text, struct.unpack_from("<H", data, offset + 1 + size)[0]))
        offset += size + 3
    return names


def _entries(data: bytes, offset: int) -> dict[int, tuple[int, int]]:
    """Entry table as {number: (segment, offset)}."""
    entries, number = {}, 1
    while data[offset]:
        count, kind = data[offset], data[offset + 1]
        offset += 2
        for _ in range(count if kind else 0):
            if kind == 0xFF:      # movable: flags, INT 3Fh, segment, offset
                segment, where = data[offset + 3], struct.unpack_from(
                    "<H", data, offset + 4)[0]
                offset += 6
            else:                 # fixed segment: flags, offset
                segment, where = kind, struct.unpack_from("<H", data, offset + 1)[0]
                offset += 3
            entries[number] = (segment, where)
            number += 1
        if not kind:
            number += count
    return entries


def _check(data: bytes) -> dict:
    if data[:2] != b"MZ":
        raise DrvError("missing MZ header")
    ne = struct.unpack_from("<I", data, 0x3C)[0]
    if data[ne:ne + 2] != b"NE":
        raise DrvError("not a 16-bit Windows (NE) file")
    entry_table = ne + struct.unpack_from("<H", data, ne + 0x04)[0]
    flags = struct.unpack_from("<H", data, ne + 0x0C)[0]
    segments, modules = struct.unpack_from("<HH", data, ne + 0x1C)
    seg_table, _, resident, mod_table, imported = (
        ne + value for value in struct.unpack_from("<HHHHH", data, ne + 0x22))
    nonresident = struct.unpack_from("<I", data, ne + 0x2C)[0]
    shift = struct.unpack_from("<H", data, ne + 0x32)[0] or 9
    if not flags & 0x8000:
        raise DrvError("not a library")
    if flags & 0x2000:
        raise DrvError("the linker marked this file as having errors")
    if data[ne + 0x36] != 2:
        raise DrvError("not built for Windows")
    if struct.unpack_from("<H", data, ne + 0x3E)[0] != 0x0400:
        raise DrvError("expected Windows version is not 4.0")

    code = {}
    calls: dict[int, set[int]] = {}
    for index in range(segments):
        sector, length, seg_flags, _ = struct.unpack_from(
            "<HHHH", data, seg_table + 8 * index)
        start, length = sector << shift, length or 0x10000
        if start + length > len(data):
            raise DrvError(f"segment {index + 1} runs past the end of the file")
        if not seg_flags & 0x0001:
            code[index + 1] = length
        if seg_flags & 0x0100:
            position = start + length
            count = struct.unpack_from("<H", data, position)[0]
            for item in range(count):
                _, kind, _, first, second = struct.unpack_from(
                    "<BBHHH", data, position + 2 + 8 * item)
                if kind & 3 == 1:
                    calls.setdefault(first, set()).add(second)

    libraries = []
    for index in range(modules):
        at = imported + struct.unpack_from("<H", data, mod_table + 2 * index)[0]
        libraries.append(data[at + 1:at + 1 + data[at]].decode("ascii", "replace"))
    if _names(data, resident)[0][0].upper() != "DISPLAY":
        raise DrvError("module name must be DISPLAY")
    description = _names(data, nonresident)[0][0]
    if not description.startswith("DISPLAY"):
        raise DrvError("description must start with DISPLAY")

    exported = {number: name.upper()
                for table in (resident, nonresident)
                for name, number in _names(data, table)[1:]}
    entries = _entries(data, entry_table)
    for number, name in GDI_ENTRY_POINTS.items():
        if exported.get(number) != name:
            raise DrvError(f"GDI entry {number} should be {name}, "
                           f"found {exported.get(number)}")
        segment, where = entries.get(number, (0, 0))
        if where >= code.get(segment, 0):
            raise DrvError(f"GDI entry {number} ({name}) does not lead to code")
    if "DIBENG" not in libraries:
        raise DrvError("does not use the DIB Engine")
    drawing = calls.get(libraries.index("DIBENG") + 1, set())
    if not drawing:
        raise DrvError("lists the DIB Engine but never calls it")
    return {"entries": len(GDI_ENTRY_POINTS), "dib_engine_calls": len(drawing),
            "libraries": sorted(libraries)}


def main(argv: list[str]) -> int:
    if len(argv) != 2:
        print("usage: verify_win9x_drv.py path/to/DISPLAY.DRV", file=sys.stderr)
        return 2
    try:
        found = check_image(Path(argv[1]).read_bytes())
    except (DrvError, OSError) as exc:
        print(f"WHP-Drivers: display driver rejected ({argv[1]}): {exc}", file=sys.stderr)
        return 1
    print(f"WHP-Drivers: display driver verified: {found['entries']} GDI entry "
          f"points, {found['dib_engine_calls']} DIB Engine routines used "
          "(NOT loaded by Windows)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
