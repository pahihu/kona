#!/usr/bin/env python3
"""Check value examples directly from the user manual in both modes."""
import os
import re
from pathlib import Path
import sys

from compat import check


def examples(path):
    cases = []
    code = False
    fence = chr(96) * 3
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if line.startswith(fence):
            code = line == fence + "k"
        elif code and " / => " in line:
            source, expected = line.rsplit(" / => ", 1)
            if not source.strip() or not expected.strip():
                raise ValueError(f"{path}:{number}: incomplete example")
            cases.append((f"{path.name}:{number}", source, expected))
    if not cases:
        raise ValueError("No reference examples found")
    return cases


def check_reserved_help(path):
    """Keep the reserved-name inventory synchronized with the built-in help."""
    source = (path.parents[1] / "src/c.c").read_text(encoding="utf-8")
    names = set(re.findall(r'"(_\w+)\s+', source))
    manual = path.read_text(encoding="utf-8")
    missing = sorted(name for name in names
                     if not re.search(r"(?<!\w)" + re.escape(name) + r"\b", manual))
    if not names or missing:
        raise ValueError(f"Missing built-in reserved-name documentation: {missing}")
    print(f"Built-in help inventory: {len(names)} reserved names documented", flush=True)


if __name__ == "__main__":
    exe = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "./k")
    path = Path(__file__).resolve().parents[1] / "doc/MANUAL.md"
    check_reserved_help(path)
    sys.exit(bool(check(exe, examples(path), "Manual examples")))
