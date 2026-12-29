"""Night run (test-plan.md T3.17, T3.18): polls portal and console for hours.

    make night               10 h
    make night HOURS=2

Ctrl-C ends early and still writes the report.
"""

from __future__ import annotations

import time
import urllib.request
from pathlib import Path
from typing import Callable, List, Optional

from . import firmware
from .bench import Bench, FAIL, PASS
from .client import DeviceError
from .link import Link

POLL_S = 2.0
PAGE_S = 60.0
PORTAL = "http://192.168.4.1"
SAMPLE_S = 60.0
MIN_DAYS = 30.0          # projected time until freeHeap reaches the floor
HEAP_FLOOR = 20000       # bytes


def slope(points: List[tuple]) -> float:
    n = len(points)
    if n < 2:
        return 0.0
    mx = sum(p[0] for p in points) / n
    my = sum(p[1] for p in points) / n
    den = sum((p[0] - mx) ** 2 for p in points)
    return sum((p[0] - mx) * (p[1] - my) for p in points) / den if den else 0.0


class Night(Bench):
    def __init__(self, link: Link, answer: Optional[Callable[[str], str]]):
        super().__init__(link, None, answer)
        self.samples: List[dict] = []
        self.missed = 0
        self.polls = 0
        self.restarts = 0
        self.portal_closed: List[float] = []
        self.http = False
        self.http_polls = 0
        self.http_missed = 0
        self.trail: Optional[Path] = None

    def trace(self, event: str, detail: str = "", s: Optional[dict] = None):
        if not self.trail:
            return
        s = s or {}
        with self.trail.open("a") as f:
            f.write("%s,%s,%s,%s,%s,%s\n" % (time.strftime("%Y-%m-%d %H:%M:%S"), event, s.get("uptime", ""),
                                            s.get("heap", ""), s.get("portal", ""), detail.replace(",", ";")))

    def get(self, path: str) -> bool:
        try:
            with urllib.request.urlopen(PORTAL + path, timeout=5) as r:
                r.read()
                return r.status == 200
        except OSError:
            return False

    def run(self, hours: float):
        self.info = self.req("info").data
        why = self.portal_on() if not self.info.get("portalUp") else None
        if why:
            self.note("T3.18", FAIL, "portal: " + why)
        a = self.ask("Connect this Mac to the device's WiFi (it polls the portal overnight). Enter (s: console only)")
        if a is not None and a != "s":
            end = time.monotonic() + 60
            while not self.http and time.monotonic() < end:
                self.http = self.get("/api/status")
                time.sleep(2)
            if not self.http:
                print("Portal not reachable from this Mac: console only.")
        t0 = time.monotonic()
        end = t0 + hours * 3600
        last_sample, last_page = -SAMPLE_S, -PAGE_S   # monotonic() starts near 0 on a fresh CI runner
        last_up = self.info.get("uptimeS", 0)
        try:
            while time.monotonic() < end:
                self.polls += 1
                try:
                    self.req("status")
                except DeviceError as e:
                    self.missed += 1
                    self.trace("console missed", str(e))
                    self.trace("back" if self.back(30.0) else "not back", self.link.last_error or "")
                now = time.monotonic()
                if self.http:
                    self.http_polls += 1
                    if not self.get("/api/status"):
                        self.http_missed += 1
                        self.trace("portal missed", "/api/status")
                    if now - last_page >= PAGE_S:
                        last_page = now
                        if not self.get("/"):
                            self.http_missed += 1
                            self.trace("portal missed", "/")
                if now - last_sample >= SAMPLE_S:
                    last_sample = now
                    try:
                        i = self.req("info").data
                    except DeviceError as e:
                        self.missed += 1
                        self.trace("console missed", str(e))
                        continue
                    up = i.get("uptimeS", 0)
                    s = {"h": (now - t0) / 3600, "uptime": up, "heap": i.get("freeHeap"),
                         "portal": i.get("portalUp"), "reset": i.get("resetReason")}
                    if up < last_up:
                        self.restarts += 1
                        self.trace("restart", "reset reason %s" % s["reset"], s)
                    last_up = up
                    self.samples.append(s)
                    self.trace("sample", "", s)
                    if not s["portal"]:
                        self.portal_closed.append(s["h"])
                        self.trace("portal closed", self.portal_on() or "reopened", s)
                    if len(self.samples) % 60 == 1:
                        print("%5.1f h  uptime %6d s  freeHeap %s  portal %s  unanswered %d console, %d portal"
                              % (s["h"], up, s["heap"], "up" if s["portal"] else "closed", self.missed,
                                 self.http_missed), flush=True)
                time.sleep(POLL_S)
        except KeyboardInterrupt:
            print("\nEnded early.")
            self.trace("stopped", "Ctrl-C")
        except Exception as e:
            print("\nAborted: %r" % e)
            self.trace("aborted", repr(e))
        self.trace("end")
        self.judge(hours)

    def judge(self, hours: float):
        ran = self.samples[-1]["h"] if self.samples else 0.0
        # The first hour settles.
        pts = [(s["h"], s["heap"]) for s in self.samples if s["h"] >= 1.0 and s["heap"] is not None]
        k = slope(pts)                                     # bytes per hour
        heap = pts[-1][1] if pts else None
        days = (heap - HEAP_FLOOR) / -k / 24 if heap is not None and k < 0 else None
        trend = "too short for a trend" if len(pts) < 30 else (
            "%+.0f B/h" % k + (", floor in %.0f days" % days if days is not None else ", not falling"))
        heap_ok = len(pts) >= 30 and (days is None or days > MIN_DAYS)
        ok17 = not self.restarts and not self.missed and heap_ok
        self.note("T3.17", PASS if ok17 else FAIL,
                  "%.1f of %g h, %d polls, %d unanswered, %d restarts, freeHeap %s" %
                  (ran, hours, self.polls, self.missed, self.restarts, trend))
        if not self.http:
            self.note("T3.18", "skip", "the portal was not polled (Mac not on the device's WiFi)")
        else:
            closed = len(self.portal_closed)
            ok = ok17 and not closed and not self.http_missed
            self.note("T3.18", PASS if ok else FAIL, "%d portal requests, %d unanswered, closed %d times"
                      % (self.http_polls, self.http_missed, closed))

    def report(self, where: str) -> str:
        out = super().report(where).replace("# Bench run", "# Night run", 1)
        lines = ["", "## Samples (hourly)", "", "| h | uptime s | freeHeap | portal |", "|---|---|---|---|"]
        lines += ["| %.1f | %s | %s | %s |" % (s["h"], s["uptime"], s["heap"], "up" if s["portal"] else "closed")
                  for s in self.samples[::60]]
        return out + "\n".join(lines) + "\n"


def run(link: Link, hours: float, answer: Optional[Callable[[str], str]] = None) -> int:
    n = Night(link, answer)
    if not n.back(20.0):
        print("No device: %s" % link.last_error)
        return 2
    out = firmware.ROOT / "diagnostics" / "exports"
    out.mkdir(parents=True, exist_ok=True)
    stem = "night-%s" % time.strftime("%Y%m%d-%H%M%S")
    n.trail = out / (stem + ".csv")
    n.trail.write_text("time,event,uptime_s,freeHeap,portal,detail\n")
    print("Running log: %s" % n.trail)
    n.trace("start", "%g h" % hours)
    n.run(hours)
    path = out / (stem + ".md")
    path.write_text(n.report(link.where or "demo"))
    failed = sum(1 for r in n.results if r[1] == FAIL)
    print("\n%d checks, %d failed. Report: %s" % (len(n.results), failed, path))
    return 1 if failed else 0
