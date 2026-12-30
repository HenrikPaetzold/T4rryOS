from __future__ import annotations

import collections
import csv
import datetime as dt
import pathlib
import time
from typing import Optional

from rich.table import Table
from rich.text import Text
from textual import on, work
from textual.worker import get_current_worker
from textual.app import App, ComposeResult
from textual.binding import Binding
from textual.containers import Grid, Horizontal, Vertical, VerticalScroll
from textual.screen import ModalScreen, Screen
from textual.widgets import (Button, DataTable, Footer, Input, Label, RichLog, Select,
                             Sparkline, Static, Switch, TabbedContent, TabPane)

from . import __version__, CODENAME, banner, firmware, protocol, texts, update, verdicts
from .client import DeviceError
from .link import Link

C_OK, C_WARN, C_BAD, C_INFO, C_DIM, C_ACC = "#2dd4aa", "#ffb347", "#ff5f56", "#7fb8ff", "#5d7a72", "#7fffd4"
LEVEL = {"ok": C_OK, "warn": C_WARN, "bad": C_BAD, "info": C_INFO, "step": C_ACC}
POLL_CMDS = {"status", "features", "info", "pin"}

FEATURE_TEXT = texts.FEATURE_TEXT


ABNORMAL_RESETS = {"watchdog", "crash", "stack overflow", "out of memory", "brownout"}


def reset_text(info: dict) -> str:
    reason = info.get("resetReason")
    if reason not in ABNORMAL_RESETS:
        return ""
    text = reason
    if reason == "watchdog":
        text += texts.RESET["silent"].format(task=info.get("resetTask") or texts.RESET["loopUnknown"])
    elif info.get("resetTask"):
        text += texts.RESET["inTask"].format(task=info["resetTask"])
    if info.get("faultPc"):
        text += texts.RESET["at"].format(pc=info["faultPc"])
    return text


def fmt(v, digits=1, unit="", none="-"):
    if v is None:
        return none
    if isinstance(v, bool):
        return "yes" if v else "no"
    if isinstance(v, float):
        return ("%." + str(digits) + "f%s") % (v, unit)
    return "%s%s" % (v, unit)


def local_time(unix: Optional[int]) -> str:
    if not unix:
        return "-"
    return dt.datetime.fromtimestamp(unix).strftime("%a %d.%m. %H:%M")


def laptop_time_zone():
    year = time.localtime().tm_year
    jan = time.localtime(time.mktime((year, 1, 15, 12, 0, 0, 0, 0, -1))).tm_gmtoff // 60
    jul = time.localtime(time.mktime((year, 7, 15, 12, 0, 0, 0, 0, -1))).tm_gmtoff // 60
    return min(jan, jul), jan != jul


def pattern(name: str) -> Text:
    out = Text()
    for p in protocol.CHIME_PATTERNS.get(name, ""):
        out.append("● " if p == "." else "▬▬ ", style="bold")
    return out


def bar(pct: Optional[float], width: int = 30) -> Text:
    if pct is None:
        return Text("░" * width, style=C_DIM)
    n = max(0, min(width, round(pct / 100 * width)))
    color = C_BAD if pct < 15 else C_WARN if pct < 30 else C_OK
    t = Text("█" * n, style=color)
    t.append("░" * (width - n), style=C_DIM)
    return t


def kv(table: Table, key: str, value, style: str = ""):
    table.add_row(Text(key, style=C_DIM), value if isinstance(value, Text) else Text(str(value), style=style))


def kv_table() -> Table:
    t = Table.grid(padding=(0, 2))
    t.add_column(no_wrap=True)
    t.add_column()
    return t


class Confirm(ModalScreen[bool]):

    def __init__(self, title: str, body: str, typed: Optional[str] = None, danger: bool = False):
        super().__init__()
        self.title_, self.body, self.typed, self.danger = title, body, typed, danger

    def compose(self) -> ComposeResult:
        with Vertical(classes="dialog" + (" danger" if self.danger else "")):
            yield Label(self.title_, classes="dialog-title")
            yield Static(self.body, classes="dialog-body")
            if self.typed:
                yield Input(placeholder="type %s to confirm" % self.typed, id="typed")
            with Horizontal(classes="dialog-buttons"):
                yield Button("Cancel", id="no")
                yield Button("Go ahead", id="yes", variant="error" if self.danger else "primary")

    @on(Button.Pressed, "#yes")
    def yes(self):
        if self.typed and self.query_one("#typed", Input).value.strip() != self.typed:
            self.notify(texts.MSG["typeToConfirm"].format(word=self.typed), severity="warning")
            return
        self.dismiss(True)

    @on(Button.Pressed, "#no")
    def no(self):
        self.dismiss(False)

    def key_escape(self):
        self.dismiss(False)


class MuteDialog(ModalScreen[Optional[str]]):
    def __init__(self, group: str):
        super().__init__()
        self.group = group

    def compose(self) -> ComposeResult:
        with Vertical(classes="dialog"):
            yield Label("Mute %s" % self.group, classes="dialog-title")
            yield Static(texts.HINT["mute"], classes="dialog-body")
            with Horizontal(classes="dialog-buttons"):
                for label, value in (("15 min", "15"), ("1 h", "60"), ("8 h", "480"), ("until restart", "boot")):
                    yield Button(label, id="m" + value)
            yield Input(placeholder="Minutes (1-1440)", id="minutes")
            with Horizontal(classes="dialog-buttons"):
                yield Button("Cancel", id="cancel")
                yield Button("Mute", id="custom", variant="primary")

    @on(Button.Pressed)
    def pressed(self, e: Button.Pressed):
        if e.button.id == "cancel":
            self.dismiss(None)
        elif e.button.id == "custom":
            v = self.query_one("#minutes", Input).value.strip()
            if v.isdigit() and 1 <= int(v) <= 1440:
                self.dismiss(v)
            else:
                self.notify(texts.MSG["muteMinutes"], severity="warning")
        elif e.button.id and e.button.id.startswith("m"):
            self.dismiss(e.button.id[1:])

    def key_escape(self):
        self.dismiss(None)


