#!/usr/bin/env python3
"""BOM and placement file of hardware2 for JLCPCB.

Without parts that have no LCSC number. JLCPCB leaves rows with differently named parts
(DIGN1,DREV1) unselected. JLC_ROT: angle between KiCad's and JLCPCB's footprint. JLCPCB places
a part by the middle of its pads.
"""

import csv
import re
import subprocess
import sys
import tempfile
from math import cos, radians, sin
from pathlib import Path

DIR = Path(__file__).resolve().parent.parent / "hardware/hardware2/pcb"
BOARD = DIR / "hardware2"
OUT = DIR / "fab/jlcpcb"


def export(cli: str, *args: str) -> list[dict]:
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "out.csv"
        subprocess.run([cli, *args, "-o", str(out)], check=True, capture_output=True)
        with out.open(newline="") as f:
            return list(csv.DictReader(f))


def write(name: str, header: list[str], rows: list[list[str]]) -> None:
    path = OUT / name
    with path.open("w", newline="") as f:
        csv.writer(f).writerows([header, *rows])
    print(path.relative_to(Path.cwd()) if path.is_relative_to(Path.cwd()) else path)


def pad_middles() -> dict[str, tuple[float, float]]:
    """From the footprint's origin, unrotated, Y down"""
    middles = {}
    for block in Path(f"{BOARD}.kicad_pcb").read_text().split("\n\t(footprint ")[1:]:
        ref = re.search(r'\(property "Reference" "([^"]+)"', block)[1]
        pads = re.findall(r'\(pad "[^"]*" (?:smd|thru_hole) \w+\s+\(at (\S+) ([^\s)]+)', block)
        if pads:
            xs, ys = ([float(v) for v in axis] for axis in zip(*pads))
            middles[ref] = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
    return middles


def designator(ref: str) -> str:
    return ref.replace("_", "")


def middle(place: dict, offset: tuple[float, float]) -> list[str]:
    a, (x, y) = radians(float(place["Rot"])), offset
    return [f"{float(place['PosX']) + x * cos(a) + y * sin(a):.3f}",
            f"{float(place['PosY']) + x * sin(a) - y * cos(a):.3f}"]


def main() -> None:
    cli = sys.argv[1]
    fields = "Reference,Value,Footprint,LCSC,JLC_ROT"
    parts = {p["Reference"]: p for p in export(
        cli, "sch", "export", "bom", "--fields", fields, "--labels", fields,
        "--group-by", "", f"{BOARD}.kicad_sch") if p["LCSC"]}
    places = {p["Ref"]: p for p in export(
        cli, "pcb", "export", "pos", "--format", "csv", "--units", "mm",
        f"{BOARD}.kicad_pcb") if p["Ref"] in parts}
    missing = sorted(set(parts) - set(places))
    if missing:
        sys.exit(f"not on the board: {' '.join(missing)}")

    OUT.mkdir(parents=True, exist_ok=True)
    groups: dict[tuple, list[str]] = {}
    for ref, p in parts.items():
        groups.setdefault((p["Footprint"].split(":")[1], p["LCSC"]), []).append(ref)
    write("bom.csv", ["Comment", "Designator", "Footprint", "LCSC Part #"],
          [[parts[refs[0]]["Value"] if len({parts[r]["Value"] for r in refs}) == 1 else fp,
            ",".join(map(designator, refs)), fp, lcsc] for (fp, lcsc), refs in groups.items()])
    middles = pad_middles()
    write("cpl.csv", ["Designator", "Mid X", "Mid Y", "Layer", "Rotation"],
          [[designator(ref), *middle(p, middles[ref]), "Top" if p["Side"] == "top" else "Bottom",
            f"{(float(p['Rot']) + float(parts[ref]['JLC_ROT'] or 0)) % 360:g}"]
           for ref, p in places.items()])


if __name__ == "__main__":
    main()
