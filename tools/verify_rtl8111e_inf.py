#!/usr/bin/env python3
"""Fail-closed Windows 95 RTL8111E INF research scaffold validator.

No installation or hardware-bound packaging is authorized by this module.
This is not a general Windows INF parser or a Windows 95 installer emulator.
"""
from __future__ import annotations

from pathlib import Path
import sys

from whp_inf import InfError, parse

PATH = Path(__file__).resolve().parents[1] / "packaging/win95rtm/RTL8111E.INF"
SECTIONS = ("version", "manufacturer", "whp.rtl8111e", "strings")
ACTIVE = {
    "version": {
        "signature": '"$CHICAGO$"',
        "class": "Net",
        "provider": "%WHP%",
    },
    "manufacturer": {"%whp%": "WHP.RTL8111E"},
    "whp.rtl8111e": {},
    "strings": {
        "whp": '"WHP-Drivers (research only)"',
        "rtl8111e": '"Realtek RTL8111E Ethernet (research, not installable)"',
    },
}
COMMENTS_REQUIRED = (
    "DELIBERATELY NON-INSTALLABLE",
    "PCI\\VEN_10EC&DEV_8168",
    "UpperRange=ndis3",
    "LowerRange=ethernet",
    "DeviceVxDs",
    "DevLoader",
    "SourceDisks",
    "Win95 RTM",
)


def validate(text: str) -> None:
    """Allow only exact inert metadata; reject every INF side-effect."""
    sections, comments = parse(text, SECTIONS)
    if sections != ACTIVE:
        raise InfError("unsafe network INF change: model/installation metadata differs")
    joined = "\n".join(comments)
    if not all(value in joined for value in COMMENTS_REQUIRED):
        raise InfError("missing non-installable warning or historical research checklist")


def main(argv: list[str]) -> int:
    if len(argv) > 2:
        print("usage: verify_rtl8111e_inf.py [path/to/RTL8111E.INF]", file=sys.stderr)
        return 2
    file = Path(argv[1]) if len(argv) == 2 else PATH
    try:
        validate(file.read_text(encoding="ascii"))
    except (InfError, OSError, UnicodeError) as exc:
        print(f"WHP-Drivers: unsafe RTL8111E INF ({file}): {exc}", file=sys.stderr)
        return 1
    print("WHP-Drivers: Win95 RTL8111E INF research scaffold validated (NOT INSTALLABLE)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
