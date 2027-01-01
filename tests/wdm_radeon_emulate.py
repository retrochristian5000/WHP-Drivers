#!/usr/bin/env python3
"""Run WHPR3D.SYS or WHPR3DNT.SYS on an emulated CPU with a simulated Radeon.

Any write to the card, to PCI configuration, or outside the mapped registers
fails the test. So does a PCI port access while interrupts are on. This is a
simulation: it does not show that Windows loads the driver.
"""
from __future__ import annotations

from pathlib import Path
import struct
import sys

from unicorn import (UC_HOOK_INSN, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE)
from unicorn.x86_const import UC_X86_INS_IN, UC_X86_INS_OUT, UC_X86_REG_EFLAGS

from wdm_emulate import (CLEANUP, CLOSE, CREATE, Failure, INVALID_REQUEST, IRP_SIZE,
                         Kernel, NOT_READY, NOT_SUPPORTED, PNP, REMOVE, START, STACK_SLOT,
                         STOP, SUCCESS, SURPRISE, expect)

CONTROL, SURVEY = 0x0E, 0x00226000
TOO_SMALL, NAME_TAKEN = 0xC0000023, 0xC0000035
CARD, MAPPED, SPACE = 0xFEB00000, 0x60000000, 0x10000
OK, BAD_ADDRESS, MEMORY_OFF, NOT_ALONE, NOT_FOUND, NOT_MAPPED, SILENT = range(7)
# Written out here on purpose, separately from r3d_survey.c.
REGISTERS = [0x98F4, 0x5428, 0x86D8, 0x6E70, 0x7A70,
             0x6024, 0x601C, 0x6030, 0x6028, 0x603C, 0x6034,
             0x6048, 0x6040, 0x6054, 0x604C, 0x6060, 0x6058,
             0x265C, 0x2660, 0x2664, 0x98F8, 0x8010, 0x6804, 0x7404, 0x6800, 0x7400,
             0x6818, 0x7418, 0x6810, 0x7410, 0x681C, 0x741C, 0x2024, 0x203C, 0x2038, 0x2034,
             0x3F00, 0x0E50, 0x1410]
REPORT = 4 * (3 + 16 + len(REGISTERS))


def header(device=0x9644, command=7, area2=CARD, high=0, class_code=0x03000000):
    words = [0] * 64
    words[0], words[1], words[2] = device << 16 | 0x1002, command, class_code
    words[4], words[6], words[7] = 0xC0000008, area2, high
    return words


