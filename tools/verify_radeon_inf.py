#!/usr/bin/env python3
"""Fail-closed validation for the NOT-INSTALLABLE Win95 Radeon INF scaffold.

This checks the current fixed research-only profile, NOT arbitrary INF syntax.
Do not expand accepted install directives without verified Win95 RTM binaries.
"""
from __future__ import annotations

from pathlib import Path
import sys

from whp_inf import InfError, parse

SECTIONS = ("version", "manufacturer", "whp.radeonmodels", "strings")
EXPECTED = {
    "version": {
        "signature": '"$CHICAGO$"',
        "class": "Display",
        "provider": "%WHP%",
    },
    "manufacturer": {"%whp%": "WHP.RadeonModels"},
    "whp.radeonmodels": {},
    "strings": {
        "whp": '"WHP-Drivers (research only)"',
        "radeon6410d": '"AMD Radeon HD 6410D (prototype, not installable)"',
    },
}
CANDIDATE_IDS = ("PCI\\VEN_1002&DEV_9644", "PCI\\VEN_1002&DEV_9645")


def validate(text: str) -> None:
    """Check exact Win95 research metadata; reject *every* added active key."""
    sections, comments = parse(text, SECTIONS)
    if sections != EXPECTED:
        raise InfError("unsafe INF change: exact metadata differs; no install/binding enabled")
    # Protect against an accidental replacement of the unverified IDs or
    # accidental loss of explicit safety notice.
    comment_text = "\n".join(comments)
    if "DELIBERATELY NON-INSTALLABLE" not in comment_text:
        raise InfError("missing non-installable warning")
    if not all(value in comment_text for value in CANDIDATE_IDS):
        raise InfError("unconfirmed PCI candidates must remain documented as comments")


def main(argv: list[str]) -> int:
    if len(argv) > 2:
        print("usage: verify_radeon_inf.py [path/to/R6410D.INF]", file=sys.stderr)
        return 2
    path = (
        Path(argv[1])
        if len(argv) == 2
        else Path(__file__).resolve().parents[1] / "packaging/win95rtm/R6410D.INF"
    )
    try:
        validate(path.read_text(encoding="ascii"))
    except (InfError, OSError, UnicodeError) as exc:
        print(f"WHP-Drivers: unsafe Radeon INF ({path}): {exc}", file=sys.stderr)
        return 1
    print("WHP-Drivers: Win95 Radeon INF research skeleton validated (NOT INSTALLABLE)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
