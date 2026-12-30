"""Guided checks: the operator acts or answers, the device is read back.

    t4rry-diag --guide board    hardware1 on the bench
    t4rry-diag --guide board2   hardware2 on the bench
    t4rry-diag --guide van      installed

Rows: test-plan.md (T...), hardware.md (#...), hardware2.md (P...: first power, N...: new
functions). At every prompt: Enter goes, s skips, q stops; the next start offers to resume.
"""

from __future__ import annotations

import json
import time
from dataclasses import dataclass, field, replace
from typing import Callable, List, Optional

from .bench import Bench, FAIL, PASS, SKIP, fresh_input
from .client import DeviceError


@dataclass
class Measure:
    """lo..hi; with field, within tol (absolute) or pct of that status field"""
    what: str
    unit: str
    lo: Optional[float] = None
    hi: Optional[float] = None
    field: str = ""                   # a status field or an earlier reading
    tol: float = 0.0
    pct: float = 0.0
    name: str = ""                    # for a later step's field

    def judge(self, v: float, s: dict) -> Optional[str]:
        if self.lo is not None and v < self.lo or self.hi is not None and v > self.hi:
            return "%g %s outside %s to %s" % (v, self.unit, "-" if self.lo is None else "%g" % self.lo,
                                               "-" if self.hi is None else "%g" % self.hi)
        if self.field:
            dev = s.get(self.field)
            if dev is None:
                return "%s not reported" % self.field
            if abs(v - dev) > max(self.tol, self.pct / 100 * abs(v)):
                return "%g %s, device %s %g" % (v, self.unit, self.field, dev)
        return None


@dataclass
class Step:
    ref: str
    title: str
    do: str = ""                          # before the check
    setup: List[str] = field(default_factory=list)    # commands before the prompt
    cmds: List[str] = field(default_factory=list)     # commands after it
    check: Optional[Callable[["Ctx"], bool]] = None    # polled until true or timeout
    timeout: float = 30.0
    ask: str = ""                         # {field} from the status
    undo: List[str] = field(default_factory=list)
    reconnect: bool = False               # the device restarts during the step
    needs: str = ""                       # "ign": only with the ignition wired
    run: Optional[Callable[["Guide"], None]] = None
    measure: Optional[Measure] = None
    offline: bool = False                 # USB unplugged
    board: int = 0                        # 1 or 2: only there


class Ctx:

    def __init__(self, bench: "Guide"):
        self.b = bench
        self.before = bench.req("status").data
        self.info = bench.req("info").data
        self.mark = len(bench.events)
        self.s = self.before

    @property
    def ev(self) -> List[dict]:
        return self.b.events[self.mark:]

    def chimes(self, name: str, muted: Optional[bool] = None) -> int:
        return sum(1 for e in self.ev if e.get("event") == "chime" and e.get("name") == name
                   and (muted is None or bool(e.get("muted")) == muted))

    def portal(self, up: bool) -> bool:
        return any(e.get("event") == "portal" and e.get("up") == up for e in self.ev)

    def feature(self, name: str) -> dict:
        return next(f for f in self.b.req("features").items if f.get("feature") == name)

    def refresh(self):
        self.s = self.b.req("status").data

    def now(self) -> dict:
        self.refresh()
        return self.s


def near(a, b, tol) -> bool:
    return a is not None and b is not None and abs(a - b) <= tol


# hardware1's name -> hardware2's
NAMES2 = {"J1 pin 1": "POWER BAT", "J1 pin 3": "POWER IGN", "to pin 3, EIN": "to IGN, EIN",
          "back on pin 1, pin 3 open": "back on BAT, IGN open", "into pin 3": "into IGN",
          "SDA of the INA228": "SDA1 (Pico pin 9)", "EIN/AUS": "the switch"}


def for_board(steps: List[Step], rev: int) -> List[Step]:
    def names(text):
        for a, b in NAMES2.items():
            text = text.replace(a, b)
        return text

    steps = [st for st in steps if st.board in (0, rev)]
    if rev == 1:
        return steps
    return [replace(st, title=names(st.title), do=names(st.do), ask=names(st.ask),
                    measure=st.measure and replace(st.measure, what=names(st.measure.what))) for st in steps]


