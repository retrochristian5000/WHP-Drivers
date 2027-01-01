#!/usr/bin/env python3
"""Validate a standalone 386 DOS flat image against its ELF32 input."""
import argparse
from pathlib import Path
import struct


def text_size(obj):
    if len(obj) < 52 or obj[:7] != b"\x7fELF\x01\x01\x01":
        raise ValueError("expected little-endian ELF32 object")
    if struct.unpack_from("<HHI", obj, 16) != (1, 3, 1):
        raise ValueError("expected relocatable i386 ELF object")
    offset, = struct.unpack_from("<I", obj, 32)
    entry_size, count, names_index = struct.unpack_from("<HHH", obj, 46)
    if (entry_size != 40 or not count or not 0 < names_index < count or
            offset < 52 or offset + entry_size * count > len(obj)):
        raise ValueError("invalid ELF section table")
    sections = [struct.unpack_from("<10I", obj, offset + i * entry_size)
                for i in range(count)]
    names = sections[names_index]
    if names[1] != 3 or names[4] + names[5] > len(obj):
        raise ValueError("invalid ELF section names")
    table = obj[names[4]:names[4] + names[5]]
    text = []
    for name, kind, flags, _, start, size, *_ in sections:
        end = table.find(b"\0", name)
        if end < 0:
            raise ValueError("invalid ELF section name")
        label = table[name:end]
        if label == b".text":
            if kind != 1 or flags & 6 != 6 or start + size > len(obj):
                raise ValueError("invalid executable .text section")
            text.append(size)
        elif flags & 2 and size:
            raise ValueError("unexpected allocated section: " + label.decode("ascii", "replace"))
    if len(text) != 1 or not text[0]:
        raise ValueError("expected exactly one nonempty .text section")
    return text[0]


def verify_flat(obj, image, kind):
    size = text_size(obj)
    origin = 0 if kind == "sys" else 0x100
    if len(image) != size or origin + size > 0xff00:
        raise ValueError("flat image size differs from the linked segment or exceeds limit")
    if kind == "sys":
        if size <= 18 or image[:6] != b"\xff\xff\xff\xff\x00\xc8":
            raise ValueError("invalid DOS character device header")
        strategy, interrupt = struct.unpack_from("<HH", image, 6)
        if (not (18 <= strategy < size and 18 <= interrupt < size)
                or strategy == interrupt or image[10:18] != b"WHPHLY2 "):
            raise ValueError("invalid DOS device name or entry points")
    elif kind == "com":
        if image[:2] in (b"MZ", b"ZM"):
            raise ValueError("MZ program is not a flat COM image")
    else:
        raise ValueError("unknown DOS image kind")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("kind", choices=("sys", "com"))
    parser.add_argument("object", type=Path)
    parser.add_argument("image", type=Path)
    args = parser.parse_args()
    try:
        image = args.image.read_bytes()
        verify_flat(args.object.read_bytes(), image, args.kind)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))
    print(f"DOS {args.kind.upper()} image: {len(image)} bytes; ELF32 i386 layout verified")


if __name__ == "__main__":
    main()
