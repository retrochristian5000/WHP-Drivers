#!/usr/bin/env python3
"""Fail-closed check of the TEST-ONLY WHP WDM INF files.

Each may install one virtual device and nothing else. This does not
emulate Windows Setup or show that any Windows version accepts the file.
"""
from __future__ import annotations

from pathlib import Path
import sys

from whp_inf import InfError, parse

FOLDER = Path(__file__).resolve().parents[1] / "packaging/wdm"


def expected(name: str, nt_name: str, device_id: str, disk: str, device: str,
             access: list[str] | None = None) -> dict:
    """Every line the file may hold. "nt_name" is the file for 2000 and XP, and
    "access" says there who may open the driver."""
    files = {f"{name}.SYS".lower(): "1", f"{nt_name}.SYS".lower(): "1"}
    low = name.lower()
    return {
        "version": {
            "signature": '"$CHICAGO$"',
            "class": "System",
            "classguid": "{4d36e97d-e325-11ce-bfc1-08002be10318}",
            "provider": "%WHP%",
            "driverver": "12/31/2026,0.1.0.0",
        },
        "destinationdirs": {"defaultdestdir": "10,system32\\drivers"},
        "sourcedisksnames": {"1": "%Disk%,,0"},
        "sourcedisksfiles": files,
        "manufacturer": {"%whp%": "WHP.Models"},
        "whp.models": {"%device%": f"{name},{device_id}"},
        low: {"copyfiles": f"@{name}.SYS", "addreg": f"{name}.Reg"},
        f"{low}.reg": ["HKR,,DevLoader,,*ntkern", f"HKR,,NTMPDriver,,{name}.SYS"],
        f"{low}.ntx86": {"copyfiles": f"@{nt_name}.SYS"},
        **({f"{low}.ntx86.hw": {"addreg": f"{name}.Access"},
            f"{low}.access": access} if access else {}),
        f"{low}.ntx86.services": {
            "addservice": f"{name},0x00000002,{name}.Service",
        },
        f"{low}.service": {
            "servicetype": "1",
            "starttype": "3",
            "errorcontrol": "1",
            "servicebinary": f"%10%\\system32\\drivers\\{nt_name}.SYS",
        },
        "strings": {
            "whp": '"WHP-Drivers (test only)"',
            "disk": f'"{disk}"',
            "device": f'"{device}"',
        },
    }


FILES = {
    "WHPR3D.INF": expected("WHPR3D", "WHPR3DNT", "*WHP0002",
                           "WHP Radeon reader test disk",
                           "WHP Radeon register reader (test only)",
                           # FILE_DEVICE_SECURE_OPEN; system all, administrators read.
                           ["HKR,,DeviceCharacteristics,0x00010001,0x00000100",
                            'HKR,,Security,,"D:P(A;;GA;;;SY)(A;;GR;;;BA)"']),
    "WHPWDM.INF": expected("WHPWDM", "WHPWDM", "*WHP0001",
                           "WHP WDM skeleton test disk",
                           "WHP WDM skeleton (virtual test device)"),
}


def validate(text: str, name: str = "WHPWDM.INF") -> None:
    wanted = FILES[name]
    lists = tuple(key for key, lines in wanted.items() if isinstance(lines, list))
    sections, comments = parse(text, tuple(wanted), lists)
    for section, lines in wanted.items():
        if sections[section] != lines:
            raise InfError(f"unexpected change in [{section}]")
    notes = "\n".join(comments)
    for phrase in ("TEST ONLY", "NOT a display driver", "Windows 95 RTM"):
        if phrase not in notes:
            raise InfError(f"missing warning: {phrase}")


def main(argv: list[str]) -> int:
    if len(argv) > 2:
        print("usage: verify_wdm_inf.py [path/to/FILE.INF]", file=sys.stderr)
        return 2
    paths = [Path(argv[1])] if len(argv) == 2 else [FOLDER / name for name in FILES]
    for path in paths:
        try:
            if path.name.upper() not in FILES:
                raise InfError("not one of the reviewed INF files")
            validate(path.read_text(encoding="ascii"), path.name.upper())
        except (InfError, OSError, UnicodeError) as exc:
            print(f"WHP-Drivers: unsafe WDM INF ({path}): {exc}", file=sys.stderr)
            return 1
        print(f"WHP-Drivers: {path.name} validated (virtual test device only)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
