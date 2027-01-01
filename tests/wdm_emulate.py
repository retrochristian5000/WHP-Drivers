#!/usr/bin/env python3
"""Run the built WDM skeleton .SYS on an emulated x86 CPU (opt-in).

The real driver file is relocated, linked to a small simulated kernel, and
sent the Plug and Play sequences that Windows 98 and Windows 2000 document.
Structure offsets are written out here on purpose, separately from the header
used to build the driver, so a wrong layout fails.

This is a simulation. It does not show that Windows loads the driver.
Needs the "unicorn" Python package.
"""
from __future__ import annotations

from pathlib import Path
import struct
import sys

from unicorn import UC_ARCH_X86, UC_HOOK_CODE, UC_MODE_32, Uc
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBP, UC_X86_REG_EBX,
                               UC_X86_REG_ECX, UC_X86_REG_EDI, UC_X86_REG_EDX,
                               UC_X86_REG_EIP, UC_X86_REG_ESI, UC_X86_REG_ESP)

SUCCESS, PENDING = 0x00000000, 0x00000103
UNSUCCESSFUL, INVALID_REQUEST = 0xC0000001, 0xC0000010
BUSY = 0x80000011
MORE_PROCESSING, NOT_READY, NOT_SUPPORTED = 0xC0000016, 0xC00000A3, 0xC00000BB
CREATE, CLOSE, READ, CLEANUP = 0x00, 0x02, 0x03, 0x12
POWER, WMI, PNP = 0x16, 0x17, 0x1B
START, QUERY_REMOVE, REMOVE, CANCEL_REMOVE = 0, 1, 2, 3
STOP, QUERY_STOP, CANCEL_STOP, QUERY_CAPS, SURPRISE = 4, 5, 6, 9, 0x17

STUBS, HEAP, STACK = 0x70000000, 0x20000000, 0x30000000
RETURN = STUBS + 0xF00
STACK_SLOT, IRP_SIZE = 0x24, 0x70
SAVED = (UC_X86_REG_EBX, UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP)


class Failure(AssertionError):
    pass


def expect(condition, message):
    if not condition:
        raise Failure(message)