def board_steps(rev: int = 1) -> List[Step]:
    return for_board([
        Step("P1", "Supply, switch open", offline=True, board=2,
             do="No Pico yet. Lab supply 12 V, limit 100 mA, on POWER BAT and GND; SWITCH open.",
             measure=Measure("the supply current", "mA", 0, 1)),
        Step("P2", "Buck output", offline=True, board=2, do="SWITCH bridged.",
             measure=Measure("TP1 to GND", "V", 4.85, 5.15)),
        Step("P2", "Current without the Pico", offline=True, board=2,
             measure=Measure("the supply current", "mA", 0, 20)),
        Step("P3", "I²C chips", offline=True, board=2,
             ask="3.3 V on Pico pad 36: an I²C scan finds 0x40 on SDA1/SCL1 and 0x51 on SDA0/SCL0?"),
        Step("P4", "Pico", offline=True, board=2,
             do="Supply off, solder the Pico, supply on; make upload with [board] version = 2, USB out."),
        Step("#2", "Buck output", offline=True, board=1,
             do="D_5V1 not fitted, USB unplugged, the pack on J1 pin 1, EIN/AUS on.",
             measure=Measure("TP1 to TP2", "V", 4.85, 5.15)),
        Step("#2", "VSYS with D_5V1", offline=True, board=1,
             do="EIN/AUS off, solder the 1N5819 as D_5V1 (band on the square pad), EIN/AUS on.",
             measure=Measure("VSYS (Pico pin 39)", "V", 4.4, 4.8)),
        Step("#7", "Power-up chime", offline=True, ask="Did it play · — · at power-up?"),
        Step("#3", "Idle current", offline=True,
             do="Meter (mA) in series with J1 pin 1, portal down, wait a minute.",
             measure=Measure("the idle current", "mA", 0, 15, name="idle")),
        Step("#4", "Idle current after the portal", offline=True,
             do="Short press on Portal Wake, page closed; after the two long chirps (5 min) wait a minute.",
             measure=Measure("the idle current", "mA", field="idle", tol=2)),
        Step("#13", "Starts from the ignition feed", offline=True,
             do="EIN/AUS off, the pack's + from J1 pin 1 to pin 3, EIN/AUS on.", ask="· — · heard?"),
        Step("#14", "No back-feed into pin 3", offline=True,
             do="The pack's + back on pin 1, pin 3 open.", measure=Measure("J1 pin 3 to GND", "V", hi=0.1)),
        Step("#8 #34", "Console", do="Plug USB in.",
             check=lambda c: c.info.get("protocol") == 1 and c.info.get("boardRev") == rev,
             ask="make upload found the port, and t4rry-diag --doctor lists nothing missing?"),
        Step("T2.16 #1", "Tick matches the clock", run=Bench.t2_16),
        Step("T2.5 #35", "Every chime", cmds=["chime all"],
             check=lambda c: sum(1 for e in c.ev if e.get("event") == "chime") >= 11, timeout=40,
             ask="Eleven chimes, each told apart (150/450 ms, 150 ms gaps)?"),
        Step("T2.6", "Mutes end on restart", cmds=["mute acks boot", "portal on"],
             check=lambda c: c.chimes("portalUp", muted=True) >= 1, ask="Was it silent?",
             undo=["portal off", "unmute acks"]),
        Step("T2.6", "After the restart heard again", cmds=["!restart", "portal on"],
             check=lambda c: c.chimes("portalUp", muted=False) >= 1, ask="Heard the single chirp?",
             undo=["portal off"]),
        Step("T2.8 #43", "Quiet hours hold the reminder back", do="Unplug the DS18B20 probe (a standing fault).",
             run=Bench.t2_8),
        Step("T2.8", "Probe back", do="Plug the DS18B20 probe back in."),
        Step("T2.8a", "Summer time switch", run=Bench.t2_8a),
        Step("T2.8a", "Log times local", cmds=["!export"],
             ask="Page (Fehlerspeicher) and the exported CSV show log times in local time?"),
        Step("T2.8b", "Quiet hours from the page",
             do="On the page: Einstellungen, PIN, quiet hours from this hour to two hours later, save.",
             check=lambda c: c.feature("quiet").get("enabled") is True,
             ask="The page shows the hours it saved?"),
        Step("T2.8b", "Press confirmed in quiet hours", do="Press Portal Wake briefly.",
             check=lambda c: c.chimes("portalUp", muted=False) >= 1, ask="Heard the chirp?",
             undo=["portal off"]),
        Step("T2.8b", "Boot hello held back", cmds=["!restart"],
             check=lambda c: c.chimes("hello", muted=True) >= 1),
        Step("T2.8b", "acks 0 silences the press", setup=["feature quiet acks 0"], do="Press Portal Wake briefly.",
             check=lambda c: c.chimes("portalUp", muted=True) >= 1, ask="Silent?",
             undo=["portal off", "feature quiet acks 1", "feature quiet off"]),
        Step("T2.8c", "Clock 10 s off: quiet fix", cmds=["!time+10"], do="Open the page on the phone, leave it open.",
             check=lambda c: abs((c.b.req("time").get("unixTime") or 0) - time.time()) <= 2, timeout=660,
             ask="No banner, no chime?"),
        Step("T2.8c", "Clock 5 min off: fixed at once", cmds=["!time+300"],
             check=lambda c: abs((c.b.req("time").get("unixTime") or 0) - time.time()) <= 2, timeout=60,
             ask="A banner and · ·?"),
        Step("T2.8c", "Zone from the phone", cmds=["tz 0 fixed"],
             check=lambda c: c.b.req("tz").get("nowOffsetMin") == time.localtime().tm_gmtoff // 60,
             timeout=60, ask="A banner about the zone?"),
        Step("T2.20", "Trip notices", run=Bench.t2_20),
        Step("T3.47", "Trip about to end, on the page", setup=["!tripsoon", "portal on"],
             do="Page: the notification about the end of the trip, tap OK.",
             check=lambda c: c.now().get("notices") == "" and c.now().get("tripDays") == 1,
             ask="It was easy to read, and gone after OK?", undo=["trip 0", "portal off"]),
        Step("T3.47", "Portal Wake ends the chimes", setup=["feature faults intervalMin 1", "!tripover"],
             do="After — ·, press Portal Wake briefly and wait 90 s.",
             check=lambda c: c.portal(True), ask="The portal opened, and no further — · in the 90 s?",
             undo=["trip 0", "feature faults intervalMin 60", "portal off"]),
        Step("T2.7", "Switches persist", cmds=["feature acks off", "!restart"],
             check=lambda c: c.feature("acks").get("enabled") is False, undo=["feature acks on"]),
        Step("#5", "Portal Wake opens the portal", do="Press Portal Wake briefly.",
             check=lambda c: c.portal(True),
             ask="One chirp, and the phone sees the WiFi and loads the page?"),
        Step("#5", "Portal Wake closes it", do="Press Portal Wake briefly again.",
             check=lambda c: c.portal(False), ask="Two long chirps?"),
        Step("#9", "iPhone and Android", setup=["portal on"],
             ask="The page loads on an iPhone and on an Android phone (by name, else 192.168.42.1)?"),
        Step("#10", "QR codes", ask="The printed WiFi QR code joins the WiFi and the portal code opens the page?"),
        Step("#11", "Home screen", ask="'Zum Home-Bildschirm' on the iPhone: the icon, opens without the browser bar?"),
        Step("#12", "Out of range and back",
             do="Page open: walk out of WiFi range and back; then the phone's screen off for a minute and on.",
             ask="'keine Verbindung' and greyed out, then 'Wieder verbunden'; after the screen 'verbinde …' "
                 "until the first reading?", undo=["portal off"]),
        Step("T2.7a #49", "Own WiFi password",
             cmds=["wifi BenchPass1", "portal off", "portal on"],
             check=lambda c: c.b.req("info").get("wifiCustom") is True,
             ask="The phone joins with BenchPass1, not with the printed one?",
             undo=["wifi default", "portal off"]),
        Step("#6", "Button reset", setup=["pin 4711"],
             do="Close the bypass (ignition off), then hold Portal Wake for 10 s.",
             check=lambda c: any(e.get("event") == "pinCleared" for e in c.ev), timeout=60,
             ask="Three short chirps, and the portal did not toggle?"),
        Step("T3.9 #44", "Portal timeout", setup=["feature portal timeoutMin 2", "portal on"],
             do="Keep the page closed on every phone.", check=lambda c: c.portal(False), timeout=180,
             undo=["feature portal timeoutMin 5", "portal off"]),
        Step("T3.19 #53", "Portal on/off 100 times", cmds=["!portal100"],
             check=lambda c: near(c.b.heap_after, c.info.get("freeHeap"), 1024), timeout=5),
        Step("T3.20 #54", "Portal without ignition sense", needs="noign",
             check=lambda c: c.feature("portal").get("ignitionSense") is False
             and c.feature("portal").get("enabled") is True),
        Step("T3.20 #54", "The button still toggles it", needs="noign", do="Short press on Portal Wake.",
             check=lambda c: c.portal(True), undo=["portal off"]),
        Step("T3.15", "Portal and console at once", do="Join this Mac to the device's WiFi.",
             run=lambda g: g.t3_15()),
        Step("T3.14", "Temperature probe", ask="tempC {tempC} °C is the room temperature?"),
        Step("T3.14 T3.33", "Probe unplugged", do="Unplug the DS18B20.",
             check=lambda c: c.now().get("tempValid") is False, timeout=30),
        Step("T3.14", "Probe back", do="Plug the DS18B20 back in.",
             check=lambda c: c.now().get("tempValid") is True, timeout=30),
        Step("T3.14", "Probe steady", run=lambda g: g.t3_14()),
        Step("T3.42", "Chips identified", run=lambda g: g.t3_42()),
        Step("N1", "Outputs dark through the boot", board=2, do="A lamp between 12V and each of IO1 to IO4.",
             cmds=["!restart"], ask="All four stayed dark?"),
        Step("N5", "IO1 and IO2 measure", board=2, setup=["portal on"], do="About 15 V on IO1 and IO2, lamps off.",
             run=lambda g: g.n5(), undo=["portal off"]),
        Step("N6", "IO3 and IO4 on", board=2, setup=["portal on"], do="8.1 V on IO3 and IO4.",
             check=lambda c: [p["high"] for p in c.b.ports()[2:]] == [True, True], timeout=5),
        Step("N6", "IO3 and IO4 off", board=2, do="Lower IO3 and IO4 to 3.2 V.",
             check=lambda c: [p["high"] for p in c.b.ports()[2:]] == [False, False], timeout=5, undo=["portal off"]),
        Step("N11", "VE.Direct levels", board=2,
             do="A Victron device on VE.DIRECT 1, scope on pins 2 and 3.",
             ask="Both idle high at the device's level?"),
        Step("N12", "VE.Direct text", board=2, run=lambda g: g.vedirect()),
        Step("N2 N3 N4", "Outputs under load (test build)", board=2, run=lambda g: g.outputs()),
        Step("#17", "State of charge unknown before the first full charge",
             check=lambda c: c.now().get("socValid") is True and c.now().get("socUnknown") is True),
        Step("#17", "Current near zero", do="No load through the shunt.",
             check=lambda c: near(c.now().get("currentA"), 0.0, 0.05)),
        Step("#17", "Current at about 1 A", do="Switch on a load of about 1 A (a lamp, the fridge).",
             measure=Measure("the meter's current", "A", 0.5, 1.5, field="currentA", pct=2)),
        Step("#17", "Current at the largest load", do="Switch on the largest load you have (3 A or more).",
             measure=Measure("the meter's current", "A", 3, 20, field="currentA", pct=2)),
        Step("#17", "Bus voltage", measure=Measure("the meter on the pack", "V", 10, 15, field="busV", tol=0.05)),
        Step("#15", "Ignition sense on", do="J1 pin 3 on the pack's +.", needs="ign",
             check=lambda c: c.now().get("ignitionOn") is True,
             measure=Measure("the meter on J1 pin 3", "V", 10, 16, field="starterV", tol=0.3)),
        Step("#16", "starterV at the pack voltage", needs="ign",
             measure=Measure("the meter on J1 pin 3", "V", 11, 14, field="starterV", tol=0.3)),
        Step("#15", "Ignition sense off", do="J1 pin 3 open.", needs="ign",
             check=lambda c: c.now().get("ignitionOn") is False
             and c.now().get("blockReason") == "ignition"),
        Step("#28", "Bypass at room temperature", do="Close the bypass during the on-delay.",
             check=lambda c: c.chimes("bypassSafe") >= 1, timeout=30,
             ask="The page showed the bypass banner?"),
        Step("#38", "Bypass chime muted", cmds=["mute bypass 1"], do="Open the bypass and close it again.",
             check=lambda c: c.chimes("bypassSafe", muted=True) >= 1, timeout=30,
             undo=["unmute bypass"]),
        Step("#28", "Bypass open", do="Open the bypass.",
             check=lambda c: c.now().get("bypassClosed") is False),
        Step("T3.6 #29", "Critical alarm",
             do="Probe below T_OFF (ice water) or unplugged, bypass closed, a load through the shunt.",
             check=lambda c: c.chimes("bypassCritical") >= 1, timeout=60, ask="Heard — — —?"),
        Step("T3.6", "Alarm output on", board=2, run=lambda g: g.alarm_output("T3.6", True)),
        Step("T3.7 #42", "Critical cannot be switched off, only muted",
             cmds=["?feature critical off", "mute critical 1"],
             check=lambda c: c.chimes("bypassCritical", muted=True) >= 1, timeout=60,
             undo=["unmute critical"]),
        Step("T3.7", "Alarm output off while muted", board=2, cmds=["mute critical 1"],
             run=lambda g: g.alarm_output("T3.7", False), undo=["unmute critical"]),
        Step("T3.8 #42", "Critical interval", cmds=["feature critical intervalS 60"],
             check=lambda c: c.chimes("bypassCritical") >= 2, timeout=130,
             undo=["feature critical intervalS 30"], ask="Now every 60 s? Then end the alarm (bypass open)."),
        Step("T3.31 #58 T3.33", "INA228 glitch 2 s", do="SDA of the INA228 to GND for 2 s, then release.",
             check=lambda c: near(c.now().get("socPercent"), c.before.get("socPercent"), 0.5)
             and c.chimes("faultStanding") == 0, timeout=10),
        Step("T3.31 #58", "INA228 lost after 5 s", do="SDA of the INA228 to GND for 5 s, then release.",
             check=lambda c: c.chimes("faultStanding") >= 1, timeout=60,
             ask="After release the current reading came back ({currentA} A)?"),
        Step("T3.33", "INA228 unplugged a minute", board=1, do="Unplug the INA228 module for a minute, then plug it in.",
             check=lambda c: c.now().get("currentA") is not None, timeout=120),
        Step("T3.34", "INA228 flood", setup=["portal on"],
             do="SDA of the INA228 to GND with a jumper; unplug the DS18B20 for a moment in between.",
             run=lambda g: g.t3_34(), undo=["portal off"]),
        Step("T3.33", "Wrong PIN on the page", setup=["pin 4711", "portal on"],
             do="On the page: open Einstellungen, enter a wrong PIN once.",
             ask="The page said the PIN is wrong?", undo=["pin clear", "portal off"]),
        Step("T3.12", "USB with 12 V on and off", do="With USB plugged: EIN/AUS off, then on again.",
             check=lambda c: c.b.req("info").get("uptimeS", 0) >= c.info.get("uptimeS", 0), timeout=10),
        Step("T3.11 #47", "No USB backfeed", do="EIN/AUS off, USB plugged.",
             measure=Measure("+12V_BAT and TP1, the higher one", "V", hi=0.5)),
        Step("T3.13", "Supply dip", do="EIN/AUS on. Dip 12 V for 50 ms, then 200 ms (tap the pack lead off and on).",
             reconnect=True, check=lambda c: c.b.req("info").get("uptimeS") is not None, timeout=10),
        Step("#19 T3.33", "Clock kept without power", setup=["!time+0"],
             do="EIN/AUS off and USB out for a minute, coin cell in, then both back.", reconnect=True,
             check=lambda c: abs(c.b.req("time").get("unixTime", 0) - time.time()) < 5),
        Step("T3.33", "Clock lost without its supply",
             do="EIN/AUS off and USB out, coin cell out, then both back; the cell back in afterwards.",
             reconnect=True, check=lambda c: c.b.req("time").get("clockValid") is False),
        Step("T3.33", "Clock set again", cmds=["!time+0"],
             check=lambda c: c.b.req("time").get("clockValid") is True),
        Step("T3.38 #61", "Correction saved before a power cut", setup=["soc 50"],
             do="At once: EIN/AUS off and on (USB out).", reconnect=True,
             check=lambda c: near(c.now().get("socPercent"), 50, 1) and c.now().get("stale") is True),
        Step("T3.48", "Back on without a trip", setup=["trip 0"], do="EIN/AUS off and on (USB out).", reconnect=True,
             check=lambda c: c.now().get("notices") == "poweredOn" and c.b.req("info").get("resetReason") == "power",
             timeout=20, ask="· — ·, then — · within 15 s?", undo=["trip 0"]),
        Step("T3.5 #21", "Power cycle marks an estimate", do="EIN/AUS off and on (USB out).", reconnect=True,
             check=lambda c: c.now().get("stale") is True),
        Step("T3.5b #59", "Flat band at rest keeps the value",
             do="No load: the pack rests at 13.1-13.3 V for 2 h (leave the guide waiting).",
             check=lambda c: near(c.now().get("socPercent"), c.before.get("socPercent"), 0.5)
             and c.now().get("stale") is True, timeout=2.2 * 3600),
        Step("T3.5b #59", "Resting voltage at 12.9 V sets the value",
             do="Discharge to 12.9 V, then 2 h at rest.",
             check=lambda c: c.now().get("socPercent") != c.before.get("socPercent"), timeout=2.2 * 3600),
        Step("T3.1", "Counter synced for the handoff checks", cmds=["sync"],
             check=lambda c: c.now().get("synced") is True),
        Step("T3.1 #36", "Counter handoff on restart", do="A steady load through the shunt.",
             cmds=["!restart"], check=lambda c: c.now().get("synced") is True
             and near(c.now().get("socPercent"), c.before.get("socPercent"), 0.5)),
        Step("T3.2 T2.10 T2.11 #37", "Counter through a console update", do="A steady load through the shunt.",
             run=lambda g: g.update_keeps(minutes=0, ina_off=False, tid="T3.2")),
        Step("T3.4 #46", "INA228 unplugged in the bootloader", board=1,
             run=lambda g: g.update_keeps(minutes=1, ina_off=True, tid="T3.4")),
        Step("T2.13 #41", "Bootsel by hand", run=Bench.t2_13),
        Step("T2.12 #40", "Older layout refused", run=Bench.t2_12),
        # Unattended from here until the fault run's portal step: about 70 min.
        Step("#18", "Counter against I × t",
             do="A steady load of about 1 A through the shunt, meter in the line. It stays on: nothing more "
                "to answer for about 70 min, until the portal step.",
             run=lambda g: g.t18()),
        Step("T3.3 #46", "Counter after 11 min in the bootloader",
             run=lambda g: g.update_keeps(minutes=11, ina_off=False, tid="T3.3")),
        Step("T3.47", "Three chimes per trip notice", run=lambda g: g.t3_47()),
        Step("#51 #52 #56 #57", "Test-build rows", run=lambda g: g.faults()),
        Step("T3.33", "Every area in the diagnostics", run=lambda g: g.t3_33()),
        Step("T3.30", "Clear refused with 2 presses", setup=["pin 4711", "portal on"],
             do="Page: Fehlerspeicher löschen (PIN 4711), then Portal Wake twice within 10 s; wait 10 s.",
             check=lambda c: len(c.b.req("log", 30.0).items) > 1, ask="'Löschen fehlgeschlagen' and — ?"),
        Step("T3.30", "Clear refused with 4 presses",
             do="Again, then Portal Wake four times within 10 s; wait 10 s.",
             check=lambda c: len(c.b.req("log", 30.0).items) > 1, ask="'Löschen fehlgeschlagen' and — ?"),
        Step("T3.30 T3.35", "Clear with 3 presses",
             do="Again, then Portal Wake three times within 10 s.",
             check=lambda c: len(c.b.req("log", 30.0).items) <= 1, timeout=30,
             ask="'Löschen erfolgreich' and · ·, the portal stayed up?", undo=["pin clear", "portal off"]),
        Step("T3.35 #60", "Clear from the console", run=lambda g: g.t3_35()),
        Step("T3.32 #60", "Diagnostics export", cmds=["!export"],
             check=lambda c: c.b.exported > 0, timeout=5),
        Step("P5", "Clock without power for an hour", do="Cell in; the switch off and USB out for an hour, then both back.",
             board=2, setup=["!time+0"], reconnect=True,
             check=lambda c: abs(c.b.req("time").get("unixTime", 0) - time.time()) < 5),
        Step("P6", "Current from the cell", do="The switch off, USB out.", offline=True, board=2,
             measure=Measure("the voltage across R21", "mV", 0, 0.65)),
        Step("T3.41 T3.10 #45 #50 #63", "Factory reset before installing", run=Bench.t3_41),
    ], rev)


