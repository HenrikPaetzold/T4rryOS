#!/usr/bin/env python3
"""Serves the portal page with fake /api/* responses.

    ./tools/serve_page.py                     normal state
    ./tools/serve_page.py critical            pick a scenario
    ./tools/serve_page.py cycle               every scenario in turn
    ./tools/serve_page.py --fail /api/trip    force 503 on one route
    ./tools/serve_page.py --host 127.0.0.1    this machine only (default: whole WiFi)
    ./tools/serve_page.py --list              show scenarios
    curl 127.0.0.1:8080/dev/wake              one Portal Wake press

?scenario=cold on the page URL switches live.
"""

import argparse
import re
import socket
import sys
import json
import math
import pathlib
import time
import urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT.parent / "portal"))
import build  # noqa: E402
sys.path.insert(0, str(ROOT))
import settings_spec  # noqa: E402

SPECS = settings_spec.specs()

SCENARIOS = {
    "normal":      "healthy, synced, charge released",
    "cold":        "too cold, charging blocked",
    "delay":       "on-delay running",
    "storage":     "target reached, storage gate blocking",
    "critical":    "charging at a harmful temperature, cause unknown",
    "bypass":      "bypass switch sensed closed, temperature harmless",
    "bypasscold":  "bypass switch sensed closed at a harmful temperature",
    "reserve":     "below the reserve",
    "bpwarn":      "voltage approaching the BatteryProtect cutoff",
    "implausible": "counter disagrees with the resting voltage",
    "noshunt":     "SHUNT_INSTALLED false: voltage only, no state of charge",
    "nosync":      "never synchronised, estimate stale",
    "socunknown":  "first value from the voltage: no state of charge until a resting voltage or a full charge",
    "noclock":     "RTC not set (triggers the automatic clock sync)",
    "full":        "pack full and resting: the only state where a manual sync is accepted",
    "charging":    "charging hard: the manual sync must be refused despite high voltage",
    "hot":         "too warm, charging blocked",
    "sensor":      "temperature probe not answering, charging blocked",
    "parked":      "ignition off, charging blocked",
    "reset":       "booted after a hung portal task and a supply dip: firmware and hardware entries",
    "fwalarm":     "the firmware keeps restarting: internal-error notice until Alarm beenden",
    "clockfar":    "device clock 5 min off: the page sets it, with a banner",
    "tzdiff":      "device time zone differs from the phone's: the page takes the phone's",
    "tripsoon":    "the trip ends within a day: notification with OK",
    "tripover":    "the trip is over: store or go on",
    "store":       "storage mode, charge right: switch off",
    "storefull":   "storage mode, charge too high: run the loads, for how long",
    "storelow":    "storage mode, charge too low: charge first",
    "storeshore":  "storage mode, charge too low, shore power charging: how long",
    "storeblind":  "storage mode, state of charge unknown: the voltage decides",
    "unplug":      "storage mode, storage target reached on shore power: unplug it",
    "poweron":     "back on after 43 days: full charge, reminder to set the trip",
    "solar":       "hardware2: a solar charger on IO1 and VE.Direct 1, starter battery on IO2, door contact on IO3, horn on IO4",
    "offline":     "status requests fail, as if the phone had left the WiFi",
}

# Seconds per scenario.
CYCLE_S = 12
OFFLINE_S = 12
CYCLE_START = time.time()
_last_shown = [None]


def current_scenario():
    if Handler.scenario != "cycle":
        return Handler.scenario
    plan = [(n, OFFLINE_S if n == "offline" else CYCLE_S) for n in SCENARIOS]
    t = (time.time() - CYCLE_START) % sum(d for _, d in plan)
    for name, d in plan:
        if t < d:
            break
        t -= d
    if name != _last_shown[0]:
        _last_shown[0] = name
        print("  -> %-12s %s" % (name, SCENARIOS[name]))
    return name

DAY = 86400
TRIP_MAX_DAYS = 365

