"""SETTING_SPECS from Settings.h."""

import pathlib
import re

SETTINGS_H = pathlib.Path(__file__).resolve().parent.parent / "t4rryos/src/Settings.h"

_ROW = re.compile(r'^\s*\{"(\w+)", "(\w+)", ([\d.]+)f, ([\d.]+)f, ([\d.]+)f, (\d+), (true|false), &Settings::\w+\},', re.M)


def specs():
    src = SETTINGS_H.read_text()
    table = src[src.index("SETTING_SPECS[] = {"):]
    table = table[:table.index("};")]
    return [dict(key=k, alias=a, lo=float(lo), hi=float(hi), step=float(st), decimals=int(d), zeroOff=z == "true")
            for k, a, lo, hi, st, d, z in _ROW.findall(table)]


def clamp(spec, v):
    if spec["zeroOff"] and v == 0:
        return 0.0
    return max(spec["lo"], min(spec["hi"], v))
