"""Exercise actual 16-bit DOS device and QEMM-compatible query transports."""
import struct
import sys
from pathlib import Path


def run(directory):
    from dos_linked import linked_probe
    from unicorn import UC_HOOK_INTR
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX,
                                   UC_X86_REG_CX, UC_X86_REG_DX,
                                   UC_X86_REG_DI, UC_X86_REG_DS,
                                   UC_X86_REG_ES, UC_X86_REG_EFLAGS)
    cpu, record, invoke = linked_probe(directory)
    calls = []

    def dos(uc, vector, _):
        ax = uc.reg_read(UC_X86_REG_AX)
        calls.append((vector, ax))
        carry = 0
        if vector == 0x21:
            if ax == 0x3d00:
                ds = uc.reg_read(UC_X86_REG_DS)
                dx = uc.reg_read(UC_X86_REG_DX)
                assert bytes(uc.mem_read(ds * 16 + dx, len(device_name))) == device_name
                uc.reg_write(UC_X86_REG_AX, 2 if absent else 5)
                carry = absent
            elif ax == 0x4400:
                assert uc.reg_read(UC_X86_REG_BX) == 5
                uc.reg_write(UC_X86_REG_DX, device_word)
                carry = ioctl_error
            elif ax == 0x3e00:
                assert uc.reg_read(UC_X86_REG_BX) == 5
                carry = close_error
            else:
                raise AssertionError(hex(ax))
        else:
            assert vector == 0x67 and ax == 0x3f00
            assert uc.reg_read(UC_X86_REG_CX) == 0x5145
            assert uc.reg_read(UC_X86_REG_DX) == 0x4d4d
            assert uc.reg_read(UC_X86_REG_ES) == 0
            assert uc.reg_read(UC_X86_REG_DI) == 0
            uc.reg_write(UC_X86_REG_AX, ah << 8)
            uc.reg_write(UC_X86_REG_ES, segment)
            uc.reg_write(UC_X86_REG_DI, offset)
            carry = 1  # EMS-style status is in AH, not CF.
        uc.reg_write(UC_X86_REG_EFLAGS,
                     (uc.reg_read(UC_X86_REG_EFLAGS) & ~1) | int(carry))

    cpu.hook_add(UC_HOOK_INTR, dos)
    for device_name in (b"QEMM386$\0", b"386MAX$$\0"):
        for absent, device_word, ioctl_error, close_error, expected in (
            (True, 0, False, False, 0),
            (False, 0x80, False, False, 1),
            (False, 0, False, False, 2),
            (False, 0x80, True, False, 3),
            (False, 0x80, False, True, 4),
        ):
            cpu.mem_write(record, device_name)
            calls.clear()
            invoke("whp_memmgr_device_query")
            assert cpu.reg_read(UC_X86_REG_AX) == expected
            assert calls == ([(0x21, 0x3d00)] if absent else
                             [(0x21, 0x3d00), (0x21, 0x4400), (0x21, 0x3e00)])
    for ready, ah, segment, offset, expected in (
        (0, 0, 0x7000, 0x100, 0),
        (1, 0x84, 0x7000, 0x100, 1),
        (1, 0, 0, 0, 2),
        (1, 0, 0xb800, 0, 2),
        (1, 0, 0xffff, 0xffff, 2),
        (1, 0, 0x7000, 0x100, 3),
        (1, 0, 0xf000, 0x100, 3),
    ):
        cpu.mem_write(record, bytes([0xff] * 8))
        calls.clear()
        invoke("whp_memmgr_qpi_query", ready)
        got = struct.unpack("<4H", cpu.mem_read(record, 8))
        assert got == ((expected, ah, segment, offset) if ready else (0, 0, 0, 0)), got
        assert calls == ([(0x67, 0x3f00)] if ready else [])
    print("WHPPROBE linked manager identity: 17 device and QPI transport cases passed")


if __name__ == "__main__":
    run(Path(sys.argv[1]))
