"""Simulated device for demo and tests; live values from tools/serve_page.py."""

from __future__ import annotations

import json
import re
import math
import random
import pathlib
import sys
import calendar
import time
from typing import Callable, Optional

from . import protocol

ROOT = pathlib.Path(__file__).resolve().parents[2]
CODENAME = re.search(r'T4_FW_CODENAME "(.*)"', (ROOT / "t4rryos/src/api/Status.cpp").read_text()).group(1)
sys.path.insert(0, str(ROOT / "tools"))
import serve_page  # noqa: E402

DEMO_REVISION = "demo"
DEMO_LAYOUT = ("cfg=43464732/56/96 soc=534f4334/50 log=4c4f4735/28 meta=4d455432/12 "
               "diag=44524331/32 dsum=44534d31/3652")
DEMO_FS = "102fe000-103fe000"


def default_features() -> dict:
    return {
        "chimes": True, "acks": True,
        "bypassReminder": True, "bypassIntervalMin": 15,
        "faultReminder": True, "faultIntervalMin": 60,
        "criticalIntervalS": 30, "criticalLateMin": 5, "criticalUrgentRepeats": 10,
        "quiet": False, "quietFromHour": 21, "quietToHour": 6, "quietAcks": 1,
        "portalIgnition": True, "portalTimeoutMin": 5,
    }


SWITCH = {"chimes": "chimes", "acks": "acks", "bypass": "bypassReminder",
          "faults": "faultReminder", "quiet": "quiet", "portal": "portalIgnition"}
VALUE = {("bypass", "intervalmin"): "bypassIntervalMin", ("faults", "intervalmin"): "faultIntervalMin",
         ("critical", "intervals"): "criticalIntervalS", ("critical", "lateintervalmin"): "criticalLateMin",
         ("critical", "urgentrepeats"): "criticalUrgentRepeats",
         ("quiet", "fromhour"): "quietFromHour", ("quiet", "tohour"): "quietToHour",
         ("quiet", "acks"): "quietAcks",
         ("portal", "timeoutmin"): "portalTimeoutMin"}
GROUP_OF_CHIME = {"bypassSafe": "bypass", "faultStanding": "faults", "bypassCritical": "critical",
                  "firmwareAlarm": "firmware"}


