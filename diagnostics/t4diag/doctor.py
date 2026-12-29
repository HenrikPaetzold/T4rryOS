"""Standard library only: runs without the console's dependencies."""

from __future__ import annotations

import importlib
import importlib.util
import os
import pathlib
import sys
from typing import List, Tuple

from . import firmware

ROOT = pathlib.Path(__file__).resolve().parents[2]


def _repo_doctor():
    spec = importlib.util.spec_from_file_location("t4rry_repo_doctor", ROOT / "tools" / "doctor.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


repo = _repo_doctor()
CORE, LIBS, CORE_INDEX = repo.CORE, repo.LIBS, repo.CORE_INDEX


def checks() -> List[Tuple[str, bool, str, str]]:
    """(what, ok, detail, fix)"""
    out = [repo.python_row()]
    for mod, pkg in (("serial", "pyserial"), ("textual", "textual")):
        try:
            m = importlib.import_module(mod)
            out.append((pkg, True, getattr(m, "__version__", getattr(m, "VERSION", "ok")), ""))
        except ImportError:
            out.append((pkg, False, "missing", "start through diagnostics/t4rry-diag; it installs the requirements"))

    try:
        from .transport import list_ports
        ports = list_ports()
    except Exception:
        ports = []
    out.append(("Pico on USB", bool(ports), ", ".join(p for p, _ in ports) or "none found",
                "connect the Pico with a USB data cable (charge-only cables carry no data)"))
    if sys.platform.startswith("linux") and ports:
        ok = os.access(ports[0][0], os.R_OK | os.W_OK)
        out.append(("serial port access", ok, "dialout group" if ok else "permission denied",
                    "sudo usermod -aG dialout $USER  (then log out and back in)"))

    for what, ok, detail, fix in [repo.git_row(), repo.make_row()] + repo.arduino_rows():
        if what in ("git", "make", "arduino-cli"):
            what += " (to build)"
        if what == "make (to build)" and not ok and sys.platform == "win32":
            fix = "use WSL, or flash a ready .uf2 from diagnostics/firmware/"
        out.append((what, ok, detail, fix))
    pt = firmware.picotool()
    out.append(("picotool", bool(pt), pt or "not found: an update fails when the boot drive does not mount",
                "arduino-cli core install rp2040:rp2040 (brings one), or brew install picotool"))
    return out


def main() -> int:
    return repo.report([("", checks())])
