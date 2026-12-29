"""Test-build rows of test-plan.md (make bench FAULTS=1). Without an RTC the clock parts are
skipped. Ends with the normal image and the factory reset.
"""

from __future__ import annotations

import pathlib
import re
import shutil
import subprocess
import time
import urllib.request
from typing import List, Optional

from . import firmware, update
from .bench import Bench, FAIL, PASS, SKIP
from .client import DeviceError
from .night import PORTAL

HOUR = 3601          # past RESET_LOG_REPEAT_S
DIAG_FLOOD = 4500
DIAG_CAPACITY = 4096
DIAG_SEGMENT = 128
LOG_CAPACITY = int(re.search(r"const int LOG_CAPACITY = (\d+);",
                             (firmware.ROOT / "t4rryos/src/Config.h").read_text()).group(1))
LOG_FLOOD = LOG_CAPACITY + 52


def addr2line() -> Optional[str]:
    found = shutil.which("arm-none-eabi-addr2line")
    if found:
        return found
    tools = pathlib.Path.home() / "Library/Arduino15/packages/rp2040/tools/pqt-gcc"
    hits = sorted(tools.glob("*/bin/arm-none-eabi-addr2line"))
    return str(hits[-1]) if hits else None


class Faults:
    def __init__(self, b: Bench, faults: firmware.Image, normal: Optional[firmware.Image]):
        self.b = b
        self.faults = faults
        self.normal = normal
        self.offset = 0              # device clock = now + offset
        self.clock_survives = False
        self.clock_kept = False
        self.up16 = 0
        self.full = 0

    def set_clock(self):
        self.b.ok("time %d" % (int(time.time()) + self.offset))

    def later(self):
        """So the next reset entry is not held back as a repeat."""
        self.offset += HOUR
        self.set_clock()

    def update(self, image: firmware.Image) -> update.Outcome:
        steps = self.b.update_log
        return update.run(image, request=self.b.req, reconnect=self.b.link.reconnect,
                          bootloader=self.b.link.bootloader,
                          flash_drive=lambda img, d: self.b.link.flash_drive(img, d, steps.append),
                          log=lambda level, text: steps.append("%s %s" % (level, text)))

    def log(self, timeout: float = 600.0) -> List[dict]:
        """Waits while FlashLogTask is busy (503)."""
        end = time.monotonic() + timeout
        while True:
            r = self.b.req("log", timeout)
            if r.ok or r.code != 503 or time.monotonic() > end:
                return r.items
            time.sleep(5.0)

    def reset_after(self, cmd: str, timeout: float) -> Optional[float]:
        """Seconds from cmd to the reset, or None"""
        t0 = time.monotonic()
        try:
            self.b.req(cmd)
        except DeviceError:
            pass
        while time.monotonic() - t0 < timeout:
            time.sleep(1.0)
            try:
                up = self.b.req("info").get("uptimeS")
            except DeviceError:
                self.b.back(30.0)
                continue
            elapsed = time.monotonic() - t0
            if up is not None and up < elapsed:
                return elapsed - up
        return None

    def after_reset(self) -> dict:
        i = self.b.req("info").data
        self.clock_kept = bool(self.b.req("time").get("clockValid")) and self.offset_kept()
        if self.offset and not self.clock_kept:
            self.set_clock()
        return i

    def newest(self, entries: List[dict], since: int) -> List[str]:
        return [e.get("category") for e in entries if e.get("id", -1) >= since]

    def expected(self, entries: List[dict], category: str) -> int:
        """None while one exists and the clock is lost on restart"""
        return 0 if not self.clock_kept and any(e.get("category") == category for e in entries) else 1

    def next_id(self) -> int:
        entries = self.log()
        return max((e.get("id", -1) for e in entries), default=-1) + 1

    def reset_row(self, tid: str, cmd: str, lo: float, hi: float, cause: str, task, category: str):
        self.later()
        entries = self.log()
        since = max((e.get("id", -1) for e in entries), default=-1) + 1
        want = self.expected(entries, category)
        dt = self.reset_after(cmd, hi + 30)
        if dt is None:
            return self.b.note(tid, FAIL, "no reset within %.0f s" % (hi + 30)), None
        i = self.after_reset()
        new = self.newest(self.log(), since)
        bad = []
        if not lo <= dt <= hi:
            bad.append("reset after %.0f s, expected %.0f-%.0f" % (dt, lo, hi))
        if i.get("resetReason") != cause:
            bad.append("resetReason %s" % i.get("resetReason"))
        if i.get("resetTask") != task:
            bad.append("resetTask %s" % i.get("resetTask"))
        if new.count(category) != want:
            bad.append("log: %s, expected %d %s" % (", ".join(new) or "nothing new", want, category))
        self.b.ok("ack")
        self.b.note(tid, FAIL if bad else PASS, "; ".join(bad) or
                    "reset after %.0f s, %s/%s, %s" % (dt, cause, task or "-", "one %s entry" % category
                                                        if want else "entry held back (no clock, one exists)"))
        return None, i

    def t3_36_into(self):
        info = self.b.req("info").data
        warned = any("Diagnostic records start empty" in t for _l, t in
                     firmware.preflight(self.faults, info).lines)
        orig = self.b.req("status").get("storagePct", 55)
        marker = 65 if orig != 65 else 60
        self.b.ok("set storagePct %g" % marker)
        self.b.ok("trip 5")
        self.b.until("status", "storagePct", marker)
        self.b.until("status", "tripDays", 5)
        before = self.b.req("status").data
        out = self.update(self.faults)
        if not out.ok:
            self.b.note("T3.36", FAIL, out.summary)
            return False
        after = self.b.req("status").data
        i = self.b.req("info").data
        bad = []
        if not warned:
            bad.append("no warning about the diagnostic records")
        if not str(i.get("firmware", "")).endswith("-faults"):
            bad.append("runs %s" % i.get("firmware"))
        for k in ("storagePct", "tripDays", "tripEndUnix", "synced", "socPercent"):
            if before.get(k) != after.get(k):
                bad.append("%s %s -> %s" % (k, before.get(k), after.get(k)))
        self.b.note("T3.36", FAIL if bad else PASS, "; ".join(bad) or
                    "warned, updated, settings, trip and counter kept")
        self.b.ok("trip 0")
        self.b.ok("set storagePct %g" % orig)
        return True

    def flood(self, tid: str, field: str, total: int, limit_s: float, every_s: float = 60.0):
        start = time.monotonic()
        shown = start
        print("  %s: writing %d records" % (tid, total), flush=True)
        while time.monotonic() - start < limit_s:
            left = self.b.req("fault").get(field)
            if not left:
                return
            if time.monotonic() - shown >= every_s:
                shown = time.monotonic()
                print("  %s: %d of %d written, %.0f min" % (tid, total - left, total, (shown - start) / 60),
                      flush=True)
            time.sleep(2.0)

    def t3_37(self):
        self.b.ok("fault diag %d" % DIAG_FLOOD)
        self.flood("T3.37", "diagLeft", DIAG_FLOOD, 20 * 60)
        time.sleep(10.0)
        rows = [i.get("csv", "").split(",") for i in self.b.req("diag", 120.0).items]
        seqs = sorted(int(r[1]) for r in rows if r[0] == "rec")
        codes = {r[1] for r in rows if r[0] == "code"}
        bad = []
        if len(seqs) < DIAG_CAPACITY - DIAG_SEGMENT:
            bad.append("%d records" % len(seqs))
        if seqs and seqs[-1] - seqs[0] != len(seqs) - 1:
            bad.append("seq has gaps")
        if seqs and seqs[0] <= 1:
            bad.append("ring did not lap")
        if "304" in codes:
            bad.append("FS_FULL")
        self.b.note("T3.37", FAIL if bad else PASS, "; ".join(bad) or
                    "%d records, seq %d-%d without gaps, no FS_FULL" % (len(seqs), seqs[0], seqs[-1]))

    def t3_16(self):
        self.up16 = self.b.req("info").get("uptimeS", 0)
        t0 = time.monotonic()
        self.b.ok("fault log %d" % LOG_FLOOD)
        self.flood("T3.16", "logLeft", LOG_FLOOD, 30 * 60)
        time.sleep(10.0)
        flood = time.monotonic() - t0
        t1 = time.monotonic()
        first = [e.get("id") for e in self.log()]
        dump = time.monotonic() - t1
        second = [e.get("id") for e in self.log()]
        bad = []
        if len(first) != LOG_CAPACITY:
            bad.append("%d entries" % len(first))
        if first and (min(first) == 0 or max(first) - min(first) != len(first) - 1):
            bad.append("ids %d-%d" % (min(first), max(first)))
        if second != first:
            bad.append("second dump differs (%d entries)" % len(second))
        self.b.note("T3.16", FAIL if bad else PASS, "; ".join(bad) or
                    "%d entries, ids %d-%d, flood %.0f s, dump %.0f s" % (len(first), min(first), max(first),
                                                                         flood, dump))

    def t3_25(self):
        bad = []
        rows = self.b.req("diag", 120.0)
        if not rows.ok:
            bad.append("diag: %s %s" % (rows.code, rows.error))
        i = self.b.req("info").data
        if i.get("uptimeS", 0) < self.up16:
            bad.append("restarted (%s)" % i.get("resetReason"))
        t0 = time.monotonic()
        if self.reset_after("reboot", 30.0) is None:
            return self.b.note("T3.25", FAIL, "no restart within 30 s")
        while time.monotonic() - t0 < 120:
            try:
                if self.b.req("log", 60.0).ok:
                    break
            except DeviceError:
                self.b.back(10.0)
            time.sleep(1.0)
        answer = time.monotonic() - t0
        if answer > 20:
            bad.append("log answered %.0f s after the restart" % answer)
        self.b.note("T3.25", FAIL if bad else PASS, "; ".join(bad) or
                    "no reset, diag export ok, log %.0f s after a restart" % answer)

    def t3_22(self):
        before = self.b.req("status").data
        self.reset_row("T3.22", "fault hang", 60, 80, "watchdog", "Portal", "WATCHDOG PORTAL")
        if before.get("socValid"):        # with a shunt: the counter continues
            after = self.b.req("status").data
            ok = after.get("synced") == before.get("synced") and \
                abs((after.get("socPercent") or 0) - (before.get("socPercent") or 0)) <= 1.0
            self.b.note("T3.22", PASS if ok else FAIL, "SoC %s -> %s, synced %s -> %s" % (
                before.get("socPercent"), after.get("socPercent"), before.get("synced"), after.get("synced")))

    def t3_45(self):
        if self.b.req("info").get("boardRev") != 2:
            return self.b.note("T3.45", SKIP, "hardware2 only")
        self.b.ok("fault vedirect 5")
        time.sleep(3.0)
        got = {r["key"]: r["text"] or r["value"] for r in self.b.req("readings").items if r["port"] == "vedirect1"}
        if not got:
            return self.b.note("T3.45", SKIP, "no readings: no jumper GPIO8-GPIO9, or no adapter in the image")
        want = {"V": 13.24, "I": 6.4, "PPV": 87, "CS": "Bulk"}
        time.sleep(16.0)
        old = [r["key"] for r in self.b.req("readings").items if r["port"] == "vedirect1"]
        self.b.note("T3.45", PASS if got == want and not old else FAIL,
                    "%s; 10 s after the last block: %s" % (got, old or "gone"))

    def t3_23(self):
        self.reset_row("T3.23", "fault loop", 5, 15, "watchdog", None, "WATCHDOG")

    def t3_26(self):
        _, i = self.reset_row("T3.26", "fault null", 0, 3, "crash", "Portal", "CRASH")
        pc = (i or {}).get("faultPc")
        tool = addr2line()
        elf = self.faults.path.with_suffix(".elf")
        if pc and tool and elf.exists():
            where = subprocess.run([tool, "-e", str(elf), pc], capture_output=True, text=True).stdout.strip()
            self.b.note("T3.26", PASS if "Faults.cpp" in where else FAIL, "faultPc %s: %s" % (pc, where))
        else:
            self.b.note("T3.26", FAIL if not pc else SKIP,
                        "no faultPc" if not pc else "faultPc %s, no addr2line or .elf to place it" % pc)
        self.reset_row("T3.26", "fault recurse", 0, 3, "stack overflow", "Portal", "STACK OVERFLOW")
        self.reset_row("T3.26", "fault panic", 0, 3, "crash", "Portal", "CRASH")

    def crash(self) -> bool:
        return self.reset_after("fault null", 30) is not None and bool(self.after_reset())

    def t3_27(self):
        self.later()
        entries = self.log()
        since = max((e.get("id", -1) for e in entries), default=-1) + 1
        want = self.expected(entries, "CRASH")
        for _ in range(4):
            if not self.crash():
                return self.b.note("T3.27", FAIL, "no crash restart")
        n = self.newest(self.log(), since).count("CRASH")
        self.b.note("T3.27", PASS if n == want else FAIL,
                    "4 crashes, %d new CRASH entries, expected %d" % (n, want))
        self.clock_survives = self.clock_kept
        if not self.clock_survives:
            self.b.note("T3.27", SKIP, "an hour later a second entry: needs the RTC (board)")
            return
        self.offset += HOUR
        self.set_clock()
        since = self.next_id()
        self.crash()
        new = self.newest(self.log(), since)
        self.b.note("T3.27", PASS if new.count("CRASH") == 1 else FAIL,
                    "an hour later: %d CRASH entries" % new.count("CRASH"))

    def offset_kept(self) -> bool:
        t = self.b.req("time").get("unixTime") or 0
        return abs(t - (time.time() + self.offset)) < 120

    def t3_29(self):
        self.b.ok("ack")
        for _ in range(3):
            self.crash()
        mark = len(self.b.events)
        alarm = self.b.req("status").get("firmwareAlarm")
        got = self.b.wait_chimes(mark, "firmwareAlarm", 8, 300)
        gaps = [b["_t"] - a["_t"] for a, b in zip(got, got[1:])]
        self.b.ok("ack")
        off = self.b.until("status", "firmwareAlarm", False, 10.0)
        bad = []
        if not alarm:
            bad.append("no firmwareAlarm after 3 crashes")
        if len(gaps) < 7:
            bad.append("%d chimes in 5 min" % len(got))
        elif not (all(15 <= g <= 25 for g in gaps[:5]) and all(35 <= g <= 45 for g in gaps[5:7])):
            bad.append("gaps %s s" % ", ".join("%.0f" % g for g in gaps))
        if not off:
            bad.append("ack: alarm still on")
        self.b.note("T3.29", FAIL if bad else PASS, "; ".join(bad) or
                    "alarm after 3 crashes; gaps %s s; ack clears it" % ", ".join("%.0f" % g for g in gaps[:7]))
        if not self.clock_survives:
            return self.b.note("T3.29", SKIP, "three watchdog resets an hour apart: needs the RTC (board)")
        for _ in range(3):
            self.offset += HOUR
            self.set_clock()
            self.reset_after("fault hang", 110)
            self.after_reset()
        on = self.b.req("status").get("firmwareAlarm")
        self.b.note("T3.29", PASS if on else FAIL, "three watchdog resets an hour apart: alarm %s"
                    % ("on" if on else "OFF"))
        self.b.ok("ack")

    def t3_28(self):
        entries = self.log()
        cats = {e.get("category") for e in entries}
        self.b.note("T3.29", PASS if "FIRMWARE ALARM ACK" in cats else FAIL,
                    "ack entry %s" % ("in the log" if "FIRMWARE ALARM ACK" in cats else "MISSING"))
        fw = {"WATCHDOG PORTAL", "WATCHDOG", "CRASH", "STACK OVERFLOW", "FIRMWARE ALARM ACK"}
        wrong = sorted({e.get("category") for e in entries
                        if (e.get("category") in fw) != (e.get("group") == "firmware")
                        or (e.get("category") == "SENSOR ERROR" and e.get("group") != "hardware")})
        self.b.note("T3.28", FAIL if wrong else PASS, "console log: %s" %
                    ("wrong group for " + ", ".join(wrong) if wrong else "firmware and hardware groups right"))

    def on_the_portal(self):
        if self.b.answer is None:
            return self.b.note("T3.16", SKIP, "CSV and page: needs an operator")
        if self.b.ask("  Last step, the portal: Enter when you are at the Mac (s skips)") == "s":
            return self.b.note("T3.16", SKIP, "CSV and page: skipped")
        while True:
            if not self.b.link.connected and not self.b.back(30.0):
                return self.b.note("T3.16", FAIL, "device gone")
            why = self.b.portal_on()      # the portal closes after 5 min unused
            if why:
                return self.b.note("T3.16", FAIL, "CSV: " + why)
            if self.b.ask("  Join this Mac to the device's WiFi, then Enter (s skips)") == "s":
                return self.b.note("T3.16", SKIP, "CSV and page: skipped")
            n = len(self.log())
            try:
                with urllib.request.urlopen(PORTAL + "/api/log.csv", timeout=300) as r:
                    rows = len(r.read().decode().strip().splitlines()) - 1
                break
            except OSError as e:
                print("  CSV not loaded (%s): once more." % e, flush=True)
        lost = "; %d after the fault run" % self.full if n < self.full else ""
        self.b.note("T3.16", PASS if rows == n and not lost else FAIL,
                    "CSV %d rows, console %d entries%s" % (rows, n, lost))
        a = self.b.ask("  T3.28: page Fehler > Firmware: only crash and watchdog entries, "
                       "SENSOR ERROR only under Hardware; 'Fehlerspeicher als CSV' turns, "
                       "then 'Exportiert: %d Einträge', never 'keine Verbindung'? y/n" % n)
        self.b.note("T3.28", PASS if a == "y" else FAIL, "page tabs and export: answered %s" % a)

    def back_to_normal(self):
        if self.normal is None:
            return self.b.note("T3.24", FAIL, "no normal image: flash it by hand (make upload)")
        out = self.update(self.normal)
        i = self.b.req("info").data if out.ok else {}
        r1 = i.get("resetReason")
        self.reset_after("reboot", 30)
        r2 = self.b.req("info").get("resetReason")
        ok = out.ok and r1 == "restart" and r2 == "restart"
        self.b.note("T3.24", PASS if ok else FAIL, "%s; resetReason after update %s, after reboot %s"
                    % (out.summary, r1, r2))

    def t3_10(self):
        r = self.b.req("reset", 130.0)
        if not r.ok:
            return self.b.note("T3.10", FAIL, "reset: %s %s" % (r.code, r.error))
        time.sleep(2.0)
        if not self.b.back(30.0):
            return self.b.note("T3.10", FAIL, "not back within 30 s")
        i = self.b.req("info").data
        n = len(self.log())
        ok = i.get("resetReason") != "watchdog" and n <= 1
        self.b.note("T3.10", PASS if ok else FAIL, "resetReason %s, %d log entries" % (i.get("resetReason"), n))
        self.offset = 0

    def run(self):
        if not self.t3_36_into():
            return
        # Without a clock each reset category is logged once.
        r = self.b.req("log clear", 130.0)
        if not r.ok:
            self.b.note("T3.22", FAIL, "log clear: %s %s" % (r.code, r.error))
        self.set_clock()
        # on_the_portal() needs the crash entries on top of a full log.
        steps = [("T3.37", self.t3_37), ("T3.16", self.t3_16), ("T3.25", self.t3_25), ("T3.45", self.t3_45),
                 ("T3.22", self.t3_22), ("T3.23", self.t3_23), ("T3.26", self.t3_26),
                 ("T3.27", self.t3_27), ("T3.29", self.t3_29), ("T3.28", self.t3_28)]
        for tid, step in steps:
            try:
                step()
            except DeviceError as e:
                self.b.note(tid, FAIL, "device lost: %s" % e)
                if not self.b.back(60.0):
                    break
        self.offset = 0
        try:
            self.set_clock()
            self.back_to_normal()
            self.full = len(self.log())
        except DeviceError as e:
            self.b.note("T3.24", FAIL, "device lost: %s" % e)
