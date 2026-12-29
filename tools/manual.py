#!/usr/bin/env python3
"""make manual: documentation/Handbuch.pdf with the defaults; with an own t4rryos.conf also
build/manual/ with your name, WiFi password and QR codes (macOS only)."""

import pathlib
import shutil
import subprocess
import sys

import config

ROOT = config.ROOT
DOC = ROOT / "documentation"
OWN = ROOT / "build" / "manual"


def qr(folder, name, *args):
    """Path from the Typst root, or "" without swift."""
    out = folder / name
    if shutil.which("swift"):
        svg = subprocess.run(["swift", str(ROOT / "tools" / "qr_svg.swift"), *args],
                             check=True, capture_output=True, text=True).stdout
        config.write(out, svg)
    return "/" + out.relative_to(ROOT).as_posix() if out.exists() else ""


def build(conf, source, target, qr_folder):
    name, ssid, password = conf["device", "name"], conf["wifi", "ssid"], conf["wifi", "password"]
    url = "http://%s.local" % conf["wifi", "hostname"]
    inputs = {
        "title": ("%s %s" % (name, conf["device", "subtitle"])).strip(),
        "ssid": ssid, "password": password, "url": url,
        "qr-wifi": qr(qr_folder, "qr-wifi.svg", "wifi", ssid, password),
        "qr-portal": qr(qr_folder, "qr-portal.svg", "url", url),
    }
    args = [a for k, v in inputs.items() for a in ("--input", "%s=%s" % (k, v))]
    subprocess.run(["typst", "compile", "--root", str(ROOT), *args, str(source), str(target)], check=True)
    print(target.relative_to(ROOT))


def main():
    try:
        own, defaults = config.load(), config.load(config.EXAMPLE)
    except ValueError as e:
        sys.exit(str(e))
    build(defaults, DOC / "Handbuch.typ", DOC / "Handbuch.pdf", DOC / "Bedienanleitung" / "assets")
    if own != defaults:
        OWN.mkdir(parents=True, exist_ok=True)
        for source in (DOC / "Handbuch.typ", DOC / "Bedienanleitung" / "Bedienanleitung.typ",
                       DOC / "Serviceanleitung" / "Serviceanleitung.typ"):
            build(own, source, OWN / (source.stem + ".pdf"), OWN)


if __name__ == "__main__":
    main()
