#!/usr/bin/env python3
"""Structural checks for the 32-bit programs and DLLs made for Windows 98 SE.

Passing means the files have the shape Windows 98 SE needs. It is not evidence
that any Windows version has loaded them.
"""
from __future__ import annotations

from pathlib import Path
import struct
import sys

SHARED = 0x10000000
BOTH = """CloseHandle CreateDirectoryA CreateFileA DeleteFileA
    DisableThreadLibraryCalls FlushFileBuffers GetCurrentProcessId
    GetCurrentThreadId GetLastError GetProcessHeap GetStdHandle
    GetSystemTimeAsFileTime GetTickCount HeapAlloc HeapFree HeapReAlloc
    MoveFileExA QueryPerformanceCounter ReadFile SetFilePointer
    WriteFile""".split()
# Reviewed by hand. A new import needs a check that Windows 98 SE has it.
ALLOWED = {
    "r3dread.exe": {
        "KERNEL32.DLL": {"CloseHandle", "CreateFileA", "DeviceIoControl",
                         "ExitProcess", "GetLastError", "GetStdHandle", "WriteFile",
                         "lstrlenA"},
    },
    "vmhal9x.dll": {
        "KERNEL32.DLL": set(BOTH) | {
            "GetExitCodeProcess", "GetModuleHandleA", "GetProcAddress",
            "HeapCreate", "HeapDestroy", "LoadLibraryA", "OpenProcess",
            "QueryPerformanceFrequency"},
        "USER32.DLL": {"EnumDisplaySettingsA"},
    },
    "vmdisp9x.dll": {
        "ADVAPI32.DLL": {"RegCloseKey", "RegEnumKeyExA", "RegEnumValueA",
                         "RegOpenKeyExA", "RegQueryValueExA"},
        "GDI32.DLL": {"ExtEscape"},
        "KERNEL32.DLL": set(BOTH) | {"DeviceIoControl",
                                      "GetModuleFileNameA"},
        "USER32.DLL": {"GetDC", "GetDesktopWindow"},
    },
}
EXPORTS = {
    "r3dread.exe": set(),
    "vmhal9x.dll": {"DriverInit"},
    "vmdisp9x.dll": {
        "FBHDA_DD_surface_delete", "FBHDA_DD_surface_get",
        "FBHDA_DD_surface_modify", "FBHDA_DD_surface_notify",
        "FBHDA_DD_surface_set", "FBHDA_DD_surface_watch",
        "FBHDA_access_begin", "FBHDA_access_end", "FBHDA_access_rect",
        "FBHDA_mode_query", "FBHDA_page_modify", "FBHDA_setup", "FBHDA_swap",
        "vmhal_setup_dw", "vmhal_setup_str"},
}


class DllError(ValueError):
    """The DLL would not load, or uses something not reviewed."""


def check_image(data: bytes, name: str) -> dict[str, int]:
    """Raise DllError on the first problem; return a few counts."""
    if name not in EXPORTS:
        raise DllError(f"unknown DLL name {name}")
    try:
        return _check(data, name)
    except (struct.error, IndexError, ValueError) as exc:
        if isinstance(exc, DllError):
            raise
        raise DllError(f"truncated or malformed image: {exc}") from exc


def _check(data: bytes, name: str) -> dict[str, int]:
    if data[:2] != b"MZ":
        raise DllError("missing MZ header")
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe:pe + 4] != b"PE\0\0":
        raise DllError("missing PE header")
    machine, count, _, _, _, opt_size, flags = struct.unpack_from(
        "<HHIIIHH", data, pe + 4)
    opt = pe + 24
    if machine != 0x14C or struct.unpack_from("<H", data, opt)[0] != 0x10B:
        raise DllError("not a 32-bit x86 image")
    program = name.endswith(".exe")
    if bool(flags & 0x2000) == program:
        raise DllError("not a program" if program else "not a DLL")
    base = struct.unpack_from("<I", data, opt + 28)[0]
    if struct.unpack_from("<HH", data, opt + 48) > (4, 10):
        raise DllError("needs a Windows version later than 98")
    if struct.unpack_from("<H", data, opt + 70)[0] & 0x0140:
        raise DllError("marked for moved or no-execute memory, unknown to Windows 98")

    sections = []
    for index in range(count):
        at = opt + opt_size + 40 * index
        size, rva, raw_size, raw = struct.unpack_from("<IIII", data, at + 8)
        attributes = struct.unpack_from("<I", data, at + 36)[0]
        if raw + raw_size > len(data):
            raise DllError("a section runs past the end of the file")
        sections.append((rva, max(size, raw_size), raw, attributes))

    def offset(rva: int) -> int:
        for start, size, raw, _ in sections:
            if start <= rva < start + size:
                return raw + rva - start
        raise DllError(f"address {rva:#x} is in no section")

    def string(rva: int) -> str:
        at = offset(rva)
        return data[at:data.index(b"\0", at)].decode("ascii")

    # Every program shares one copy of vmhal9x.dll, as DirectDraw calls it from
    # whichever program is running. Above 2 GB is the area Win9x shares.
    if name == "vmhal9x.dll":
        if not 0x80000000 <= base < 0xC0000000:
            raise DllError("load address is outside the area Windows 98 shares")
        if not all(attributes & SHARED for *_, attributes in sections):
            raise DllError("a section is not shared between programs")
    elif not 0x00400000 <= base < 0x80000000:
        raise DllError("load address is outside the program area")

    export_rva, _, import_rva = struct.unpack_from("<III", data, opt + 96)
    if not import_rva or not (export_rva or program):
        raise DllError("missing export or import table")
    exports: set[str] = set()
    if export_rva:
        table = offset(export_rva)
        names_count = struct.unpack_from("<I", data, table + 24)[0]
        names_at = offset(struct.unpack_from("<I", data, table + 32)[0])
        exports = {string(struct.unpack_from("<I", data, names_at + 4 * i)[0])
                   for i in range(names_count)}
    missing = sorted(EXPORTS[name] - exports)
    if missing:
        raise DllError("missing exports: " + ", ".join(missing))

    allowed = ALLOWED[name]
    entry, total = offset(import_rva), 0
    while True:
        lookup, _, _, library_rva, iat = struct.unpack_from("<IIIII", data, entry)
        if not library_rva:
            break
        library = string(library_rva).upper()
        if library not in allowed:
            raise DllError(f"unreviewed library {library}")
        slot = offset(lookup or iat)
        while hint := struct.unpack_from("<I", data, slot)[0]:
            if hint & 0x80000000:
                raise DllError(f"import by number from {library}")
            routine = string(hint + 2)
            if routine not in allowed[library]:
                raise DllError(f"unreviewed import {library}:{routine}")
            total += 1
            slot += 4
        entry += 20
    return {"exports": len(exports), "imports": total}


def main(argv: list[str]) -> int:
    if len(argv) < 2:
        print("usage: verify_win9x_dll.py FILE.DLL...", file=sys.stderr)
        return 2
    for item in argv[1:]:
        path = Path(item)
        try:
            found = check_image(path.read_bytes(), path.name.lower())
        except (DllError, OSError) as exc:
            print(f"WHP-Drivers: DLL rejected ({path}): {exc}", file=sys.stderr)
            return 1
        print(f"WHP-Drivers: {path.name} verified, {found['exports']} exports, "
              f"{found['imports']} reviewed imports (NOT loaded by Windows)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