settings = {
    "tripDays": 3,
    "tripEndUnix": int(time.time()) + 2 * DAY + 5 * 3600,   # a trip already running
    "pin": "",                                              # none yet
    "wifiPass": "",                                         # "" = PORTAL_PASSWORD
    "reservePct": 20.0,
    "storagePct": 55.0,
    "manualDailyAh": 0.0,
    "bpCutoffV": 11.8,
    "quietOn": False,
    "tzOffsetMin": 60,
    "tzEu": True,
    "quietFromHour": 21,
    "quietToHour": 6,
    "forceFull": False,
    "lastSyncUnix": int(time.time()) - 2 * DAY,
}
# Offset to the host clock.
clock = {"valid": True, "offset": 0}


def now():
    return int(time.time()) + clock["offset"] if clock["valid"] else 0


def days_left():
    """As logic/TripPlan.cpp."""
    d, end, t = settings["tripDays"], settings["tripEndUnix"], now()
    if d <= 0:
        return 0
    if end == 0 or t == 0:
        return d
    if t >= end:
        return 0
    return min(TRIP_MAX_DAYS, -(-(end - t) // DAY))


def read_notices():
    """Rows of NOTICES in Notices.h: name -> chime, chimes, everyMin."""
    src = (ROOT.parent / "t4rryos/src/logic/Notices.h").read_text()
    return {name: dict(chime=chime[0].lower() + chime[1:], chimes=int(n), everyMin=int(every))
            for name, chime, n, every in re.findall(r'^  \{"(\w+)", Chime::(\w+), (\d+), (\d+), \w+, \w+\},', src, re.M)}


NOTICES = read_notices()
facts = {"poweredOn": False, "offDays": 0, "unplugShore": False}     # NoticeFacts
OVER = dict(tripDays=0, tripEndUnix=0)


def trip_running(end, t):
    return settings["tripDays"] > 0 and (end == 0 or t < end)


# As logic/Notices.cpp: standing(end, now), what an answer stores, what it changes in the facts.
NOTICE_RULES = {
    "poweredOn": (lambda end, t: facts["poweredOn"] and not trip_running(end, t), OVER, dict(poweredOn=False)),
    "unplugShore": (lambda end, t: facts["unplugShore"], {}, dict(unplugShore=False)),
    "tripSoon": (lambda end, t: settings["tripDays"] > 1 and 0 < end - t <= DAY, dict(tripDays=1), {}),
    "tripOver": (lambda end, t: settings["tripDays"] > 0 and not trip_running(end, t) and not facts["poweredOn"],
                 OVER, {}),
    "tripEnded": (lambda end, t: settings["tripDays"] == 0 and end != 0 and not facts["poweredOn"], OVER, {}),
}


def standing_notices():
    t = now()
    return [n for n in NOTICES if t and NOTICE_RULES[n][0](settings["tripEndUnix"], t)]


def answer_notice(name):
    if name in standing_notices():
        settings.update(NOTICE_RULES[name][1])
        facts.update(NOTICE_RULES[name][2])


# Newest first.
LOG = []
FACTORY = dict(settings, tripDays=0, tripEndUnix=0, lastSyncUnix=0)
SUSTAIN_S = 10          # EVENT_SUSTAIN_MS
INCIDENTS = {
    "cold":        ["COLD BLOCK"],
    "hot":         ["HIGH TEMP"],
    "sensor":      ["SENSOR ERROR"],
    "critical":    ["COLD BLOCK", "CHARGE WHILE BLOCKED"],
    "bypasscold":  ["COLD BLOCK", "CHARGE WHILE BLOCKED"],
    "bpwarn":      ["BATTERY LOW"],
    "implausible": ["SOC IMPLAUSIBLE"],
    "nosync":      ["SOC UNSYNCED"],
}
# As in EventCategory.h; the rest is "battery".
GROUPS = {
    "SENSOR ERROR": "hardware", "BROWNOUT": "hardware",
    "WATCHDOG CHARGE": "firmware", "WATCHDOG BATTERY": "firmware", "WATCHDOG PORTAL": "firmware",
    "WATCHDOG SERIALCMD": "firmware", "WATCHDOG FLASHLOG": "firmware", "WATCHDOG": "firmware",
    "WATCHDOG PORTS": "firmware",
    "CRASH": "firmware", "STACK OVERFLOW": "firmware", "OUT OF MEMORY": "firmware",
    "FIRMWARE ALARM ACK": "firmware",
}


def group_of(cat):
    return GROUPS.get(cat, "battery")


# As logic/EventCategory.h.
CRITICAL = {"SENSOR ERROR", "CHARGE WHILE BLOCKED", "WATCHDOG CHARGE", "WATCHDOG BATTERY",
            "WATCHDOG PORTAL", "WATCHDOG SERIALCMD", "WATCHDOG FLASHLOG", "WATCHDOG PORTS", "WATCHDOG", "CRASH",
            "STACK OVERFLOW", "OUT OF MEMORY"}

log_clear = {"state": "idle", "until": 0.0, "presses": 0, "wipe": False}


def clear_now(wipe):
    """The restart is not modelled."""
    LOG.clear()
    firmware_alarm[0] = False
    if wipe:
        settings.clear()
        settings.update(FACTORY)


def log_clear_state():
    if log_clear["state"] == "waiting" and time.time() >= log_clear["until"]:
        if log_clear["presses"] == 3:
            clear_now(log_clear["wipe"])
            log_clear["state"] = "done"
        else:
            log_clear["state"] = "failed"
    return log_clear["state"]


WITH_TEMP = {"COLD BLOCK", "HIGH TEMP", "CHARGE WHILE BLOCKED"}
open_incidents = {}
firmware_alarm = [False]
_prev_scenario = [None]


def when_text():
    if not clock["valid"]:
        return "ohne Uhr"
    return time.strftime("%d.%m. %H:%M", time.localtime(now()))


def log_events(*cats):
    for cat in cats:
        LOG.insert(0, {"when": when_text(), "cat": cat, "grp": group_of(cat), "detail": "einmalig"})
    del LOG[60:]                         # the cycle comes round again


scenario_since = [time.time()]
TRIPS = {"tripsoon": 23 * 3600, "tripover": -2 * 3600}     # end from now
SHORE = dict(ignitionOn=False, starterV=None, currentA=15.2)
STORED = {                                                 # no trip
    "store": {},
    "storefull": dict(socPercent=88.0, busV=13.31),
    "storelow": dict(socPercent=31.0, busV=13.07),
    "storeshore": dict(SHORE, socPercent=31.0, busV=13.42),
    "storeblind": dict(synced=False, stale=True, socUnknown=True, lastSyncUnix=0, busV=13.19),
    "unplug": dict(SHORE, socPercent=56.0, busV=13.49),
    "poweron": dict(stale=True, socPercent=51.0, busV=13.17),
}


def enter(scenario):
    if scenario == _prev_scenario[0]:
        return
    if _prev_scenario[0] in TRIPS or _prev_scenario[0] in STORED:       # back to a running trip
        settings.update(tripDays=3, tripEndUnix=int(time.time()) + 2 * DAY + 5 * 3600)
    _prev_scenario[0] = scenario
    scenario_since[0] = time.time()
    if scenario == "noclock":
        clock["valid"] = False           # the page sets it again
    if scenario == "reset":
        log_events("BROWNOUT", "WATCHDOG PORTAL")
    if scenario == "fwalarm":            # three entries: the alarm is due
        log_events("CRASH", "WATCHDOG PORTAL", "CRASH")
        firmware_alarm[0] = True
    if scenario in TRIPS:
        clock.update(valid=True, offset=0)
        settings.update(tripDays=3, tripEndUnix=now() + TRIPS[scenario])
    if scenario in STORED:
        clock.update(valid=True, offset=0)
        settings.update(OVER)
    facts.update(poweredOn=scenario == "poweron", offDays=43 if scenario == "poweron" else 0,
                 unplugShore=scenario == "unplug")
    if scenario == "clockfar":
        clock.update(valid=True, offset=-300)
    if scenario == "tzdiff":
        settings.update(tzOffsetMin=0, tzEu=False)
    if scenario == "full":
        settings["forceFull"] = False
        if clock["valid"]:
            settings["lastSyncUnix"] = now()


def track(scenario, s):
    t = time.time()
    active = set(INCIDENTS.get(scenario, []))
    for cat in active:
        inc = open_incidents.setdefault(cat, {"since": t, "entry": None, "temp": ""})
        if inc["entry"] is None and t - inc["since"] >= SUSTAIN_S:
            inc["temp"] = (", %.1f C" % s["tempC"]) if cat in WITH_TEMP and s["tempValid"] else ""
            inc["entry"] = {"when": when_text(), "cat": cat, "grp": group_of(cat), "detail": "offen" + inc["temp"]}
            LOG.insert(0, inc["entry"])
    for cat in [c for c in open_incidents if c not in active]:
        inc = open_incidents.pop(cat)
        if inc["entry"]:
            inc["entry"]["detail"] = "behoben, %ds%s" % (int(t - inc["since"]), inc["temp"])


def full_reason(s, d=None):
    """As logic/TripPlan.cpp. d: default the running trip"""
    d = days_left() if d is None else d
    since = (now() - s["lastSyncUnix"]) // DAY if s["lastSyncUnix"] and clock["valid"] else 0
    if not s["socValid"]:
        return "off"
    if not (s["synced"] and not s["stale"] and not s["implausible"]):
        return "unsure"
    if settings["forceFull"]:
        return "forced"
    return "interval" if d > 0 and since >= (17 if d <= 3 else 14) else "none"


def target_percent(s, d=None):
    """As TripPlan.cpp. d: default the running trip"""
    d = days_left() if d is None else d
    if full_reason(s, d) != "none":
        return 100.0
    if d == 0:
        return settings["storagePct"]
    daily = s["dailyAh"] if s.get("dailySource") == "measured" else settings["manualDailyAh"] or s["dailyAh"]
    need = (d * daily + s["capacityAh"] * settings["reservePct"] / 100) / s["capacityAh"] * 100
    return min(100.0, max(settings["storagePct"], need))


def charge_source(s, other=False):
    """As logic/ChargeSource.cpp"""
    if s["currentA"] is None or s["currentA"] <= 0.5:
        return "none"
    if s["ignitionOn"]:
        return "engine"
    return "shore" if s["ignitionOn"] is False and not s["bypassClosed"] and not other else "unknown"


def charge_left_min(s):
    """As Status.cpp"""
    goal = s["targetPercent"] if trip_running(settings["tripEndUnix"], now()) else settings["storagePct"]
    left = goal / 100 * s["capacityAh"] - s["remainingAh"]
    if s["chargeSource"] == "none" or not s["socValid"] or s["socUnknown"] or left <= 0:
        return 0
    return math.ceil(left / s["currentA"] * 60)


def clamp_settings():
    """As Settings.h."""
    for sp in SPECS:
        settings[sp["key"]] = settings_spec.clamp(sp, settings[sp["key"]])


def status(scenario):
    enter(scenario)
    s = {
        "socPercent": 62.4, "socValid": True, "remainingAh": 62.4,
        "synced": True, "stale": False, "socUnknown": False,
        "busV": 13.24, "currentA": -4.2, "tempC": 18.5, "tempValid": True,
        "chargeEnabled": True, "blockReason": "none", "waitRemainingS": 0,
        "chargeWhileCritical": False, "bypassClosed": False,
        "ignitionOn": True, "starterV": 14.12,
        "bpWarning": False, "implausible": False,
        "capacityAh": 100.0, "lastSyncUnix": settings["lastSyncUnix"],
        "dailyAh": 14.2, "dailySource": "measured", "dailySamples": 4,
        "driftRate": 2.4, "driftSpread": 0.7, "driftSamples": 5, "chargeEff": 99.6,
        "driftDays": 2.0,
        "clockValid": clock["valid"], "unixTime": now(),
        "uptimeS": int(time.time()) % 100000,
        "firmwareAlarm": firmware_alarm[0] and scenario == "fwalarm",
        "logClear": log_clear_state(),
        "tzOffsetMin": settings["tzOffsetMin"], "tzEu": settings["tzEu"],
    }

    if scenario == "cold":
        s.update(tempC=3.1, chargeEnabled=False, blockReason="cold")
    elif scenario == "delay":
        s.update(chargeEnabled=False, blockReason="delay",
                 waitRemainingS=90 - int(time.time() - scenario_since[0]) % 90)
    elif scenario == "storage":
        soc = round(target_percent(s) + 0.5, 1)
        s.update(socPercent=soc, remainingAh=soc)
    elif scenario == "critical":
        s.update(tempC=2.4, currentA=18.6, chargeEnabled=False, blockReason="cold",
                 chargeWhileCritical=True)
    elif scenario == "bypass":
        s.update(bypassClosed=True)
    elif scenario == "bypasscold":
        s.update(tempC=2.4, chargeEnabled=False, blockReason="cold",
                 bypassClosed=True, chargeWhileCritical=True)
    elif scenario == "reserve":
        s.update(busV=12.98, socPercent=16.0, remainingAh=16.0)
    elif scenario == "bpwarn":
        s.update(busV=11.95, socPercent=9.0, remainingAh=9.0, currentA=-0.3,
                 bpWarning=True)
    elif scenario == "implausible":
        s.update(implausible=True, stale=True)
    elif scenario == "noshunt":
        s.update(socValid=False, socPercent=0.0, remainingAh=0.0, currentA=None,
                 synced=False, stale=True, dailySource="fallback", dailyAh=20.0,
                 dailySamples=0)
    elif scenario == "nosync":
        s.update(synced=False, stale=True, lastSyncUnix=0)
    elif scenario == "socunknown":
        s.update(synced=False, stale=True, socUnknown=True, lastSyncUnix=0)
    elif scenario == "full":
        s.update(busV=13.92, currentA=1.4, socPercent=97.5, remainingAh=97.5)
    elif scenario == "charging":
        s.update(busV=14.25, currentA=22.0, socPercent=34.0, remainingAh=34.0, stale=True)
    elif scenario == "hot":
        s.update(tempC=46.2, chargeEnabled=False, blockReason="hot")
    elif scenario == "sensor":
        s.update(tempValid=False, tempC=None, chargeEnabled=False, blockReason="sensor")
    elif scenario == "parked":
        s.update(ignitionOn=False, starterV=None, chargeEnabled=False, blockReason="ignition")

    standing = TRIPS.get(scenario, 0) < 0 or scenario in STORED
    if standing:
        s.update(ignitionOn=False, starterV=None, currentA=-1.6)
        s.update(STORED.get(scenario, {}))
        s["remainingAh"] = s["socPercent"]

    s["tripDays"] = settings["tripDays"]
    s["tripEndUnix"] = settings["tripEndUnix"]
    s["tripDaysLeft"] = days_left()
    s["notices"] = ",".join(standing_notices())
    s["offDays"] = facts["offDays"]
    s["pinSet"] = settings["pin"] != ""
    for k in [sp["key"] for sp in SPECS] + ["quietOn", "quietFromHour", "quietToHour"]:
        s[k] = settings[k]
    if settings["manualDailyAh"] > 0 and s["dailySource"] != "measured":
        s["dailyAh"] = settings["manualDailyAh"]
        s["dailySource"] = "manual"

    s["targetPercent"] = target_percent(s)
    usable = s["socValid"] and s["synced"] and not s["stale"] and not s["implausible"]
    if (s["targetPercent"] < 100 and usable and s["blockReason"] == "none"
            and s["socPercent"] >= s["targetPercent"]):
        s.update(chargeEnabled=False, blockReason="storage")
    s["capping"] = s["socValid"]         # no shunt, no capping
    s["chargeSource"] = charge_source(s, other=scenario == "solar")
    s["chargeLeftMin"] = charge_left_min(s)
    if standing and s["blockReason"] == "none":
        s.update(chargeEnabled=False, blockReason="ignition")
    track(scenario, s)

    daily = s["dailyAh"] or 20.0
    # As Api.cpp: down to the reserve
    usable = max(0.0, s["remainingAh"] - settings["reservePct"])
    s["daysLeft"] = int(usable / daily) if s["socValid"] else 0
    return s


def io_ports(scenario):
    """As cmdIo; empty on hardware1."""
    if scenario != "solar":
        return []
    rows = [("charge_other", True, False, 0.1), ("voltage", False, True, 12.71),
            ("contact", False, True, None), ("alarm", False, True, None)]
    return [{"terminal": i + 1, "role": role, "on": on, "high": high, "volts": volts, "fault": "none", "waitS": 0}
            for i, (role, on, high, volts) in enumerate(rows)]



def readings(scenario):
    """As api/Readings.cpp"""
    if scenario != "solar":
        return []
    rows = [("vedirect1", "PPV", "Solar", 87, 0, "W", None), ("vedirect1", "V", "Spannung", 13.31, 2, "V", None),
            ("vedirect1", "I", "Strom", 6.4, 1, "A", None), ("vedirect1", "CS", "Zustand", 3, 0, "", "Bulk"),
            ("vedirect1", "H20", "Ertrag heute", 0.42, 2, "kWh", None),
            ("io2", "voltage", "IO2", 12.71, 2, "V", None), ("io3", "contact", "IO3", 1, 0, "", "an")]
    return [dict(zip(("port", "key", "label", "value", "decimals", "unit", "text"), r)) for r in rows]


class Handler(BaseHTTPRequestHandler):
    scenario = "normal"
    fail_routes = ()

    def log_message(self, fmt, *a):
        print("  %s %s" % (self.command, self.path))

    def _send(self, code, ctype, body):
        raw = body.encode() if isinstance(body, str) else body
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(raw)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(raw)

    def _json(self, code, obj):
        self._send(code, "application/json", json.dumps(obj))

    def _switch_scenario(self, query):
        args = urllib.parse.parse_qs(query)
        if "scenario" in args:
            Handler.scenario = args["scenario"][0]
            print("  -> scenario: %s" % Handler.scenario)

    def do_GET(self):
        path, _, query = self.path.partition("?")
        self._switch_scenario(query)

        if path in ("/", "/index.html"):
            gz = build.read_asset(build.refresh())[0]
            self.send_response(200)
            self.send_header("Content-Type", "text/html")
            self.send_header("Content-Encoding", "gzip")
            self.send_header("Content-Length", str(len(gz)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(gz)
        elif path == "/icon.png":
            self._send(200, "image/png", build.icon(build.config.load()))
        elif path == "/manifest.webmanifest":
            self._send(200, "application/manifest+json", build.manifest(build.config.load()))
        elif path == "/api/target":
            days = max(0, min(365, int(urllib.parse.parse_qs(query).get("days", ["0"])[0])))
            self._send(200, "application/json",
                       json.dumps({"targetPercent": round(target_percent(status(current_scenario()), days))}))
        elif path == "/api/status":
            sc = current_scenario()
            if sc == "offline":
                self._send(503, "text/plain", "offline")
            else:
                self._json(200, status(sc))
        elif path == "/api/readings":
            self._json(200, readings(current_scenario()))
        elif path == "/api/log":
            grp = urllib.parse.parse_qs(query).get("grp", [""])[0]
            self._json(200, [dict(e, crit=e["cat"] in CRITICAL)
                             for e in LOG if not grp or group_of(e["cat"]) == grp][:20])
        elif path == "/dev/wake":
            if log_clear["state"] == "waiting":
                log_clear["presses"] += 1
            self._send(200, "text/plain", "presses %d\n" % log_clear["presses"])
        elif path == "/api/diag.csv":
            now = int(time.time())
            body = "\r\n".join([
                "# t4rry diag,firmware,page-dev,boot,1,unix,%d,uptime_s,60,records,1,capacity,4096" % now,
                "#build,first_boot,revision", "build,1,page-dev",
                "#code,code,name,severity,count,first_unix,first_boot,last_unix,last_boot,"
                "min_a,max_a,last_a,sum_a,a_means,b_means",
                "code,901,BOOT,info,1,%d,1,%d,1,0,0,0,0,reset cause,task" % (now, now),
                "#rec,seq,unix,boot,uptime_s,code,name,severity,a,b,soc_pct,voltage_v,current_a,temp_c",
                "rec,1,%d,1,0,901,BOOT,info,0,5,,,," % now]) + "\r\n"
            self.send_response(200)
            self.send_header("Content-Type", "text/csv")
            self.send_header("Content-Disposition", 'attachment; filename="t4rry-diag.csv"')
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body.encode())
        elif path == "/api/log.csv":
            rows = ["id,time_local,category,group,state,duration_s,temp_start_c,temp_end_c,boot"]
            for i, e in enumerate(LOG):
                rows.append("%d,%s,%s,%s,%s,%s,%s,,%d"
                            % (i, e["when"], e["cat"], e.get("grp", group_of(e["cat"])),
                               "resolved" if "behoben" in e["detail"] or e["detail"] == "einmalig" else "open",
                               "", "", 1))
            body = "\r\n".join(rows) + "\r\n"
            self.send_response(200)
            self.send_header("Content-Type", "text/csv")
            self.send_header("Content-Disposition", 'attachment; filename="t4rry-log.csv"')
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body.encode())
        else:
            self._send(404, "text/plain", "not found")

    def do_POST(self):
        path, _, query = self.path.partition("?")
        self._switch_scenario(query)
        length = int(self.headers.get("Content-Length", 0))
        form = urllib.parse.parse_qs(self.rfile.read(length).decode())

        def arg(name, cast=float):
            return cast(form[name][0]) if name in form else None

        if path in Handler.fail_routes:
            print("  -> forced failure")
            return self._json(503, {"ok": False, "error": "busy"})

        def pin_ok():
            # As pinOrFail() in Api.cpp, without the lockout
            why = ("pin not set" if not settings["pin"] else
                   "wrong pin" if form.get("pin", [""])[0] != settings["pin"] else None)
            if why:
                self._json(403, {"ok": False, "error": why})
            return why is None

        if path == "/api/trip":
            t = now()
            if "days" in form:
                d = int(arg("days", int))
                if not 0 <= d <= TRIP_MAX_DAYS:
                    return self._json(400, {"ok": False, "error": "bad request"})
                ended = t if settings["tripDays"] > 0 else 0        # as actEndTrip
                settings["tripDays"] = d
                settings["tripEndUnix"] = (t and t + d * DAY) if d > 0 else ended
                facts["poweredOn"] = False
            elif "endUnix" in form:
                end = int(arg("endUnix", int))
                if not t or end <= t or end > t + TRIP_MAX_DAYS * DAY:
                    return self._json(400, {"ok": False, "error": "bad request"})
                settings["tripEndUnix"] = end
                settings["tripDays"] = max(settings["tripDays"], 1)
                settings["tripDays"] = days_left()
                facts["poweredOn"] = False
            else:
                return self._json(400, {"ok": False, "error": "bad request"})
        elif path == "/api/notice":
            name = form.get("name", [""])[0]
            if name not in NOTICES:
                return self._json(400, {"ok": False, "error": "bad request"})
            answer_notice(name)
        elif path == "/api/pin":
            new = form.get("new", [None])[0]
            if new is None:
                if not pin_ok():
                    return
            else:
                if not (new.isdigit() and 4 <= len(new) <= 8):
                    return self._json(400, {"ok": False, "error": "bad pin"})
                if settings["pin"] and not pin_ok():
                    return
                settings["pin"] = new
        elif path == "/api/wifi":
            if not pin_ok():
                return
            new = form.get("new", [None])[0]
            if "default" in form:
                settings["wifiPass"] = ""
            elif new is not None and 8 <= len(new) <= 63 and all(0x20 < ord(c) < 0x7F for c in new):
                settings["wifiPass"] = new
            else:
                return self._json(400, {"ok": False, "error": "bad wifi password" if new is not None else "bad request"})
        elif path == "/api/settings":
            if not pin_ok():
                return
            for sp in SPECS:
                v = arg(sp["key"])
                if v is not None:
                    settings[sp["key"]] = v
            if arg("quiet") is not None and arg("quietFrom") is not None and arg("quietTo") is not None:
                frm, to = int(arg("quietFrom")), int(arg("quietTo"))
                if not (0 <= frm <= 23 and 0 <= to <= 23):
                    return self._json(400, {"ok": False, "error": "bad request"})
                settings.update(quietOn=arg("quiet") == 1, quietFromHour=frm, quietToHour=to)
            clamp_settings()
        elif path == "/api/time":
            clock["offset"] = int(arg("unix", int) or 0) - int(time.time())
            clock["valid"] = True
            if arg("tz") is not None and arg("eu") is not None:
                settings.update(tzOffsetMin=int(arg("tz")), tzEu=arg("eu") == 1)
        elif path == "/api/action":
            what = form.get("do", [""])[0]
            if what in ("clearlog", "wipe"):
                if not pin_ok():
                    return
                wipe = what == "wipe"
                if any(e["cat"] in CRITICAL for e in LOG):
                    if log_clear_state() == "waiting":
                        return self._json(409, {"ok": False, "error": "busy"})
                    log_clear.update(state="waiting", until=time.time() + 10, presses=0, wipe=wipe)
                    return self._json(200, {"ok": True, "wait": True})
                clear_now(wipe)
                log_clear["state"] = "done"
                return self._json(200, {"ok": True, "wait": True})
            elif what == "forget":
                if not pin_ok():
                    return
            elif what == "ackfw":
                LOG.insert(0, {"when": when_text(), "cat": "FIRMWARE ALARM ACK", "grp": "firmware",
                               "detail": "einmalig"})
                firmware_alarm[0] = False
            elif what == "sync":
                if not pin_ok():
                    return
                st = status(current_scenario())
                if not st["socValid"]:
                    return self._json(409, {"ok": False, "error": "no shunt fitted"})
                if st["busV"] is None or st["currentA"] is None:
                    return self._json(409, {"ok": False, "error": "no reading"})
                if abs(st["currentA"]) >= 3.0:   # TAIL_CURRENT_A
                    return self._json(409, {"ok": False, "error": "not resting"})
                if st["busV"] < 13.3:            # SYNC_MIN_VOLTAGE_V
                    return self._json(409, {"ok": False, "error": "not full"})
                settings["forceFull"] = False
            elif what == "save":
                pass
            elif what == "full":
                settings["forceFull"] = True
            else:
                return self._json(400, {"ok": False, "error": "unknown action"})
        else:
            return self._json(404, {"ok": False, "error": "not found"})

        return self._json(200, {"ok": True})


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("scenario", nargs="?", default="normal", choices=["cycle"] + list(SCENARIOS),
                    help="default: normal; 'cycle' goes through all of them")
    ap.add_argument("--fail", action="append", default=[], metavar="ROUTE",
                    help="force 503 on this route, e.g. /api/trip")
    ap.add_argument("--port", type=int, default=8080)
    ap.add_argument("--host", default="0.0.0.0",
                    help="default 0.0.0.0, so a phone on the same WiFi reaches it; "
                         "127.0.0.1 for this machine only")
    ap.add_argument("--list", action="store_true", help="list scenarios and exit")
    a = ap.parse_args()

    if a.list:
        for name, desc in SCENARIOS.items():
            print("  %-12s %s" % (name, desc))
        return

    Handler.scenario = a.scenario
    Handler.fail_routes = tuple(a.fail)

    print("http://127.0.0.1:%d/   scenario: %s" % (a.port, a.scenario))
    if a.host == "0.0.0.0":
        # Nothing is sent.
        try:
            s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            s.connect(("10.255.255.255", 1))
            print("on the phone: http://%s:%d/" % (s.getsockname()[0], a.port))
            s.close()
        except OSError:
            pass
    if a.fail:
        print("forced failures: %s" % ", ".join(a.fail))
    print("switch live with ?scenario=NAME   (%s)" % ", ".join(SCENARIOS))
    ThreadingHTTPServer((a.host, a.port), Handler).serve_forever()


if __name__ == "__main__":
    main()
