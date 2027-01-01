"""Load a WHPPROBE MZ image and invoke small-model Watcom functions."""
import re
import struct


def linked_probe(directory, stem="WHPPROBE"):
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_CS,
                                  UC_X86_REG_DS, UC_X86_REG_DX, UC_X86_REG_ES,
                                  UC_X86_REG_SP, UC_X86_REG_SS, UC_X86_REG_IP)
    image = (directory / (stem + ".EXE")).read_bytes()
    symbols = (directory / (stem + ".MAP")).read_text(errors="replace")
    base, data = 0x1000, 0x5000
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    count, header = struct.unpack_from("<HH", image, 6)
    table, = struct.unpack_from("<H", image, 24)
    code = bytearray(image[header * 16:])
    for i in range(count):
        off, seg = struct.unpack_from("<HH", image, table + 4 * i)
        pos = 16 * seg + off
        value, = struct.unpack_from("<H", code, pos)
        struct.pack_into("<H", code, pos, (value + base) & 0xffff)
    cpu.mem_write(base * 16, bytes(code))
    record = data * 16 + 0x200

    def invoke(name, request=0):
        match = re.search(r"(?im)^\s*([0-9a-f]+):([0-9a-f]+)[*+ ]*\s+_?"
                          + name + r"_?\b", symbols)
        assert match, [line for line in symbols.splitlines() if name in line.lower()]
        cs = base + int(match[1], 16)
        ip = int(match[2], 16)
        # Small-model Watcom register convention: AX = near pointer, DX = request.
        for reg, value in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, data),
                           (UC_X86_REG_ES, data), (UC_X86_REG_SS, data),
                           (UC_X86_REG_SP, 0xf000), (UC_X86_REG_AX, 0x200),
                           (UC_X86_REG_DX, request)):
            cpu.reg_write(reg, value)
        cpu.mem_write(data * 16 + 0xf000, struct.pack("<H", 0xff00))
        cpu.emu_start(cs * 16 + ip, cs * 16 + 0xff00, count=10000)
        assert cpu.reg_read(UC_X86_REG_IP) == 0xff00, name
        assert cpu.reg_read(UC_X86_REG_SP) == 0xf002
        assert cpu.reg_read(UC_X86_REG_DS) == data

    return cpu, record, invoke