class TimingDialog(ModalScreen[Optional[dict]]):

    def __init__(self, group: str, current: dict):
        super().__init__()
        self.group, self.current = group, current

    def compose(self) -> ComposeResult:
        with Vertical(classes="dialog"):
            yield Label("Timings: %s" % self.group, classes="dialog-title")
            for key, (lo, hi, unit) in protocol.FEATURE_KEYS[self.group].items():
                value = self.current.get(key)
                yield Label("%s  (%g-%g %s)" % (key, lo, hi, unit))
                yield Input(value="" if value is None else str(value), id="k_" + key)
            with Horizontal(classes="dialog-buttons"):
                yield Button("Cancel", id="cancel")
                yield Button("Save", id="save", variant="primary")

    @on(Button.Pressed, "#cancel")
    def cancel(self):
        self.dismiss(None)

    @on(Button.Pressed, "#save")
    def save(self):
        out = {}
        for key in protocol.FEATURE_KEYS[self.group]:
            raw = self.query_one("#k_" + key, Input).value.strip()
            if not raw:
                continue
            try:
                v = int(raw)
            except ValueError:
                self.notify(texts.MSG["wholeNumber"].format(key=key), severity="warning")
                return
            if v != self.current.get(key):
                out[key] = v
        self.dismiss(out)

    def key_escape(self):
        self.dismiss(None)



class Splash(Screen):

    def __init__(self):
        super().__init__()
        # The boot worker may report before the screen is up.
        self.lines = []
        self.waiting = None               # a status line that updates in place
        self.ready = False
        self.t0 = time.monotonic()

    def compose(self) -> ComposeResult:
        with Vertical(id="splash"):
            yield Static(id="splash-banner")
            yield Static(id="splash-log")
            yield Static("", id="splash-hint")

    def on_mount(self):
        self.t0 = time.monotonic()
        self._draw(self.lines)
        self.set_interval(1 / 24, self.tick)

    def tick(self):
        now = time.monotonic()
        self.query_one("#splash-banner", Static).update(
            banner.render(now, min(1.0, (now - self.t0) / banner.WARMUP_S)))
        self.query_one("#splash-hint", Static).update(
            Text(verdicts.splash_hint(self.ready, self.waiting is not None, now), style=C_DIM))
        if not self.ready and self.waiting is not None:
            dots = "." * (int(now * 2) % 4)
            self._draw(self.lines + [Text("[ .. ] ", style="bold " + C_INFO) +
                                     Text(self.waiting + dots, style="#cfe8e0")])

    def add(self, level: str, text: str):
        tag = {"ok": "[ OK ]", "warn": "[WARN]", "bad": "[FAIL]", "info": "[ .. ]"}[level]
        line = Text(tag + " ", style="bold " + LEVEL[level])
        line.append(text, style="#cfe8e0")
        self.lines.append(line)
        self.waiting = None
        self._draw(self.lines)

    def wait_for(self, text: str):
        self.waiting = text

    def _draw(self, lines):
        if self.is_mounted:
            self.query_one("#splash-log", Static).update(Text("\n").join(lines))

    def finish(self):
        self.waiting = None
        self._draw(self.lines)
        self.ready = True

    def on_key(self, event):
        event.stop()
        if self.ready and event.key == "enter" and time.monotonic() - self.t0 > 0.5:
            self.app.pop_screen()


