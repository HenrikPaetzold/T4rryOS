from __future__ import annotations

import math
import time

from rich.text import Text

from . import __version__, CODENAME

ART = [
    r"  ________ __  ____  ______  __",
    r" /_  __/ // / / __ \/ __ \ \/ /",
    r"  / / / // /_/ /_/ / /_/ /\  / ",
    r" / / /__  __/ _, _/ _, _/ / /  ",
    r"/_/    /_/ /_/ |_/_/ |_| /_/   ",
]

TAGLINE = [
    "",
    "LIFE SUPPORT",
    "diagnostics console",
    '%s "%s"' % (__version__, CODENAME),
    "serial protocol t4/1",
]

WARMUP_S = 1.7

DIM = (8, 70, 58)
MID = (45, 212, 170)
HOT = (225, 255, 245)
AMBER = (255, 179, 71)


def _mix(a, b, t):
    t = max(0.0, min(1.0, t))
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))


def _hex(c):
    return "#%02x%02x%02x" % c


def glow(t: float, x: int, y: int, width: int) -> tuple:
    period = 3.8
    sweep = ((t % period) / period) * (width + 24) - 12
    d = (x + y * 1.5) - sweep
    peak = math.exp(-(d * d) / 18.0)
    breath = 0.5 + 0.5 * math.sin(t * 1.4)
    base = 0.55 + 0.12 * breath
    if peak > 0.02:
        return _mix(MID, HOT, peak)
    return _mix(DIM, MID, base + 0.3 * math.sin(x * 0.35 + t * 1.9) * 0.15)


def render(t: float = None, warmup: float = 1.0) -> Text:
    t = time.monotonic() if t is None else t
    width = max(len(line) for line in ART)
    out = Text(no_wrap=True)
    for y, line in enumerate(ART):
        for x, ch in enumerate(line.ljust(width)):
            if ch == " ":
                out.append(" ")
                continue
            c = glow(t, x, y, width)
            if warmup < 1.0:
                lit = warmup * (width + 8) - x
                if lit <= 0:
                    out.append(" ")
                    continue
                if lit < 4 and int(t * 25 + x) % 3 == 0:
                    c = _mix((0, 0, 0), c, 0.35)
            out.append(ch, style="bold " + _hex(c))
        tag = TAGLINE[y] if y < len(TAGLINE) else ""
        if tag:
            style = "bold " + _hex(_mix(MID, HOT, 0.35)) if y == 1 else _hex(_mix(DIM, MID, 0.75))
            if y == 3:
                style = _hex(AMBER)
            out.append("   " + tag, style=style)
        out.append("\n")
    out.rstrip()
    return out


def mini(t: float = None) -> Text:
    t = time.monotonic() if t is None else t
    word = "T4RRY"
    out = Text(no_wrap=True)
    for x, ch in enumerate(word):
        out.append(ch, style="bold " + _hex(glow(t, x * 6, 0, 30)))
    out.append(" // ", style=_hex(DIM))
    out.append("LIFE SUPPORT DIAGNOSTICS", style="bold " + _hex(_mix(DIM, MID, 0.8)))
    return out
