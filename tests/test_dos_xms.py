"""Run the linked WHPPROBE transport against a simulated real-mode XMS manager."""
import struct
import sys
from pathlib import Path


def run(directory):
    from dos_linked import linked_probe
    from unicorn import UC_HOOK_INTR, UC_HOOK_CODE
    from unicorn.x86_const import UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_ES
    cpu, record, invoke = linked_probe(directory)
    entry = 0x70100
    calls = []
    interrupts = []

    def multiplex(uc, vector, _):
        ax = uc.reg_read(UC_X86_REG_AX)
        assert vector == 0x2f and ax in (0x4300, 0x4310), (vector, ax)
        interrupts.append(ax)
        if ax == 0x4300:
            uc.reg_write(UC_X86_REG_AX, 0x4380)
        else:
            uc.reg_write(UC_X86_REG_ES, 0x7000)
            uc.reg_write(UC_X86_REG_BX, 0x0100)

    def manager(uc, address, size, _):
        assert address == entry and uc.reg_read(UC_X86_REG_BX) == 0
        calls.append(uc.reg_read(UC_X86_REG_AX))

    cpu.hook_add(UC_HOOK_INTR, multiplex)
    cpu.hook_add(UC_HOOK_CODE, manager, begin=entry, end=entry)
    # Return distinguishable high halves and BL, then RETF to the caller.
    cpu.mem_write(entry, bytes.fromhex("66 b8 00 03 02 00 66 ba 01 00 08 00 "
                                        "66 b9 ff ff ff 8f bb 00 12 cb"))

    invoke("whp_xms_find")
    assert interrupts == [0x4300, 0x4310] and cpu.reg_read(UC_X86_REG_AX) == 1
    assert bytes(cpu.mem_read(record, 4)) == struct.pack("<HH", 0x100, 0x7000)
    for function in (0, 0x700, 0x800, 0x8800):
        invoke("whp_xms_call", function)
        result = struct.unpack("<IIIH", cpu.mem_read(record + 4, 14))
        expected = (0x20300, 0x80001, 0x8fffffff, 0x1200) if function == 0x8800 else (
            0x300, 1, 0, 0x1200)
        assert result == expected, (function, result)
    for refused in (0x100, 0x300, 0x900, 0x8900):
        invoke("whp_xms_call", refused)
    assert calls == [0, 0x700, 0x800, 0x8800], calls
    print("WHPPROBE linked XMS: multiplex, far calls and 32-bit returns passed")


if __name__ == "__main__":
    run(Path(sys.argv[1]))
