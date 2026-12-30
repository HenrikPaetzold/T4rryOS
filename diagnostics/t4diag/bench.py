"""L2 bench run (documentation/test-plan.md): the Pico alone on USB.

    t4rry-diag --bench [--wipe] [--soak 60]  run against what is flashed
    t4rry-diag --bench --virtual --force     the simulated device

Every setting it changes is put back. --wipe ends with the factory reset (T3.41).
"""

from __future__ import annotations

import calendar
import dataclasses
import pathlib
import sys
import time
from typing import Callable, List, Optional, Tuple

from . import firmware, protocol, update
from .client import DeviceError
from .link import Link


def fresh_input(text: str) -> str:
    """Drops keys typed before the question."""
    try:
        import termios
        termios.tcflush(sys.stdin, termios.TCIFLUSH)
    except Exception:          # no terminal: Windows, a pipe
        pass
    return input(text)

PASS, FAIL, SKIP = "pass", "FAIL", "skip"


class Bench:
    def __init__(self, link: Link, image: Optional[firmware.Image],
                 answer: Optional[Callable[[str], str]] = None):
        self.link = link
        self.image = image
        self.answer = answer                # None: skip steps that need an operator
        self.results: List[Tuple[str, str, str]] = []
        self.text: List[str] = []
        self.events: List[dict] = []
        self.update_log: List[str] = []
        link.on_text = self.text.append
        link.on_event = lambda e: self.events.append(dict(e, _t=time.monotonic()))

    def note(self, tid: str, result: str, detail: str):
        self.results.append((tid, result, detail))
        print("%-6s %-4s %s" % (tid, result, detail), flush=True)
        self.save()

    def save(self):
        if self.report_path:
            self.report_path.write_text(self.report(self.link.where or "demo"))

    def req(self, cmd: str, timeout: float = 5.0):
        return self.link.request(cmd, timeout=timeout)

    def ok(self, cmd: str, timeout: float = 5.0) -> Optional[str]:
        """None when ok, else why not"""
        try:
            r = self.req(cmd, timeout)
        except DeviceError as e:
            return "%s: %s" % (cmd, e)
        return None if r.ok else "%s: %s %s" % (cmd, r.code, r.error)

    def refused(self, cmd: str, code: int) -> Optional[str]:
        try:
            r = self.req(cmd)
        except DeviceError as e:
            return "%s: %s" % (cmd, e)
        return None if not r.ok and r.code == code else "%s: expected %d, got %s %s" % (cmd, code, r.code, r.error)

    def raw(self, line: str, wait: float = 1.0) -> str:
        self.text.clear()
        self.link.device.send_text(line)
        time.sleep(wait)
        return "\n".join(self.text)

    def until(self, cmd: str, key: str, want, timeout: float = 3.0) -> bool:
        end = time.monotonic() + timeout
        while True:
            if self.req(cmd).get(key) == want:
                return True
            if time.monotonic() > end:
                return False
            time.sleep(0.2)

    def done_asking(self, last_step: bool = False):
        if self.answer is not None:
            print("  Nothing more to answer%s." % (
                " until the last step (the portal): come back any time" if last_step else ""), flush=True)

    def ask(self, text: str) -> Optional[str]:
        """None without an operator."""
        if self.answer is None:
            return None
        while True:
            a = (self.answer(text + " ") or "").strip().lower()
            if a in ("y", "n") or not text.rstrip("]").endswith("y/n"):
                return a

    def wait_chimes(self, mark: int, name: Optional[str], n: int, timeout: float) -> List[dict]:
        """Chime events since mark (None: any name)"""
        end = time.monotonic() + timeout
        while True:
            got = [e for e in self.events[mark:] if e.get("event") == "chime"
                   and (name is None or e.get("name") == name)]
            if len(got) >= n or time.monotonic() > end:
                return got
            time.sleep(0.3)

    def portal_on(self) -> Optional[str]:
        """None once the softAP is up, else why not"""
        mark = len(self.events)
        why = self.ok("portal on", 20.0)
        end = time.monotonic() + 30
        while not why:
            ev = self.events[mark:]
            if any(e.get("event") == "portal" and e.get("up") for e in ev):
                return None
            if any(e.get("event") == "chime" and e.get("name") == "apFailed" for e in ev):
                return "softAP failed (apFailed)"
            if time.monotonic() > end:
                return "portal not up within 30 s"
            time.sleep(0.3)
        return why

    def restart(self) -> bool:
        r = self.req("reboot", 20.0)
        return r.ok and self.back()

    def back(self, timeout: float = 30.0) -> bool:
        return self.link.reconnect(timeout)

    def t2_1(self):
        i = self.req("info").data
        self.info = i
        good = i.get("protocol") == protocol.PROTOCOL_VERSION and i.get("firmware")
        self.note("T2.1", PASS if good else FAIL, "firmware %s, protocol %s" % (i.get("firmware"), i.get("protocol")))

    def t2_2(self):
        bad: List[str] = []
        s = self.req("status").data
        pin = self.req("pin").data
        tz = self.req("tz").data
        n = len(self.req("help").items)
        if n != len(protocol.COMMANDS):
            bad.append("help lists %d commands, expected %d" % (n, len(protocol.COMMANDS)))
        for cmd in ("info", "status", "log", "diag", "time", "tz", "io", "readings", "features", "pin"):
            bad.append(self.ok(cmd, 15.0))

        bad.append(self.ok("time %d" % int(time.time())))
        bad.append(self.ok("tz 0 fixed"))
        bad.append(self.ok("tz %d %s" % (tz.get("offsetMin", 60), "eu" if tz.get("rule") == "eu" else "fixed")))

        days = s.get("tripDaysLeft") or 0
        bad.append(self.ok("trip 3"))
        if not self.until("status", "tripDays", 3):
            bad.append("trip 3 not in the status")
        bad.append(self.ok("trip %d" % days))

        orig = s.get("reservePct", 20)
        bad.append(self.ok("set reservePct 25"))
        if not self.until("status", "reservePct", 25):
            bad.append("set reservePct 25 not in the status")
        bad.append(self.ok("set reservePct %g" % orig))

        bad.append(self.ok("pin 4711"))
        if not self.until("pin", "pin", "4711"):
            bad.append("pin 4711 not read back")
        bad.append(self.ok("pin %s" % pin["pin"] if pin.get("pinSet") else "pin clear"))

        if not self.info.get("wifiCustom"):          # an own password cannot be put back
            bad.append(self.ok("wifi BenchPass1"))
            if not self.until("info", "wifiCustom", True):
                bad.append("wifi password not taken")
            bad.append(self.ok("wifi default"))

        for cmd in ("soc 50", "full", "sync", "portal on", "portal off", "chime hello",
                    "feature acks off", "feature acks on", "mute acks 1", "unmute acks", "unmute all",
                    "ack", "forget"):
            bad.append(self.ok(cmd))
        bad.append(self.ok("log clear", 130.0))

        human = self.raw("info")
        if str(self.info.get("firmware")) not in human:
            bad.append("human 'info' does not show the revision")

        bad = [b for b in bad if b]
        self.note("T2.2", FAIL if bad else PASS, "; ".join(bad) or "every command answered, changes read back and undone")

    def t2_3(self):
        up = self.req("info").get("uptimeS", 0)
        bad = []
        for line, want in (("@", "bad id"), ("@123456789 x", "bad id"), ("x" * 200, "line too long")):
            if want not in self.raw(line):
                bad.append("%r: no '%s'" % (line[:16], want))
        for cmd, code in (("bogus", 404), ("set reservePct abc", 400), ("trip -1", 400),
                          ("mute portal 5", 400), ("feature critical off", 409)):
            bad.append(self.refused(cmd, code))
        bad = [b for b in bad if b]
        if self.req("info").get("uptimeS", 0) < up:
            bad.append("restarted")
        self.note("T2.3", FAIL if bad else PASS, "; ".join(bad) or "each refused, no restart")

    def t2_4(self, minutes: float, every_s: float = 300.0):
        info0 = self.req("info")
        heap0, up0 = info0.get("freeHeap"), info0.get("uptimeS", 0)
        start = time.monotonic()
        end, missed, n, shown, reopened, first = start + minutes * 60, 0, 0, start, 0, ""
        print("  T2.4: polling for %g min, a line every %g min" % (minutes, every_s / 60), flush=True)
        while time.monotonic() < end:
            n += 1
            try:
                self.req("status")
            except DeviceError as e:
                missed += 1
                if not first:
                    first = "first at %.0f min: %s" % ((time.monotonic() - start) / 60, e)
                    print("  T2.4: " + first, flush=True)
                if not self.link.connected:
                    reopened += 1
                    self.back(30.0)
            time.sleep(4.0)
            if time.monotonic() - shown >= every_s:
                shown = time.monotonic()
                print("  T2.4: %.0f of %g min, %d polls, %d unanswered"
                      % ((shown - start) / 60, minutes, n, missed), flush=True)
        info1 = self.req("info")
        bad = ["%d unanswered, %s" % (missed, first)] if missed else []
        if reopened:
            bad.append("port reopened %d times" % reopened)
        if info1.get("uptimeS", 0) < up0:
            bad.append("device restarted")
        self.note("T2.4", FAIL if bad else PASS, "%d polls in %g min, %sfreeHeap %s -> %s" % (
            n, minutes, "".join(x + ", " for x in bad), heap0, info1.get("freeHeap")))

    def t2_16(self):
        while True:
            rows = [i.get("csv", "").split(",") for i in self.req("diag", 15.0).items]
            head = rows[0] if rows else []
            field = dict(zip(head[1::2], head[2::2]))        # "# t4rry diag,firmware,v..,boot,7,.."
            up = int(field.get("uptime_s", 45))
            if up >= 45:
                break
            time.sleep(45 - up)
        boot = field.get("boot", "")
        slow = [r for r in rows if r[0] == "rec" and len(r) > 9 and r[3] == boot and r[5] == "506"]
        self.note("T2.16", FAIL if slow else PASS,
                  "; ".join("SLOW_LOOP task %s, gap %s ms" % (r[8], r[9]) for r in slow) or "no slow loop this boot")

    def t2_5(self):
        mark = len(self.events)
        n = self.req("chime all").get("count") or len(protocol.CHIMES)
        got = self.wait_chimes(mark, None, n, n * 2.5 + 10)
        names = {e.get("name") for e in got}
        missing = [c for c in protocol.CHIMES if c not in names]
        self.note("T2.5", PASS if not missing else FAIL,
                  "%d chime events (by ear: guide-board)" % len(got) + ("; missing %s" % ", ".join(missing) if missing else ""))

    def t2_6(self):
        bad = [self.ok("mute acks boot")]
        mark = len(self.events)
        bad.append(self.portal_on())
        first = self.wait_chimes(mark, "portalUp", 1, 5)
        bad.append(self.ok("portal off", 20.0))
        if not first or not first[0].get("muted"):
            bad.append("portal on not held back while muted")
        again = self.portal_on()
        if again:
            bad.append("second portal on: " + again)
        bad.append(self.ok("portal off", 20.0))
        if not self.restart():
            bad.append("not back after the restart")
        else:
            mark = len(self.events)
            bad.append(self.portal_on())
            after = self.wait_chimes(mark, "portalUp", 1, 5)
            bad.append(self.ok("portal off", 20.0))
            if not after or after[0].get("muted"):
                bad.append("still muted after the restart")
        bad = [b for b in bad if b]
        self.note("T2.6", FAIL if bad else PASS, "; ".join(bad) or "held back, heard after the restart")

    def t2_7(self):
        bad = [self.ok("feature acks off")]
        if not self.restart():
            bad.append("not back after the restart")
        else:
            acks = next((f for f in self.req("features").items if f.get("feature") == "acks"), {})
            if acks.get("enabled") is not False:
                bad.append("acks on again after the restart")
        bad.append(self.ok("feature acks on"))
        bad = [b for b in bad if b]
        self.note("T2.7", FAIL if bad else PASS, "; ".join(bad) or "still off after the restart")

    def t2_7a(self):
        if self.answer is None or self.req("info").get("wifiCustom"):
            return self.note("T2.7a", SKIP, "needs an operator with a phone" if self.answer is None
                             else "an own WiFi password is set")
        bad = [self.ok("wifi BenchPass1"), self.ok("portal off", 20.0), self.portal_on()]
        if bad[-1]:
            bad.append("phone not asked")
        elif self.ask("  T2.7a: does the phone join with BenchPass1, not with the printed one? [y/n]") != "y":
            bad.append("phone: no")
        if not self.restart():
            bad.append("not back after the restart")
        else:
            up = self.portal_on()
            bad.append(up)
            if not up and self.ask("  T2.7a: after the restart, BenchPass1 again? [y/n]") != "y":
                bad.append("phone after restart: no")
        bad += [self.ok("wifi default"), self.ok("portal off", 20.0)]
        if not self.until("info", "wifiCustom", False):
            bad.append("wifi default not taken")
        bad = [b for b in bad if b]
        self.note("T2.7a", FAIL if bad else PASS, "; ".join(bad) or "own password works, also after the restart")

    def t2_13(self):
        if self.answer is None or self.image is None:
            return self.note("T2.13", SKIP, "needs an operator" if self.answer is None else "no image (make build)")
        orig = self.req("status").get("storagePct", 55)
        marker = 60 if orig != 60 else 65
        self.ok("set storagePct %g" % marker)
        if not self.until("status", "storagePct", marker):
            return self.note("T2.13", FAIL, "marker setting not stored")
        if self.ask("  T2.13: hold BOOTSEL, unplug and replug USB, release. Enter (s skips)") == "s":
            return self.note("T2.13", SKIP, "skipped")
        self.link.close()
        roots = [self.link.virtual.drive_root] if self.link.virtual is not None else []
        end = time.monotonic() + 60
        drive = None
        while drive is None and time.monotonic() < end:
            drive = firmware.find_bootloader_drive(roots)
            time.sleep(0.5)
        if drive is None:
            self.back(60.0)
            return self.note("T2.13", FAIL, "no RP2350 drive within 60 s")
        self.link.flash_drive(self.image, drive, self.update_log.append)
        if not self.back(45.0):
            return self.note("T2.13", FAIL, "not back within 45 s after the copy")
        kept = self.until("status", "storagePct", marker)
        self.ok("set storagePct %g" % orig)
        self.note("T2.13", PASS if kept else FAIL, "setting %s" % ("kept" if kept else "LOST"))

    def feature(self, name: str) -> dict:
        return next((f for f in self.req("features").items if f.get("feature") == name), {})

    def clock_ok(self, tid: str) -> bool:
        self.ok("time %d" % int(time.time()))      # without an RTC: kept in RAM
        if self.until("status", "clockValid", True):
            return True
        self.note(tid, FAIL, "clock not set")
        return False

    def t2_17(self):
        if self.req("info").get("uptimeS", 99) < 5:
            time.sleep(5)      # the RTC lookup takes 3 s
        rows = [i.get("csv", "").split(",") for i in self.req("diag", 15.0).items]
        head = rows[0] if rows else []
        boot = dict(zip(head[1::2], head[2::2])).get("boot")
        if not any(r[0] == "code" and len(r) > 8 and r[2] == "RTC_MISSING" and r[8] == boot for r in rows):
            return self.note("T2.17", SKIP, "an RTC answers")
        bad = [self.ok("time %d" % int(time.time()))]
        if not self.until("status", "clockValid", True):
            bad.append("clockValid stays false")
        else:
            t0 = self.req("time").get("unixTime") or 0
            time.sleep(5)
            t1 = self.req("time").get("unixTime") or 0
            if not 4 <= t1 - t0 <= 6:
                bad.append("clock does not run (%d s in 5 s)" % (t1 - t0))
            if abs(t1 - time.time()) > 3:
                bad.append("%.0f s off" % (t1 - time.time()))
        if not self.restart():
            bad.append("not back after the restart")
        elif self.req("status").get("clockValid"):
            bad.append("clock still valid after the restart")
        bad = [b for b in bad if b]
        self.note("T2.17", FAIL if bad else PASS, "; ".join(bad) or "kept in RAM, runs, gone after restart")

    def t2_18(self):
        if self.req("status").get("tempValid"):
            return self.note("T2.18", SKIP, "a probe answers")
        settle = 50   # SENSOR_SETTLE_MS + EVENT_SUSTAIN_MS, and margin
        ids = []
        for _ in range(2):
            if not self.restart():
                return self.note("T2.18", FAIL, "not back after the restart")
            time.sleep(settle)
            entries = self.req("log", 15.0).items
            last = entries[-1] if entries else {}
            if last.get("category") != "SENSOR ERROR" or last.get("resolved"):
                return self.note("T2.18", FAIL, "newest entry is not an open SENSOR ERROR")
            ids.append(last.get("id"))
        self.note("T2.18", PASS if ids[0] == ids[1] else FAIL,
                  "newest entry %s, %s after the second restart" % tuple(ids))

    def t2_8(self):
        """Needs a standing fault."""
        if not self.clock_ok("T2.8"):
            return
        quiet, faults = self.feature("quiet"), self.feature("faults")
        off = self.req("tz").get("nowOffsetMin") or 0
        fh = quiet.get("fromHour", 21)
        now = int(time.time())
        day = (now + off * 60) // 86400 * 86400
        boundary = day + fh * 3600 - off * 60                  # local, in UTC
        bad = [self.ok("feature quiet on"), self.ok("feature faults on"), self.ok("feature faults intervalMin 1"),
               self.ok("time %d" % (boundary - 90))]
        t0, mark = time.monotonic(), len(self.events)
        got = self.wait_chimes(mark, "faultStanding", 99, 170)
        before = [e for e in got if e["_t"] < t0 + 90]
        after = [e for e in got if e["_t"] >= t0 + 92]
        if not before or any(e.get("muted") for e in before):
            bad.append("no reminder heard before the boundary (a standing fault? unplug the DS18B20)")
        if not after or not all(e.get("muted") for e in after):
            bad.append("reminder not held back after the boundary")
        bad += [self.ok("feature quiet %s" % ("on" if quiet.get("enabled") else "off")),
                self.ok("feature faults intervalMin %d" % faults.get("intervalMin", 60)),
                self.ok("feature faults %s" % ("on" if faults.get("enabled", True) else "off")),
                self.ok("time %d" % int(time.time()))]
        bad = [b for b in bad if b]
        self.note("T2.8", FAIL if bad else PASS, "; ".join(bad) or "%d heard before, %d held back after" % (len(before), len(after)))

    def t2_8a(self):
        if not self.clock_ok("T2.8a"):
            return
        tz = self.req("tz").data
        y = time.gmtime().tm_year
        mar31 = calendar.timegm((y, 3, 31, 0, 59, 50))
        sunday = mar31 - ((time.gmtime(mar31).tm_wday + 1) % 7) * 86400  # last Sunday of March
        bad = [self.ok("tz 60 eu"), self.ok("time %d" % sunday)]
        if not self.until("tz", "nowOffsetMin", 60):
            bad.append("not 60 before 01:00 UTC")
        time.sleep(12)
        if not self.until("tz", "nowOffsetMin", 120):
            bad.append("not 120 after 01:00 UTC")
        bad += [self.ok("tz %d %s" % (tz.get("offsetMin", 60), "eu" if tz.get("rule") == "eu" else "fixed")),
                self.ok("time %d" % int(time.time()))]
        bad = [b for b in bad if b]
        self.note("T2.8a", FAIL if bad else PASS, "; ".join(bad) or "60, then 120 at 01:00 UTC (log times: guide-board)")

    def t2_20(self):
        if not self.clock_ok("T2.20"):
            return
        s = self.req("status").data
        bad = [self.ok("trip 0")]                 # also ends poweredOn
        for what, ahead in (("tripSoon", 86400), ("tripOver", 0)):
            if not self.until("status", "notices", ""):
                bad.append("a notice before '%s'" % what)
            mark = len(self.events)
            bad.append(self.ok("trip end %d" % (self.req("time").get("unixTime") + ahead + 3)))
            if not self.until("status", "notices", what, 10.0):
                bad.append("no notice '%s'" % what)
            elif not self.wait_chimes(mark, "faultStanding", 1, 15):
                bad.append("no chime for '%s'" % what)
            bad.append(self.ok("trip 0"))
        end = s.get("tripEndUnix") or 0
        if s.get("tripDays") and end > self.req("time").get("unixTime"):
            bad.append(self.ok("trip end %d" % end))
        bad = [b for b in bad if b]
        self.note("T2.20", FAIL if bad else PASS, "; ".join(bad) or "soon and over, each with a chime")

    def t2_9(self):
        r = self.req("reboot", 20.0)
        counter = r.get("counter")
        if not r.ok or not self.back():
            return self.note("T2.9", FAIL, "no restart or not back within 30 s (%s)" % (r.error or counter))
        i = self.req("info").data
        good = i.get("uptimeS", 99) < 30 and i.get("resetReason") != "watchdog"
        self.note("T2.9", PASS if good else FAIL,
                  "counter %s, back after restart, resetReason %s" % (counter, i.get("resetReason")))

    def t2_10_11_14(self):
        if self.image is None:
            for tid in ("T2.10", "T2.11", "T2.14"):
                self.note(tid, SKIP, "no image (make build)")
            return
        orig = self.req("status").get("storagePct", 55)
        marker = 60 if orig != 60 else 65
        self.ok("set storagePct %g" % marker)
        fs = self.req("info").get("fsRegion")
        steps = self.update_log
        out = update.run(self.image, request=self.req, reconnect=self.link.reconnect,
                         bootloader=self.link.bootloader,
                         flash_drive=lambda img, d: self.link.flash_drive(img, d, steps.append),
                         log=lambda level, text: steps.append("%s %s" % (level, text)))
        if not out.ok:
            self.note("T2.10", FAIL, out.summary)
            self.note("T2.11", FAIL, out.summary)
            self.note("T2.14", SKIP, "no update")
            return
        self.note("T2.10", PASS, "boot drive appeared after 'reboot bootsel'")
        self.note("T2.11", PASS, out.summary)
        kept = self.until("status", "storagePct", marker)
        i = self.req("info").data
        same = i.get("fsRegion") == fs
        self.note("T2.14", PASS if kept and same else FAIL,
                  "setting %s, fsRegion %s" % ("kept" if kept else "LOST", i.get("fsRegion")))
        self.ok("set storagePct %g" % orig)

    def t2_12(self):
        if self.image is None:
            return self.note("T2.12", SKIP, "no image (make build)")
        layout = self.req("info").get("layout") or ""
        older = layout.replace("cfg=43464732/", "cfg=43464731/", 1) if "cfg=43464732/" in layout else "cfg=00000000/0/0"
        check = firmware.preflight(dataclasses.replace(self.image, layout=older), self.req("info").data)
        self.note("T2.12", FAIL if check.ok else PASS, "older layout %s" % ("taken" if check.ok else "refused"))

    def t3_41(self):
        self.ok("pin 4711")
        self.ok("set reservePct 30")
        r = self.req("reset", 130.0)
        if not r.ok:
            return self.note("T3.41", FAIL, "reset: %s %s" % (r.code, r.error))
        t0 = time.monotonic()
        time.sleep(2.0)
        if not self.back(30.0):
            return self.note("T3.41", FAIL, "not back within 30 s")
        bad = []
        if self.req("pin").get("pinSet"):
            bad.append("PIN still set")
        if self.req("info").get("wifiCustom"):
            bad.append("own WiFi password still set")
        if self.req("status").get("reservePct") != 20:
            bad.append("reservePct not the default")
        entries = self.req("log", 15.0).items
        if len(entries) > 1:
            bad.append("%d log entries, expected FACTORY_RESET only" % len(entries))
        self.note("T3.41", FAIL if bad else PASS,
                  "; ".join(bad) or "back after %.0f s, PIN, WiFi, settings and log reset" % (time.monotonic() - t0))

    left = 0              # steps not run
    running = False
    report_path: Optional[pathlib.Path] = None
    stage: Optional[str] = None    # of commissioning.STAGES

    def verdict(self) -> str:
        failed = sum(1 for r in self.results if r[1] == FAIL)
        skipped = sum(1 for r in self.results if r[1] == SKIP)
        if self.running:
            return "**Running:** %d so far, %d failed." % (len(self.results), failed)
        if self.left:
            return "**Not passed:** stopped with %d steps left; %d failed, %d skipped so far." % (
                self.left, failed, skipped)
        if not self.results:
            return "**Not passed:** nothing ran."
        if failed or skipped:
            return "**Not passed:** %d failed, %d skipped of %d." % (failed, skipped, len(self.results))
        return "**Passed:** all %d." % len(self.results)

    def report(self, where: str) -> str:
        rev = getattr(self, "info", {}).get("firmware", "?")
        lines = ["# Bench run %s" % time.strftime("%Y-%m-%d %H:%M"), "",
                 "Firmware %s on %s. Checks in documentation/test-plan.md." % (rev, where), "",
                 self.verdict(), "",
                 "| ID | Result | Detail |", "|---|---|---|"]
        lines += ["| %s | %s | %s |" % r for r in self.results]
        from .commissioning import tick
        lines += tick(self.results, self.stage)
        if self.update_log:
            lines += ["", "## Update steps", "", "```"] + self.update_log + ["```"]
        return "\n".join(lines) + "\n"


