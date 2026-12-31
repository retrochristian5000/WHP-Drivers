"""Exercise actual HOLLY2.SYS 16-bit machine code with synthetic PCI BIOS.
No real hardware, disk or DOS kernel is accessed.
"""
import os
import struct
import unittest
from pathlib import Path

try:
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_INTR, UC_HOOK_CODE
except ImportError:
    if os.environ.get("WHP_HOLLY2_SYS"):
        raise
    raise unittest.SkipTest("Holly2 machine-code tests require Unicorn")
from unicorn.x86_const import (
    UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX, UC_X86_REG_DI,
    UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX,
    UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP, UC_X86_REG_EFLAGS,
    UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_FS,
    UC_X86_REG_GS, UC_X86_REG_SS, UC_X86_REG_SP,
)

DRIVER, REQUEST, STACK, DATA, RETURN = 0x2000, 0x3000, 0x4000, 0x5000, 0x6000
REGS = (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX,
        UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP,
        UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_FS, UC_X86_REG_GS,
        UC_X86_REG_SS, UC_X86_REG_EFLAGS)
DEFAULT_WORDS = {
    (0x00, 0): 0x1022, (0x00, 2): 0x1705, (0x00, 10): 0x0600,
    (0xa3, 0): 0x1022, (0xa3, 2): 0x780e, (0xa3, 10): 0x0601,
}


class Driver:
    def __init__(self, image, words=None, bios=True, signature=0x20494350,
                 version=0x0210, support=0, extended=None):
        self.image = image
        self.words = DEFAULT_WORDS.copy() if words is None else words
        self.bios = bios
        self.signature = signature
        self.version = version
        self.support = support
        self.extended = extended or {}
        self.calls = []
        self.uc = Uc(UC_ARCH_X86, UC_MODE_16)
        self.uc.mem_map(0, 0x100000)
        self.uc.mem_write(DRIVER << 4, image)
        self.uc.mem_write(RETURN << 4, b"\x90")
        self.uc.hook_add(UC_HOOK_INTR, self.interrupt)
        self.uc.hook_add(UC_HOOK_CODE, self.stop, begin=RETURN << 4, end=RETURN << 4)

    def stop(self, uc, address, size, data):
        uc.emu_stop()

    def interrupt(self, uc, number, data):
        assert number == 0x1a, f"Unexpected interrupt {number:x}"
        ax = uc.reg_read(UC_X86_REG_AX)
        assert uc.reg_read(UC_X86_REG_SS) == DRIVER, "BIOS called on DOS stack"
        flags = uc.reg_read(UC_X86_REG_EFLAGS)
        if ax == 0xb101:
            self.calls.append((ax,))
            uc.reg_write(UC_X86_REG_AX, 1 if self.bios else 0x8100)
            uc.reg_write(UC_X86_REG_EDX, self.signature)
            uc.reg_write(UC_X86_REG_BX, self.version)
            uc.reg_write(UC_X86_REG_CX, 7 | (self.support << 8))
            success = self.bios
        elif ax == 0xb109:
            key = uc.reg_read(UC_X86_REG_BX), uc.reg_read(UC_X86_REG_DI)
            self.calls.append((ax, *key))
            success = key in self.words
            uc.reg_write(UC_X86_REG_AX, 0 if success else 0x8700)
            uc.reg_write(UC_X86_REG_CX, self.words.get(key, 0xdead))
        elif ax == 0xb10a:
            key = uc.reg_read(UC_X86_REG_BX), uc.reg_read(UC_X86_REG_DI)
            self.calls.append((ax, *key))
            assert key[1] == 0x8100 and self.version >= 0x0300 and self.support & 2
            success = key in self.extended
            uc.reg_write(UC_X86_REG_AX, 0 if success else 0x8100)
            uc.reg_write(UC_X86_REG_ECX, self.extended.get(key, 0xdeadbeef))
        else:
            raise AssertionError(f"Unexpected BIOS operation {ax:x}")
        # Simulate BIOS clobber of volatile and segment registers.
        uc.reg_write(UC_X86_REG_DS, 0x1234)
        uc.reg_write(UC_X86_REG_ES, 0x2345)
        uc.reg_write(UC_X86_REG_EBP, 0xaaaa1234)
        uc.reg_write(UC_X86_REG_EFLAGS, (flags & ~1) | (not success))

    def call(self, entry, request_offset=0x100):
        uc = self.uc
        for index, reg in enumerate(REGS[:7]):
            uc.reg_write(reg, 0x12340000 + index * 0x101)
        uc.reg_write(UC_X86_REG_EBX, 0x12340000 | request_offset)
        for reg, value in zip(REGS[7:12], (0x1111, REQUEST, 0x2222, 0x3333, STACK)):
            uc.reg_write(reg, value)
        uc.reg_write(UC_X86_REG_EFLAGS, 0x602)  # IF and DF must survive
        uc.reg_write(UC_X86_REG_CS, DRIVER)
        uc.reg_write(UC_X86_REG_SP, 0x800)
        uc.mem_write((STACK << 4) + 0x800, struct.pack("<HH", 0, RETURN))
        before = tuple(uc.reg_read(reg) for reg in REGS)
        uc.emu_start((DRIVER << 4) + entry, 0x100000, count=50000)
        assert uc.reg_read(UC_X86_REG_CS) == RETURN, "did not return"
        assert uc.reg_read(UC_X86_REG_SP) == 0x804, "stack unbalanced"
        assert tuple(uc.reg_read(reg) for reg in REGS) == before, "registers changed"

    def request(self, command, length=24, count=24, dest=0x100):
        request = bytearray(32)
        request[0], request[2] = length, command
        struct.pack_into("<HHH", request, 14, dest, DATA, count)
        self.uc.mem_write((REQUEST << 4) + 0x100, bytes(request))
        span = max(24, min(count, 248))
        self.uc.mem_write((DATA << 4) + dest, b"\xa5" * span)
        strategy, interrupt = struct.unpack_from("<HH", self.image, 6)
        self.call(strategy)
        self.call(interrupt)
        req = self.uc.mem_read((REQUEST << 4) + 0x100, 32)
        status = struct.unpack_from("<H", req, 3)[0]
        actual = struct.unpack_from("<H", req, 18)[0]
        buf = bytes(self.uc.mem_read((DATA << 4) + dest, span))
        return status, actual, buf, req