class FakeDevice:
    def __init__(self, scenario: str = "normal"):
        serve_page.Handler.scenario = scenario
        self.features = default_features()
        self.tz = (60, True)
        self.mutes = {}                     # group -> (until monotonic | None for boot)
        self.portal_up = False
        self.offline_until = 0.0
        self.revision = DEMO_REVISION
        self.layout = DEMO_LAYOUT
        self.booted = time.monotonic()
        self.counter_kept = None
        self._emit: Callable[[str], None] = lambda line: None
        self._last_reminder = {}
        self._notices = {}                # name -> [chimes left, last sent], as NoticeChimes
        self._chime_all = []
        self.on_bootsel = None            # set by the virtual port

    def attach(self, emit: Callable[[str], None]):
        self._emit = emit

    @property
    def offline(self) -> bool:
        return time.monotonic() < self.offline_until

    @property
    def scenario(self) -> str:
        return serve_page.current_scenario()

    def set_scenario(self, name: str):
        serve_page.Handler.scenario = name

    def _event(self, **data):
        self._emit("! " + json.dumps(data, separators=(",", ":")))

    def tick(self):
        now = time.monotonic()
        if self._chime_all and now >= self._chime_all[0][0]:
            _, name = self._chime_all.pop(0)
            self._play(name, force=True)
        if self.offline:
            return
        sc = self.scenario
        due = None
        f = self.features
        serve_page.enter(sc)
        rows = serve_page.NOTICES
        self._notices = {n: self._notices.get(n, [rows[n]["chimes"], None]) for n in serve_page.standing_notices()}
        if sc in ("critical", "bypasscold"):
            due = ("bypassCritical", f["criticalIntervalS"])
        elif sc == "bypass":
            due = ("bypassSafe", f["bypassIntervalMin"] * 60)
        elif sc in ("implausible", "reserve", "bpwarn", "sensor", "nosync"):
            due = ("faultStanding", f["faultIntervalMin"] * 60)
        name, at_device = None, False
        if due is None:
            self._last_reminder.clear()
        else:
            last = self._last_reminder.get(due[0])
            if last is None or now - last >= due[1]:
                name, at_device = due[0], last is None and due[0] == "bypassSafe"
                self._last_reminder = {name: now}
        if name is None and (due is None or due[0] == "faultStanding"):
            for n, (left, sent) in self._notices.items():
                every = min(rows[n]["everyMin"], f["faultIntervalMin"]) * 60
                if left and (sent is None or now - sent >= every):
                    name = rows[n]["chime"]
                    break
        if name is None:
            return
        heard = self._play(name, at_device=at_device)
        for n, state in self._notices.items():
            if state[0] and rows[n]["chime"] == name:
                state[:] = [state[0] - heard, now]

    def _muted(self, group: str) -> bool:
        now = time.monotonic()
        for g in ("chimes", group):
            if g in self.mutes:
                until = self.mutes[g]
                if until is None or now < until:
                    return True
                del self.mutes[g]
        return False

    def _allowed(self, name: str, at_device: bool = False) -> bool:
        group = GROUP_OF_CHIME.get(name, "acks")
        if self._muted(group):
            return False
        if group == "critical":
            return True
        f = self.features
        if not f["chimes"]:
            return False
        if group == "acks":
            on = f["acks"]
        elif group == "firmware":
            on = True                          # no stored switch, like critical
        else:
            on = f["bypassReminder"] if group == "bypass" else f["faultReminder"]
        if on and f["quiet"] and serve_page.clock["valid"]:
            h = time.gmtime(serve_page.now() + self.now_offset_min() * 60).tm_hour
            a, b = f["quietFromHour"], f["quietToHour"]
            if a != b and ((a <= h < b) if a < b else (h >= a or h < b)):
                pressed = at_device or (group == "acks" and name != "hello")
                return pressed and f["quietAcks"] == 1
        return on

    def _play(self, name: str, force: bool = False, at_device: bool = False):
        heard = force or self._allowed(name, at_device)
        self._event(event="chime", name=name, muted=not heard)
        return heard

    def handle(self, line: str):
        line = line.strip()
        if not line:
            return
        ident = ""
        if line.startswith("@"):
            head, _, rest = line.partition(" ")
            ident = head[1:]
            if not (0 < len(ident) <= protocol.ID_MAX and ident.isalnum()):
                return self._fail("", 400, "bad id: '@' and 1-8 letters or digits")
            if len(line) > protocol.LINE_MAX:
                return self._fail(ident, 400, "line too long")
            line = rest
        elif len(line) > protocol.LINE_MAX:
            return self._fail("", 400, "line too long")
        words = line.split()
        if not words:
            return
        verb, args = words[0].lower(), words[1:]
        if verb == "clear":
            verb, args = "log", ["clear"] + args
        if verb not in protocol.COMMANDS:
            return self._fail(ident, 404, "unknown command")
        try:
            getattr(self, "cmd_" + verb)(ident, args)
        except _Refused as r:
            self._fail(ident, r.code, r.error)

    def _ok(self, ident: str, **data):
        if ident:
            self._emit("@%s %s" % (ident, json.dumps(dict(ok=True, **data), separators=(",", ":"))))
        else:
            self._emit("\n".join("%-22s%s" % (k, v) for k, v in data.items()) or "ok")

    def _item(self, ident: str, data: dict):
        if ident:
            self._emit("@%s+ %s" % (ident, json.dumps(data, separators=(",", ":"))))
        else:
            self._emit("  ".join("%s=%s" % kv for kv in data.items()))

    def _fail(self, ident: str, code: int, error: str):
        if ident:
            self._emit("@%s %s" % (ident, json.dumps({"ok": False, "code": code, "error": error})))
        else:
            self._emit("error: " + error)

    def cmd_help(self, ident, args):
        for name in protocol.COMMANDS:
            a, summary, writes = protocol.HELP[name]
            if ident:
                self._item(ident, {"name": name, "args": a, "summary": summary, "writes": writes})
            else:
                self._emit("%-7s %-20s %s" % (name, a, summary))
        if ident:
            self._ok(ident, count=len(protocol.COMMANDS))

    def cmd_info(self, ident, args):
        self._ok(ident, protocol=protocol.PROTOCOL_VERSION, firmware=self.revision,
                 codename=CODENAME,
                 built="demo", board="Raspberry Pi Pico 2 W (simulated)", boardRev=2 if self.scenario == "solar" else 1,
                 uptimeS=int(time.monotonic() - self.booted), freeHeap=301520,
                 resetReason="power", resetTask=None, faultPc=None,
                 shuntInstalled=self.scenario != "noshunt", ignSenseInstalled=True,
                 capacityAh=100.0, portalUp=self.portal_up, portalSsid="T4rry",
                 portalHost="t4rry", wifiCustom=bool(serve_page.settings.get("wifiPass")),
                 layout=self.layout, fsRegion=DEMO_FS)

    def cmd_status(self, ident, args):
        if self.scenario == "offline":
            return                           # no answer: the console times out
        self._ok(ident, **self._measured(serve_page.status(self.scenario)))

    @staticmethod
    def _measured(s: dict) -> dict:
        t = time.monotonic()
        if s.get("currentA") is not None:
            s["currentA"] = round(s["currentA"] + 0.25 * math.sin(t / 7.0) + random.uniform(-0.06, 0.06), 2)
        if s.get("busV") is not None:
            s["busV"] = round(s["busV"] + 0.015 * math.sin(t / 11.0) + random.uniform(-0.004, 0.004), 2)
        return s

    def cmd_log(self, ident, args):
        if args == ["clear"]:
            serve_page.LOG.clear()
            self.diag_cleared = True
            return self._ok(ident)
        if args:
            raise _Refused(400, "usage: log [clear]")
        now = int(time.time())
        for i, e in enumerate(reversed(serve_page.LOG)):
            resolved = "behoben" in e["detail"] or e["detail"] == "einmalig"
            dur = None
            if resolved:
                try:
                    dur = int(e["detail"].split(",")[1].strip().rstrip("s"))
                except (IndexError, ValueError):
                    dur = 0
            temp = None
            if " C" in e["detail"]:
                try:
                    temp = float(e["detail"].rsplit(",", 1)[1].strip().split()[0])
                except (IndexError, ValueError):
                    pass
            self._item(ident, {"id": i, "bootId": 1, "category": e["cat"],
                               "group": serve_page.group_of(e["cat"]), "resolved": resolved,
                               "startUnix": now - 60 * (len(serve_page.LOG) - i), "durationS": dur,
                               "tempStartC": temp, "tempEndC": None})
        self._ok(ident, count=len(serve_page.LOG))

    def cmd_diag(self, ident, args):
        if args:
            raise _Refused(400, "usage: diag")
        now = int(time.time())
        lines = ["# t4rry diag,firmware,%s,boot,7,unix,%d,uptime_s,3600,records,3,capacity,4096"
                 % (self.revision, now),
                 "#build,first_boot,revision", "build,1,%s" % self.revision,
                 "#code,code,name,severity,count,first_unix,first_boot,last_unix,last_boot,"
                 "min_a,max_a,last_a,sum_a,a_means,b_means"]
        records = ["#rec,seq,unix,boot,uptime_s,code,name,severity,a,b,soc_pct,voltage_v,current_a,temp_c"]
        if getattr(self, "diag_cleared", False):
            lines.append("code,902,LOG_CLEARED,info,1,%d,7,%d,7,0,0,0,0,-,-" % (now, now))
            records.append("rec,1,%d,7,3500,902,LOG_CLEARED,info,0,0,80.0,13.250,-1.20,18.50" % now)
        else:
            lines += ["code,901,BOOT,info,7,%d,1,%d,7,0,7,0,21,reset cause,task" % (now - 86400, now),
                      "code,101,INA_READ,warn,2,%d,7,%d,7,4,4,4,8,failed reads: 1 V + 2 I + 4 charge,"
                      "failures in a row" % (now - 600, now - 590)]
            records += ["rec,1,%d,7,0,901,BOOT,info,0,5,,,," % (now - 3600),
                        "rec,2,%d,7,3000,101,INA_READ,warn,4,1,80.0,13.250,-1.20,18.50" % (now - 600),
                        "rec,3,%d,7,3010,101,INA_READ,warn,4,1,80.0,13.250,-1.20,18.50" % (now - 590)]
        for line in lines + records:
            self._item(ident, {"csv": line})
        self._ok(ident, count=len(lines) + len(records))

    def cmd_time(self, ident, args):
        if not args:
            return self._ok(ident, clockValid=serve_page.clock["valid"], unixTime=serve_page.now())
        t = _uint(args[0], "usage: time [<unix>]")
        serve_page.clock["offset"] = t - int(time.time())
        serve_page.clock["valid"] = True
        self._ok(ident)

    def cmd_ack(self, ident, args):
        if args:
            raise _Refused(400, "usage: ack")
        serve_page.LOG.insert(0, {"when": serve_page.when_text(), "cat": "FIRMWARE ALARM ACK",
                                  "grp": "firmware", "detail": "einmalig"})
        serve_page.firmware_alarm[0] = False
        self._ok(ident)

    def now_offset_min(self) -> int:
        """As logic/CivilTime."""
        t = serve_page.now()
        y = time.gmtime(t).tm_year

        def last_sunday(month):
            d = calendar.timegm((y, month, 31, 1, 0, 0))
            return d - ((time.gmtime(d).tm_wday + 1) % 7) * 86400
        summer = self.tz[1] and last_sunday(3) <= t < last_sunday(10)
        return self.tz[0] + (60 if summer else 0)

    def cmd_tz(self, ident, args):
        if not args:
            return self._ok(ident, offsetMin=self.tz[0], rule="eu" if self.tz[1] else "fixed",
                            nowOffsetMin=self.now_offset_min() if serve_page.clock["valid"] else None)
        if len(args) != 2 or args[1].lower() not in ("eu", "fixed"):
            raise _Refused(400, "usage: tz [<minutes> eu|fixed]")
        m = _int(args[0], "usage: tz [<minutes> eu|fixed]")
        if m % 15 or not -720 <= m <= 840:
            raise _Refused(400, "out of range")
        self.tz = (m, args[1].lower() == "eu")
        self._ok(ident)

    def cmd_trip(self, ident, args):
        s, t = serve_page.settings, serve_page.now()
        if len(args) == 1:
            d = _int(args[0], "usage: trip <days> | end <unix>")
            if not 0 <= d <= serve_page.TRIP_MAX_DAYS:
                raise _Refused(400, "bad request")
            s["tripDays"] = d
            s["tripEndUnix"] = t + d * serve_page.DAY if d > 0 and t else 0
        elif len(args) == 2 and args[0].lower() == "end":
            end = _uint(args[1], "usage: trip <days> | end <unix>")
            if not t or end <= t or end > t + serve_page.TRIP_MAX_DAYS * serve_page.DAY:
                raise _Refused(400, "bad request")
            s["tripEndUnix"] = end
            s["tripDays"] = max(s["tripDays"], 1)
            s["tripDays"] = serve_page.days_left()
        else:
            raise _Refused(400, "usage: trip <days> | end <unix>")
        serve_page.facts["poweredOn"] = False
        self._ok(ident)

    def cmd_set(self, ident, args):
        keys = {n.lower(): sp["key"] for sp in serve_page.SPECS for n in (sp["key"], sp["alias"])}
        if len(args) != 2:
            raise _Refused(400, "usage: set <key> <value>")
        key = keys.get(args[0].lower())
        if not key:
            raise _Refused(400, "unknown key")
        serve_page.settings[key] = _float(args[1], "usage: set <key> <value>")
        serve_page.clamp_settings()
        self._ok(ident)

    def cmd_pin(self, ident, args):
        if not args:
            pin = serve_page.settings["pin"]
            return self._ok(ident, pinSet=bool(pin), pin=pin)
        if len(args) != 1:
            raise _Refused(400, "usage: pin [<digits> | clear]")
        if args[0].lower() == "clear":
            serve_page.settings["pin"] = ""
        elif args[0].isdigit() and 4 <= len(args[0]) <= 8:
            serve_page.settings["pin"] = args[0]
        else:
            raise _Refused(400, "bad pin")
        self._ok(ident)

    def cmd_wifi(self, ident, args):
        if len(args) != 1:
            raise _Refused(400, "usage: wifi <password> | default")
        if args[0].lower() == "default":
            serve_page.settings["wifiPass"] = ""
        elif 8 <= len(args[0]) <= 63 and all(0x20 < ord(c) < 0x7F for c in args[0]):
            serve_page.settings["wifiPass"] = args[0]
        else:
            raise _Refused(400, "bad wifi password")
        self._ok(ident)

    def cmd_soc(self, ident, args):
        v = _float(args[0] if len(args) == 1 else "", "usage: soc <percent>")
        if not 0 <= v <= 100:
            raise _Refused(400, "out of range")
        self._ok(ident)

    def cmd_sync(self, ident, args):
        serve_page.settings["forceFull"] = False
        serve_page.settings["lastSyncUnix"] = serve_page.now()
        self._ok(ident)

    def cmd_full(self, ident, args):
        serve_page.settings["forceFull"] = True
        self._ok(ident)

    def cmd_io(self, ident, args):
        if args:
            raise _Refused(400, "usage: io")
        ports = serve_page.io_ports(self.scenario)
        for p in ports:
            self._item(ident, p)
        self._ok(ident, count=len(ports))

    def cmd_readings(self, ident, args):
        if args:
            raise _Refused(400, "usage: readings")
        rows = serve_page.readings(self.scenario)
        for r in rows:
            self._item(ident, r)
        self._ok(ident, count=len(rows))

    def cmd_features(self, ident, args):
        now = time.monotonic()
        f = self.features
        rows = [
            ("chimes", f["chimes"], {}), ("acks", f["acks"], {}),
            ("bypass", f["bypassReminder"], {"intervalMin": f["bypassIntervalMin"]}),
            ("faults", f["faultReminder"], {"intervalMin": f["faultIntervalMin"]}),
            ("critical", True, {"intervalS": f["criticalIntervalS"], "lateIntervalMin": f["criticalLateMin"],
                                "urgentRepeats": f["criticalUrgentRepeats"]}),
            ("firmware", True, {}),
            ("quiet", f["quiet"], {"fromHour": f["quietFromHour"], "toHour": f["quietToHour"],
                                           "acks": f["quietAcks"]}),
            ("portal", f["portalIgnition"], {"ignitionSense": True, "timeoutMin": f["portalTimeoutMin"]}),
        ]
        for name, enabled, timings in rows:
            rec = {"feature": name, "enabled": enabled}
            if name in protocol.MUTABLE_FEATURES:
                muted = self._muted(name) and name in self.mutes
                rec["muted"] = muted
                if muted:
                    until = self.mutes[name]
                    if until is None:
                        rec["mutedUntil"] = "boot"
                    else:
                        rec["mutedForS"] = int(until - now + 0.999)
            rec.update(timings)
            self._item(ident, rec)
        self._ok(ident, count=len(rows))

    def cmd_feature(self, ident, args):
        if len(args) < 2 or args[0].lower() not in protocol.FEATURES:
            raise _Refused(400, "usage: feature <group> on|off | <group> <key> <value>")
        g = args[0].lower()
        if len(args) == 2 and args[1].lower() in ("on", "off"):
            on = args[1].lower() == "on"
            if g == "critical":
                if not on:
                    raise _Refused(409, "the critical alarm can only be muted, not switched off")
            elif g == "firmware":
                if not on:
                    raise _Refused(409, "the firmware alarm can only be muted, not switched off")
            else:
                self.features[SWITCH[g]] = on
            return self._ok(ident)
        if len(args) == 3:
            field = VALUE.get((g, args[1].lower()))
            if not field:
                raise _Refused(400, "unknown key")
            v = _float(args[2], "usage: feature <group> <key> <value>")
            lo, hi, _unit = protocol.FEATURE_KEYS[g][next(k for k in protocol.FEATURE_KEYS[g]
                                                         if k.lower() == args[1].lower())]
            if v != int(v):
                raise _Refused(400, "whole numbers only")
            if not lo <= v <= hi:
                raise _Refused(400, "out of range")
            self.features[field] = int(v)
            return self._ok(ident)
        raise _Refused(400, "usage: feature <group> on|off | <group> <key> <value>")

    def cmd_mute(self, ident, args):
        if len(args) != 2 or args[0].lower() not in protocol.FEATURES:
            raise _Refused(400, "usage: mute <group> <minutes>|boot")
        g = args[0].lower()
        if g not in protocol.MUTABLE_FEATURES:
            raise _Refused(400, "only chimes, acks, bypass, faults and critical mute")
        if args[1].lower() == "boot":
            self.mutes[g] = None
        else:
            m = _uint(args[1], "usage: mute <group> <minutes>|boot")
            if not 1 <= m <= 1440:
                raise _Refused(400, "minutes out of range (1-1440)")
            self.mutes[g] = time.monotonic() + m * 60
        self._ok(ident)

    def cmd_unmute(self, ident, args):
        if len(args) != 1:
            raise _Refused(400, "usage: unmute <group> | all")
        g = args[0].lower()
        if g == "all":
            self.mutes.clear()
        elif g in protocol.MUTABLE_FEATURES:
            self.mutes.pop(g, None)
        else:
            raise _Refused(400, "usage: unmute <group> | all")
        self._ok(ident)

    def cmd_portal(self, ident, args):
        if len(args) != 1 or args[0].lower() not in ("on", "off"):
            raise _Refused(400, "usage: portal on | off")
        up = args[0].lower() == "on"
        self._ok(ident)
        if up != self.portal_up:
            self.portal_up = up
            if up:
                self._event(event="portal", up=True, ip="192.168.42.1")
                self._play("portalUp")
            else:
                self._event(event="portal", up=False)
                self._play("portalDown")

    def cmd_chime(self, ident, args):
        if len(args) != 1:
            raise _Refused(400, "usage: chime <name> | all")
        if args[0].lower() == "all":
            start = time.monotonic()
            self._chime_all = [(start + 2.2 * i, n) for i, n in enumerate(protocol.CHIMES)]
            return self._ok(ident, count=len(protocol.CHIMES))
        names = {n.lower(): n for n in protocol.CHIMES}
        name = names.get(args[0].lower())
        if not name:
            raise _Refused(400, "unknown chime")
        self._ok(ident)
        self._play(name, force=True)

    def cmd_reboot(self, ident, args):
        flags = {a.lower() for a in args}
        if not flags <= {"bootsel", "force"}:
            raise _Refused(400, "usage: reboot [bootsel] [force]")
        kept = "not saved" if "force" in flags else ("kept" if self.scenario != "noshunt" else "none")
        self.counter_kept = kept
        self._ok(ident, rebooting="bootsel" if "bootsel" in flags else "normal", counter=kept)
        if "bootsel" in flags and self.on_bootsel:
            self.on_bootsel()
        else:
            self.restart(8.0 if "bootsel" in flags else 3.0)

    def cmd_reset(self, ident, args):
        self.features = default_features()
        serve_page.clear_now(True)
        self.diag_cleared = True
        self._ok(ident)
        self.restart(3.0)

    def cmd_forget(self, ident, args):
        self._ok(ident)

    def restart(self, seconds: float):
        self.offline_until = time.monotonic() + seconds
        self.mutes.clear()
        self.portal_up = False
        self.booted = time.monotonic() + seconds

    def flash(self, revision: str, layout: Optional[str]):
        self.revision = revision or self.revision
        if layout:
            self.layout = layout


class _Refused(Exception):
    def __init__(self, code: int, error: str):
        self.code, self.error = code, error


def _uint(s: str, usage: str) -> int:
    if not s.isdigit():
        raise _Refused(400, usage)
    return int(s)


def _int(s: str, usage: str) -> int:
    if not (s.lstrip("-").isdigit() and s.count("-") <= 1 and not s.endswith("-")):
        raise _Refused(400, usage)
    return int(s)


def _float(s: str, usage: str) -> float:
    try:
        v = float(s)
    except ValueError:
        raise _Refused(400, usage)
    if v != v or v in (float("inf"), float("-inf")):
        raise _Refused(400, usage)
    return v