class Kernel:
    """The few kernel routines the skeleton imports, plus a fake bus driver."""

    # Name: (stack words, in registers, caller cleans the stack)
    routines = {
        "IofCallDriver": (0, True, False),
        "IofCompleteRequest": (0, True, False),
        "memcpy": (3, False, True),
        "IoAttachDeviceToDeviceStack": (2, False, False),
        "IoCreateDevice": (7, False, False),
        "IoDeleteDevice": (1, False, False),
        "IoDetachDevice": (1, False, False),
        "KeInitializeEvent": (3, False, False),
        "KeSetEvent": (3, False, False),
        "KeWaitForSingleObject": (5, False, False),
        "PoCallDriver": (2, False, False),
        "PoStartNextPowerIrp": (1, False, False),
    }

    def __init__(self, image: bytes, base: int):
        self.uc = Uc(UC_ARCH_X86, UC_MODE_32)
        self.uc.mem_map(STUBS, 0x1000)
        self.uc.mem_write(STUBS, b"\xC3" * 0x1000)     # never run; hook stops first
        self.uc.mem_map(STACK, 0x10000)
        self.uc.hook_add(UC_HOOK_CODE, lambda uc, *_: uc.emu_stop(),
                         begin=STUBS, end=STUBS + 0xFFF)
        self.uc.reg_write(UC_X86_REG_ESP, STACK + 0xF000)
        self.next_page = HEAP
        self.stubs: dict[int, str] = {}
        self.completed: dict[int, int] = {}
        self.deleted: list[int] = []
        self.detached = 0
        self.power_ready = 0
        self.held: list[int] = []        # IRPs the bus has not finished yet
        self.bus_holds = False
        self.bus_status: dict[int, int] = {}  # PnP minor -> status
        self.bus_seen: list[tuple[int, int]] = []
        self.entry = self.load(image, base)

    # Memory helpers
    def r32(self, a): return struct.unpack("<I", self.uc.mem_read(a, 4))[0]
    def w32(self, a, v): self.uc.mem_write(a, struct.pack("<I", v & 0xFFFFFFFF))
    def r8(self, a): return self.uc.mem_read(a, 1)[0]
    def w8(self, a, v): self.uc.mem_write(a, bytes([v & 0xFF]))

    def alloc(self, size):
        """Whole pages with a gap, so use after free or overrun faults."""
        page, span = self.next_page, (size + 0xFFF) & ~0xFFF
        self.uc.mem_map(page, span)
        self.next_page += span + 0x1000
        return page

    def load(self, image, base):
        pe = struct.unpack_from("<I", image, 0x3C)[0]
        opt = pe + 24
        entry, = struct.unpack_from("<I", image, opt + 16)
        preferred, = struct.unpack_from("<I", image, opt + 28)
        self.uc.mem_map(base, (len(image) + 0xFFF) & ~0xFFF)
        self.uc.mem_write(base, image)   # as on disk, the Windows 98 way
        rva, size = struct.unpack_from("<II", image, opt + 96 + 40)
        end = rva + size
        while rva < end:
            page, block = struct.unpack_from("<II", image, rva)
            for (item,) in struct.iter_unpack("<H", image[rva + 8:rva + block]):
                if item >> 12 == 3:
                    where = base + page + (item & 0xFFF)
                    self.w32(where, self.r32(where) + base - preferred)
            rva += block
        descriptor, = struct.unpack_from("<I", image, opt + 96 + 8)
        while struct.unpack_from("<I", image, descriptor + 12)[0]:
            lookup, _, _, _, iat = struct.unpack_from("<IIIII", image, descriptor)
            while (hint := struct.unpack_from("<I", image, lookup)[0]):
                name = image[hint + 2:image.index(b"\0", hint + 2)].decode()
                stub = STUBS + 16 * len(self.stubs)
                self.stubs[stub] = name
                self.w32(base + iat, stub)
                lookup, iat = lookup + 4, iat + 4
            descriptor += 20
        return base + entry

    # Calling convention
    def call(self, address, *args):
        """Call a stdcall function; check the stack and saved registers."""
        uc = self.uc
        esp = uc.reg_read(UC_X86_REG_ESP)
        saved = [uc.reg_read(r) for r in SAVED]
        frame = struct.pack(f"<{len(args) + 1}I", RETURN, *args)
        uc.reg_write(UC_X86_REG_ESP, esp - len(frame))
        uc.mem_write(esp - len(frame), frame)
        uc.reg_write(UC_X86_REG_EIP, address)
        while True:
            uc.emu_start(uc.reg_read(UC_X86_REG_EIP), 0xFFFFFFFF, count=200_000)
            eip = uc.reg_read(UC_X86_REG_EIP)
            if eip == RETURN:
                break
            expect(eip in self.stubs, f"driver ran away to {eip:#x}")
            self.kernel_call(self.stubs[eip])
        expect(uc.reg_read(UC_X86_REG_ESP) == esp, "stack is unbalanced")
        expect([uc.reg_read(r) for r in SAVED] == saved, "saved register lost")
        return uc.reg_read(UC_X86_REG_EAX)

    def kernel_call(self, name):
        uc = self.uc
        esp = uc.reg_read(UC_X86_REG_ESP)
        back = self.r32(esp)
        fast = (uc.reg_read(UC_X86_REG_ECX), uc.reg_read(UC_X86_REG_EDX))
        count, is_fast, is_cdecl = self.routines[name]
        args = fast if is_fast else [self.r32(esp + 4 + 4 * i) for i in range(count)]
        # The caller-saved registers really are lost across kernel calls.
        result = getattr(self, name)(*args)
        uc.reg_write(UC_X86_REG_ECX, 0xCCCCCCCC)
        uc.reg_write(UC_X86_REG_EDX, 0xDDDDDDDD)
        uc.reg_write(UC_X86_REG_EAX, (result or 0) & 0xFFFFFFFF)
        uc.reg_write(UC_X86_REG_ESP, esp + 4 + (0 if is_cdecl else 4 * count))
        uc.reg_write(UC_X86_REG_EIP, back)

    # Kernel routines
    def memcpy(self, to, source, size):
        self.uc.mem_write(to, bytes(self.uc.mem_read(source, size)))
        return to

    def new_device(self, driver, extension, kind=0x22):
        device = self.alloc(0xB8 + extension)
        self.w32(device + 0x08, driver)
        self.w32(device + 0x1C, 0x80)                 # DO_DEVICE_INITIALIZING
        self.w32(device + 0x28, device + 0xB8 if extension else 0)
        self.w32(device + 0x2C, kind)
        self.w8(device + 0x30, 1)
        return device

    def IoCreateDevice(self, driver, extension, name, kind, _flags, _excl, out):
        expect(name == 0, "skeleton must not create a named device")
        self.w32(out, self.new_device(driver, extension, kind))
        return SUCCESS

    def IoAttachDeviceToDeviceStack(self, source, target):
        self.w32(target + 0x10, source)
        self.w8(source + 0x30, self.r8(target + 0x30) + 1)
        return target

    def IoDetachDevice(self, target):
        self.w32(target + 0x10, 0)
        self.detached += 1

    def IoDeleteDevice(self, device):
        self.uc.mem_unmap(device, 0x1000)             # later use now faults
        self.deleted.append(device)

    def KeInitializeEvent(self, event, kind, state):
        expect(kind == 0, "expected a notification event")
        self.w32(event + 4, state & 0xFF)

    def KeSetEvent(self, event, _boost, _wait):
        self.w32(event + 4, 1)

    def KeWaitForSingleObject(self, event, _why, _mode, _alert, timeout):
        expect(timeout == 0, "expected a wait without timeout")
        while not self.r32(event + 4) and self.held:
            self.bus_finish(self.held.pop(0))
        expect(self.r32(event + 4), "driver waits forever")
        return SUCCESS

    def PoStartNextPowerIrp(self, _irp):
        self.power_ready += 1

    def PoCallDriver(self, device, irp):
        return self.IofCallDriver(device, irp)

    def IofCompleteRequest(self, irp, _boost):
        expect(irp not in self.completed, "request completed twice")
        self.completed[irp] = self.r32(irp + 0x18)

    def IofCallDriver(self, device, irp):
        expect(device == self.physical, "request sent to the wrong device")
        self.w8(irp + 0x23, self.r8(irp + 0x23) - 1)
        slot = self.r32(irp + 0x60) - STACK_SLOT
        self.w32(irp + 0x60, slot)
        expect(self.r8(irp + 0x23) >= 1, "IRP stack overrun")
        self.w32(slot + 0x14, device)
        self.bus_seen.append((self.r8(slot), self.r8(slot + 1)))
        if self.bus_holds:
            self.held.append(irp)
            return PENDING
        return self.bus_finish(irp)

    def bus_finish(self, irp):
        slot = self.r32(irp + 0x60)
        major, minor = self.r8(slot), self.r8(slot + 1)
        if major != PNP or minor != QUERY_CAPS:
            self.w32(irp + 0x18, self.bus_status.get(minor, SUCCESS)
                     if major == PNP else SUCCESS)
        status = self.r32(irp + 0x18)
        routine, context = self.r32(slot + 0x1C), self.r32(slot + 0x20)
        if routine and self.r8(slot + 3) & 0xE0:
            self.w8(irp + 0x23, self.r8(irp + 0x23) + 1)
            self.w32(irp + 0x60, slot + STACK_SLOT)
            upper = self.r32(self.physical + 0x10)
            if self.call(routine, upper, irp, context) == MORE_PROCESSING:
                return status
        self.IofCompleteRequest(irp, 0)
        return status

    # Driver lifetime
    def new_driver(self):
        driver = self.alloc(0xA8)
        self.w32(driver + 0x18, self.alloc(0x20))
        return driver

    def start_driver(self):
        self.driver = self.new_driver()
        extension = self.r32(self.driver + 0x18)
        path = self.alloc(8)
        expect(self.call(self.entry, self.driver, path) == SUCCESS, "DriverEntry")
        self.add_device_routine = self.r32(extension + 4)
        for major in range(0x1C):
            expect(self.r32(self.driver + 0x38 + 4 * major), f"no handler {major:#x}")
        expect(self.r32(self.driver + 0x34), "driver cannot unload")

    def add_device(self):
        self.physical = self.new_device(0, 0)
        self.w32(self.physical + 0x1C, 0x2000)        # DO_POWER_PAGABLE
        expect(self.call(self.add_device_routine, self.driver, self.physical)
               == SUCCESS, "AddDevice")
        self.device = self.r32(self.physical + 0x10)
        flags = self.r32(self.device + 0x1C)
        expect(not flags & 0x80, "device still marked initializing")
        expect(flags & 0x2000, "power flag not copied from the lower device")

    def send(self, major, minor=0, status=NOT_SUPPORTED):
        slots = self.r8(self.device + 0x30)
        irp = self.alloc(IRP_SIZE + STACK_SLOT * slots)
        self.w32(irp + 0x18, status)
        self.w8(irp + 0x22, slots)
        self.w8(irp + 0x23, slots)
        slot = irp + IRP_SIZE + STACK_SLOT * (slots - 1)
        self.w32(irp + 0x60, slot)
        self.w8(slot, major)
        self.w8(slot + 1, minor)
        self.w32(slot + 0x14, self.device)
        returned = self.call(self.r32(self.driver + 0x38 + 4 * major),
                             self.device, irp)
        while self.held:
            self.bus_finish(self.held.pop(0))
        expect(irp in self.completed, f"request {major:#x}/{minor:#x} never completed")
        if returned != PENDING:
            expect(returned == self.completed[irp], "return and IRP status differ")
        return self.completed[irp]

    def pnp(self, *minors):
        for minor in minors:
            expect(self.send(PNP, minor) == SUCCESS, f"PnP minor {minor} failed")

    def finish(self):
        expect(self.deleted == [self.device], "device object leaked")
        expect(self.detached == 1, "device not detached from the stack")
        self.call(self.r32(self.driver + 0x34), self.driver)


