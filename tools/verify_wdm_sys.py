#!/usr/bin/env python3
"""Structural checks for a WHP WDM .SYS shared by Windows 98 SE and NT.

Passing means the file has the shape those loaders need. It is not evidence
that any Windows version has loaded it.
"""
from __future__ import annotations

from pathlib import Path
import struct
import sys

ALLOWLIST = (Path(__file__).resolve().parents[1]
             / "drivers/wdm/skeleton/ntoskrnl.def")


class SysError(ValueError):
    """The driver image would not load, or uses an unlisted kernel routine."""


def library_of(def_text: str) -> str:
    for line in def_text.splitlines():
        if line.startswith("LIBRARY "):
            return line.split()[1].lower()
    raise SysError("module definition file names no library")


def allowed_imports(def_text: str) -> set[str]:
    """Undecorated names from the EXPORTS part of a module definition file."""
    names = set()
    active = False
    for raw in def_text.splitlines():
        line = raw.split(";", 1)[0].strip()
        if line == "EXPORTS":
            active = True
        elif active and line:
            names.add(line.lstrip("@").split("@", 1)[0])
    return names


def pe_checksum(data: bytes, field: int) -> int:
    """Standard PE checksum, treating the stored checksum field as zero."""
    padded = data[:field] + b"\0" * 4 + data[field + 4:]
    padded += b"\0" * (len(padded) % 2)
    total = 0
    for (word,) in struct.iter_unpack("<H", padded):
        total += word
        total = (total & 0xFFFF) + (total >> 16)
    return total + len(data)


def check_image(data: bytes, allowed: set[str] | dict[str, set[str]]) -> list[str]:
    """A plain set of names means ntoskrnl.exe only.

    Raise SysError on the first problem; return the imported names."""
    if not isinstance(allowed, dict):
        allowed = {"ntoskrnl.exe": allowed}
    try:
        return _check(data, allowed)
    except (struct.error, IndexError) as exc:
        raise SysError(f"truncated or malformed image: {exc}") from exc


def _check(data: bytes, allowed: dict[str, set[str]]) -> list[str]:
    if data[:2] != b"MZ":
        raise SysError("missing MZ header")
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe:pe + 4] != b"PE\0\0":
        raise SysError("missing PE header")
    machine, count, _, _, _, opt_size, flags = struct.unpack_from(
        "<HHIIIHH", data, pe + 4)
    opt = pe + 24
    if machine != 0x14C or struct.unpack_from("<H", data, opt)[0] != 0x10B:
        raise SysError("not a 32-bit x86 image")
    if flags & 0x0001:
        raise SysError("relocations stripped: the kernel must be able to move it")
    if flags & 0x2000 or not flags & 0x0002:
        raise SysError("not marked as an executable driver image")
    entry = struct.unpack_from("<I", data, opt + 16)[0]
    section_align, file_align = struct.unpack_from("<II", data, opt + 32)
    subsystem = struct.unpack_from("<H", data, opt + 68)[0]
    if subsystem != 1:
        raise SysError("subsystem is not NATIVE")
    if section_align != file_align or section_align < 16:
        raise SysError("section and file alignment must match for Windows 98")
    if struct.unpack_from("<I", data, opt + 64)[0] != pe_checksum(data, opt + 64):
        raise SysError("PE checksum is wrong")

    executable = []
    for index in range(count):
        base = opt + opt_size + 40 * index
        name = data[base:base + 8].rstrip(b"\0").decode("ascii", "replace")
        vsize, vaddr, raw_size, raw = struct.unpack_from("<IIII", data, base + 8)
        # Windows 98 maps the file as it lies on disk, so any difference
        # between file offset and memory address sends it into wrong bytes.
        if raw != vaddr or vsize > raw_size:
            raise SysError(f"section {name} differs between disk and memory")
        if raw + raw_size > len(data):
            raise SysError(f"section {name} runs past the end of the file")
        if struct.unpack_from("<I", data, base + 36)[0] & 0x20000000:
            executable.append(range(vaddr, vaddr + vsize))
    if not any(entry in area for area in executable):
        raise SysError("entry point is outside executable code")

    # Offsets equal addresses from here on, as proved by the loop above.
    import_rva = struct.unpack_from("<I", data, opt + 96 + 8)[0]
    reloc_size = struct.unpack_from("<I", data, opt + 96 + 8 * 5 + 4)[0]
    if not reloc_size:
        raise SysError("no base relocations")
    if not import_rva:
        raise SysError("no import table")
    names: list[str] = []
    unknown: set[str] = set()
    while True:
        lookup, _, _, dll, iat = struct.unpack_from("<IIIII", data, import_rva)
        if not dll:
            break
        library = data[dll:data.index(b"\0", dll)].decode("ascii", "replace")
        if library.lower() not in allowed:
            raise SysError(f"unexpected import library {library}")
        slot = lookup or iat
        while (hint := struct.unpack_from("<I", data, slot)[0]):
            if hint & 0x80000000:
                raise SysError("import by ordinal")
            start = hint + 2
            name = data[start:data.index(b"\0", start)].decode("ascii", "replace")
            if name not in allowed[library.lower()]:
                unknown.add(name)
            names.append(name)
            slot += 4
        import_rva += 20
    if unknown:
        raise SysError("kernel routines outside the allowlist: " + ", ".join(sorted(unknown)))
    return sorted(names)


def main(argv: list[str]) -> int:
    if len(argv) < 2:
        print("usage: verify_wdm_sys.py path/to/DRIVER.SYS [more.def...]", file=sys.stderr)
        return 2
    try:
        allowed: dict[str, set[str]] = {}
        for path in (ALLOWLIST, *argv[2:]):
            text = Path(path).read_text(encoding="ascii")
            allowed.setdefault(library_of(text), set()).update(allowed_imports(text))
        names = check_image(Path(argv[1]).read_bytes(), allowed)
    except (SysError, OSError, ValueError) as exc:
        print(f"WHP-Drivers: WDM image rejected ({argv[1]}): {exc}", file=sys.stderr)
        return 1
    print(f"WHP-Drivers: WDM image layout verified, {len(names)} listed imports "
          "(NOT loaded by Windows)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
