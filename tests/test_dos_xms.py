"""Run the linked WHPPROBE transport against a simulated real-mode XMS manager."""
import re
import struct
import sys
from pathlib import Path


def run(directory):
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_INTR, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CS,
                                  UC_X86_REG_DS, UC_X86_REG_DX, UC_X86_REG_ES,
                                  UC_X86_REG_SP, UC_X86_REG_SS, UC_X86_REG_IP)
    image = (directory / "WHPPROBE.EXE").read_bytes()
    symbols = (directory / "WHPPROBE.MAP").read_text(errors="replace")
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

    def invoke(name, request=0):
        match = re.search(r"(?im)^\s*([0-9a-f]+):([0-9a-f]+)[*+ ]*\s+_?"
                          + name + r"_?\b", symbols)
        assert match, [line for line in symbols.splitlines() if "xms" in line.lower()]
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
