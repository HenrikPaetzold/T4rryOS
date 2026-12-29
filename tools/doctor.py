#!/usr/bin/env python3
"""Checks the tools of the make targets. Standard library only; exit 1 when one is missing."""

from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys
from typing import List, Optional, Tuple

# As in .github/workflows/ci.yml.
CORE = "rp2040:rp2040", "6.3.2"
LIBS = [("OneWire", "2.3.8"), ("DallasTemperature", "4.0.6"), ("INA228", "0.4.1")]
CORE_INDEX = "https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json"

# The board files need KiCad 10.
KICAD_MAJOR = 10
# node --test needs 18.
NODE_MAJOR = 18
PYTHON = (3, 9)

KICAD_APP = "/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli"

Row = Tuple[str, bool, str, str]  # (what, ok, detail, fix)


def fix(mac: str, linux: str, win: str) -> str:
    return {"darwin": mac, "win32": win}.get(sys.platform, linux)


def run(cmd: List[str]) -> Optional[str]:
    """None unless it exits 0: macOS has shims for git, g++ and make."""
    try:
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
    except (OSError, subprocess.SubprocessError):
        return None
    return (p.stdout or p.stderr) if p.returncode == 0 else None


def _first_line(text: Optional[str]) -> str:
    lines = [l.strip() for l in (text or "").splitlines() if l.strip()]
    line = next((l for l in lines if re.search(r"\d+\.\d+", l)), lines[0] if lines else "")
    return line if len(line) <= 60 else line[:57] + "..."


def _major(text: str) -> int:
    m = re.search(r"(\d+)\.\d+", text)
    return int(m.group(1)) if m else 0


def tool(what: str, cmd: List[str], fix_cmd: str) -> Row:
    path = shutil.which(cmd[0])
    out = run(cmd) if path else None
    return (what, out is not None, _first_line(out) or (path + " does not run" if path else "missing"), fix_cmd)


def python_row() -> Row:
    v = sys.version_info
    return ("python >= %d.%d" % PYTHON, v >= PYTHON, "%d.%d.%d" % v[:3],
            fix("brew install python", "sudo apt install python3 python3-venv", "winget install Python.Python.3.12"))


def git_row() -> Row:
    return tool("git", ["git", "--version"],
                fix("xcode-select --install", "sudo apt install git", "winget install Git.Git"))


def make_row() -> Row:
    return tool("make", ["make", "--version"],
                fix("xcode-select --install", "sudo apt install make",
                    "use WSL (the make targets need bash), then: sudo apt install make"))


def arduino_rows() -> List[Row]:
    row = tool("arduino-cli", ["arduino-cli", "version"],
               fix("brew install arduino-cli",
                   "curl -fsSL https://raw.githubusercontent.com/arduino/arduino-cli/master/install.sh | sh",
                   "winget install ArduinoSA.CLI"))
    rows = [row]
    if not row[1]:
        return rows
    cores = run(["arduino-cli", "core", "list"]) or ""
    have = next((l.split()[1] for l in cores.splitlines() if l.split()[:1] == [CORE[0]]), None)
    rows.append(("core %s %s" % CORE, have == CORE[1], _have(have, CORE[1]),
                 "arduino-cli core install %s@%s --additional-urls %s" % (CORE[0], CORE[1], CORE_INDEX)))
    libs = run(["arduino-cli", "lib", "list"]) or ""
    for name, ver in LIBS:
        have = next((l.split()[1] for l in libs.splitlines() if l.split()[:1] == [name]), None)
        rows.append(("library %s %s" % (name, ver), have == ver, _have(have, ver),
                     "arduino-cli lib install %s@%s" % (name, ver)))
    return rows


def _have(have: Optional[str], want: str) -> str:
    if have is None:
        return "missing"
    return have if have == want else "%s installed, %s wanted" % (have, want)


def compiler_row() -> Row:
    cxx = os.environ.get("CXX", "g++")
    row = tool("%s (C++17)" % cxx, [cxx, "--version"],
               fix("xcode-select --install", "sudo apt install g++",
                   "use WSL (the make targets need bash), then: sudo apt install g++"))
    if not row[1] and cxx == "g++" and run(["c++", "--version"]):
        return row[:3] + ("c++ works: make test CXX=c++  (or install g++)",)
    return row


def node_row() -> Row:
    out = _first_line(run(["node", "--version"]) if shutil.which("node") else None)
    return ("node >= %d" % NODE_MAJOR, bool(out) and _major(out) >= NODE_MAJOR, out or "missing",
            fix("brew install node",
                "sudo apt install nodejs  (Ubuntu 24.04+; older releases ship Node < 18: use nodejs.org)",
                "winget install OpenJS.NodeJS.LTS"))


def kicad_row() -> Row:
    cli = os.environ.get("KICAD_CLI") or (KICAD_APP if os.access(KICAD_APP, os.X_OK) else "kicad-cli")
    out = _first_line(run([cli, "--version"]) if shutil.which(cli) else None)
    if out and _major(out) < KICAD_MAJOR:
        out += ", %d or newer wanted" % KICAD_MAJOR
    return ("kicad-cli >= %d" % KICAD_MAJOR, bool(out) and _major(out) >= KICAD_MAJOR,
            (out + "  (" + cli + ")") if out else "missing",
            fix("brew install --cask kicad",
                "KiCad %d from kicad.org/download/linux (distribution packages are often older)" % KICAD_MAJOR,
                "winget install KiCad.KiCad"))


def checks() -> List[Tuple[str, List[Row]]]:
    return [
        ("make test", [compiler_row(), node_row(), python_row()]),
        ("make build / upload", [make_row(), git_row(),
                                 tool("gzip", ["gzip", "--version"],
                                      fix("preinstalled on macOS", "sudo apt install gzip", "use WSL"))]
         + arduino_rows()),
        ("make manual", [tool("typst", ["typst", "--version"],
                              fix("brew install typst",
                                  "cargo install --locked typst-cli  (or a release from github.com/typst/typst)",
                                  "winget install Typst.Typst"))]),
        ("make pcb / bom / gerbers", [kicad_row(),
                                      tool("zip", ["zip", "-v"],
                                           fix("preinstalled on macOS", "sudo apt install zip", "use WSL"))]),
    ]


def report(groups: List[Tuple[str, List[Row]]]) -> int:
    rows = [r for _, rs in groups for r in rs]
    width = max(len(r[0]) for r in rows) + 2
    color = sys.stdout.isatty() and os.environ.get("NO_COLOR") is None
    bad = 0
    for title, rs in groups:
        if title:
            print(title)
        for what, ok, detail, fix_cmd in rs:
            mark = " ok " if ok else "MISS"
            if color:
                mark = ("\033[32m%s\033[0m" if ok else "\033[31m%s\033[0m") % mark
            print("[%s] %s%s" % (mark, what.ljust(width), detail))
            if not ok:
                bad += 1
                print("       fix: %s" % fix_cmd)
    print()
    print("All checks passed" if not bad else "%d check%s failed" % (bad, "" if bad == 1 else "s"))
    return 1 if bad else 0


def main() -> int:
    return report(checks())


if __name__ == "__main__":
    sys.exit(main())