def van_steps(rev: int = 1) -> List[Step]:
    return for_board([
        Step("T5.2", "USB reach", ask="The Pico's USB is reachable with the unit installed?"),
        Step("T5.5", "Daily figure by hand", cmds=["set manualDailyAh 10"], do="Before the first day of use.",
             check=lambda c: c.now().get("dailySource") == "manual" and near(c.s.get("dailyAh"), 10, 0.05)),
        Step("#25", "Terminal-15 slot, key off", do="Key off. Meter on the slot's live contact.",
             measure=Measure("the slot", "V", hi=0.5)),
        Step("#25", "Terminal-15 slot, key on", do="Key on.", measure=Measure("the slot", "V", 11, 15)),
        Step("#25", "Fuse tap wired", needs="ign",
             do="Key off. Fuse tap with 1 A, lead to J1 pin 3 (firmware with IGN_SENSE_INSTALLED true).",
             check=lambda c: c.now().get("ignitionOn") is False),
        Step("#22", "Load direction", do="Switch a load on (fridge).",
             check=lambda c: (c.now().get("currentA") or 0) < -0.1),
        Step("#23", "Current, engine off",
             measure=Measure("a clamp meter on the battery cable", "A", field="currentA", tol=0.3, pct=5)),
        Step("T5.1 #48", "Ground loop", do="Laptop on its own battery: note the current, then plug its charger into the van's 12 V.",
             check=lambda c: near(c.now().get("currentA"), c.before.get("currentA"), 0.05),
             timeout=15),
        Step("#25 #55", "Ignition on", do="Key on.", needs="ign",
             check=lambda c: c.now().get("ignitionOn") is True and c.portal(True),
             ask="The WiFi appeared without a chime?"),
        Step("#55", "Button ignored while the key is on", do="Short press on Portal Wake.", needs="ign",
             check=lambda c: not c.portal(False), timeout=5),
        Step("#23", "Current, engine running", do="Start the engine.",
             measure=Measure("the clamp meter", "A", field="currentA", tol=0.3, pct=5)),
        Step("T3.49", "Charging by the engine", do="Engine still running.", needs="ign",
             check=lambda c: c.now().get("chargeSource") == "engine", timeout=30),
        Step("#31", "No restart while cranking", do="(Engine was cranked.)",
             check=lambda c: c.b.req("info").get("uptimeS", 0) >= c.info.get("uptimeS", 0), timeout=5),
        Step("#26", "Key off blocks charging", do="Engine off, key off.", needs="ign",
             check=lambda c: c.now().get("blockReason") == "ignition"
             and c.now().get("chargeEnabled") is False,
             ask="VictronConnect shows the Orion off by remote?"),
        Step("T3.49", "Charging from shore power", do="Key off, shore charger plugged in.", needs="ign",
             check=lambda c: c.now().get("chargeSource") == "shore", timeout=60),
        Step("#55", "Portal closes after the timeout", do="Keep the page closed.", needs="ign",
             check=lambda c: c.portal(False), timeout=400),
        Step("#24", "Device off stops the Orion", do="EIN/AUS off, engine running.",
             ask="The Orion does not charge?"),
        Step("#27", "Starts from the ignition feed", do="EIN/AUS on, leisure 1 A fuse pulled, key on.",
             reconnect=True, ask="· — · heard and the portal reachable? Put the fuse back."),
        Step("#28", "Bypass at room temperature", do="Close the bypass.",
             check=lambda c: c.chimes("bypassSafe") >= 1, timeout=30),
        Step("#30", "BatteryProtect cutoff", ask="bpCutoffV {bpCutoffV} V matches VictronConnect?"),
        Step("#32 #20", "Full charge syncs", do="Charge to full (drive or shore power).",
             check=lambda c: c.now().get("synced") is True and near(c.s.get("socPercent"), 100, 0.5),
             timeout=4 * 3600),
        Step("#16", "starterV while charging", needs="ign", do="Engine running (about 14 V).",
             measure=Measure("the meter on J1 pin 3", "V", 13, 15, field="starterV", tol=0.3)),
        Step("T3.39 #62", "Drift interval after the sync", run=lambda g: g.t3_39()),
        Step("T3.40", "Forget", setup=["pin 4711", "portal on"],
             do="On the page: Gelerntes vergessen (PIN 4711).", run=lambda g: g.t3_40(),
             undo=["pin clear", "portal off"]),
        Step("T5.3", "Console in the afternoon heat", do="Parked in the afternoon sun, the cabin hot.",
             cmds=["!export", "mute bypass 1", "unmute bypass"],
             check=lambda c: c.b.exported > 0 and c.feature("bypass").get("enabled") is not None,
             measure=Measure("the cabin temperature", "°C", 30, 80)),
        Step("T5.5", "Daily figure measured", do="After a day of use with a restart in it, EIN/AUS off overnight "
             "(q stops; the next start resumes here).",
             check=lambda c: c.now().get("dailySource") == "measured",
             ask="The page shows 'Durch Messung ersetzt'?"),
        Step("#62 T6.7", "Second sync", do="7 days or more after the first sync, charge to full "
             "(q stops; the next start resumes here).",
             check=lambda c: c.now().get("synced") is True and (c.s.get("driftSamples") or 0) >= 1,
             timeout=4 * 3600, ask="Console: unseen loss shows 1 sample, diag lists DRIFT_SAMPLE?"),
        Step("#33", "Three weeks of use", do="After two to three weeks of use (q stops; resumes here).",
             ask="100 % at every full charge, and 'stärkster Tag · N Ah/Tag' plausible and unchanged parked?"),
        Step("T5.4", "Phone fallback", ask="An Android USB-serial app shows 'status' and 'help'?"),
    ], rev)