def run(link: Link, image: Optional[firmware.Image], wipe: bool, soak: float, force: bool,
        answer: Optional[Callable[[str], str]] = None, faults: Optional[firmware.Image] = None) -> int:
    b = Bench(link, image, answer)
    end = time.monotonic() + 20.0           # the port takes a moment after make upload
    while not link.connect():
        if time.monotonic() > end:
            print("No device: %s" % link.last_error)
            return 2
        time.sleep(1.0)
    if b.req("status").get("busV") is not None and not force:
        print("The device reads a battery: the bench run is for the Pico alone (--force runs anyway).")
        return 2
    f = None
    if faults is not None:
        from .faults import Faults
        f = Faults(b, faults, image)
    checks = [("T2.1", b.t2_1), ("T2.7a", b.t2_7a), ("T2.13", b.t2_13), ("", lambda: b.done_asking(f is not None)),
              ("T2.2", b.t2_2), ("T2.3", b.t2_3), ("T2.16", b.t2_16), ("T2.5", b.t2_5), ("T2.6", b.t2_6),
              ("T2.7", b.t2_7), ("T2.9", b.t2_9), ("T2.12", b.t2_12), ("T2.10", b.t2_10_11_14),
              ("T2.17", b.t2_17), ("T2.18", b.t2_18), ("T2.8", b.t2_8), ("T2.8a", b.t2_8a),
              ("T2.20", b.t2_20)]
    if f:
        checks.append(("T3.36", f.run))
    checks.append(("T2.4", (lambda: b.t2_4(soak)) if soak else (lambda: b.note("T2.4", SKIP, "SOAK=60 runs it"))))
    if f:
        checks += [("T3.16", f.on_the_portal), ("T3.10", f.t3_10)]
    if wipe:
        checks.append(("T3.41", b.t3_41))
    out = firmware.ROOT / "diagnostics" / "exports"
    out.mkdir(parents=True, exist_ok=True)
    path = b.report_path = out / ("bench-%s.md" % time.strftime("%Y%m%d-%H%M%S"))
    print("Report: %s" % path, flush=True)
    b.running, done = True, 0
    try:
        for i, (tid, check) in enumerate(checks):
            try:
                check()
            except DeviceError as e:
                b.note(tid, FAIL, "device lost: %s" % e)
                if not b.back(30.0):
                    for rest, _ in checks[i + 1:]:
                        if rest:
                            b.note(rest, SKIP, "device gone")
                    done = len(checks)
                    break
            done = i + 1
    finally:
        b.running, b.left = False, len(checks) - done
        b.save()
    failed = sum(1 for r in b.results if r[1] == FAIL)
    print("\n%d checks, %d failed. Report: %s" % (len(b.results), failed, path))
    return 1 if failed else 0
