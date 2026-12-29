from __future__ import annotations

import pathlib
import time
from typing import List, Optional, Tuple

from . import firmware

# 4096 records at about 800 lines/s, plus the summary
DIAG_TIMEOUT_S = 60.0


def exports_dir() -> pathlib.Path:
    out = firmware.ROOT / "diagnostics" / "exports"
    out.mkdir(parents=True, exist_ok=True)
    return out


def diag_lines(items: List[dict]) -> List[str]:
    return [i["csv"] for i in items if "csv" in i]


def write_diag(link, path: Optional[pathlib.Path] = None) -> Tuple[pathlib.Path, int]:
    reply = link.request("diag", timeout=DIAG_TIMEOUT_S)
    if not reply.ok:
        raise RuntimeError(reply.error or "diag refused")
    lines = diag_lines(reply.items)
    path = path or exports_dir() / ("t4rry-diag-%s.csv" % time.strftime("%Y%m%d-%H%M%S"))
    path.write_text("\n".join(lines) + "\n")
    return path, sum(1 for line in lines if line.startswith("rec,"))