def opens(k):
    return k.send(CREATE)


def windows_2000(k):
    expect(opens(k) == NOT_READY, "opened before start")
    k.pnp(START)
    expect(opens(k) == SUCCESS and k.send(CLOSE) == SUCCESS, "open and close")
    k.pnp(QUERY_STOP)
    expect(opens(k) == NOT_READY, "opened while stopping")
    k.pnp(CANCEL_STOP)
    expect(opens(k) == SUCCESS, "cancelled stop did not restore the device")
    k.pnp(QUERY_STOP, STOP, START)
    expect(k.send(CLOSE) == SUCCESS, "close")
    k.pnp(QUERY_REMOVE, CANCEL_REMOVE)
    expect(opens(k) == SUCCESS and k.send(CLOSE) == SUCCESS,
           "cancelled removal did not restore the device")
    k.pnp(QUERY_REMOVE, REMOVE)


def windows_98_disable(k):
    k.pnp(START, STOP)
    expect(opens(k) == NOT_READY, "opened after an unannounced stop")
    k.pnp(START)
    expect(opens(k) == SUCCESS, "restart after an unannounced stop")
    k.pnp(STOP, REMOVE)


def windows_98_failed_start(k):
    k.bus_status[START] = UNSUCCESSFUL
    expect(k.send(PNP, START) == UNSUCCESSFUL, "failed start was hidden")
    expect(opens(k) == NOT_READY, "opened after a failed start")
    k.pnp(STOP, REMOVE)


