"""Check boot volume lookup in the linked real-mode WHPPROBE."""
import sys
from pathlib import Path


def run(directory):
    from dos_linked import linked_probe
    from unicorn import UC_HOOK_INTR
    from unicorn.x86_const import UC_X86_REG_AX, UC_X86_REG_DX, UC_X86_REG_EFLAGS

    cpu, _, invoke = linked_probe(directory)
    calls = []

    def dos(uc, vector, _):
        assert vector == 0x21 and uc.reg_read(UC_X86_REG_AX) == 0x3305
        calls.append(vector)
        uc.reg_write(UC_X86_REG_DX, drive)
        uc.reg_write(UC_X86_REG_AX, result)
        uc.reg_write(UC_X86_REG_EFLAGS, (uc.reg_read(UC_X86_REG_EFLAGS) & ~1) | carry)

    cpu.hook_add(UC_HOOK_INTR, dos)
    for drive, result, carry, expected in (
        (1, 5, 0, 1), (3, 5, 0, 3), (26, 5, 0, 26),
        (0, 5, 0, 0), (27, 5, 0, 0), (3, 0xff, 0, 0), (3, 5, 1, 0)
    ):
        calls.clear()
        invoke("whp_stacks_boot_drive")
        assert calls == [0x21] and cpu.reg_read(UC_X86_REG_AX) == expected
    print("WHPPROBE linked STACKS: boot drive and invalid DOS replies passed")


if __name__ == "__main__":
    run(Path(sys.argv[1]))
