"""Regression tests for the GNU as/ld standalone DOS image boundary."""
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from verify_dos_flat import text_size, verify_flat

AS = os.environ.get("WHP_DOS_AS", "as")
LD = os.environ.get("WHP_DOS_LD", "ld")
LAYOUT = ROOT / "tools/dos/dos-flat.ld"

PREFIX = ".intel_syntax noprefix\n.code16\n.arch i386\n.text\n.global _start\n"
SYS = """_start:
.long 0xffffffff
.word 0xc800
.word strategy, interrupt
.ascii "WHPHLY2 "
strategy: retf
interrupt: nop
retf
.global __dos_resident_end
__dos_resident_end:
"""


class DosFlatTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.obj = self.root / "fixture.o"
        self.image = self.root / "fixture.bin"

    def assemble(self, text, success=True):
        src = self.root / "fixture.S"
        src.write_text(PREFIX + text)
        r = subprocess.run([AS, "--32", "--fatal-warnings", str(src),
                            "-o", str(self.obj)], capture_output=True)
        self.assertEqual(r.returncode == 0, success, r.stderr.decode())
        return r

    def link(self, origin=0, success=True):
        r = subprocess.run([LD, "-m", "elf_i386", "--fatal-warnings",
                            f"--defsym=__dos_origin={origin}", "-T", str(LAYOUT),
                            "-o", str(self.image), str(self.obj)], capture_output=True)
        self.assertEqual(r.returncode == 0, success, r.stderr.decode())
        return r

    def test_sys_flat_header_and_exact_size(self):
        self.assemble(SYS)
        self.link()
        obj, image = self.obj.read_bytes(), self.image.read_bytes()
        verify_flat(obj, image, "sys")
        self.assertEqual(text_size(obj), len(image))
        self.assertEqual(struct.unpack_from("<HH", image, 6), (18, 19))
        for bad in (image[:-1], image + b"\0",
                    image[:6] + struct.pack("<HH", 0, 19) + image[10:],
                    image[:6] + struct.pack("<HH", 18, 18) + image[10:]):
            with self.assertRaises(ValueError):
                verify_flat(obj, bad, "sys")

    def test_com_origin_and_fixups(self):
        self.assemble("_start: mov ax, offset target\nret\ntarget: .byte 0xAB\n")
        self.link(0x100)
        obj, image = self.obj.read_bytes(), self.image.read_bytes()
        self.assertEqual(image, b"\xb8\x04\x01\xc3\xab")
        verify_flat(obj, image, "com")
        with self.assertRaises(ValueError):
            verify_flat(obj, b"MZ" + image[2:], "com")

    def test_bss_silently_dropped_by_old_linker_now_rejected(self):
        self.assemble(SYS + ".bss\n.space 32\n")
        old = subprocess.run([LD, "-m", "elf_i386", "-Ttext=0", "--oformat=binary",
                              "-o", str(self.image), str(self.obj)], capture_output=True)
        self.assertEqual(old.returncode, 0, old.stderr.decode())
        # The old output did not include the 32 bytes of reserved memory.
        self.assertEqual(len(self.image.read_bytes()), 21)
        with self.assertRaisesRegex(ValueError, "allocated section"):
            text_size(self.obj.read_bytes())
        self.assertIn(b"unsupported section", self.link(success=False).stderr)

    def test_extra_sections_rejected(self):
        for payload in (".data\n.byte 1\n", ".section .rodata\n.byte 1\n",
                        ".section .mystery,\"ax\"\n.byte 0x90\n"):
            with self.subTest(payload=payload):
                self.assemble(SYS + payload)
                self.assertIn(b"unsupported section", self.link(success=False).stderr)

    def test_entry_resident_end_and_extent(self):
        cases = (
            (".byte 0\n" + SYS, b"entry not at image start"),
            (SYS + ".byte 0\n", b"resident end"),
            (SYS.replace(".global __dos_resident_end\n__dos_resident_end:\n", ""),
             b"resident end"),
            (SYS.replace(".global __dos_resident_end", ".space 0xff00\n.global __dos_resident_end"),
             b"segment limit"),
        )
        for body, expected in cases:
            with self.subTest(expected=expected):
                self.assemble(body)
                self.assertIn(expected, self.link(success=False).stderr)
        self.assemble("_start: nop\n")
        self.assertIn(b"unsupported DOS image origin", self.link(0x200, False).stderr)

    def test_cpu_and_unresolved_symbol(self):
        self.assemble("_start: cpuid\n", success=False)
        self.assemble("_start: call external_function\n")
        self.assertIn(b"undefined reference", self.link(0x100, False).stderr)

    def test_wrong_object_format_and_truncation(self):
        self.assemble(SYS)
        obj = bytearray(self.obj.read_bytes())
        for pos, val in ((4, 2), (5, 2), (16, 2), (18, 62)):
            bad = obj.copy()
            bad[pos] = val
            with self.assertRaises(ValueError):
                text_size(bad)
        with self.assertRaises(ValueError):
            text_size(obj[:51])
        with self.assertRaises(ValueError):
            text_size(obj[:-5])


if __name__ == "__main__":
    unittest.main()