class Guide(Bench):
    def __init__(self, link, answer: Callable[[str], str] = input):
        super().__init__(link, None)
        self.answer = answer
        self.heap_after = None
        self.exported = 0
        self.values = {}                  # by Measure.name

    def special(self, cmd: str) -> Optional[str]:
        if cmd in ("!tripsoon", "!tripover"):       # 2 s from now
            end = self.req("time").get("unixTime", 0) + 2 + (86400 if cmd == "!tripsoon" else 0)
            return self.ok("trip end %d" % end)
        if cmd == "!restart":
            r = self.req("reboot", 20.0)
            return None if r.ok and self.back() else "restart: %s" % (r.error or "not back")
        if cmd == "!portal100":
            for _ in range(100):
                self.ok("portal on", 10.0)
                self.ok("portal off", 10.0)
            self.heap_after = self.req("info").get("freeHeap")
            return None
        if cmd == "!export":
            from .export import write_diag
            self.exported = write_diag(self.link)[1]
            return None
        if cmd.startswith("!time+"):                # seconds ahead
            return self.ok("time %d" % (int(time.time()) + int(cmd[6:])))
        if cmd.startswith("?"):                     # must be refused
            return self.refused(cmd[1:], 409)
        return self.ok(cmd, 20.0)

    def prompt(self, text: str) -> str:
        return self.ask(text) or ""

    def reason(self) -> str:
        while True:
            why = self.prompt("  Why skipped?")
            if why:
                return why

    def number(self, m: Measure) -> Optional[float]:
        while True:
            a = self.prompt("  Enter %s in %s (s skips):" % (m.what, m.unit)).replace(",", ".")
            if a == "s":
                return None
            try:
                return float(a)
            except ValueError:
                print("  A number, please.")

    def diag_rows(self) -> List[List[str]]:
        return [i.get("csv", "").split(",") for i in self.req("diag", 120.0).items]

    def t3_14(self):
        """For a minute."""
        bad = 0
        for _ in range(30):
            if self.req("status").data.get("tempValid") is not True:
                bad += 1
            time.sleep(2.0)
        return self.note("T3.14", FAIL if bad else PASS, "%d of 30 readings invalid" % bad)

    def t3_15(self):
        import threading
        import urllib.parse
        import urllib.request
        from .night import PORTAL
        st = self.req("status").data
        self.ok("pin 4711")
        self.portal_on()

        def post(v) -> bool:
            data = urllib.parse.urlencode({"pin": "4711", "reservePct": v}).encode()
            try:
                with urllib.request.urlopen(PORTAL + "/api/settings", data, timeout=10) as r:
                    return r.status == 200
            except OSError:
                return False

        if not post(st.get("reservePct", 20)):
            self.ok("pin clear")
            return self.note("T3.15", FAIL, "portal not reachable from this Mac (on the device's WiFi?)")
        bad = []
        for i in range(10):
            web = [False]
            t = threading.Thread(target=lambda v=25 + i: web.__setitem__(0, post(v)))
            t.start()
            con = self.ok("set storagePct %d" % (50 + i))
            t.join()
            if not web[0] or con:
                bad.append("round %d: portal %s, console %s" % (i, "ok" if web[0] else "failed", con or "ok"))
        kept = self.until("status", "reservePct", 34, 5.0) and self.until("status", "storagePct", 59, 5.0)
        if not kept:
            bad.append("last writes not kept")
        self.ok("set reservePct %g" % st.get("reservePct", 20))
        self.ok("set storagePct %g" % st.get("storagePct", 55))
        self.ok("pin clear")
        self.note("T3.15", FAIL if bad else PASS, "; ".join(bad) or "10 rounds, both answered, last writes kept")

    def t18(self):
        """remainingAh over 10 min against the meter"""
        i = self.number(Measure("the meter's current", "A"))
        if i is None:
            return self.note("#18", SKIP, "Counter against I × t: " + self.reason())
        a0, t0 = self.req("status").get("remainingAh"), time.monotonic()
        print("  10 minutes ...")
        time.sleep(600)
        a1, h = self.req("status").get("remainingAh"), (time.monotonic() - t0) / 3600
        if a0 is None or a1 is None:
            return self.note("#18", FAIL, "no remainingAh")
        want = abs(i) * h
        ok = abs((a0 - a1) - want) <= max(0.02, 0.03 * want)
        self.note("#18", PASS if ok else FAIL, "counter %.3f Ah, meter × time %.3f Ah" % (a0 - a1, want))

    def t3_34(self):
        print("  Leave the jumper for 10 minutes ...")
        time.sleep(600)
        self.prompt("  Remove the jumper; the DS18B20 back in. [Enter]")
        rows = self.diag_rows()
        boot = next((r[r.index("boot") + 1] for r in rows if r[0].startswith("# t4rry diag")), None)
        recs = [r[5] for r in rows if r[0] == "rec" and r[3] == boot]
        counts = {r[1]: int(r[4]) for r in rows if r[0] == "code"}
        bad = ["%s: %d records" % (c, recs.count(c)) for c in ("101", "102", "103") if recs.count(c) > 10]
        if counts.get("101", 0) < 300:
            bad.append("INA_READ counted %d times" % counts.get("101", 0))
        bad += ["no %s record" % c for c in ("201", "202") if c not in recs]
        self.note("T3.34", FAIL if bad else PASS, "; ".join(bad) or
                  "INA records capped, INA_READ counted %d, temperature records kept" % counts["101"])

    def t3_33(self):
        want = {"101": "INA_READ", "102": "INA_LOST", "103": "INA_CONFIG", "201": "TEMP_READ",
                "202": "SENSOR_ERROR", "401": "RTC_READ", "604": "PIN_WRONG", "903": "CLOCK_SET",
                "501": "WATCHDOG", "502": "CRASH"}
        codes = {r[1] for r in self.diag_rows() if r[0] == "code"}
        missing = [n for c, n in want.items() if c not in codes]
        self.note("T3.33", FAIL if missing else PASS,
                  "missing: " + ", ".join(missing) if missing else "all %d codes in the summary" % len(want))

    def ports(self) -> List[dict]:
        return self.req("io").items

    def alarm_output(self, tid: str, on: bool):
        end = time.monotonic() + 30
        while True:
            got = [p["on"] for p in self.ports() if p["role"] == "alarm"]
            if not got:
                return self.note(tid, SKIP, "Alarm output: no alarm in [io]")
            if all(g == on for g in got) or time.monotonic() > end:
                return self.note(tid, PASS if all(g == on for g in got) else FAIL, "alarm output on: %s" % got)
            time.sleep(1.0)

    def n5(self):
        v = self.number(Measure("the meter on IO1 and IO2", "V"))
        if v is None:
            return self.note("N5", SKIP, "IO1 and IO2 measure: " + self.reason())
        got = [p["volts"] for p in self.ports()[:2]]
        bad = len(got) != 2 or any(g is None or abs(g - v) > 0.03 * v for g in got)
        self.note("N5", FAIL if bad else PASS, "meter %g V, device %s" % (v, got))

    def vedirect(self):
        for device, key in (("MPPT", "PPV"), ("BMV or SmartShunt", "SOC")):
            self.prompt("  %s on VE.DIRECT 1, the adapter victron in t4rryos.conf. [Enter]" % device)
            time.sleep(12.0)                  # the last device's values are gone
            keys = [r["key"] for r in self.req("readings").items if r["port"] == "vedirect1"]
            self.note("N12", PASS if key in keys else FAIL, "%s: %s" % (device, ", ".join(keys) or "no readings"))

    def outputs(self):
        """Test build only."""
        from . import firmware
        from .faults import Faults
        img = firmware.ROOT / "build" / "faults" / "t4rryos.ino.uf2"
        if not img.exists() or self.image is None:
            return self.note("N2 N3 N4", FAIL, "no test build: make faults")
        f = Faults(self, firmware.read_image(img), self.image)
        out = f.update(f.faults)
        if not out.ok:
            return self.note("N2 N3 N4", FAIL, "test build: %s" % out.summary)
        self.ok("portal on", 20.0)

        def switch(mask: int) -> bool:
            self.ok("fault io %d" % mask)
            time.sleep(0.5)
            return [p["on"] for p in self.ports()] == [bool(mask >> i & 1) for i in range(4)]

        self.prompt("  0.5 A on each of IO1 to IO4, fed from the supply, not from the 12V poles. [Enter]")
        on = switch(15)
        v = self.number(Measure("the highest IOx after 10 min", "V"))
        warm = self.prompt("  U5 and U6 at most hand-warm? [y/n]") == "y"
        switch(0)
        self.note("N2", PASS if on and v is not None and v < 0.2 and warm else FAIL,
                  "on %s, %s V, hand-warm %s" % (on, v, warm))

        self.prompt("  Loads off. [Enter]")
        on = switch(1)
        trips = self.prompt("  IO1 to 12V: F1 trips, and works again a minute after it is off? [y/n]") == "y"
        switch(0)
        self.note("N3", PASS if on and trips else FAIL, "on %s, F1 %s" % (on, trips))

        self.prompt("  A relay between 12V and IO1. [Enter]")
        up, errors = self.req("info").get("uptimeS", 0), self.ina_errors()
        missed = sum(not (switch(1) and switch(0)) for _ in range(100))
        restarted = self.req("info").get("uptimeS", 0) < up
        errors = self.ina_errors() - errors
        self.note("N4", FAIL if missed or restarted or errors else PASS,
                  "100 times: %d missed, restarted %s, %d I²C errors" % (missed, restarted, errors))
        back = f.update(self.image)
        if not back.ok:
            self.note("N2 N3 N4", FAIL, "normal image: %s" % back.summary)

    def ina_errors(self) -> int:
        return sum(int(r[4]) for r in self.diag_rows() if r[0] == "code" and r[1] == "101")

    def t3_47(self):
        """Two held back by quiet hours, then three heard, then none"""
        if not self.clock_ok("T3.47"):
            return
        quiet, faults = self.feature("quiet"), self.feature("faults")
        h = (self.req("time").get("unixTime") // 60 + (self.req("tz").get("nowOffsetMin") or 0)) // 60 % 24
        print("  About 6 minutes ...")
        bad = [self.ok(c) for c in ("feature faults intervalMin 1", "feature quiet fromHour %d" % h,
                                    "feature quiet toHour %d" % ((h + 2) % 24), "feature quiet on")]
        mark = len(self.events)
        bad.append(self.special("!tripover"))
        held = self.wait_chimes(mark, "faultStanding", 2, 100)
        bad.append(self.ok("feature quiet off"))
        mark = len(self.events)
        heard = self.wait_chimes(mark, "faultStanding", 4, 300)
        if len(held) != 2 or not all(e.get("muted") for e in held):
            bad.append("not held back in quiet hours")
        if len(heard) != 3 or any(e.get("muted") for e in heard):
            bad.append("%d heard, expected 3" % len(heard))
        bad += [self.ok(c) for c in (
            "trip 0", "feature faults intervalMin %d" % faults.get("intervalMin", 60),
            "feature quiet fromHour %d" % quiet.get("fromHour", 21), "feature quiet toHour %d" % quiet.get("toHour", 6),
            "feature quiet %s" % ("on" if quiet.get("enabled") else "off"))]
        bad = [b for b in bad if b]
        self.note("T3.47", FAIL if bad else PASS, "; ".join(bad) or "2 held back, then 3 heard, then none")

    def t3_42(self):
        codes = {r[1] for r in self.diag_rows() if r[0] == "code"}
        wrong = [n for c, n in (("120", "INA_CHIP"), ("405", "RTC_CHIP"), ("701", "CAN_CHIP")) if c in codes]
        self.note("T3.42", FAIL if wrong else PASS, ", ".join(wrong) or "all identified")

    def t3_35(self):
        r = self.req("log clear", 130.0)
        rows = self.diag_rows()
        codes = [x[1] for x in rows if x[0] == "code"]
        recs = [x[5] for x in rows if x[0] == "rec"]
        ok = r.ok and codes == ["902"] and recs == ["902"]
        self.note("T3.35", PASS if ok else FAIL, "summary %s, records %s" % (codes, recs))

    def update_keeps(self, minutes: float, ina_off: bool, tid: str):
        if self.image is None:
            return self.note(tid, FAIL, "no image (make build)")
        before = self.req("status").data
        r = self.req("reboot bootsel", 20.0)
        if not r.ok:
            return self.note(tid, FAIL, "reboot bootsel: %s" % r.error)
        drive = self.link.bootloader(30.0)
        if ina_off:
            self.prompt("  Unplug the INA228 now. [Enter]")
        if minutes:
            print("  %g min in the bootloader ..." % minutes)
            time.sleep(minutes * 60)
        if ina_off:
            self.prompt("  Plug the INA228 back in. [Enter]")
        self.link.flash_drive(self.image, drive, self.update_log.append)
        if not self.back(45.0):
            return self.note(tid, FAIL, "not back within 45 s")
        time.sleep(2.0)
        after = self.req("status").data
        if ina_off:
            ok = after.get("stale") is True
            detail = "marked estimate" if ok else "NOT marked estimate"
        else:
            ok = (after.get("synced") == before.get("synced") and after.get("stale") == before.get("stale")
                  and near(after.get("socPercent"), before.get("socPercent"), 0.5))
            detail = "SoC %s -> %s, synced %s -> %s" % (before.get("socPercent"), after.get("socPercent"),
                                                       before.get("synced"), after.get("synced"))
        self.note(tid, PASS if ok else FAIL, detail)

    def t3_39(self):
        d0 = self.req("status").get("driftDays")
        if d0 is None or d0 > 0.1:
            return self.note("T3.39", FAIL, "driftDays %s after the sync" % d0)
        self.update_keeps(minutes=0, ina_off=False, tid="T3.39")
        d1 = self.req("status").get("driftDays")
        if d1 is None:
            return self.note("T3.39", FAIL, "driftDays lost over the update")
        self.prompt("  EIN/AUS off and on. [Enter]")
        self.back(60.0)
        d2 = self.req("status").get("driftDays")
        self.note("T3.39", PASS if d2 is None else FAIL,
                  "driftDays %s, %s after the update, %s after the power cycle" % (d0, d1, d2))

    def t3_40(self):
        before = self.req("status").data
        ok_seen = self.until("status", "driftSamples", 0, 60.0)
        after = self.req("status").data
        codes = {r[1] for r in self.diag_rows() if r[0] == "code"}
        bad = []
        if not ok_seen:
            bad.append("driftSamples %s" % after.get("driftSamples"))
        if after.get("dailySource") == "measured":
            bad.append("daily figure still measured")
        if after.get("lastSyncUnix") != before.get("lastSyncUnix"):
            bad.append("last sync changed")
        if "908" not in codes:
            bad.append("no LEARNED_FORGOTTEN in diag")
        self.note("T3.40", FAIL if bad else PASS, "; ".join(bad) or "learned values reset, last sync kept")

    def faults(self):
        from . import firmware
        from .faults import Faults
        img = firmware.ROOT / "build" / "faults" / "t4rryos.ino.uf2"
        if not img.exists():
            return self.note("#56", FAIL, "no test build: make faults")
        f = Faults(self, firmware.read_image(img), self.image)
        f.run()          # T3.30 needs the log entries.
        f.on_the_portal()

    def offline(self, st: Step) -> bool:
        go = self.prompt("  %s [Enter/s/q]" % st.do) if st.do else ""
        if go == "q":
            return False
        if go == "s":
            self.note(st.ref, SKIP, "%s: %s" % (st.title, self.reason()))
            return True
        why, detail = None, ""
        if st.ask and self.prompt("  %s [y/n]" % st.ask) != "y":
            why = "answered no"
        if not why and st.measure:
            v = self.number(st.measure)
            if v is None:
                self.note(st.ref, SKIP, "%s: %s" % (st.title, self.reason()))
                return True
            why = st.measure.judge(v, self.values)
            detail = "%g %s" % (v, st.measure.unit)
            if st.measure.name:
                self.values[st.measure.name] = v
        self.note(st.ref, FAIL if why else PASS, st.title + (": " + (why or detail) if why or detail else ""))
        return True

    def step(self, st: Step) -> bool:
        print("\n%s  %s" % (st.ref, st.title))
        if st.offline:
            return self.offline(st)
        if not self.link.connected and not self.back(60.0):
            self.note(st.ref, FAIL, st.title + ": no device on USB")
            return True
        ign = self.req("info").get("ignSenseInstalled")
        if st.needs == "ign" and not ign or st.needs == "noign" and ign:
            self.note(st.ref, SKIP, st.title + (": no ignition sense" if st.needs == "ign" else
                                                ": ignition sense installed (T3.21 instead)"))
            return True
        try:
            for cmd in st.setup:
                why = self.special(cmd) if cmd.startswith(("!", "?")) else self.ok(cmd, 20.0)
                if why:
                    self.note(st.ref, FAIL, "%s: %s: %s" % (st.title, cmd, why))
                    return True
        except DeviceError as e:
            self.note(st.ref, FAIL, "%s: %s" % (st.title, e))
            return True
        c = Ctx(self)
        go = self.prompt("  %s [Enter/s/q]" % st.do) if st.do or st.ask or st.measure else ""
        if go == "q":
            return False
        if go == "s":
            self.note(st.ref, SKIP, "%s: %s" % (st.title, self.reason()))
            return True
        if st.run:
            try:
                for cmd in st.cmds:
                    self.special(cmd) if cmd.startswith(("!", "?")) else self.ok(cmd, 20.0)
                st.run(self)
            except DeviceError as e:
                self.note(st.ref, FAIL, "%s: %s" % (st.title, e))
            finally:
                for cmd in st.undo:
                    try:
                        self.ok(cmd, 20.0)
                    except DeviceError:
                        pass
            return True
        why = None
        measured = ""
        try:
            for cmd in st.cmds:
                why = why or (self.special(cmd) if cmd.startswith(("!", "?")) else self.ok(cmd, 20.0))
            if st.reconnect and not self.back(60.0):
                why = why or "device not back within 60 s"
            if not why and st.check:
                end = time.monotonic() + st.timeout
                while not st.check(c):
                    if time.monotonic() > end:
                        why = "not seen within %.0f s" % st.timeout
                        break
                    time.sleep(0.5)
            if not why and st.ask:
                c.refresh()
                if self.prompt("  " + st.ask.format(**{k: ("-" if v is None else v) for k, v in c.s.items()})
                               + " [y/n]") != "y":
                    why = "answered no"
            if not why and st.measure:
                v = self.number(st.measure)
                if v is None:
                    self.note(st.ref, SKIP, "%s: %s" % (st.title, self.reason()))
                    return True
                c.refresh()
                why = st.measure.judge(v, {**self.values, **c.s})
                measured = "%g %s" % (v, st.measure.unit)
                if st.measure.name:
                    self.values[st.measure.name] = v
        except DeviceError as e:
            why = str(e)
        finally:
            for cmd in st.undo:
                try:
                    self.ok(cmd, 20.0)
                except DeviceError:
                    pass
        detail = why or measured
        self.note(st.ref, FAIL if why else PASS, st.title + (": " + detail if detail else ""))
        return True


def run(link, which: str, answer: Callable[[str], str] = fresh_input, steps: Optional[List[Step]] = None,
        out=None) -> int:
    from . import firmware
    out = out or firmware.ROOT / "diagnostics" / "exports"
    out.mkdir(parents=True, exist_ok=True)
    state = out / ("guide-%s.resume.json" % which)
    g = Guide(link, answer)
    g.stage = which
    imgs = firmware.image_candidates()
    g.image = firmware.read_image(imgs[0]) if imgs else None
    if (which == "van" if steps is None else not steps[0].offline) and not g.back(20.0):
        print("No device: %s" % link.last_error)
        return 2
    g.info = g.req("info").data if link.connected else {}
    if steps is None:
        steps = van_steps(g.info.get("boardRev", 1)) if which == "van" else board_steps(2 if which == "board2" else 1)
    start = resume(g, state, steps)
    path = g.report_path = out / ("guide-%s-%s.md" % (which, time.strftime("%Y%m%d-%H%M%S")))
    g.running = True
    i = start
    try:
        while i < len(steps):
            if not g.step(steps[i]):
                break
            i += 1
            state.write_text(json.dumps({"next": i, "key": key(steps[i]) if i < len(steps) else None,
                                         "results": g.results}))
    finally:
        g.running, g.left = False, len(steps) - i
        g.save()
    if i == len(steps):
        state.unlink(missing_ok=True)
    else:
        print("\nStopped. The next start resumes at %s %s." % key(steps[i]))
    print("\n%s Report: %s" % (g.verdict().replace("**", ""), path))
    return 0 if i == len(steps) and "Passed" in g.verdict() else 1


def key(st: Step) -> tuple:
    return (st.ref, st.title)


def resume(g: Guide, state, steps: List[Step]) -> int:
    if not state.exists():
        return 0
    try:
        saved = json.loads(state.read_text())
        i = int(saved["next"])
        if i >= len(steps) or key(steps[i]) != tuple(saved["key"]):
            raise ValueError("steps changed")
    except (ValueError, KeyError, TypeError) as e:
        print("Saved state not usable (%s): starting over." % e)
        return 0
    if g.prompt("Resume at step %d of %d, %s %s (%d results kept)? [Enter/n]"
                % (i + 1, len(steps), steps[i].ref, steps[i].title, len(saved["results"]))) == "n":
        return 0
    g.results = [tuple(r) for r in saved["results"]]
    return i
