#!/usr/bin/env python3
"""Checklist of the solder joints of hardware1, without the two Adafruit modules."""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PCB = ROOT / "hardware/hardware1/pcb/hardware1.kicad_pcb"
OUT = ROOT / "hardware/hardware1/pcb/fab/joints.md"

SKIP = {"J_INA1", "J_RTC1", "TP1", "TP2"}
LATER = {"J2": "Mini360, fitted before step 2", "D_5V1": "fitted after step 2"}


def block(text: str, start: int) -> str:
    depth = 0
    for i in range(start, len(text)):
        if text[i] == "(":
            depth += 1
        elif text[i] == ")":
            depth -= 1
            if depth == 0:
                return text[start:i + 1]
    raise ValueError("unbalanced s-expression")


def footprints(text: str):
    for m in re.finditer(r"\n\t\(footprint ", text):
        fp = block(text, m.start() + 2)
        ref = re.search(r'\(property "Reference" "([^"]+)"', fp).group(1)
        value = re.search(r'\(property "Value" "([^"]*)"', fp).group(1)
        at = re.search(r"\(at ([-\d.]+) ([-\d.]+)", fp)
        pads = []
        for p in re.finditer(r'\(pad "([^"]*)" thru_hole (\w+)', fp):
            pad = block(fp, p.start())
            net = re.search(r'\(net "([^"]*)"\)', pad)
            pads.append((p.group(1), p.group(2), net.group(1).lstrip("/") if net else ""))
        yield ref, value, float(at.group(1)), float(at.group(2)), pads


def board_box(text: str):
    m = re.search(r"\(gr_rect\s*\(start ([-\d.]+) ([-\d.]+)\)\s*\(end ([-\d.]+) ([-\d.]+)\)", text)
    return tuple(float(v) for v in m.groups())


def where(x: float, y: float, box) -> str:
    """Seen from the parts side, terminal row on top"""
    x0, y0, x1, y1 = box
    col = ("left", "centre", "right")[min(2, int(3 * (x - x0) / (x1 - x0)))]
    row = ("top", "middle", "bottom")[min(2, int(3 * (y - y0) / (y1 - y0)))]
    return row + " " + col


def note(net: str, shape: str) -> str:
    notes = []
    if shape in ("rect", "roundrect"):
        notes.append("square pad")
    if net == "GND":
        notes.append("GND pour: most often cold")
    elif not net or net.startswith("unconnected-"):
        notes.append("no net, holds the part only")
    return ", ".join(notes)


def main() -> int:
    text = PCB.read_text()
    box = board_box(text)
    parts = [f for f in footprints(text) if f[4] and f[0] not in SKIP]
    parts.sort(key=lambda f: (int(3 * (f[3] - box[1]) / (box[3] - box[1])), f[2]))

    joints = sum(len(f[4]) for f in parts)
    lines = [
        "# Solder joints",
        "",
        "Generated from `hardware/hardware1/pcb/hardware1.kicad_pcb` by `make joints`.",
        f"{joints} joints on {len(parts)} parts; `J_INA1`, `J_RTC1` and the test points left out.",
        "",
        "Unpowered, meter on continuity, back side: one probe on the solder, the other on",
        "the bare copper ring of the same pad. A beep passes. A solder ball that sits on",
        "the lead and leaves the ring bare fails, even if it looks shiny. A cone that",
        "covers the whole ring passes without probing. Locations are seen from the parts",
        "side, terminal row at the top; on the back, left and right swap.",
        "",
    ]
    for ref, value, x, y, pads in parts:
        later = LATER.get(ref)
        head = f"## {ref} · {value} · {where(x, y, box)}"
        lines += [head + (f" · {later}" if later else ""), "",
                  "| ok | pad | net | note |", "|---|---|---|---|"]
        for num, shape, net in pads:
            shown = "" if net.startswith("unconnected-") else net
            lines.append(f"| [ ] | {num} | {shown} | {note(net, shape)} |")
        lines.append("")
    lines += [
        "## Then, unpowered",
        "",
        "- Diode test, red on GND, black on `+12V_UNSW` (C5 +): 0.5–0.8 V (`D_TVS1`).",
        "- Ω, `J_DS18B201` middle to outer: about 4.7 kΩ (`R1`).",
        "- Diode test, red on `J1` pin 1, black on C5 +: under 0.5 V; swapped: OL (`D_REV1`).",
        "- The same from `J1` pin 3 (`D_IGN1`).",
        "",
    ]

    out = Path(sys.argv[1]) if len(sys.argv) > 1 else OUT
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\n".join(lines))
    print(out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
