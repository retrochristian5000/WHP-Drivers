"""Shared, deliberately strict reader for WHP's own Windows INF files.

This is not a general INF parser or a Windows Setup emulator. It rejects
anything it does not recognize; each driver's checker owns its own rules.
"""
from __future__ import annotations

import re

MAX_CHARS = 32_768


class InfError(ValueError):
    """An INF is malformed, or may install or bind something unsupported."""


def parse(text: str, sections: tuple[str, ...],
          list_sections: tuple[str, ...] = ()) -> tuple[dict, list[str]]:
    """Return ({section: entries}, comments) for exactly the named sections.

    Entries are {key: value}; sections named in list_sections (registry
    lines, for example) are kept as a list of raw lines instead.
    """
    if len(text) > MAX_CHARS or "\x00" in text or any(ord(c) > 127 for c in text):
        raise InfError("INF must be small, NUL-free, plain ASCII")
    found: dict = {}
    comments: list[str] = []
    current: str | None = None
    for number, raw in enumerate(text.splitlines(), 1):
        line = raw.strip()
        if not line:
            continue
        if line.startswith(";"):
            comments.append(line[1:].strip())
            continue
        if line.startswith("["):
            if not line.endswith("]") or line.count("[") != 1 or line.count("]") != 1:
                raise InfError(f"line {number}: malformed section declaration")
            current = line[1:-1].strip().lower()
            if current not in sections or current in found:
                raise InfError(f"line {number}: unexpected or duplicate section {current}")
            found[current] = [] if current in list_sections else {}
            continue
        # Access rules hold semicolons, but only inside quotes.
        bare = re.sub(r'"[^"]*"', '""', line)
        if current is None or ";" in bare or line.startswith("#"):
            raise InfError(f"line {number}: unexpected active installation directive")
        if current in list_sections:
            found[current].append(line)
            continue
        if "=" not in line:
            raise InfError(f"line {number}: unexpected active installation directive")
        key, value = (part.strip() for part in line.split("=", 1))
        key = key.lower()
        if not key or not value or key in found[current]:
            raise InfError(f"line {number}: missing or duplicate INF entry {key}")
        found[current][key] = value
    if tuple(found) != sections:
        raise InfError("required INF sections missing or reordered")
    return found, comments
