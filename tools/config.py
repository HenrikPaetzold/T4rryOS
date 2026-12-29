#!/usr/bin/env python3
"""Checks t4rryos.conf and writes UserConfig.h."""

import configparser
import os
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
EXAMPLE = ROOT / "t4rryos.example.conf"
SRC = ROOT / "t4rryos" / "src"


def conf_path():
    return pathlib.Path(os.environ.get("CONF") or ROOT / "t4rryos.conf")


def _text(lo, hi):
    def check(v):
        if not lo <= len(v.encode()) <= hi:
            raise ValueError("%d to %d bytes" % (lo, hi))
        if not v.isprintable():
            raise ValueError("printable characters only")
        return v
    return check


def _password(v):
    if not re.fullmatch(r"[!-~]{8,63}", v):
        raise ValueError("8 to 63 ASCII characters, no spaces")
    return v


def _hostname(v):
    if not re.fullmatch(r"[a-z0-9]([a-z0-9-]{0,30}[a-z0-9])?", v):
        raise ValueError("a-z, 0-9 and -, up to 32")
    return v


def _number(lo, hi):
    def check(v):
        v = v.replace(",", ".")
        if not re.fullmatch(r"\d+(\.\d+)?", v) or not lo <= float(v) <= hi:
            raise ValueError("%g to %g" % (lo, hi))
        return float(v)
    return check


def _choice(**values):
    def check(v):
        if v.lower() not in values:
            raise ValueError(" or ".join(values))
        return values[v.lower()]
    return check


# Name in t4rryos.conf -> IoRole
IO_ROLES = {"none": "None", "charge_other": "ChargeOther", "charge_engine": "ChargeEngine",
            "loads": "Loads", "alarm": "Alarm", "voltage": "Voltage", "contact": "Contact"}


def _io(n):
    names = [r for r in IO_ROLES if n <= 2 or r != "voltage"]
    return _choice(**{r: IO_ROLES[r] for r in names}), "IO%d: %s" % (n, ", ".join(names))


def _adapter(v):
    v = v.lower()
    if v == "none":
        return None
    if not re.fullmatch(r"[a-z][a-z0-9_]*", v) or not any(
            (SRC / "adapters" / d / (v + ".cpp")).is_file() for d in ("", "own")):
        raise ValueError("none, victron or a file in t4rryos/src/adapters/own")
    return v


YES_NO = _choice(yes=True, no=False)

# (section, key) -> (check, question)
FIELDS = {
    ("board", "version"): (_choice(**{"1": 1, "2": 2}), "Board: 1 = hardware1, 2 = hardware2"),
    **{("io", "io%d" % n): _io(n) for n in (1, 2, 3, 4)},
    ("adapters", "vedirect1"): (_adapter, "VE.Direct 1: none, victron or your own adapter"),
    ("device", "name"): (_text(1, 16), "Name on the portal page"),
    ("device", "subtitle"): (_text(0, 24), "Subtitle"),
    ("device", "logo"): (_choice(t4rry="t4rry", text="text"), "Logo: t4rry or text"),
    ("wifi", "ssid"): (_text(1, 32), "WiFi name"),
    ("wifi", "password"): (_password, "WiFi password"),
    ("wifi", "hostname"): (_hostname, "Address, without .local"),
    ("battery", "capacity_ah"): (_number(20, 300), "Battery capacity in Ah"),
    ("shunt", "installed"): (YES_NO, "Shunt wired: yes or no"),
    ("shunt", "max_a"): (_number(20, 300), "Shunt rating in A"),
    ("shunt", "mv"): (_number(20, 100), "Shunt rating in mV"),
    ("ignition", "installed"): (YES_NO, "Ignition wired: yes or no"),
}


def read(path):
    """Raw strings, missing ones from the defaults"""
    cp = configparser.ConfigParser(interpolation=None)
    cp.read([str(EXAMPLE), str(path)], encoding="utf-8")
    unknown = [(s, k) for s in cp.sections() for k in cp[s] if (s, k) not in FIELDS]
    if unknown:
        raise ValueError("%s: unknown setting [%s] %s" % ((path.name,) + unknown[0]))
    return {f: cp.get(*f) for f in FIELDS}


def load(path=None):
    path = path or conf_path()
    out = {}
    for f, v in read(path).items():
        try:
            out[f] = FIELDS[f][0](v)
        except ValueError as e:
            raise ValueError("%s: [%s] %s: %s" % (path.name, f[0], f[1], e)) from None
    roles = [out["io", "io%d" % n] for n in (1, 2, 3, 4)]
    if out["board", "version"] == 1 and set(roles) != {"None"}:
        raise ValueError("%s: [io] needs [board] version = 2" % path.name)
    if out["board", "version"] == 1 and out["adapters", "vedirect1"]:
        raise ValueError("%s: [adapters] needs [board] version = 2" % path.name)
    if "ChargeEngine" in roles and not out["ignition", "installed"]:
        raise ValueError("%s: charge_engine needs [ignition] installed = yes" % path.name)
    if "Loads" in roles and not out["shunt", "installed"]:
        raise ValueError("%s: loads needs [shunt] installed = yes" % path.name)
    return out


def adapters(c):
    a = c["adapters", "vedirect1"]
    return (("extern const SerialAdapter %sAdapter;\n" % a if a else "")
            + "const SerialAdapter* const SERIAL_ADAPTERS[SERIAL_PORTS] = {%s};\n" % ("&%sAdapter" % a if a else "nullptr"))


def header(c, source):
    def text(v):
        return '"%s"' % v.replace("\\", "\\\\").replace('"', '\\"')

    def number(v):
        s = "%.6g" % v
        return s + ("f" if "." in s or "e" in s else ".0f")

    def flag(v):
        return "true" if v else "false"

    io = ", ".join("IoRole::" + c["io", "io%d" % n] for n in (1, 2, 3, 4))
    rows = [
        ("int", "BOARD_REV", "%d" % c["board", "version"]),
        ("IoRole", "IO_ROLES[]", "{%s}" % io),
        ("char", "PORTAL_SSID[]", text(c["wifi", "ssid"])),
        ("char", "PORTAL_PASSWORD[]", text(c["wifi", "password"])),
        ("char", "PORTAL_HOSTNAME[]", text(c["wifi", "hostname"])),
        ("float", "BATTERY_CAPACITY_AH", number(c["battery", "capacity_ah"])),
        ("bool", "SHUNT_INSTALLED", flag(c["shunt", "installed"])),
        ("float", "SHUNT_MAX_CURRENT_A", number(c["shunt", "max_a"])),
        ("float", "SHUNT_OHM", number(c["shunt", "mv"] / 1000 / c["shunt", "max_a"])),
        ("bool", "IGN_SENSE_INSTALLED", flag(c["ignition", "installed"])),
    ]
    return ("#pragma once\n\n// Generated by tools/config.py from %s.\n\n" % source
            + "".join("const %s %s = %s;\n" % r for r in rows) + adapters(c))


def write(path, content):
    if content is None:
        path.unlink(missing_ok=True)
    elif not path.exists() or path.read_text(encoding="utf-8") != content:
        path.write_text(content, encoding="utf-8")


def main():
    try:
        own, defaults = load(), load(EXAMPLE)
    except (ValueError, configparser.Error) as e:
        sys.exit(str(e))
    write(SRC / "DefaultConfig.h", header(defaults, EXAMPLE.name))
    write(SRC / "UserConfig.h", None if own == defaults else header(own, conf_path().name))
    print("config: %s" % ("defaults" if own == defaults else conf_path().name))


if __name__ == "__main__":
    main()
