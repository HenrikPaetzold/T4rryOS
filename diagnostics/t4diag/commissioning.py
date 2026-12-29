"""Ticks off the commissioning steps of hardware.md."""

from __future__ import annotations

import re
from typing import Dict, List, Optional, Set, Tuple

from . import firmware

# 39 is the first flash.
VAN = [20] + list(range(22, 34)) + [48, 55, 62]
STAGES = {
    "board": [n for n in range(1, 64) if n not in VAN and n != 39],
    "van": VAN,
    "board2": [n for n in range(1, 64) if n not in VAN and n not in (2, 39)],
}


def expand(ref: str) -> List[str]:
    """T3.26–T3.28 -> T3.26, T3.27, T3.28."""
    m = re.fullmatch(r"T(\d)\.(\d+)[–-]T\d\.(\d+)", ref)
    if not m:
        return [ref]
    return ["T%s.%d" % (m.group(1), n) for n in range(int(m.group(2)), int(m.group(3)) + 1)]


def steps(text: Optional[str] = None) -> Dict[int, Tuple[str, Set[str]]]:
    """Step number -> (check, test-plan rows)"""
    text = text or (firmware.ROOT / "documentation" / "hardware.md").read_text()
    table = text[text.index("## Commissioning"):]
    out = {}
    for n, check in re.findall(r"^\| (\d+) \| (.*?) \|", table, re.M):
        rows = set()
        for r in re.findall(r"T\d\.\d+[a-z]?(?:[–-]T\d\.\d+)?", check):
            rows.update(expand(r))
        out[int(n)] = (check, rows)
    return out


def tick(results: List[tuple], stage: Optional[str] = None, text: Optional[str] = None) -> List[str]:
    all_steps = steps(text)
    lines = []
    for n in STAGES.get(stage, sorted(all_steps)):
        check, rows = all_steps.get(n, ("", set()))
        mine = [r for r in results if "#%d" % n in r[0].split() or rows & set(r[0].split())]
        if not mine and stage is None:
            continue
        verdicts = {r[1] for r in mine}
        ran = {t for r in mine for t in r[0].split()}
        missing = sorted(rows - ran)
        if not mine:
            mark = "open"
        elif "FAIL" in verdicts:
            mark = "✗"
        elif "skip" in verdicts:
            mark = "skip: " + "; ".join(r[2] for r in mine if r[1] == "skip")
        elif missing:
            mark = "open: " + ", ".join(missing)
        else:
            mark = "✓"
        lines.append("| %d | %s | %s |" % (n, mark, check.replace("|", "/")[:90]))
    if not lines:
        return []
    return ["", "## Commissioning (hardware.md)", "", "| # | Done | Check |", "|---|---|---|"] + lines