def program_still_open(k):
    """On Windows 98 and Me only the driver can refuse this."""
    k.pnp(START)
    expect(opens(k) == SUCCESS and opens(k) == SUCCESS, "open twice")
    for _ in range(2):
        passed = len(k.bus_seen)
        expect(k.send(PNP, QUERY_REMOVE) == BUSY, "removal allowed while open")
        expect(len(k.bus_seen) == passed, "refused request was passed down")
        expect(opens(k) == SUCCESS and k.send(CLOSE) == SUCCESS, "refusal changed state")
        k.pnp(CANCEL_REMOVE)                          # Windows always follows up
        expect(opens(k) == SUCCESS and k.send(CLOSE) == SUCCESS, "lost after refusal")
        expect(k.send(CLEANUP) == SUCCESS and k.send(CLOSE) == SUCCESS, "close")
    k.pnp(QUERY_REMOVE)
    expect(opens(k) == NOT_READY, "opened while being removed")
    k.pnp(CANCEL_REMOVE, QUERY_REMOVE, REMOVE)        # refused open left no count


def surprise_removal(k):
    k.pnp(START, SURPRISE)
    expect(opens(k) == NOT_READY, "opened after surprise removal")
    k.pnp(REMOVE)


def other_requests(k):
    k.pnp(START)
    expect(k.send(PNP, QUERY_CAPS) == NOT_SUPPORTED, "unknown PnP status changed")
    expect(k.send(READ) == INVALID_REQUEST, "read should be refused")
    expect(k.send(POWER, 2) == SUCCESS and k.power_ready == 1, "power request")
    expect(k.send(WMI) == SUCCESS, "WMI request")
    for major in (PNP, POWER, WMI):
        expect(any(seen[0] == major for seen in k.bus_seen), f"{major:#x} not passed down")
    expect(all(seen[0] != READ for seen in k.bus_seen), "read reached the bus")
    k.pnp(REMOVE)


SCENARIOS = (other_requests, program_still_open, surprise_removal, windows_2000,
             windows_98_disable, windows_98_failed_start)


def main(argv):
    if len(argv) != 2:
        print("usage: wdm_emulate.py path/to/WHPWDM.SYS", file=sys.stderr)
        return 2
    image = Path(argv[1]).read_bytes()
    runs = 0
    for scenario in SCENARIOS:
        for base in (0x00010000, 0x0F7E3000):         # preferred and relocated
            for held in (False, True):                # bus answers now or later
                k = Kernel(image, base)
                k.start_driver()
                k.add_device()
                k.bus_holds = held
                try:
                    scenario(k)
                    k.finish()
                except Exception as exc:
                    print(f"FAILED {scenario.__name__} base={base:#x} "
                          f"held={held}: {exc}", file=sys.stderr)
                    return 1
                runs += 1
    print(f"WHP-Drivers: WDM skeleton passed {runs} emulated runs "
          "(simulated kernel, NOT Windows)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