class RadeonKernel(Kernel):
    routines = Kernel.routines | {
        "HalGetBusDataByOffset": (6, False, False),
        "IoCreateSymbolicLink": (2, False, False),
        "IoDeleteSymbolicLink": (1, False, False),
        "IoIsWdmVersionAvailable": (2, False, False),
        "MmMapIoSpace": (4, False, False),
        "MmUnmapIoSpace": (2, False, False),
    }

    def __init__(self, image, base, nt):
        super().__init__(image, base)
        self.nt = nt
        self.version = (1, 0x20) if nt else (1, 0x00)
        expect(("HalGetBusDataByOffset" in self.stubs.values()) == nt, "wrong PCI method")
        self.pci = {0x08: header()}
        self.links, self.maps, self.read = set(), 0, []
        self.refuse_map = self.refuse_link = self.silent = False
        self.selected = self.before = 0x12345678
        self.uc.mem_map(MAPPED, SPACE)
        self.uc.hook_add(UC_HOOK_MEM_READ, self.on_read, begin=MAPPED, end=MAPPED + SPACE - 1)
        self.uc.hook_add(UC_HOOK_MEM_WRITE, self.on_write, begin=MAPPED, end=MAPPED + SPACE - 1)
        self.uc.hook_add(UC_HOOK_INSN, self.on_in, None, 1, 0, UC_X86_INS_IN)
        self.uc.hook_add(UC_HOOK_INSN, self.on_out, None, 1, 0, UC_X86_INS_OUT)
        self.uc.reg_write(UC_X86_REG_EFLAGS, 0x202)
        self.problem = None

    def fail(self, why):
        self.problem = self.problem or why
        self.uc.emu_stop()

    @staticmethod
    def value(reg):
        return reg * 0x10001 ^ 0x00C0FFEE

    def on_read(self, uc, _kind, address, size, _value, _user):
        if not self.maps or size != 4:
            self.fail("register read while not mapped, or not 32 bits")
        reg = address - MAPPED
        self.read.append(reg)
        uc.mem_write(address, struct.pack("<I", 0xFFFFFFFF if self.silent else self.value(reg)))

    def on_write(self, *_args):
        self.fail("the driver wrote to the card")

    def ports_allowed(self):
        if self.nt:
            self.fail("PCI ports used on Windows NT")
        if self.uc.reg_read(UC_X86_REG_EFLAGS) & 0x200:
            self.fail("PCI ports used with interrupts on")

    def on_in(self, _uc, port, size, _user):
        self.ports_allowed()
        if size != 4 or port not in (0xCF8, 0xCFC):
            self.fail(f"unexpected port read {port:#x}")
        if port == 0xCF8:
            return self.selected
        if not self.selected >> 31 or self.selected & 0x7F000003 or self.selected >> 16 & 0xFF:
            self.fail(f"bad PCI address {self.selected:#x}")
        return self.config(self.selected >> 8 & 0xFF, self.selected & 0xFF)

    def on_out(self, _uc, port, size, value, _user):
        self.ports_allowed()
        if size != 4 or port != 0xCF8:
            self.fail(f"unexpected port write {port:#x}")
        self.selected = value

    def config(self, devfn, offset):
        return self.pci[devfn][offset // 4] if devfn in self.pci else 0xFFFFFFFF

    def kernel_call(self, name):
        if self.problem:
            raise Failure(self.problem)
        super().kernel_call(name)

    def call(self, address, *args):
        try:
            result = super().call(address, *args)
        except Exception:
            if self.problem:
                raise Failure(self.problem) from None
            raise
        expect(not self.problem, self.problem)
        expect(self.uc.reg_read(UC_X86_REG_EFLAGS) & 0x200, "interrupts left off")
        return result

    # Kernel routines
    def text(self, string):
        length, room = struct.unpack("<HH", self.uc.mem_read(string, 4))
        expect(room == length + 2, "counted string sizes")
        return bytes(self.uc.mem_read(self.r32(string + 4), length)).decode("utf-16-le")

    def IoCreateDevice(self, driver, extension, name, kind, _flags, _excl, out):
        expect(self.text(name) == "\\Device\\WHPR3D", "device name")
        self.w32(out, self.new_device(driver, extension, kind))
        return SUCCESS

    def IoCreateSymbolicLink(self, link, target):
        expect(self.text(target) == "\\Device\\WHPR3D", "link target")
        if self.refuse_link:
            return NAME_TAKEN
        self.links.add(self.text(link))
        return SUCCESS

    def IoDeleteSymbolicLink(self, link):
        self.links.remove(self.text(link))
        return SUCCESS

    def IoIsWdmVersionAvailable(self, major, minor):
        # A BOOLEAN is one byte: whatever is above it is garbage.
        return 0xABCDEF00 | (self.version >= (major & 0xFF, minor & 0xFF))

    def MmMapIoSpace(self, low, high, size, cache):
        expect((low, high, size, cache) == (CARD, 0, SPACE, 0), "mapped the wrong memory")
        if self.refuse_map:
            return 0
        self.maps += 1
        return MAPPED

    def MmUnmapIoSpace(self, address, size):
        expect((address, size) == (MAPPED, SPACE) and self.maps == 1, "unmap")
        self.maps -= 1

    def HalGetBusDataByOffset(self, kind, bus, slot, buffer, offset, length):
        expect((kind, bus, length) == (4, 0, 4) and slot < 256, "configuration request")
        devfn = (slot & 31) << 3 | slot >> 5
        if devfn not in self.pci:
            self.w32(buffer, 0xFFFF)                  # as Windows: no such device
            return 2
        self.w32(buffer, self.config(devfn, offset))
        return 4

    def ask(self, code=SURVEY, room=REPORT):
        """A program's control request. Returns the status and the answer."""
        buffer = self.alloc(max(room, 4))
        self.uc.mem_write(buffer, b"\xEE" * max(room, 4))
        irp, done = self.send_control(buffer, code, room)
        used = self.r32(irp + 0x1C)
        expect(used <= room, "answer longer than the buffer")
        return done, struct.unpack(f"<{used // 4}I", self.uc.mem_read(buffer, used))

    def send_control(self, buffer, code, room):
        slots = self.r8(self.device + 0x30)
        irp = self.alloc(IRP_SIZE + STACK_SLOT * slots)
        self.w32(irp + 0x0C, buffer)
        self.w8(irp + 0x22, slots)
        self.w8(irp + 0x23, slots)
        slot = irp + IRP_SIZE + STACK_SLOT * (slots - 1)
        self.w32(irp + 0x60, slot)
        self.w8(slot, CONTROL)
        self.w32(slot + 4, room)
        self.w32(slot + 12, code)
        self.w32(slot + 0x14, self.device)
        returned = self.call(self.r32(self.driver + 0x38 + 4 * CONTROL), self.device, irp)
        expect(self.completed.get(irp) == returned, "control request not completed properly")
        expect(not self.maps, "registers left mapped")
        expect(self.nt or self.selected == self.before, "PCI address port not restored")
        return irp, returned


def reads(k):
    expect(k.ask()[0] == NOT_READY, "answered before start")
    k.pnp(START)
    expect(k.links == NAME, "program name missing")
    expect(k.send(CREATE) == SUCCESS, "open")
    for _ in range(2):
        k.read.clear()
        status, words = k.ask()
        expect(status == SUCCESS and words[:3] == (2, OK, 8), f"answer {words[:3]}")
        expect(list(words[3:19]) == header()[:16], "PCI bytes")
        expect(list(words[19:]) == [k.value(r) for r in REGISTERS], "register values")
        expect(sorted(k.read) == sorted(REGISTERS + [0x8010]), "registers read")
    expect(k.ask(room=REPORT - 1) == (TOO_SMALL, ()), "short buffer")
    expect(k.ask(room=0) == (TOO_SMALL, ()), "no buffer")
    expect(k.ask(code=SURVEY + 4) == (INVALID_REQUEST, ()), "unknown request")
    expect(k.ask(code=SURVEY + 3) == (INVALID_REQUEST, ()), "uncopied buffer")
    expect(k.send(CLOSE) == SUCCESS, "close")
    k.pnp(STOP)
    expect(k.ask()[0] == NOT_READY, "answered after stop")
    k.pnp(REMOVE)


def refuses(k):
    cases = [
        ({}, NOT_FOUND), ({8: header(0x9640)}, NOT_FOUND),
        ({8: header(class_code=0x04030000)}, NOT_FOUND),
        ({8: header(), 16: header(0x9645)}, NOT_ALONE),
        ({8: header(command=5)}, MEMORY_OFF), ({8: header(area2=CARD | 1)}, BAD_ADDRESS),
        ({8: header(area2=CARD | 2)}, BAD_ADDRESS), ({8: header(area2=0)}, BAD_ADDRESS),
        ({8: header(area2=CARD | 4, high=1)}, BAD_ADDRESS),
        ({8: header(area2=CARD + 0x100)}, BAD_ADDRESS),
    ]
    k.pnp(START)
    for k.pci, wanted in cases:
        status, words = k.ask()
        expect(status == SUCCESS and words[1] == wanted and not any(words[19:]),
               f"expected {wanted}, got {words[1]}")
        expect(not k.read, "read registers after a refusal")
    k.pci = {0xFF: header(0x9645, area2=CARD | 4)}    # last place, 64-bit address
    expect(k.ask()[1][1:3] == (OK, 0xFF), "64-bit address below 4 GB")
    k.refuse_map = True
    expect(k.ask()[1][1] == NOT_MAPPED, "map refused")
    k.refuse_map, k.silent = False, True
    k.read.clear()
    expect(k.ask()[1][1] == SILENT and k.read == [0x8010], "silent chip")
    k.pnp(REMOVE)


NAME = {"\\DosDevices\\WHPR3D"}


def windows_98(k):
    """Disabling is only a stop, and a failed start is followed by one."""
    expect(not k.links, "name visible before start")
    k.pnp(START)
    expect(k.links == NAME and k.send(CREATE) == SUCCESS, "start")
    k.pnp(STOP)                                       # with a program still open
    expect(not k.links, "a disabled device still has its name")
    expect(k.ask()[0] == NOT_READY and not k.read, "answered while disabled")
    expect(k.send(CLOSE) == SUCCESS, "close after disable")
    k.pnp(START)
    expect(k.links == NAME and k.ask()[1][1] == OK, "enabled again")
    k.pnp(STOP)
    k.refuse_link = True
    expect(k.send(PNP, START) == NAME_TAKEN, "start without a name")
    expect(k.ask()[0] == NOT_READY, "answered after a failed start")
    k.pnp(STOP, REMOVE)


def windows_xp(k):
    """A surprise is announced first; removal waits until programs let go."""
    k.pnp(START)
    expect(k.send(CREATE) == SUCCESS and k.ask()[1][1] == OK, "start")
    k.pnp(SURPRISE)
    expect(not k.links, "the name outlived a surprise removal")
    k.read.clear()
    expect(k.ask()[0] == NOT_READY and not k.read, "touched a card that is gone")
    expect(k.send(CLEANUP) == SUCCESS and k.send(CLOSE) == SUCCESS, "close")
    k.pnp(REMOVE)


def name_taken(k):
    """Another copy has the name; Windows 2000 and later remove at once."""
    k.refuse_link = True
    expect(k.send(PNP, START) == NAME_TAKEN, "start without a name")
    k.pnp(REMOVE)


def main(argv):
    if len(argv) < 2:
        print("usage: wdm_radeon_emulate.py path/to/WHPR3D.SYS...", file=sys.stderr)
        return 2
    runs = 0
    for path in map(Path, argv[1:]):
        nt = path.stem.upper().endswith("NT")
        image = path.read_bytes()
        for scenario in (name_taken, reads, refuses, windows_98, windows_xp):
            for base in (0x00010000, 0x0F7E3000):
                k = RadeonKernel(image, base, nt)
                try:
                    k.start_driver()
                    k.add_device()
                    scenario(k)
                    k.finish()
                    expect(not k.links, "program name left behind")
                except Exception as exc:
                    print(f"FAILED {path.name} {scenario.__name__} base={base:#x}: {exc}",
                          file=sys.stderr)
                    return 1
                runs += 1
        for version in ((1, 0x00), (1, 0x05), (1, 0x10), (1, 0x20), (1, 0x30)):
            k = RadeonKernel(image, 0x00010000, nt)
            k.version = version
            status = k.call(k.entry, k.new_driver(), k.alloc(8))
            wanted = SUCCESS if nt == (version >= (1, 0x10)) else NOT_SUPPORTED
            if status != wanted:
                print(f"FAILED {path.name} on WDM {version}: {status:#x}", file=sys.stderr)
                return 1
            runs += 1
    print(f"WHP-Drivers: Radeon register reader passed {runs} emulated runs, no write to "
          "the card (simulated kernel and card, NOT Windows)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
