#!/usr/bin/env python3
"""Fail-closed check of the TEST-ONLY WHP WDM skeleton INF.

The skeleton may install one virtual device and nothing else. This does not
emulate Windows Setup or show that any Windows version accepts the file.
"""
from __future__ import annotations

from pathlib import Path
import sys

from whp_inf import InfError, parse

PATH = Path(__file__).resolve().parents[1] / "packaging/wdm/WHPWDM.INF"
REGISTRY = "whpwdm.reg"
EXPECTED = {
    "version": {
        "signature": '"$CHICAGO$"',
        "class": "System",
        "classguid": "{4d36e97d-e325-11ce-bfc1-08002be10318}",
        "provider": "%WHP%",
        "driverver": "12/31/2026,0.1.0.0",
    },
    "destinationdirs": {"defaultdestdir": "10,system32\\drivers"},
    "sourcedisksnames": {"1": "%Disk%,,0"},
    "sourcedisksfiles": {"whpwdm.sys": "1"},
    "manufacturer": {"%whp%": "WHP.Models"},
    "whp.models": {"%device%": "WHPWDM,*WHP0001"},
    "whpwdm": {"copyfiles": "@WHPWDM.SYS", "addreg": "WHPWDM.Reg"},
    REGISTRY: ["HKR,,DevLoader,,*ntkern", "HKR,,NTMPDriver,,WHPWDM.SYS"],
    "whpwdm.ntx86": {"copyfiles": "@WHPWDM.SYS"},
    "whpwdm.ntx86.services": {
        "addservice": "WHPWDM,0x00000002,WHPWDM.Service",
    },
    "whpwdm.service": {
        "servicetype": "1",
        "starttype": "3",
        "errorcontrol": "1",
        "servicebinary": "%10%\\system32\\drivers\\WHPWDM.SYS",
    },
    "strings": {
        "whp": '"WHP-Drivers (test only)"',
        "disk": '"WHP WDM skeleton test disk"',
        "device": '"WHP WDM skeleton (virtual test device)"',
    },
}


def validate(text: str) -> None:
    sections, comments = parse(text, tuple(EXPECTED), (REGISTRY,))
    for name, expected in EXPECTED.items():
        if sections[name] != expected:
            raise InfError(f"unexpected change in [{name}]")
    notes = "\n".join(comments)
    for phrase in ("TEST ONLY", "NOT a display driver", "Windows 95 RTM"):
        if phrase not in notes:
            raise InfError(f"missing warning: {phrase}")


def main(argv: list[str]) -> int:
    if len(argv) > 2:
        print("usage: verify_wdm_inf.py [path/to/WHPWDM.INF]", file=sys.stderr)
        return 2
    path = Path(argv[1]) if len(argv) == 2 else PATH
    try:
        validate(path.read_text(encoding="ascii"))
    except (InfError, OSError, UnicodeError) as exc:
        print(f"WHP-Drivers: unsafe WDM INF ({path}): {exc}", file=sys.stderr)
        return 1
    print("WHP-Drivers: WDM skeleton INF validated (virtual test device only)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