class Holly2Test(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        path = os.environ.get("WHP_HOLLY2_SYS")
        if path:
            cls.image = Path(path).read_bytes()
        else:
            raise unittest.SkipTest("Set WHP_HOLLY2_SYS to the freshly built driver")

    def test_header_and_matching_chipset(self):
        self.assertEqual(self.image[:6], b"\xff\xff\xff\xff\x00\xc8")
        self.assertEqual(self.image[10:18], b"WHPHLY2 ")
        d = Driver(self.image)
        status, _, _, packet = d.request(0)
        self.assertEqual(status, 0x100)
        self.assertEqual(struct.unpack_from("<HH", packet, 14), (len(self.image), DRIVER))
        status, count, report, _ = d.request(3)
        self.assertEqual((status, count), (0x100, 24))
        self.assertEqual(struct.unpack("<4sBBBB8H", report),
                         (b"HLY2", 1, 24, 15, 7, 0x0210, 0x1022, 0x1705,
                          0x0600, 0x1022, 0x780e, 0x0601, 0))
        self.assertEqual(d.calls, [(0xb101,)] +
                         [(0xb109, dev, off) for dev in (0, 0xa3) for off in (0, 2, 10)] +
                         [(0xb109, dev, 0) for dev in (0x10, 0x18, 0x20, 0x28, 0x30, 0x38, 0x40, 0xa8, 0xa9, 0xaa, 0xab)])
        d.request(3)
        self.assertEqual(len(d.calls), 18)

    def test_missing_bios_and_full_signature(self):
        for d in (Driver(self.image, bios=False), Driver(self.image, signature=0x4943)):
            self.assertEqual(d.request(0)[0], 0x100)
            status, count, report, _ = d.request(3)
            self.assertEqual((status, count, report[6]), (0x100, 24, 0))
            self.assertEqual(len(d.calls), 1)

    def test_nonmatching_and_partial_function(self):
        for key in DEFAULT_WORDS:
            words = DEFAULT_WORDS.copy()
            words[key] ^= 1
            d = Driver(self.image, words)
            d.request(0)
            self.assertEqual(d.request(3)[2][6], 7)
            del words[key]
            d = Driver(self.image, words)
            d.request(0)
            report = d.request(3)[2]
            expected = 5 if key[0] == 0 else 3
            self.assertEqual(report[6], expected)
            start = 10 if key[0] == 0 else 16
            self.assertEqual(report[start:start + 6], b"\xff" * 6)

    def test_packet_boundaries_and_read_only(self):
        d = Driver(self.image)
        self.assertEqual(d.request(0, length=22)[0], 0x8105)
        self.assertEqual(d.calls, [])
        d.request(0)
        for length in range(5, 20):
            self.assertEqual(d.request(3, length=length)[0], 0x8105)
        for size in (0, 1, 23):
            status, count, buf, _ = d.request(3, count=size)
            self.assertEqual((status, count, buf), (0x8105, 0, b"\xa5" * 24))
        self.assertEqual(d.request(3, dest=0xffe8)[:2], (0x100, 24))
        self.assertEqual(d.request(3, dest=0xffe9)[:2], (0x8105, 0))
        for cmd in (8, 9, 12):
            self.assertEqual(d.request(cmd)[:2], (0x8100, 0))
        self.assertEqual(d.request(4)[:2], (0x100, 0))
        self.assertEqual(d.request(5)[0], 0x300)
        for cmd in (6, 7, 10, 11, 13, 14):
            self.assertEqual(d.request(cmd)[0], 0x100)
        self.assertEqual(d.request(0xff)[0], 0x8103)
        self.assertEqual(len(d.calls), 18)


    @staticmethod
    def port_words(dev, identity, reporting=True):
        return {(dev, 0): 0x1022, (dev, 2): identity, (dev, 10): 0x0604,
                (dev, 0x0e): 1, (dev, 0x18): 0x0300, (dev, 0x1a): 4,
                (dev, 6): 0x10, (dev, 0x34): 0x40,
                # use a valid, non-leading PCIe capability
                (dev, 0x40): 0x5001, (dev, 0x50): 0x10,
                (dev, 0x52): 0x42, (dev, 0x5e): 0x10 if reporting else 0,
                (dev, 0x62): 0x2042}

    def test_pcie_exact_ports_and_extension(self):
        words = DEFAULT_WORDS.copy()
        pairs = [(dev, 0x1705 + (dev >> 3)) for dev in range(0x10, 0x41, 8)]
        pairs += [(dev, 0x43a0 + (dev & 3)) for dev in range(0xa8, 0xac)]
        for dev, identity in pairs:
            words.update(self.port_words(dev, identity, dev != 0x18))
        ext = {(dev, 0x8100): 0x00010001 for dev, _ in pairs if dev != 0x18}
        for version, support in ((0x0210, 3), (0x0300, 1), (0x0300, 3)):
            d = Driver(self.image, words, version=version, support=support, extended=ext)
            self.assertEqual(d.request(0)[0], 0x100)
            status, length, report, _ = d.request(3, count=248)
            self.assertEqual((status, length), (0x100, 248))
            self.assertEqual(report[:6], b"HLY2\x02\xf8")
            self.assertEqual(report[24:28], bytes((support if version >= 0x0300 else 0xff, 11, 20, 0)))
            for i, (dev, identity) in enumerate(pairs):
                row = struct.unpack_from("<BBHHHBBBBHHI", report, 28 + i * 20)
                flags = 0x1f | (0x20 if dev != 0x18 else 0)
                if version >= 0x0300 and support & 2:
                    flags |= 0x40 | (0x80 if dev != 0x18 else 0)
                self.assertEqual(row, (dev, flags, 0x1022, identity, 0x0604,
                                       0, 3, 4, 0x50, 0x2042,
                                       0x10 if dev != 0x18 else 0,
                                       0x10001 if flags & 0x80 else 0xffffffff))
            ext_calls = [c for c in d.calls if c[0] == 0xb10a]
            self.assertEqual(len(ext_calls), 11 if version >= 0x0300 and support & 2 else 0)
            self.assertEqual(d.request(3, count=24)[2][:6], b"HLY2\x01\x18")
            self.assertEqual(d.request(3, count=247)[:2], (0x100, 24))
            self.assertEqual(d.request(3, count=248, dest=0xff08)[:2], (0x100, 248))
            self.assertEqual(d.request(3, count=248, dest=0xff09)[:2], (0x8105, 0))

    def test_pcie_rejects_mismatches_and_malformed_chains(self):
        for mutate, expected in (
            ({(0x10, 2): 0x1708}, 1),        # wrong port device ID
            ({(0x10, 0x0e): 0}, 1),         # endpoint header
            ({(0x10, 0x34): 0x41}, 7),      # unaligned
            ({(0x10, 0x40): 0x4001}, 7),    # loop
            ({(0x10, 0x50): 0x4010}, 7),    # loop after PCIe hit
            ({(0x10, 0x50): 0x6010, (0x10, 0x60): 0x10}, 7), # duplicate
            ({(0x10, 0x52): 0x92}, 15),     # no link register group
            ({(0x10, 0x52): 0x40}, 15),     # reserved version
            ({(0x10, 0x34): 0xfc, (0x10, 0xfc): 0x10}, 15),
        ):
            words = DEFAULT_WORDS.copy()
            words.update(self.port_words(0x10, 0x1707))
            words.update(mutate)
            d = Driver(self.image, words, version=0x0300, support=3)
            d.request(0)
            report = d.request(3, count=248)[2]
            self.assertEqual(report[29], expected, mutate)
            self.assertFalse(any(c[0] == 0xb10a for c in d.calls))
        # A failed conventional link read must not become zero speed/width.
        for off in (0x5e, 0x62):
            words = DEFAULT_WORDS.copy()
            words.update(self.port_words(0x10, 0x1707))
            del words[(0x10, off)]
            d = Driver(self.image, words, version=0x0300, support=3)
            d.request(0)
            self.assertEqual(d.request(3, count=248)[2][29], 15)
            self.assertFalse(any(c[0] == 0xb10a for c in d.calls))
        for missing in ((0, 2), (0xa3, 2)):
            words = DEFAULT_WORDS.copy()
            words[missing] ^= 1
            d = Driver(self.image, words)
            d.request(0)
            scanned = {call[1] for call in d.calls if len(call) == 3 and call[1] not in (0, 0xa3)}
            expected = set(range(0xa8, 0xac)) if missing[0] == 0 else set(range(0x10, 0x41, 8))
            self.assertEqual(scanned, expected)
        d = Driver(self.image, version=0x0300, support=2)
        d.request(0)
        self.assertEqual(d.calls, [(0xb101,)])
        self.assertEqual(d.request(3, count=248)[2][6], 1)


class Holly2ClientTest(unittest.TestCase):
    def run_client(self, record, character=True, open_ok=True):
        path = os.environ.get("WHP_HOLLYQ_COM")
        if not path:
            self.skipTest("WHP_HOLLYQ_COM not set")
        uc = Uc(UC_ARCH_X86, UC_MODE_16)
        uc.mem_map(0, 0x100000)
        seg = 0x2000
        base = seg << 4
        uc.mem_write(base + 0x100, Path(path).read_bytes())
        for reg in (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_SS):
            uc.reg_write(reg, seg)
        uc.reg_write(UC_X86_REG_SP, 0xfffe)
        output = bytearray()
        calls = []
        exit_code = []
        def dos(u, number, _):
            self.assertEqual(number, 0x21)
            ax = u.reg_read(UC_X86_REG_AX)
            ah = ax >> 8
            dx = u.reg_read(UC_X86_REG_EDX) & 0xffff
            calls.append(ax if ah in (0x3d, 0x44) else ah)
            flags = u.reg_read(UC_X86_REG_EFLAGS) & ~1
            if ax == 0x3d00:
                self.assertEqual(bytes(u.mem_read(base + dx, 8)), b"WHPHLY2\0")
                u.reg_write(UC_X86_REG_AX, 5 if open_ok else 2)
                flags |= not open_ok
            elif ax == 0x4400:
                self.assertEqual(u.reg_read(UC_X86_REG_BX), 5)
                u.reg_write(UC_X86_REG_EDX, 0x80 if character else 0)
            elif ax == 0x4402:
                self.assertEqual(u.reg_read(UC_X86_REG_BX), 5)
                self.assertEqual(u.reg_read(UC_X86_REG_CX), 248)
                u.mem_write(base + dx, record)
                u.reg_write(UC_X86_REG_AX, len(record))
            elif ah == 0x3e:
                self.assertEqual(u.reg_read(UC_X86_REG_BX), 5)
            elif ah == 9:
                for i in range(200):
                    c = u.mem_read(base + dx + i, 1)[0]
                    if c == 36:
                        break
                    output.append(c)
                else:
                    self.fail("unterminated DOS message")
            elif ah == 2:
                output.append(dx & 0xff)
            elif ah == 0x4c:
                exit_code.append(ax & 0xff)
                u.emu_stop()
            else:
                self.fail(f"unexpected DOS operation {ax:x}")
            u.reg_write(UC_X86_REG_EFLAGS, flags)
        uc.hook_add(UC_HOOK_INTR, dos)
        uc.emu_start(base + 0x100, 0x100000, count=50000)
        self.assertEqual(len(exit_code), 1)
        return exit_code[0], output.decode("ascii"), calls

    def test_client_success_and_refusal(self):
        record = struct.pack("<4sBBBB8H", b"HLY2", 1, 24, 15, 7, 0x0210,
                             0x1022, 0x1705, 0x0600, 0x1022, 0x780e, 0x0601, 0)
        code, output, calls = self.run_client(record)
        self.assertEqual(code, 0)
        self.assertIn("1022:1705/0600", output)
        self.assertIn("1022:780E/0601", output)
        self.assertIn("exact HP board NOT confirmed", output)
        self.assertEqual(calls.count(0x3e), 1)
        v2 = bytearray(record)
        v2[4:6] = b"\x02\xf8"
        v2 += bytes((3, 11, 20, 0))
        v2 += struct.pack("<BBHHHBBBBHHI", 0x10, 0xff, 0x1022, 0x1707,
                          0x0604, 0, 3, 4, 0x50, 0x2042, 0x10, 0x10001)
        v2 += bytes(200)
        code, output, _ = self.run_client(bytes(v2))
        self.assertEqual(code, 0)
        self.assertIn("1022:1707/0604", output)
        self.assertIn("speed-code=02 width(hex)=04 DLL-active=1", output)
        self.assertIn("ext100(raw)=00010001", output)
        for rec, char, opened in ((record, False, True), (record, True, False),
                                  (record[:23], True, True),
                                  (b"FAIL" + record[4:], True, True)):
            code, output, calls = self.run_client(rec, char, opened)
            self.assertEqual(code, 1)
            self.assertIn("absent or incompatible", output)
            self.assertEqual(calls.count(0x3e), int(opened))
            if not char or not opened:
                self.assertNotIn(0x4402, calls)


if __name__ == "__main__":
    unittest.main()
