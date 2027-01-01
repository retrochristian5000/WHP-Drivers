"""Exercise real linked 16-bit E820 transport without touching RAM hardware."""
import struct
import sys
from pathlib import Path


def run(directory):
    from dos_linked import linked_probe
    from unicorn import UC_HOOK_INTR
    from unicorn.x86_const import (
        UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX,
        UC_X86_REG_EFLAGS, UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_DI,
        UC_X86_REG_SI, UC_X86_REG_AX,
    )

    cpu, record, invoke = linked_probe(directory)
    calls = []

    def intr(uc, vector, _):
        read, write = uc.reg_read, uc.reg_write
        assert vector == 0x15
        assert read(UC_X86_REG_EAX) == 0xe820
        assert read(UC_X86_REG_EDX) == 0x534d4150
        assert read(UC_X86_REG_ECX) == 24
        assert read(UC_X86_REG_EBX) == token
        addr = read(UC_X86_REG_ES) * 16 + read(UC_X86_REG_DI)
        assert addr == record + 14
        calls.append(addr)
        uc.mem_write(addr, struct.pack("<QQII", 0x100000000, 0x200000000, 1, 1))
        write(UC_X86_REG_EAX, 0x534d4150)
        write(UC_X86_REG_EBX, next_token)
        write(UC_X86_REG_ECX, 24)
        write(UC_X86_REG_EFLAGS, (read(UC_X86_REG_EFLAGS) & ~1) | carry)
        # Buggy BIOSes may clobber segment/index registers. Restore them.
        write(UC_X86_REG_DS, 0x1234)
        write(UC_X86_REG_ES, 0x4321)
        write(UC_X86_REG_SI, 0x7777)

    cpu.hook_add(UC_HOOK_INTR, intr)
    for token, next_token, carry in ((0, 0x87654321, 0),
                                      (0x87654321, 0, 0),
                                      (0xabcdef01, 0x12345678, 1)):
        cpu.mem_write(record, struct.pack("<IIIH", token, 0, 24, 1) + bytes(24))
        invoke("whp_e820_query")
        assert cpu.reg_read(UC_X86_REG_AX) == 1
        cont, sig, size, flags = struct.unpack("<IIIH", cpu.mem_read(record, 14))
        assert (cont, sig, size, flags & 1) == (next_token, 0x534d4150, 24, carry)
        assert struct.unpack("<QQII", cpu.mem_read(record + 14, 24)) == (
            0x100000000, 0x200000000, 1, 1)
        assert cpu.reg_read(UC_X86_REG_ES) == 0x5000
    assert calls == [record + 14] * 3
    print("WHPPROBE E820 linked transport: full-width registers and buffer passed")


if __name__ == "__main__":
    run(Path(sys.argv[1]))
