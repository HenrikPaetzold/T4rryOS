"""The firmware update, step by step. link: request(cmd), reconnect(timeout),
bootloader(timeout), flash_drive(image, drive).
"""

from __future__ import annotations

import time
from dataclasses import dataclass
from typing import Callable, Optional

from . import firmware
from .client import DeviceError


@dataclass
class Outcome:
    ok: bool
    summary: str


class UpdateAborted(Exception):
    pass


def run(image: firmware.Image, *, request, reconnect, bootloader, flash_drive,
        log: Callable[[str, str], None], force: bool = False) -> Outcome:
    """level: step, ok, warn, bad or info"""
    try:
        return _run(image, request, reconnect, bootloader, flash_drive, log, force)
    except UpdateAborted as e:
        log("bad", str(e))
        return Outcome(False, str(e))
    except (DeviceError, firmware.FlashError) as e:
        log("bad", str(e))
        return Outcome(False, str(e))


def _run(image, request, reconnect, bootloader, flash_drive, log, force) -> Outcome:
    log("step", "1/5  Checking the image against the device")
    try:
        info = request("info").data
    except DeviceError:
        info = None
    check = firmware.preflight(image, info)
    for level, text in check.lines:
        log(level, text)
    if not check.ok and not force:
        raise UpdateAborted("Update refused: stored data would not carry over (see above). "
                            "Device unchanged.")
    if not check.ok:
        log("warn", "--allow-data-loss: continuing although stored data will not carry over")

    before = None
    if info is not None:
        try:
            before = request("status").data
        except DeviceError:
            pass

    log("step", "2/5  Saving the counter, starting the bootloader")
    if info is not None:
        cmd = "reboot bootsel force" if force else "reboot bootsel"
        r = request(cmd)
        if not r.ok:
            raise UpdateAborted("Restart refused by the device: %s. Device unchanged." % r.error)
        counter = r.get("counter", "?")
        log("ok" if counter in ("kept", "none") else "warn",
            {"kept": "Counter saved with the INA228 CHARGE register (handoff)",
             "none": "No counter to save (no shunt reading)"}.get(
                counter, "Counter not saved: restored as an estimate"))
    else:
        log("warn", "No answer: sending the 1200-baud bootloader request")

    log("step", "3/5  Waiting for the RP2350 boot drive")
    drive = bootloader(30.0)
    log("step", "4/5  Writing the image")
    flash_drive(image, drive)

    log("step", "5/5  Waiting for the device to restart")
    if not reconnect(45.0):
        raise UpdateAborted("Device not back within 45 s: unplug and reconnect USB, "
                            "then check 'info'")
    after_info = request("info").data
    rev = after_info.get("firmware")
    if image.revision and rev != image.revision:
        log("warn", "Device runs %s, the image is %s" % (rev, image.revision))
    else:
        log("ok", "Device runs %s" % rev)
    if after_info.get("layout") != (info or {}).get("layout"):
        log("warn", "Layout stamp changed to " + str(after_info.get("layout")))

    if before is not None:
        time.sleep(1.5)                   # first counter step after the handoff
        after = request("status").data
        _compare(before, after, log)
    return Outcome(True, "Updated to %s" % rev)


def _compare(before: dict, after: dict, log):
    if before.get("tripDays") == after.get("tripDays") and before.get("tripEndUnix") == after.get("tripEndUnix"):
        end = after.get("tripEndUnix")
        when = time.strftime("%a %d.%m. %H:%M", time.localtime(end)) if end else "-"
        log("ok", "Trip unchanged: %s days, ends %s" % (after.get("tripDays"), when))
    else:
        log("bad", "Trip changed: %s -> %s days" % (before.get("tripDays"), after.get("tripDays")))
    b, a = before.get("socPercent"), after.get("socPercent")
    if b is not None and a is not None:
        step = abs(a - b)
        level = "ok" if step <= 1.0 else "warn"
        log(level, "State of charge %.1f %% -> %.1f %%" % (b, a))
    if before.get("synced") == after.get("synced") and before.get("stale") == after.get("stale"):
        log("ok", "Counter unchanged: %s, %s" % ("synced" if after.get("synced") else "not synced",
                                                  "estimate" if after.get("stale") else "exact"))
    else:
        log("warn", "Counter changed: synced %s -> %s, estimate %s -> %s"
            % (before.get("synced"), after.get("synced"), before.get("stale"), after.get("stale")))
