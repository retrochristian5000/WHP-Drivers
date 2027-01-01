"""Exercise the shared HDA classifier from the actual linked DOS EXE."""
import struct
import sys
from pathlib import Path


def run(directory):
    from dos_linked import linked_probe
    from unicorn import UC_HOOK_INTR, UC_HOOK_INSN
    from unicorn.x86_const import UC_X86_REG_AX, UC_X86_INS_IN, UC_X86_INS_OUT
    cpu, record, invoke = linked_probe(directory)

    def unexpected(*args):
        raise AssertionError("HDA snapshot decoder must not call BIOS or ports")

    cpu.hook_add(UC_HOOK_INTR, unexpected)
    cpu.hook_add(UC_HOOK_INSN, unexpected, None, 1, 0, UC_X86_INS_IN)
    cpu.hook_add(UC_HOOK_INSN, unexpected, None, 1, 0, UC_X86_INS_OUT)
    fixtures = (
        (0x8086, 0x2668, 4, 3, 0, 0, 64, 1),
        (0x8086, 0x27d8, 4, 3, 0, 0, 64, 1),
        (0x8086, 0x293e, 4, 3, 0, 0x80, 64, 1),
        (0x8086, 0x1234, 4, 3, 0, 0, 64, 1),
        (0x1022, 0x780d, 4, 3, 0, 0, 64, 1),
        (0x1002, 0xaa01, 4, 3, 0, 0, 64, 1),
        (0x8086, 0x2668, 4, 1, 0, 0, 64, 0),
        (0x8086, 0x2668, 4, 3, 1, 0, 64, 0),
        (0x8086, 0x2668, 4, 3, 0, 1, 64, 0),
        (0xffff, 0xffff, 4, 3, 0, 0, 64, 0),
        (0x8086, 0x2668, 4, 3, 0, 0, 63, 0),
    )
    for vendor, device, cls, sub, pi, header, length, expected in fixtures:
        cfg = bytearray(64)
        struct.pack_into("<HH", cfg, 0, vendor, device)
        cfg[9:12] = bytes((pi, sub, cls))
        cfg[14] = header
        struct.pack_into("<II", cfg, 16, 0x00100004, 1)
        cpu.mem_write(record, bytes(cfg))
        invoke("whp_hda_is_candidate", length)
        assert cpu.reg_read(UC_X86_REG_AX) == expected
        assert bytes(cpu.mem_read(record, 64)) == bytes(cfg)
    print(f"WHPPROBE linked HDA classifier: {len(fixtures)} read-only cases passed")


if __name__ == "__main__":
    run(Path(sys.argv[1]))
