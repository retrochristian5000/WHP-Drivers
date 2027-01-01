"""Verify the linked OpenWatcom INT 2Fh transport (no mode entry)."""
import struct
import sys
from pathlib import Path


def run(directory):
    from dos_linked import linked_probe
    from unicorn import UC_HOOK_INTR
    from unicorn.x86_const import (
        UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX, UC_X86_REG_DX,
        UC_X86_REG_SI, UC_X86_REG_DI, UC_X86_REG_ES,
    )

    cpu, record, invoke = linked_probe(directory)
    calls = []

    def interrupt(uc, vector, _):
        read, write = uc.reg_read, uc.reg_write
        assert vector == 0x2f and read(UC_X86_REG_AX) == 0x1687
        assert all(read(reg) == 0xffff for reg in
                   (UC_X86_REG_BX, UC_X86_REG_CX, UC_X86_REG_DX, UC_X86_REG_SI))
        assert read(UC_X86_REG_ES) == 0 and read(UC_X86_REG_DI) == 0
        calls.append(vector)
        for reg, val in zip((UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX,
                             UC_X86_REG_DX, UC_X86_REG_SI, UC_X86_REG_ES,
                             UC_X86_REG_DI), reply):
            write(reg, val)

    cpu.hook_add(UC_HOOK_INTR, interrupt)
    for reply in ((0, 1, 3, 0x005a, 0x123, 0x9000, 0x5678),
                  (0x1687, 0xffff, 0xffff, 0xffff, 0xffff, 0, 0),
                  (0, 0, 2, 0x0100, 0, 0xabcd, 0x1234)):
        cpu.mem_write(record, bytes([0xaa] * 14))
        invoke("whp_dpmi_query")
        assert struct.unpack("<7H", cpu.mem_read(record, 14)) == reply
    assert calls == [0x2f] * 3
    print("WHPPROBE DPMI linked installation query: all seven registers passed")


if __name__ == "__main__":
    run(Path(sys.argv[1]))
