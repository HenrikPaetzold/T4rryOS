#!/usr/bin/env python3
"""Flashes flash/T4rryOS.uf2 for make upload.

    upload.py check [PORT...]        a Pico is there, also in Bootsel
    upload.py flash FQBN [PORT...]   flash it and wait until it is back
"""

import glob
import pathlib
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "diagnostics"))

from t4diag import firmware  # noqa: E402

IMAGE = ROOT / "flash" / "T4rryOS.uf2"
BACK_S = 30


def serial_ports() -> list:
    return sorted(glob.glob("/dev/cu.usbmodem*") + glob.glob("/dev/ttyACM*"))


def boot_device():
    """"picotool" for a Bootsel Pico without a drive, or None"""
    drive = firmware.find_bootloader_drive()
    if drive:
        return drive
    tool = firmware.picotool()
    if tool and subprocess.run([tool, "info"], capture_output=True).returncode == 0:
        return "picotool"
    return None


def flash_boot_device(device) -> None:
    before = serial_ports()
    image = firmware.read_image(IMAGE)
    if device == "picotool":
        firmware.load_with_picotool(image, print)
    else:
        firmware.copy_to_drive(image, device, print)
    end = time.monotonic() + BACK_S
    while time.monotonic() < end:
        new = [p for p in serial_ports() if p not in before]
        if new:
            print(f"Pico is back on {new[0]}")
            return
        time.sleep(0.5)
    sys.exit(f"Flashed, but no serial port within {BACK_S} s: unplug and replug USB.")


def wait_for_boot_device(seconds: float):
    end = time.monotonic() + seconds
    while True:
        device = boot_device()
        if device or time.monotonic() > end:
            return device
        time.sleep(0.5)


def check(ports: list) -> None:
    if len(ports) > 1:
        sys.exit(f"Several ports found ({' '.join(ports)}). Pick one with PORT=...")
    if ports:
        print(f"Pico on {ports[0]}")
        return
    device = boot_device()
    if not device:
        sys.exit("No Pico found on USB. Plug it in, or set PORT=/dev/cu.usbmodemXXXX")
    print(f"Pico in Bootsel ({device})")


def flash(fqbn: str, ports: list) -> None:
    device = None if ports else boot_device()
    if not device:
        ports = ports or serial_ports()
        check(ports)
        if subprocess.run(["arduino-cli", "upload", "--fqbn", fqbn, "-p", ports[0],
                           "t4rryos"], cwd=ROOT).returncode == 0:
            return
        device = wait_for_boot_device(10)
        if not device:
            sys.exit("Upload failed: no serial connection and no boot drive.")
    flash_boot_device(device)


if __name__ == "__main__":
    mode, *args = sys.argv[1:]
    try:
        check(args or serial_ports()) if mode == "check" else flash(args[0], args[1:])
    except (firmware.FlashError, OSError, ValueError) as e:
        sys.exit(f"Upload failed: {e}")
