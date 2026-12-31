#!/usr/bin/env python3
"""Fail-closed check of the TEST-ONLY Windows 98 SE display INF.

Its one active hardware match must stay QEMU's test card. This does not
emulate Windows Setup or show that Windows accepts the file.
"""
from __future__ import annotations

from pathlib import Path
import re
import sys

from whp_inf import InfError, parse

PATH = Path(__file__).resolve().parents[1] / "packaging/win98se/WHPDISP.INF"
TEST_CARD = "PCI\\VEN_1234&DEV_1111"
LISTS = ("whpdisp.files", "whpdisp.oldreg", "whpdisp.reg", "whpdisp.modes",
         "whpdisp.vesa")
# The driver names vmhal9x.dll to DirectDraw, so it must never ship without it.
FILES = ["vesamini.drv", "vesamini.vxd", "vmdisp9x.dll", "vmhal9x.dll"]
EXPECTED = {
    "version": {
        "signature": '"$CHICAGO$"',
        "class": "DISPLAY",
        "classguid": "{4d36e968-e325-11ce-bfc1-08002be10318}",
        "provider": "%WHP%",
        "driverver": "12/31/2026,0.1.0.0",
    },
    "destinationdirs": {"defaultdestdir": "11"},
    "sourcedisksnames": {"1": "%Disk%,,0"},
    "sourcedisksfiles": {name: "1" for name in FILES},
    "manufacturer": {"%whp%": "WHP.Display"},
    "whp.display": {"%qemuvga%": "WHPDISP," + TEST_CARD},
    "whpdisp": {
        "copyfiles": "WHPDISP.Files",
        "delreg": "WHPDISP.OldReg",
        "addreg": "WHPDISP.Reg,WHPDISP.Modes,WHPDISP.Vesa",
    },
    "whpdisp.files": FILES,
    "whpdisp.oldreg": ["HKR,,Ver", "HKR,,DevLoader", "HKR,DEFAULT",
                       "HKR,MODES", "HKR,CURRENT"],
    "whpdisp.reg": [
        "HKR,,Ver,,4.0",
        "HKR,,DevLoader,,*vdd",
        "HKR,DEFAULT,drv,,vesamini.drv",
        "HKR,DEFAULT,minivdd,,vesamini.vxd",
        'HKR,DEFAULT,Mode,,"16,640,480"',
        "HKR,DEFAULT,RefreshRate,,-1",
        'HKR,DEFAULT,vdd,,"*vdd"',
    ],
    "whpdisp.modes": None,   # checked line by line below
    "whpdisp.vesa": [
        "HKLM,Software\\vmdisp9x\\vesa,HWDoubleBuffer,,0",
        "HKLM,Software\\vmdisp9x\\vesa,VRAMLimit,,32",
    ],
    "strings": {
        "whp": '"WHP-Drivers (test only)"',
        "disk": '"WHP Windows 98 SE display test disk"',
        "qemuvga": '"WHP VESA display (QEMU test card)"',
    },
}
# Windows' own 16-color VGA driver must stay available as the way back.
FALLBACK = ['HKR,"MODES\\4\\640,480",drv,,vga.drv',
            'HKR,"MODES\\4\\640,480",vdd,,*vdd']
MODE = re.compile(r'HKR,"MODES\\(8|16|32)\\(\d{3,4}),(\d{3,4})"')


def validate(text: str) -> None:
    sections, comments = parse(text, tuple(EXPECTED), LISTS)
    for name, expected in EXPECTED.items():
        if expected is not None and sections[name] != expected:
            raise InfError(f"unexpected change in [{name}]")
    modes = sections["whpdisp.modes"]
    if modes[:2] != FALLBACK:
        raise InfError("the standard VGA fallback mode is missing")
    if len(set(modes)) != len(modes):
        raise InfError("duplicate display mode")
    if not all(MODE.fullmatch(line) for line in modes[2:]):
        raise InfError("unsupported display mode line")
    if 'HKR,"MODES\\16\\640,480"' not in modes:
        raise InfError("the default mode is not listed")
    notes = "\n".join(comments)
    for phrase in ("TEST ONLY", "MIT License, see VMDISP9X.TXT",
                   "MIT License, see VMHAL9X.TXT",
                   "no Direct3D hardware", "NOT enabled matches",
                   "Standard Display Adapter (VGA)"):
        if phrase not in notes:
            raise InfError(f"missing notice: {phrase}")


def main(argv: list[str]) -> int:
    if len(argv) > 2:
        print("usage: verify_win98se_inf.py [path/to/WHPDISP.INF]", file=sys.stderr)
        return 2
    path = Path(argv[1]) if len(argv) == 2 else PATH
    try:
        validate(path.read_text(encoding="ascii"))
    except (InfError, OSError, UnicodeError) as exc:
        print(f"WHP-Drivers: unsafe Win98 SE display INF ({path}): {exc}",
              file=sys.stderr)
        return 1
    print("WHP-Drivers: Win98 SE display INF validated (QEMU test card only)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
