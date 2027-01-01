"""Check the INT 67h guard inside the actual 16-bit WHPPROBE executable."""
import sys
from pathlib import Path


def run(directory):
    from dos_linked import linked_probe
    from unicorn import UC_HOOK_INTR, UC_HOOK_MEM_READ
    from unicorn.x86_const import UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_ES
    cpu, _, invoke = linked_probe(directory)
    interrupts = []
    aperture_reads = []

    def vector(uc, number, _):
        ax = uc.reg_read(UC_X86_REG_AX)
        interrupts.append((number, ax))
        if number == 0x21 and ax == 0x3567:
            uc.reg_write(UC_X86_REG_ES, segment)
            uc.reg_write(UC_X86_REG_BX, offset)
        else:
            assert number == 0x67, interrupts
            uc.reg_write(UC_X86_REG_AX, {0x4000: 0, 0x4600: version,
                                         0x4200: 0, 0x4100: 0}[ax])

    def video_read(uc, access, address, size, value, user):
        aperture_reads.append(address)

    cpu.hook_add(UC_HOOK_INTR, vector)
    cpu.hook_add(UC_HOOK_MEM_READ, video_read, begin=0xa0000, end=0xbffff)
    get = [(0x21, 0x3567)]
    identify = get + [(0x67, 0x4000), (0x67, 0x4600)]
    active = identify + [(0x67, 0x4200), (0x67, 0x4100)]
    for segment, offset, signature, version, expected in (
        (0, 0, None, 0, get),
        (0xb800, 0x100, None, 0, get),
        (0xffff, 0xffff, None, 0, get),
        (0x7000, 0x100, b"EMMXXXXO", 0, get),
        (0xd000, 0x100, b"EMMXXXX0", 0x8400, identify),
        (0x7000, 0x100, b"EMMXXXX0", 0x40, active),
    ):
        interrupts.clear()
        if signature:
            cpu.mem_write(segment * 16 + 10, signature)
        invoke("whp_ems_probe")
        assert interrupts == expected, (segment, interrupts, expected)
        assert not aperture_reads, aperture_reads
    print("WHPPROBE linked EMS: absent, unsafe, unrelated and active vectors passed")


if __name__ == "__main__":
    run(Path(sys.argv[1]))
