#!/usr/bin/env python3
"""Read PIIX3 IDE PCI configuration through QEMU qtest; no guest disks.

The only writes are to the virtual PCI configuration address selector (CF8).
Never write CFC or touch IDE ports, guest RAM, DMA, or physical hardware.
"""
import argparse
import os
from pathlib import Path
import shutil
import socket
import struct
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]


def pci_snapshot(qemu, machine, directory):
    sockname = str(directory / "qtest.sock")
    log = directory / "qemu.log"
    with log.open("wb") as trace:
        proc = subprocess.Popen(
            [qemu, "-machine", machine, "-accel", "tcg", "-S",
             "-nodefaults", "-no-user-config", "-nic", "none",
             "-display", "none", "-monitor", "none",
             "-serial", "none", "-qtest", f"unix:{sockname},server=on,wait=off"],
            stdin=subprocess.DEVNULL, stdout=trace, stderr=trace)
        try:
            with socket.socket(socket.AF_UNIX) as sock:
                sock.settimeout(5)
                deadline = time.monotonic() + 15
                while True:
                    try:
                        sock.connect(sockname)
                        break
                    except (FileNotFoundError, ConnectionRefusedError):
                        if proc.poll() is not None or time.monotonic() >= deadline:
                            raise RuntimeError("QEMU qtest did not start: " +
                                               log.read_text(errors="replace")[-2000:])
                        time.sleep(0.05)
                with sock.makefile("rwb", buffering=0) as stream:
                    def command(text):
                        stream.write(text.encode("ascii") + b"\n")
                        for _ in range(32):
                            reply = stream.readline().decode("ascii").strip()
                            if reply.startswith("IRQ "):
                                continue
                            if reply == "OK" or reply.startswith("OK "):
                                return reply[2:].strip()
                            raise RuntimeError(f"qtest {text}: {reply!r}")
                        raise RuntimeError("unexpected asynchronous qtest traffic")

                    def read_dword(slot, offset):
                        # PIIX3 IDE is function 1 of a bus-0 southbridge.
                        selector = 0x80000000 | slot << 11 | 1 << 8 | offset
                        command(f"outl 0xcf8 {selector:#x}")
                        return int(command("inl 0xcfc"), 16)

                    found = [slot for slot in range(32)
                             if read_dword(slot, 0) == 0x70108086]
                    if not found:
                        return None
                    if len(found) != 1:
                        raise RuntimeError(f"duplicate PIIX3 IDE functions: {found}")
                    return b"".join(struct.pack("<I", read_dword(found[0], n))
                                    for n in range(0, 256, 4))
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait(timeout=5)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--qemu", required=True, help="qemu-system-i386 or x86_64 executable")
    args = p.parse_args()
    qemu = shutil.which(args.qemu)
    if not qemu:
        p.error(f"QEMU executable unavailable: {args.qemu}")
    with tempfile.TemporaryDirectory(prefix="whp-piix3-") as tmp:
        work = Path(tmp)
        decoder = work / "snapshot-test"
        source = ROOT / "drivers/storage/piix3_ide"
        subprocess.run([os.environ.get("CC", "cc"), "-std=c89", "-Wall",
                        "-Wextra", "-Werror", "-I" + str(source),
                        str(source / "pci_snapshot.c"),
                        str(ROOT / "tests/pci-piix3-ide.c"), "-o", str(decoder)],
                       check=True)
        subprocess.run([str(decoder)], check=True)
        pc = work / "pc"
        pc.mkdir()
        snapshot = pci_snapshot(qemu, "pc", pc)
        if snapshot is None:
            raise RuntimeError("pc machine did not expose PIIX3 IDE 8086:7010")
        image = work / "pci-config.bin"
        image.write_bytes(snapshot)
        subprocess.run([str(decoder), str(image)], check=True)
        q35 = work / "q35"
        q35.mkdir()
        if pci_snapshot(qemu, "q35", q35) is not None:
            raise RuntimeError("q35 unexpectedly exposed PIIX3 IDE")
        print("QEMU pc PIIX3 and q35 non-PIIX3 machine identity verified")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
