"""Check DOS console detection, BIOS screen clearing and page boundaries in the MZ."""
import struct
import sys
from pathlib import Path


def run(directory):
    from dos_linked import linked_probe
    from unicorn import UC_HOOK_INTR
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX,
                                   UC_X86_REG_DX, UC_X86_REG_EFLAGS)

    cpu, record, invoke = linked_probe(directory)
    calls = []

    def interrupt(uc, vector, _):
        read, write = uc.reg_read, uc.reg_write
        ax, bx = read(UC_X86_REG_AX), read(UC_X86_REG_BX)
        cx, dx = read(UC_X86_REG_CX), read(UC_X86_REG_DX)
        if vector == 0x21:
            assert ax == 0x4400 and bx in (0, 1)
            calls.append(bx)
            info = devices[bx]
            write(UC_X86_REG_DX, info or 0)
            write(UC_X86_REG_EFLAGS, (read(UC_X86_REG_EFLAGS) & ~1) |
                  int(info is None))
            return
        assert vector == 0x10, vector
        calls.append(ax)
        if ax == 0x0f00:
            write(UC_X86_REG_AX, (width << 8) | mode)
            write(UC_X86_REG_BX, page << 8)
        elif ax == 0x0600:
            assert bx == 0x0700 and cx == 0
            assert dx == ((height - 1) << 8) | (width - 1)
            write(UC_X86_REG_BX, 0)  # Page must survive a clobbered BH.
        elif ax == 0x0200:
            assert bx == page << 8 and dx == 0
        elif ax == 0x0300:
            assert bx == page << 8
            write(UC_X86_REG_DX, row << 8)
        else:
            raise AssertionError(hex(ax))

    cpu.hook_add(UC_HOOK_INTR, interrupt)
    for devices, expected, handles in (
        ((0x80d3, 0x80d3), 1, [0, 1]), ((0x81, 0x82), 1, [0, 1]),
        ((0x02, 0x83), 0, [0]), ((0x83, 0x02), 0, [0, 1]),
        ((0x84, 0x83), 0, [0]), ((0x83, 0x87), 0, [0, 1]),
        ((0x83, 0x80), 0, [0, 1]), ((0x82, 0x83), 0, [0]),
        ((None, 0x83), 0, [0]), ((0x83, None), 0, [0, 1])
    ):
        calls.clear()
        invoke("whp_menu_console")
        assert calls == handles and cpu.reg_read(UC_X86_REG_AX) == expected

    # Input mode, columns, active page, BDA row byte, page bytes, expected rows.
    for mode, width, page, last, size, height in (
        (0, 40, 3, 0, 2048, 25), (1, 40, 7, 24, 2048, 25),
        (2, 80, 1, 24, 4096, 25), (3, 80, 2, 42, 8192, 43),
        (0x83, 80, 1, 49, 8192, 50), (7, 80, 0, 255, 4096, 25),
        (3, 132, 0, 29, 8192, 30), (3, 80, 0, 49, 4096, 25),
        (0x13, 40, 0, 24, 4096, 0), (3, 0, 0, 24, 4096, 0),
        (3, 80, 8, 24, 4096, 0)
    ):
        calls.clear()
        cpu.mem_write(record, bytes([255] * 3))
        cpu.mem_write(0x484, bytes([last]))
        cpu.mem_write(0x44c, struct.pack("<H", size))
        invoke("whp_menu_clear_text")
        assert cpu.reg_read(UC_X86_REG_AX) == int(bool(height))
        if not height:
            assert calls == [0x0f00] and cpu.mem_read(record, 3) == bytes(3)
            calls.clear()
            invoke("whp_menu_fits", 5)
            assert not calls and cpu.reg_read(UC_X86_REG_AX) == 1
            continue
        assert calls == [0x0f00, 0x0600, 0x0200]
        assert cpu.mem_read(record, 3) == bytes([width, height, page])
        for row, fits in ((0, 1), (height - 7, 1), (height - 6, 0), (255, 0)):
            calls.clear()
            invoke("whp_menu_fits", 5)
            assert calls == [0x0300] and cpu.reg_read(UC_X86_REG_AX) == fits
    print("WHPPROBE linked menu: console handles, active pages and pagination passed")


if __name__ == "__main__":
    run(Path(sys.argv[1]))