class Diag(App):
    CSS_PATH = "app.tcss"
    TITLE = "T4rry diagnostics"
    BINDINGS = [
        Binding("f1", "tab('overview')", "Overview"),
        Binding("f2", "tab('features')", "Features"),
        Binding("f3", "tab('control')", "Control"),
        Binding("f4", "tab('faults')", "Faults"),
        Binding("f5", "tab('firmware')", "Firmware"),
        Binding("f6", "tab('terminal')", "Terminal"),
        Binding("ctrl+r", "refresh", "Refresh"),
        Binding("ctrl+s", "scenario", "Demo scenario", show=False),
        Binding("ctrl+q", "quit", "Quit", priority=True),
    ]

    def __init__(self, port=None, demo=None, splash=True, allow_data_loss=False, virtual=None):
        super().__init__()
        self.link = Link(port=port, demo=demo, virtual=virtual,
                         on_event=lambda e: self.ui(self.add_event, e),
                         on_traffic=lambda d, l: self.ui(self.traffic, d, l),
                         on_state=lambda s: self.ui(self.link_state, s))
        self.show_splash = splash
        self.allow_data_loss = allow_data_loss
        self.status: dict = {}
        self.info: dict = {}
        self.features: list = []
        self.pin = ""                      # read back with "pin"
        self.hist_i = collections.deque(maxlen=120)
        self.hist_v = collections.deque(maxlen=120)
        self._polling = False
        self._req_cmd = collections.OrderedDict()
        self._last_status = 0.0
        self._last_features = 0.0
        self._prefilled = False
        self.updating = False
        self.splash: Optional[Splash] = None

    def ui(self, fn, *args):
        """From the reader or the UI thread."""
        try:
            self.call_from_thread(fn, *args)
        except RuntimeError:
            fn(*args)

    def compose(self) -> ComposeResult:
        with Horizontal(id="topbar"):
            yield Static(id="logo")
            yield Static(id="conn")
        with TabbedContent(id="tabs", initial="overview"):
            with TabPane("Overview", id="overview"):
                with Grid(id="grid"):
                    yield Static(id="battery", classes="panel")
                    yield Static(id="charge", classes="panel")
                    yield Static(id="verdicts", classes="panel")
                    yield Static(id="trip", classes="panel")
                    with Vertical(id="trends", classes="panel"):
                        yield Label("current, last 2 min", classes="spark-label", id="spark-i-label")
                        yield Sparkline([], id="spark-i")
                        yield Label("voltage, last 2 min", classes="spark-label", id="spark-v-label")
                        yield Sparkline([], id="spark-v")
                    yield RichLog(id="events", classes="panel", max_lines=300, markup=False, wrap=True,
                                  min_width=20)
            with TabPane("Features", id="features"):
                with Vertical():
                    yield DataTable(id="feature-table", cursor_type="row", zebra_stripes=True)
                    with Horizontal(classes="buttons"):
                        yield Button("On / off", id="f-toggle")
                        yield Button("Mute...", id="f-mute")
                        yield Button("Unmute", id="f-unmute")
                        yield Button("Timings...", id="f-edit")
                        yield Button("Unmute all", id="f-unmute-all")
                    yield Static(id="feature-help", classes="hint")
            with TabPane("Control", id="control"):
                with VerticalScroll():
                    yield Label("Trip", classes="section")
                    with Horizontal(classes="row"):
                        yield Input(placeholder="days (0 ends the trip)", id="trip-days", type="integer")
                        yield Button("Start trip", id="c-trip")
                        yield Button("End trip", id="c-trip-end")
                    with Horizontal(classes="row"):
                        yield Input(placeholder="new end, local: YYYY-MM-DD HH:MM", id="trip-at")
                        yield Button("Move end", id="c-trip-move")
                    yield Label("Settings", classes="section")
                    with Horizontal(classes="row", id="settings-row"):
                        for key, (lo, hi, unit) in protocol.SETTINGS_KEYS.items():
                            with Vertical(classes="field"):
                                yield Label("%s  %g-%g %s" % (key, lo, hi, unit))
                                yield Input(id="s-" + key)
                        yield Button("Apply", id="c-settings")
                    yield Label("PIN", classes="section", id="pin-label")
                    with Horizontal(classes="row"):
                        yield Input(placeholder="new PIN, 4-8 digits", id="pin")
                        yield Button("Set PIN", id="c-pin")
                        yield Button("Clear PIN", id="c-pin-clear")
                    yield Label("WiFi password (8-63 characters, no spaces; from the portal's next start)",
                                classes="section")
                    with Horizontal(classes="row"):
                        yield Input(placeholder="new WiFi password", id="wifi", password=True)
                        yield Button("Set WiFi password", id="c-wifi")
                        yield Button("Factory default", id="c-wifi-default")
                    yield Label("Clock and charge", classes="section")
                    with Horizontal(classes="row"):
                        yield Button("Set clock from this computer", id="c-time")
                        yield Button("Charge to 100 % once", id="c-full")
                        yield Button("Mark full and synced...", id="c-sync")
                    with Horizontal(classes="row"):
                        yield Input(placeholder="state of charge, %", id="soc")
                        yield Button("Set SoC (estimate)", id="c-soc")
                    yield Label("Portal and buzzer", classes="section")
                    with Horizontal(classes="row"):
                        yield Button("Portal on", id="c-portal-on")
                        yield Button("Portal off", id="c-portal-off")
                        yield Select([(n + "  " + protocol.CHIME_PATTERNS[n], n) for n in protocol.CHIMES],
                                     id="chime", prompt="chime", value="hello")
                        yield Button("Play", id="c-chime")
                        yield Button("Play all", id="c-chime-all")
                    yield Label("Device", classes="section")
                    with Horizontal(classes="row"):
                        yield Button("Restart (counter kept)", id="c-reboot")
                        yield Button("Factory reset...", id="c-reset", variant="error")
            with TabPane("Faults", id="faults"):
                with Vertical():
                    yield DataTable(id="log-table", zebra_stripes=True)
                    with Horizontal(classes="buttons"):
                        yield Button("Refresh", id="l-refresh")
                        yield Button("Export CSV", id="l-export")
                        yield Button("Export diagnostics", id="l-diag")
                        yield Button("Clear log...", id="l-clear", variant="error")
            with TabPane("Firmware", id="firmware"):
                with Horizontal():
                    with Vertical(id="fw-left"):
                        yield Static(id="fw-device", classes="panel")
                        yield Select([], id="fw-image", prompt="firmware image (.uf2)")
                        with Horizontal(classes="buttons"):
                            yield Button("Rescan", id="fw-rescan")
                            yield Button("Build (make build)", id="fw-build")
                            yield Button("Check", id="fw-check")
                            yield Button("Update...", id="fw-update", variant="primary")
                    # RichLog renders at least 78 columns otherwise.
                    yield RichLog(id="fw-log", classes="panel", markup=False, wrap=True, min_width=20)
            with TabPane("Terminal", id="terminal"):
                with Vertical():
                    yield RichLog(id="term", markup=False, wrap=True, max_lines=2000, min_width=20)
                    with Horizontal(classes="row"):
                        yield Input(placeholder="command, e.g. help, status, features   (plain text answers)",
                                    id="term-in")
                        yield Label("show polling", classes="switch-label")
                        yield Switch(value=False, id="term-polls")
        yield Footer()

    def on_mount(self):
        ft = self.query_one("#feature-table", DataTable)
        ft.add_columns("Group", "What", "Switch", "Mute", "Timings")
        lt = self.query_one("#log-table", DataTable)
        lt.add_columns("#", "Started (local)", "Category", "Group", "State", "Duration", "Temp start", "Temp end", "Boot")
        self.query_one("#feature-help", Static).update(Text(texts.HINT["features"], style=C_DIM))
        self.rescan_images()
        # Timers still fire while the app shuts down.
        self.logo_w = self.query_one("#logo", Static)
        self.conn_w = self.query_one("#conn", Static)
        self.set_interval(1 / 8, self.animate)
        self.set_interval(1.0, self.poll)
        if self.show_splash:
            self.splash = Splash()
            self.push_screen(self.splash)
        self.boot()

    def animate(self):
        if self.logo_w.is_attached:
            self.logo_w.update(banner.mini())

    def say(self, level: str, text: str):
        if self.splash is not None and self.splash.is_attached:
            self.splash.add(level, text)

    @work(thread=True, exclusive=True, group="boot")
    def boot(self):
        import platform
        import textual
        self.call_from_thread(self.say, "ok", texts.SAY["console"].format(
            version=__version__, codename=CODENAME, python=platform.python_version(), textual=textual.__version__))
        if self.link.virtual is not None:
            self.call_from_thread(self.say, "warn", texts.SAY["virtual"].format(
                port=self.link.port, scenario=self.link.fake.scenario))
        elif self.link.demo:
            self.call_from_thread(self.say, "warn", texts.SAY["demo"].format(scenario=self.link.fake.scenario))
        else:
            self.call_from_thread(self.say, "info", texts.SAY["searching"])
        worker = get_current_worker()
        told = False
        while not worker.is_cancelled:
            if self.link.connect():
                try:
                    info = self.link.request("info").data
                    s = self.link.request("status").data
                    break
                except DeviceError:
                    self.link.close()
            if not told:
                told = True
                self.call_from_thread(self.say, "bad", self.link.last_error)
                self.call_from_thread(self.wait_for, texts.SAY["waiting"])
            time.sleep(1.0)
        else:
            return
        self.info = info
        self.call_from_thread(self.say, "ok", texts.SAY["connected"].format(
            where=self.link.where, board=info.get("board", "")))
        self.call_from_thread(self.say, "ok", texts.SAY["firmware"].format(
            firmware=info.get("firmware"), codename=info.get("codename", "?"), built=info.get("built"), protocol=info.get("protocol")))
        if info.get("protocol") != protocol.PROTOCOL_VERSION:
            self.call_from_thread(self.say, "warn", texts.SAY["protocolMismatch"].format(
                device=info.get("protocol"), console=protocol.PROTOCOL_VERSION))
        self.call_from_thread(self.say, "ok", texts.SAY["soc"].format(
            soc=fmt(s.get("socPercent")), state=texts.SAY["synced" if s.get("synced") else "estimated"],
            charge=verdicts.charge_line(s)))
        self.call_from_thread(self.apply_status, s)
        self.call_from_thread(self.render_firmware_device)
        self.call_from_thread(self._splash_done)

    def _splash_done(self):
        if self.splash is not None and self.splash.is_attached:
            self.splash.finish()

    def wait_for(self, text: str):
        if self.splash is not None and self.splash.is_attached:
            self.splash.wait_for(text)

    def link_state(self, state: str):
        if state == "connected":
            self._prefilled = False
            self.refresh_all()
        self.render_conn()

    def render_conn(self):
        t = Text(justify="right")
        if self.link.connected:
            t.append("● ", style="bold " + C_OK)
            t.append(self.link.where + "  ", style="#cfe8e0")
            if self.info:
                t.append("T4rryOS %s  " % self.info.get("firmware", "?"), style=C_DIM)
            if self.status:
                up = int(self.status.get("uptimeS") or 0)
                t.append("up %dh%02dm  " % (up // 3600, up % 3600 // 60), style=C_DIM)
        else:
            t.append("● ", style="bold " + (C_WARN if self.updating else C_BAD))
            t.append(("updating" if self.updating else "searching") + "  ", style="#cfe8e0")
            if self.link.last_error and not self.updating:
                t.append(self.link.last_error[:40] + "  ", style=C_DIM)
        if self.link.demo:
            t.append("%s %s  " % ("VIRTUAL" if self.link.virtual is not None else "DEMO",
                                  self.link.fake.scenario), style="bold " + C_WARN)
        t.append(time.strftime("%H:%M:%S"), style=C_ACC)
        if self.conn_w.is_attached:
            self.conn_w.update(t)

    def poll(self):
        self.render_conn()
        if self._polling or self.updating or (self.splash is not None and self.splash.is_attached):
            return
        self._polling = True
        self.poll_worker()

    @work(thread=True, group="poll")
    def poll_worker(self):
        try:
            if not self.link.connected:
                self.link.connect()
                return
            now = time.monotonic()
            s = self.link.request("status").data
            self.call_from_thread(self.apply_status, s)
            if now - self._last_features > 5 or not self.features:
                self._last_features = now
                feats = self.link.request("features").items
                self.call_from_thread(self.apply_features, feats)
                pin = self.link.request("pin")
                if pin.ok:
                    self.call_from_thread(self.apply_pin, pin.get("pin", ""))
            if not self.info:
                self.info = self.link.request("info").data
                self.call_from_thread(self.render_firmware_device)
        except DeviceError:
            pass
        finally:
            self._polling = False

    def refresh_all(self):
        self._last_features = 0
        self.info = {}
        self.fetch_log()

    def action_refresh(self):
        self.refresh_all()
        self.poll()

    def action_tab(self, tab: str):
        # Focus in the old pane pulls TabbedContent back.
        self.set_focus(None)
        self.query_one("#tabs", TabbedContent).active = tab

    def action_scenario(self):
        if not self.link.demo:
            return
        import serve_page
        names = list(serve_page.SCENARIOS)
        i = names.index(self.link.fake.scenario) if self.link.fake.scenario in names else -1
        nxt = names[(i + 1) % len(names)]
        self.link.fake.set_scenario(nxt)
        self.notify(texts.MSG["scenario"].format(name=nxt, text=serve_page.SCENARIOS[nxt]))

    def apply_status(self, s: dict):
        self.status = s
        cur, volt = s.get("currentA"), s.get("busV")
        if cur is not None:
            self.hist_i.append(cur)
            self.query_one("#spark-i", Sparkline).data = list(self.hist_i)
        if volt is not None:
            self.hist_v.append(volt)
            self.query_one("#spark-v", Sparkline).data = list(self.hist_v)
        if self.hist_i:
            self.query_one("#spark-i-label", Label).update(
                "current, last 2 min   %+.1f .. %+.1f A" % (min(self.hist_i), max(self.hist_i)))
        if self.hist_v:
            self.query_one("#spark-v-label", Label).update(
                "voltage, last 2 min   %.2f .. %.2f V" % (min(self.hist_v), max(self.hist_v)))
        self.render_battery(s)
        self.render_charge(s)
        self.render_verdicts(s)
        self.render_trip(s)
        self.prefill(s)

    def render_battery(self, s):
        t = Text()
        t.append("BATTERY\n", style="bold " + C_DIM)
        pct = s.get("socPercent") if s.get("socValid") and not s.get("socUnknown") else None
        t.append(("%5.1f" % pct) if pct is not None else "  ---", style="bold " + C_ACC)
        t.append(" %   ", style=C_ACC)
        badge = ("SYNCED", C_OK) if s.get("synced") and not s.get("stale") else ("ESTIMATE", C_WARN)
        if s.get("socUnknown"):
            badge = ("UNKNOWN", C_WARN)
        if not s.get("socValid"):
            badge = ("NO SHUNT", C_DIM)
        t.append(" %s " % badge[0], style="bold #0b1210 on " + badge[1])
        t.append("\n")
        t.append_text(bar(pct))
        t.append("\n\n")
        g = kv_table()
        kv(g, "remaining", fmt(s.get("remainingAh"), 1, " Ah"))
        kv(g, "to reserve", "%s days" % fmt(s.get("daysLeft")))
        kv(g, "voltage", fmt(s.get("busV"), 2, " V"))
        cur = s.get("currentA")
        kv(g, "current", (fmt(cur, 2, " A") + ("  charging" if cur and cur > 0.05 else "  discharging"
                                              if cur and cur < -0.05 else "")) if cur is not None else "-")
        kv(g, "temperature", fmt(s.get("tempC"), 1, " °C") if s.get("tempValid") else Text("sensor not responding", style=C_BAD))
        panel = Table.grid()
        panel.add_row(t)
        panel.add_row(g)
        self.query_one("#battery", Static).update(panel)

    def render_charge(self, s):
        g = kv_table()
        enabled = s.get("chargeEnabled")
        kv(g, "output", Text("RELEASED" if enabled else "HELD", style="bold " + (C_OK if enabled else C_WARN)))
        kv(g, "", verdicts.charge_line(s))
        kv(g, "target", fmt(s.get("targetPercent"), 0, " %"))
        src, left = s.get("chargeSource", "none"), s.get("chargeLeftMin")
        kv(g, "charger", "%s, %d min left" % (src, left) if left else src)
        ign = s.get("ignitionOn")
        kv(g, "ignition", "sense not installed" if ign is None else ("on, %s" % fmt(s.get("starterV"), 2, " V") if ign else "off"))
        kv(g, "bypass", Text("closed: protection bypassed", style="bold " + C_WARN) if s.get("bypassClosed") else "open")
        kv(g, "reserve / storage", "%s / %s" % (fmt(s.get("reservePct"), 0, " %"), fmt(s.get("storagePct"), 0, " %")))
        kv(g, "BatteryProtect", "cutoff %s" % fmt(s.get("bpCutoffV"), 1, " V"))
        self._panel("#charge", "CHARGING", g)

    def render_verdicts(self, s):
        t = Text()
        for level, text in verdicts.verdicts(s):
            t.append("● " if level in ("ok", "bad", "warn") else "  ", style="bold " + LEVEL[level])
            t.append(text + "\n", style="#cfe8e0" if level != "info" else C_DIM)
        mutes = [f["feature"] for f in self.features if f.get("muted")]
        off = [f["feature"] for f in self.features
               if f.get("enabled") is False and f["feature"] not in ("quiet", "portal")]
        info = getattr(self, "info", None) or {}
        reset = reset_text(info)
        if reset:
            t.append("● ", style="bold " + C_WARN)
            t.append(texts.VERDICT["lastBoot"].format(reset=reset) + "\n")
        if mutes:
            t.append("● ", style="bold " + C_WARN)
            t.append(texts.VERDICT["muted"].format(groups=", ".join(mutes)) + "\n")
        if off:
            t.append("  " + texts.VERDICT["off"].format(groups=", ".join(off)) + "\n", style=C_DIM)
        self._panel("#verdicts", "VERDICTS", t)

    def render_trip(self, s):
        g = kv_table()
        days = s.get("tripDays") or 0
        kv(g, "trip", "%d days, %s left" % (days, fmt(s.get("tripDaysLeft"))) if days else "parked (storage target)")
        kv(g, "ends", local_time(s.get("tripEndUnix")) if days else "-")
        kv(g, "daily use", "%s Ah (%s, %s days)" % (fmt(s.get("dailyAh")), s.get("dailySource", "-"),
                                                   fmt(s.get("dailySamples"))))
        kv(g, "unseen loss", "%s ± %s %%/month (%s samples)" % (
            fmt(s.get("driftRate"), 1), fmt(s.get("driftSpread"), 1), fmt(s.get("driftSamples"))))
        kv(g, "charge efficiency", fmt(s.get("chargeEff"), 2, " %"))
        kv(g, "drift interval", fmt(s.get("driftDays"), 1, " days", none="none (opens at the next full sync)"))
        kv(g, "last full sync", local_time(s.get("lastSyncUnix")))
        clock = local_time(s.get("unixTime")) if s.get("clockValid") else Text("not set", style=C_WARN)
        kv(g, "device clock", clock)
        kv(g, "PIN", self.pin if self.pin else Text("not set", style=C_WARN))
        self._panel("#trip", "TRIP AND PLAN", g)

    def _panel(self, wid: str, title: str, body):
        p = Table.grid()
        p.add_row(Text(title, style="bold " + C_DIM))
        p.add_row(body)
        self.query_one(wid, Static).update(p)

    def add_event(self, e: dict):
        log = self.query_one("#events", RichLog)
        line = Text(time.strftime("%H:%M:%S "), style=C_DIM)
        kind = e.get("event")
        if kind == "chime":
            name = e.get("name", "?")
            muted = e.get("muted")
            line.append("♪ %-15s" % name, style=C_DIM if muted else ("bold " + C_BAD if name == "bypassCritical"
                                                                      else C_ACC))
            line.append_text(pattern(name))
            if muted:
                line.append(texts.EVENT["heldBack"], style=C_DIM)
            elif name in ("bypassCritical", "bypassSafe", "faultStanding"):
                self.notify(texts.MSG["chime"].format(name=name), severity="error" if name == "bypassCritical" else "warning", timeout=4)
        elif kind == "portal":
            line.append(texts.EVENT["portalOn"].format(ip=e.get("ip", "")) if e.get("up") else texts.EVENT["portalOff"],
                        style=C_INFO)
        elif kind == "boot":
            line.append(texts.EVENT["boot"].format(firmware=e.get("firmware")), style=C_INFO)
        elif kind == "pinCleared":
            line.append(texts.EVENT["pinCleared"], style=C_WARN)
        elif kind == "wifiDefault":
            line.append(texts.EVENT["wifiDefault"], style=C_WARN)
        else:
            line.append(str(e), style=C_DIM)
        log.write(line)

    def apply_features(self, items: list):
        self.features = items
        table = self.query_one("#feature-table", DataTable)
        row = table.cursor_row
        table.clear()
        for f in items:
            name = f.get("feature")
            en = f.get("enabled")
            sw = Text("-", style=C_DIM) if en is None else Text("ON", style="bold " + C_OK) if en else \
                Text("OFF", style="bold " + C_WARN)
            if name == "critical":
                sw = Text("ALWAYS", style="bold " + C_OK)
            elif en and f.get("ignitionSense") is False:
                sw = Text("ON, no effect: no ignition sense", style="bold " + C_WARN)
            if f.get("muted"):
                left = "until restart" if f.get("mutedUntil") == "boot" else "%d min" % ((f.get("mutedForS", 0) + 59) // 60)
                mute = Text("muted, " + left, style="bold " + C_WARN)
            elif name in protocol.MUTABLE_FEATURES:
                mute = Text("-", style=C_DIM)
            else:
                mute = Text("")
            timings = []
            for key, (_lo, _hi, unit) in protocol.FEATURE_KEYS.get(name, {}).items():
                v = f.get(key)
                if key.endswith("Hour") and v is not None:
                    timings.append("%s %02d:00" % ("from" if key.startswith("from") else "to", v))
                else:
                    timings.append("%s %s %s" % (key, v, unit))
            table.add_row(name, FEATURE_TEXT.get(name, ""), sw, mute, ", ".join(timings), key=name)
        if items:
            table.move_cursor(row=min(row, len(items) - 1))
        if self.status:
            self.render_verdicts(self.status)

    def apply_pin(self, pin: str):
        self.pin = pin
        self.query_one("#pin-label", Label).update("PIN: %s" % (pin or "not set"))
        if self.status:
            self.render_trip(self.status)

    def selected_feature(self) -> Optional[dict]:
        table = self.query_one("#feature-table", DataTable)
        if not self.features or table.cursor_row is None:
            return None
        return self.features[min(table.cursor_row, len(self.features) - 1)]

    @on(Button.Pressed, "#f-toggle")
    def f_toggle(self):
        f = self.selected_feature()
        if not f:
            return
        if f["feature"] == "critical":
            self.notify(texts.MSG["criticalNoOff"], severity="warning")
            return
        if f.get("enabled") is None:
            self.notify(texts.MSG["noSwitch"].format(group=f["feature"]), severity="warning")
            return
        on = not f["enabled"]
        self.send("feature %s %s" % (f["feature"], "on" if on else "off"),
                  texts.MSG["switched"].format(group=f["feature"], state="on" if on else "off"))

    @on(Button.Pressed, "#f-mute")
    def f_mute(self):
        f = self.selected_feature()
        if not f:
            return
        if f["feature"] not in protocol.MUTABLE_FEATURES:
            self.notify(texts.MSG["onlyMutable"], severity="warning")
            return

        def done(v):
            if v:
                how = texts.MSG["mutedUntilRestart"] if v == "boot" else texts.MSG["mutedFor"].format(min=v)
                self.send("mute %s %s" % (f["feature"], v), texts.MSG["muted"].format(group=f["feature"], how=how))
        self.push_screen(MuteDialog(f["feature"]), done)

    @on(Button.Pressed, "#f-unmute")
    def f_unmute(self):
        f = self.selected_feature()
        if f and f["feature"] in protocol.MUTABLE_FEATURES:
            self.send("unmute %s" % f["feature"], texts.MSG["unmuted"].format(group=f["feature"]))

    @on(Button.Pressed, "#f-edit")
    def f_edit(self):
        f = self.selected_feature()
        if not f:
            return
        if f["feature"] not in protocol.FEATURE_KEYS:
            self.notify(texts.MSG["noTimings"].format(group=f["feature"]), severity="warning")
            return

        def done(changes):
            for key, v in (changes or {}).items():
                self.send("feature %s %s %s" % (f["feature"], key, v),
                          texts.MSG["timingSet"].format(group=f["feature"], key=key, value=v))
        self.push_screen(TimingDialog(f["feature"], f), done)

    def prefill(self, s: dict):
        if self._prefilled:
            return
        self._prefilled = True
        for key in protocol.SETTINGS_KEYS:
            inp = self.query_one("#s-" + key, Input)
            if not inp.value and s.get(key) is not None:
                inp.value = "%g" % s[key]

    @work(thread=True, group="act")
    def send(self, command: str, label: Optional[str] = None, timeout: float = 4.0):
        try:
            r = self.link.request(command, timeout=timeout)
        except DeviceError as e:
            self.call_from_thread(self.notify, "'%s' not done: %s" % (protocol.masked(command), e),
                                  severity="error")
            return
        if r.ok:
            self.call_from_thread(self.notify, label or "'%s' done" % protocol.masked(command), timeout=3)
        else:
            self.call_from_thread(self.notify, "'%s' refused: %s" % (protocol.masked(command),
                                                                    protocol.explain(r.error)),
                                  severity="error")
        self._last_features = 0
        self.call_from_thread(self.poll)

    # confirm: a texts.CONFIRM key.
    SIMPLE = {
        "f-unmute-all": dict(cmd="unmute all", msg=texts.MSG["allUnmuted"]),
        "c-trip-end": dict(cmd="trip 0", msg=texts.MSG["tripEnded"]),
        "c-pin-clear": dict(cmd="pin clear", msg=texts.MSG["pinCleared"]),
        "c-wifi-default": dict(cmd="wifi default", msg=texts.MSG["wifiDefault"], confirm="wifiDefault"),
        "c-full": dict(cmd="full", msg=texts.MSG["full"]),
        "c-sync": dict(cmd="sync", msg=texts.MSG["synced"], confirm="sync"),
        "c-portal-on": dict(cmd="portal on", msg=texts.MSG["portalOn"]),
        "c-portal-off": dict(cmd="portal off", msg=texts.MSG["portalOff"]),
        "c-chime-all": dict(cmd="chime all", msg=texts.MSG["chimesAll"].format(n=len(protocol.CHIMES))),
        "c-reboot": dict(cmd="reboot", msg=texts.MSG["restarting"], confirm="reboot", timeout=20.0),
        "c-reset": dict(cmd="reset", msg=texts.MSG["factoryReset"], confirm="reset", typed="RESET", danger=True),
        "l-clear": dict(cmd="log clear", msg=texts.MSG["logCleared"], confirm="clearLog", danger=True, timeout=130.0),
    }

    @on(Button.Pressed)
    def simple(self, e: Button.Pressed):
        b = self.SIMPLE.get(e.button.id or "")
        if not b:
            return
        go = lambda: self.send(b["cmd"], b["msg"], timeout=b.get("timeout", 4.0))  # noqa: E731
        if "confirm" not in b:
            go()
            return
        self.push_screen(Confirm(*texts.CONFIRM[b["confirm"]], typed=b.get("typed"), danger=b.get("danger", False)),
                         lambda ok: ok and go())

    @on(Button.Pressed, "#c-trip")
    def c_trip(self):
        v = self.query_one("#trip-days", Input).value.strip()
        if v.isdigit():
            self.send("trip %s" % v, texts.MSG["tripStarted"].format(days=v) if v != "0" else texts.MSG["tripEnded"])

    @on(Button.Pressed, "#c-trip-move")
    def c_trip_move(self):
        raw = self.query_one("#trip-at", Input).value.strip()
        try:
            unix = int(time.mktime(time.strptime(raw, "%Y-%m-%d %H:%M")))
        except ValueError:
            self.notify(texts.MSG["tripEndFormat"], severity="warning")
            return
        self.send("trip end %d" % unix, texts.MSG["tripEndMoved"].format(end=raw))

    @on(Button.Pressed, "#c-settings")
    def c_settings(self):
        for key in protocol.SETTINGS_KEYS:
            raw = self.query_one("#s-" + key, Input).value.strip()
            if not raw:
                continue
            try:
                v = float(raw)
            except ValueError:
                self.notify(texts.MSG["number"].format(key=key), severity="warning")
                continue
            if self.status.get(key) is None or abs(self.status[key] - v) > 1e-6:
                self.send("set %s %g" % (key, v), texts.MSG["settingSet"].format(
                    key=key, value=v, unit=protocol.SETTINGS_KEYS[key][2].split(",")[0]))

    @on(Button.Pressed, "#c-pin")
    def c_pin(self):
        v = self.query_one("#pin", Input).value.strip()
        if v.isdigit() and 4 <= len(v) <= 8:
            self.send("pin %s" % v, texts.MSG["pinSet"].format(pin=v))
            self.query_one("#pin", Input).value = ""
        else:
            self.notify(texts.MSG["pinFormat"], severity="warning")

    @on(Button.Pressed, "#c-wifi")
    def c_wifi(self):
        v = self.query_one("#wifi", Input).value
        if 8 <= len(v) <= 63 and all(0x20 < ord(c) < 0x7F for c in v):
            self.send("wifi %s" % v, texts.MSG["wifiSet"])
            self.query_one("#wifi", Input).value = ""
        else:
            self.notify(texts.MSG["wifiFormat"], severity="warning")

    @on(Button.Pressed, "#c-time")
    def c_time(self):
        self.send("time %d" % int(time.time()), texts.MSG["clockSet"].format(time=time.strftime("%d.%m. %H:%M:%S")))
        winter, eu = laptop_time_zone()
        self.send("tz %d %s" % (winter, "eu" if eu else "fixed"),
                  texts.MSG["zoneSet"].format(offset=winter / 60, summer=texts.MSG["zoneSummer"] if eu else ""))

    @on(Button.Pressed, "#c-soc")
    def c_soc(self):
        v = self.query_one("#soc", Input).value.strip()
        self.send("soc %s" % v, texts.MSG["socSet"].format(soc=v))

    @on(Button.Pressed, "#c-chime")
    def c_chime(self):
        v = self.query_one("#chime", Select).value
        if isinstance(v, str):
            self.send("chime %s" % v, texts.MSG["chimePlayed"].format(name=v))

    @on(Button.Pressed, "#l-refresh")
    def l_refresh(self):
        self.fetch_log()

    @work(thread=True, exclusive=True, group="log")
    def fetch_log(self):
        try:
            items = self.link.request("log", timeout=10.0).items
        except DeviceError as e:
            self.call_from_thread(self.notify, "log: %s" % e, severity="error")
            return
        self.call_from_thread(self.apply_log, items)

    def apply_log(self, items: list):
        self.log_items = items
        t = self.query_one("#log-table", DataTable)
        t.clear()
        for r in reversed(items):
            state = Text("resolved", style=C_OK) if r.get("resolved") else Text("OPEN", style="bold " + C_WARN)
            t.add_row(str(r.get("id")), local_time(r.get("startUnix")) if r.get("startUnix") else "no clock",
                      r.get("category"), r.get("group", "-"), state, fmt(r.get("durationS"), unit=" s"),
                      fmt(r.get("tempStartC"), 1, " °C"), fmt(r.get("tempEndC"), 1, " °C"), str(r.get("bootId")))

    @on(Button.Pressed, "#l-export")
    def l_export(self):
        items = getattr(self, "log_items", [])
        out = firmware.ROOT / "diagnostics" / "exports"
        out.mkdir(parents=True, exist_ok=True)
        path = out / ("t4rry-log-%s.csv" % time.strftime("%Y%m%d-%H%M%S"))
        with path.open("w", newline="") as f:
            w = csv.writer(f)
            w.writerow(["id", "start_local", "category", "group", "resolved", "duration_s", "temp_start_c",
                        "temp_end_c", "boot"])
            for r in items:
                w.writerow([r.get("id"), local_time(r.get("startUnix")), r.get("category"), r.get("group"),
                            r.get("resolved"),
                            r.get("durationS"), r.get("tempStartC"), r.get("tempEndC"), r.get("bootId")])
        self.notify(texts.MSG["exported"].format(n=len(items), path=path))

    @on(Button.Pressed, "#l-diag")
    def l_diag(self):
        self.export_diag()

    @work(thread=True, exclusive=True, group="diag")
    def export_diag(self):
        from .export import write_diag
        try:
            path, n = write_diag(self.link)
        except Exception as e:  # noqa: BLE001
            self.call_from_thread(self.notify, "diag: %s" % e, severity="error")
            return
        self.call_from_thread(self.notify, texts.MSG["exported"].format(n=n, path=path))

    def render_firmware_device(self):
        i = self.info
        g = kv_table()
        kv(g, "running", i.get("firmware", "-"))
        kv(g, "board", "hardware%s" % i.get("boardRev", 1))
        kv(g, "codename", i.get("codename", "-"))
        kv(g, "built", i.get("built", "-"))
        kv(g, "protocol", "t4/%s" % i.get("protocol", "?"))
        kv(g, "layout", i.get("layout", "-"))
        kv(g, "filesystem", i.get("fsRegion", "-"))
        kv(g, "WiFi password", "own" if i.get("wifiCustom") else "factory default")
        kv(g, "shunt / ignition", "%s / %s" % (fmt(i.get("shuntInstalled")), fmt(i.get("ignSenseInstalled"))))
        kv(g, "free heap", fmt(i.get("freeHeap"), unit=" B"))
        reset = reset_text(i)
        kv(g, "last reset", Text(reset.upper(), style="bold " + C_WARN) if reset else i.get("resetReason", "-"))
        self._panel("#fw-device", "DEVICE", g)
        self.render_conn()

    def rescan_images(self):
        sel = self.query_one("#fw-image", Select)
        imgs = firmware.image_candidates()
        sel.set_options([("%s  %s" % (p.relative_to(firmware.ROOT) if p.is_relative_to(firmware.ROOT) else p,
                                      time.strftime("%d.%m. %H:%M", time.localtime(p.stat().st_mtime))), str(p))
                         for p in imgs])
        if imgs:
            sel.value = str(imgs[0])

    def fw_log(self, level: str, text: str):
        line = Text({"step": "▶ ", "ok": "✔ ", "warn": "! ", "bad": "✖ ", "info": "  "}.get(level, "  "),
                    style="bold " + LEVEL.get(level, C_DIM))
        line.append(text, style="bold " + C_ACC if level == "step" else "#cfe8e0")
        self.query_one("#fw-log", RichLog).write(line)

    def chosen_image(self) -> Optional[firmware.Image]:
        v = self.query_one("#fw-image", Select).value
        if not isinstance(v, str):
            self.notify(texts.MSG["noImage"], severity="warning")
            return None
        try:
            return firmware.read_image(v)
        except (OSError, firmware.ImageError) as e:
            self.notify(str(e), severity="error")
            return None

    @on(Button.Pressed, "#fw-rescan")
    def fw_rescan(self):
        self.rescan_images()

    @on(Button.Pressed, "#fw-build")
    def fw_build(self):
        why = firmware.can_build()
        if why:
            self.notify(texts.MSG["noBuild"].format(why=why), severity="error")
            return
        self.build_worker()

    @work(thread=True, exclusive=True, group="fw")
    def build_worker(self):
        self.call_from_thread(self.fw_log, "step", "Running make build")
        ok = firmware.build(lambda line: self.call_from_thread(self.fw_log, "info", line))
        self.call_from_thread(self.fw_log, "ok" if ok else "bad", "Build finished" if ok else "Build failed (see above)")
        self.call_from_thread(self.rescan_images)

    @on(Button.Pressed, "#fw-check")
    def fw_check(self):
        img = self.chosen_image()
        if img:
            self.check_worker(img)

    @work(thread=True, exclusive=True, group="fw")
    def check_worker(self, img):
        try:
            info = self.link.request("info").data
        except DeviceError:
            info = None
        chk = firmware.preflight(img, info)
        self.call_from_thread(self.fw_log, "step", "Checking %s" % img.path.name)
        for level, text in chk.lines:
            self.call_from_thread(self.fw_log, level, text)
        self.call_from_thread(self.fw_log, "ok" if chk.ok else "bad",
                              "Update possible: stored data carries over" if chk.ok
                              else "Update would be refused (see above)")

    @on(Button.Pressed, "#fw-update")
    def fw_update(self):
        img = self.chosen_image()
        if not img:
            return
        self.push_screen(Confirm(
            "Update the firmware to %s?" % (img.revision or "an untagged image"),
            "Image: %s\n\nChecked first: filesystem region and file formats. Then the device saves\n"
            "its counter, restarts into the bootloader, takes the image and restarts. The charge\n"
            "output is off for about 30 s. Keep the USB cable connected." % img.path.name),
            lambda ok: ok and self.update_worker(img))

    @work(thread=True, exclusive=True, group="fw")
    def update_worker(self, img):
        self.updating = True
        log = lambda level, text: self.call_from_thread(self.fw_log, level, text)  # noqa: E731
        try:
            result = update.run(
                img, request=lambda c: self.link.request(c, timeout=20.0 if c.startswith("reboot") else 4.0),
                reconnect=self.link.reconnect, bootloader=self.link.bootloader,
                flash_drive=lambda image, drive: self.link.flash_drive(image, drive, lambda t: log("info", t)),
                log=log, force=self.allow_data_loss)
        finally:
            self.updating = False
        self.info = {}
        self.call_from_thread(self.notify, result.summary, severity="information" if result.ok else "error",
                              timeout=8)

    def traffic(self, direction: str, line: str):
        if direction == ">":
            ident = line[1:].split(" ", 1)[0] if line.startswith("@") else None
            cmd = line.split(" ", 2)[1] if ident and " " in line else line.split(" ")[0]
            if ident:
                self._req_cmd[ident] = cmd
                while len(self._req_cmd) > 64:
                    self._req_cmd.popitem(last=False)
        else:
            ident = None
            if line.startswith("@"):
                ident = line[1:].split(" ", 1)[0].rstrip("+")
            cmd = self._req_cmd.get(ident) if ident else None
        if cmd in POLL_CMDS and ident and not self.query_one("#term-polls", Switch).value:
            return
        t = Text(time.strftime("%H:%M:%S "), style=C_DIM)
        if direction == ">":
            t.append("> " + protocol.masked(line), style="bold " + C_ACC)
        elif line.startswith("! "):
            t.append("< " + line, style=C_WARN)
        elif line.startswith("@"):
            t.append("< " + line, style="#cfe8e0" if '"ok":true' in line or "+" in line.split(" ")[0] else C_BAD)
        else:
            t.append("< " + line, style="#9fc9bf")
        self.query_one("#term", RichLog).write(t)

    @on(Input.Submitted, "#term-in")
    def term_submit(self, e: Input.Submitted):
        line = e.value.strip()
        e.input.value = ""
        if not line:
            return
        if not self.link.connected:
            self.notify(texts.MSG["noDevice"], severity="error")
            return
        try:
            self.link.device.send_text(line)
        except DeviceError as err:
            self.notify(str(err), severity="error")


def run(port=None, demo=None, splash=True, allow_data_loss=False, virtual=None):
    app = Diag(port=port, demo=demo, splash=splash, allow_data_loss=allow_data_loss, virtual=virtual)
    try:
        app.run()
    finally:
        app.link.shutdown()
