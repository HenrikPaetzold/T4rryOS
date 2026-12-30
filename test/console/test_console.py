"""The diagnostics console without its UI. Standard library only.

    python3 -B -m unittest discover -s test/console
"""

import contextlib
import io
import json
import pathlib
import struct
import sys
import tempfile
import time
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "diagnostics"))

from t4diag import firmware, protocol, update, verdicts  # noqa: E402
from t4diag.client import Device, DeviceError  # noqa: E402
from t4diag.fake import DEMO_LAYOUT, FakeDevice  # noqa: E402
import t4diag.fake as fake_module  # noqa: E402
from t4diag.link import Link  # noqa: E402
from t4diag.transport import DemoTransport  # noqa: E402


def demo_device(scenario="normal"):
    events, texts = [], []
    fake = FakeDevice(scenario)
    dev = Device(DemoTransport(fake), on_event=events.append, on_text=texts.append).start()
    return fake, dev, events, texts


class Protocol(unittest.TestCase):
    def test_lines_are_classified(self):
        self.assertEqual(protocol.parse_line('@7 {"ok":true}').kind, "reply")
        item = protocol.parse_line('@a1+ {"id":3}')
        self.assertEqual((item.kind, item.id, item.data), ("item", "a1", {"id": 3}))
        ev = protocol.parse_line('! {"event":"chime","name":"hello"}')
        self.assertEqual((ev.kind, ev.data["name"]), ("event", "hello"))
        for raw in ("hello world", "@7 not json", "@ {}", "! [1]", "@123456789 {}", "socPercent  62.4"):
            self.assertEqual(protocol.parse_line(raw).kind, "text", raw)

    def test_requests_are_framed_and_bounded(self):
        self.assertEqual(protocol.frame("z9", " status "), "@z9 status")
        with self.assertRaises(protocol.ProtocolError):
            protocol.frame("1", "x" * 100)
        with self.assertRaises(protocol.ProtocolError):
            protocol.frame("1", "status\ninfo")

    def test_ids_stay_short_and_valid(self):
        ids = protocol.id_sequence()
        seen = [next(ids) for _ in range(2000)]
        self.assertEqual(len(set(seen)), 2000)
        self.assertTrue(all(0 < len(i) <= protocol.ID_MAX and i.isalnum() for i in seen))

    def test_reply_splits_status_from_data(self):
        r = protocol.to_reply({"ok": False, "code": 409, "error": "not resting"}, [])
        self.assertEqual((r.ok, r.code, r.error, r.data), (False, 409, "not resting", {}))


class Splash(unittest.TestCase):
    def test_hint_blinks_enter_or_the_way_out(self):
        self.assertEqual(verdicts.splash_hint(True, False, 0.0), "enter")
        self.assertEqual(verdicts.splash_hint(False, True, 0.0), "wait, or ctrl+q to exit")
        self.assertEqual(verdicts.splash_hint(False, False, 0.0), "")        # still searching
        self.assertEqual(verdicts.splash_hint(False, True, 0.5), "")         # the dark half of the blink


class Client(unittest.TestCase):
    def setUp(self):
        self.fake, self.dev, self.events, self.texts = demo_device()

    def tearDown(self):
        self.dev.close()

    def test_status_has_the_portal_fields(self):
        s = self.dev.status()
        for key in ("socPercent", "busV", "chargeEnabled", "blockReason", "tripDays", "unixTime"):
            self.assertIn(key, s)

    def test_lists_come_as_items(self):
        feats = self.dev.features()
        self.assertEqual([f["feature"] for f in feats], protocol.FEATURES)
        self.assertEqual(len(self.dev.help()), len(protocol.COMMANDS))

    def test_refusals_come_back_or_raise(self):
        r = self.dev.request("feature critical off")
        self.assertEqual((r.ok, r.code), (False, 409))
        with self.assertRaises(DeviceError) as e:
            self.dev.request("bogus", check=True)
        self.assertEqual(e.exception.code, 404)

    def test_settings_round_trip(self):
        self.assertTrue(self.dev.request("set reservePct 25").ok)
        self.assertEqual(self.dev.status()["reservePct"], 25.0)
        self.assertTrue(self.dev.request("set reserve 99").ok)       # clamped like the firmware
        self.assertEqual(self.dev.status()["reservePct"], 40.0)
        self.assertFalse(self.dev.request("set colour 3").ok)
        self.dev.request("set reservePct 20")

    def test_features_switch_mute_and_time(self):
        self.assertTrue(self.dev.request("feature bypass off").ok)
        self.assertTrue(self.dev.request("feature bypass intervalMin 12").ok)
        self.assertFalse(self.dev.request("feature bypass intervalMin 0").ok)
        self.assertFalse(self.dev.request("feature bypass intervalMin 2.5").ok)
        self.assertTrue(self.dev.request("mute critical 30").ok)
        self.assertFalse(self.dev.request("mute portal 30").ok)
        feats = {f["feature"]: f for f in self.dev.features()}
        self.assertFalse(feats["bypass"]["enabled"])
        self.assertEqual(feats["bypass"]["intervalMin"], 12)
        self.assertTrue(feats["critical"]["muted"])
        self.assertGreater(feats["critical"]["mutedForS"], 29 * 60)
        self.assertTrue(self.dev.request("unmute all").ok)
        self.assertTrue(self.dev.request("feature bypass on").ok)

    def test_portal_follows_ignition(self):
        feats = {f["feature"]: f for f in self.dev.features()}
        self.assertTrue(feats["portal"]["enabled"])
        self.assertIn("ignitionSense", feats["portal"])
        self.assertTrue(self.dev.request("feature portal off").ok)
        self.assertFalse({f["feature"]: f for f in self.dev.features()}["portal"]["enabled"])
        self.assertTrue(self.dev.request("feature portal on").ok)

    def test_wifi_password(self):
        self.assertFalse(self.dev.info()["wifiCustom"])
        self.assertTrue(self.dev.request("wifi MyOwnPass1").ok)
        self.assertTrue(self.dev.info()["wifiCustom"])
        for bad in ("short", "x" * 64):
            r = self.dev.request("wifi " + bad)
            self.assertEqual((r.ok, r.error), (False, "bad wifi password"))
        self.assertTrue(self.dev.request("reset").ok)               # wipe, then a restart
        self.assertEqual(fake_module.serve_page.settings["wifiPass"], "")

    def test_pin_reads_back(self):
        self.assertTrue(self.dev.request("pin 4711").ok)
        r = self.dev.request("pin")
        self.assertEqual((r["pinSet"], r["pin"]), (True, "4711"))
        self.assertTrue(self.dev.request("pin clear").ok)
        self.assertEqual(self.dev.request("pin")["pin"], "")

    def test_secrets_are_masked_for_display(self):
        self.assertEqual(protocol.masked("@3 wifi MyOwnPass1"), "@3 wifi ********")
        self.assertEqual(protocol.masked("pin 1234"), "pin 1234")
        self.assertEqual(protocol.masked("@4 wifi default"), "@4 wifi default")
        self.assertEqual(protocol.masked("@5 status"), "@5 status")

    def test_events_arrive(self):
        self.assertTrue(self.dev.request("chime hello").ok)
        deadline = time.monotonic() + 2
        while not self.events and time.monotonic() < deadline:
            time.sleep(0.05)
        self.assertEqual(self.events[0], {"event": "chime", "name": "hello", "muted": False})

    def test_an_answer_survives_the_restart_right_after_it(self):
        r = self.dev.request("reboot")
        self.assertTrue(r.ok)
        self.assertEqual(r["counter"], "kept")


class TripChimes(unittest.TestCase):
    def setUp(self):
        import serve_page
        from t4diag import fake
        self.fake, self.page = fake, serve_page
        self.kept, self.facts = dict(serve_page.settings), dict(serve_page.facts)
        self.got, self.t = [], 1000.0
        self.dev = fake.FakeDevice("normal")
        self.dev.attach(lambda line: self.got.append(json.loads(line[2:])["muted"]))

    def tearDown(self):
        self.page.settings.update(self.kept)
        self.page.facts.update(self.facts)

    def minutes(self, n):
        from unittest import mock
        with mock.patch.object(self.fake.time, "monotonic", lambda: self.t):
            for _ in range(n):
                self.dev.tick()
                self.t += 60
        got, self.got = self.got, []
        return got

    def test_three_per_notice_half_an_hour_apart(self):
        self.dev.set_scenario("tripsoon")
        self.assertEqual(self.minutes(31), [False, False])
        self.assertEqual(self.minutes(300), [False])
        self.dev.set_scenario("tripover")
        self.assertEqual(self.minutes(300), [False] * 3)

    def test_back_on_and_unplug(self):
        self.dev.set_scenario("poweron")
        self.assertEqual(self.minutes(300), [False] * 3)
        self.dev.set_scenario("unplug")
        self.assertEqual(self.minutes(31), [False] * 2)
        self.page.answer_notice("unplugShore")
        self.assertEqual(self.minutes(300), [])

    def test_held_back_does_not_count_and_the_reserve_goes_on(self):
        self.dev.features["faultReminder"] = False
        self.dev.set_scenario("tripover")
        self.assertEqual(self.minutes(120), [True] * 4)
        self.dev.features["faultReminder"] = True
        self.assertEqual(self.minutes(300), [False] * 3)
        self.dev.set_scenario("reserve")
        self.assertEqual(self.minutes(300), [False] * 5)


class Images(unittest.TestCase):
    @staticmethod
    def uf2(program: bytes, base=0x10000000, layout=True, extra_absolute=True):
        blocks = []
        payload = program
        if layout:
            stamp = struct.pack(firmware.STAMP_FORMAT, b"T4LAYOUT", 0x43464732, 56, 96,
                                0x534F4334, 50, 0x4C4F4735, 28, 0x4D455432, 12,
                                0x44524331, 32, 0x44534D31, 3652)
            payload += b"\0" * 7 + stamp + b"T4REV:abc1234\0T4BOARD:2\0"
        chunks = [payload[i:i + 256] for i in range(0, len(payload), 256)]
        n = len(chunks) + (1 if extra_absolute else 0)
        if extra_absolute:
            blocks.append((0x10FFFF00, b"\xef" * 256, firmware.FAMILY_ABSOLUTE))
        for i, c in enumerate(chunks):
            blocks.append((base + i * 256, c.ljust(256, b"\0"), firmware.FAMILY_RP2350_ARM_S))
        out = b""
        for no, (addr, data, fam) in enumerate(blocks):
            head = struct.pack("<IIIIIIII", firmware.UF2_MAGIC0, firmware.UF2_MAGIC1, 0x2000,
                               addr, 256, no, n, fam)
            out += head + data + b"\0" * (476 - 256) + struct.pack("<I", firmware.UF2_MAGIC_END)
        return out

    def write(self, data):
        f = tempfile.NamedTemporaryFile(suffix=".uf2", delete=False)
        f.write(data)
        f.close()
        return pathlib.Path(f.name)

    def test_reads_range_stamp_and_revision(self):
        img = firmware.read_image(self.write(self.uf2(b"\x01" * 3000)))
        self.assertEqual(img.program[0], 0x10000000)
        self.assertEqual(img.layout, DEMO_LAYOUT)
        self.assertEqual(img.revision, "abc1234")
        self.assertEqual(img.board, 2)
        self.assertEqual(img.other_writes, [(0x10FFFF00, 0x11000000)])

    def test_rejects_non_uf2(self):
        with self.assertRaises(firmware.ImageError):
            firmware.read_image(self.write(b"x" * 100))

    def test_layout_losses_name_what_goes(self):
        self.assertEqual(firmware.layout_losses(DEMO_LAYOUT, DEMO_LAYOUT), [])
        other = DEMO_LAYOUT.replace("534f4334/50", "534f4335/54")
        losses = firmware.layout_losses(DEMO_LAYOUT, other)
        self.assertEqual(len(losses), 1)
        self.assertIn("/soc.bin", losses[0])
        bigger = DEMO_LAYOUT.replace("/56/96", "/60/96")
        self.assertIn("trip", firmware.layout_losses(DEMO_LAYOUT, bigger)[0])
        self.assertTrue(firmware.layout_losses(None, DEMO_LAYOUT))

    def test_preflight_refuses_what_would_lose_data(self):
        img = firmware.read_image(self.write(self.uf2(b"\x01" * 3000)))
        info = {"firmware": "old", "layout": DEMO_LAYOUT, "fsRegion": "102fe000-103fe000"}
        self.assertTrue(firmware.preflight(img, info).ok)
        self.assertFalse(firmware.preflight(img, dict(info, layout=DEMO_LAYOUT.replace("/56/", "/52/"))).ok)
        self.assertFalse(firmware.preflight(img, dict(info, fsRegion="10000800-10100000")).ok)
        self.assertFalse(firmware.preflight(img, None).ok)
        no_stamp = firmware.read_image(self.write(self.uf2(b"\x01" * 3000, layout=False)))
        self.assertFalse(firmware.preflight(no_stamp, info).ok)
        self.assertIsNone(no_stamp.board)

    def test_the_other_board_only_warns(self):
        img = firmware.read_image(self.write(self.uf2(b"\x01" * 3000)))
        info = {"firmware": "old", "layout": DEMO_LAYOUT, "fsRegion": "102fe000-103fe000"}
        for rev, want in ((None, 1), (1, 1), (2, 0)):
            check = firmware.preflight(img, info if rev is None else dict(info, boardRev=rev))
            self.assertTrue(check.ok)
            self.assertEqual(sum("hardware2" in t for _l, t in check.lines), want)

    def test_diag_change_warns_but_updates(self):
        img = firmware.read_image(self.write(self.uf2(b"\x01" * 3000)))
        old = DEMO_LAYOUT.replace("dsum=44534d31/3652", "dsum=44534d31/3000")
        check = firmware.preflight(img, {"firmware": "old", "layout": old, "fsRegion": "102fe000-103fe000"})
        self.assertTrue(check.ok)
        self.assertTrue(any(level == "warn" and "Diagnostic" in text for level, text in check.lines))
        no_diag = DEMO_LAYOUT.split(" diag=")[0]   # firmware without diagnostic records
        self.assertEqual(firmware.layout_warnings(no_diag, DEMO_LAYOUT), [])
        self.assertTrue(firmware.preflight(img, {"firmware": "old", "layout": no_diag,
                                                 "fsRegion": "102fe000-103fe000"}).ok)

    def test_the_real_build_if_there_is_one(self):
        built = ROOT / "flash" / "T4rryOS.uf2"
        if not built.exists():
            self.skipTest("no make build output")
        img = firmware.read_image(built)
        self.assertIsNotNone(img.layout)
        self.assertIsNotNone(img.revision)
        self.assertFalse(firmware.overlaps(img.program, (0x102FE000, 0x103FE000)))


class Update(unittest.TestCase):
    def test_demo_update_keeps_trip_and_counter(self):
        link = Link(demo="normal")
        self.assertTrue(link.connect())
        img = firmware.read_image(Images.write(Images(), Images.uf2(b"\x02" * 4000)))
        lines = []
        result = update.run(img, request=lambda c: link.request(c, timeout=10),
                            reconnect=link.reconnect, bootloader=link.bootloader,
                            flash_drive=lambda i, d: link.flash_drive(i, d, lambda t: None),
                            log=lambda level, text: lines.append((level, text)))
        self.assertTrue(result.ok, lines)
        self.assertEqual(link.request("info")["firmware"], "abc1234")
        self.assertIn(("ok", "Counter saved with the INA228 CHARGE register (handoff)"), lines)
        self.assertTrue(any(level == "ok" and text.startswith("Trip unchanged") for level, text in lines))
        self.assertFalse(any(level == "bad" for level, _ in lines), lines)
        link.close()

    def test_refused_update_changes_nothing(self):
        link = Link(demo="normal")
        self.assertTrue(link.connect())
        link.fake.layout = DEMO_LAYOUT.replace("/56/", "/52/")     # another layout
        img = firmware.read_image(Images.write(Images(), Images.uf2(b"\x02" * 4000)))
        result = update.run(img, request=lambda c: link.request(c), reconnect=link.reconnect,
                            bootloader=link.bootloader, flash_drive=lambda i, d: self.fail("flashed"),
                            log=lambda level, text: None)
        self.assertFalse(result.ok)
        self.assertIn("Update refused", result.summary)
        self.assertEqual(link.request("info")["firmware"], "demo")
        link.close()


def have_pty():
    import os
    return hasattr(os, "openpty")


def have_pyserial():
    try:
        import serial  # noqa: F401
        return True
    except ImportError:
        return False


@unittest.skipUnless(have_pty(), "no pseudo-terminals (Windows)")
class VirtualPortRaw(unittest.TestCase):
    """The wire format, without pyserial."""

    def setUp(self):
        import os
        import tty
        from t4diag.virtual import VirtualDevice
        self.vd = VirtualDevice("normal").start()
        self.fd = os.open(self.vd.port, os.O_RDWR | os.O_NOCTTY)
        tty.setraw(self.fd)

    def tearDown(self):
        import os
        os.close(self.fd)
        self.vd.stop()

    def exchange(self, line, until, timeout=3.0):
        import os
        import select
        os.write(self.fd, line.encode())
        buf, end = b"", time.monotonic() + timeout
        while time.monotonic() < end and until not in buf:
            r, _, _ = select.select([self.fd], [], [], 0.1)
            if r:
                buf += os.read(self.fd, 4096)
        return buf.decode()

    def test_framed_answer_over_the_wire(self):
        out = self.exchange("@q1 info\n", b"@q1 {")
        line = next(l for l in out.splitlines() if l.startswith("@q1 "))
        self.assertTrue(protocol.parse_line(line).data["ok"])

    def test_crlf_and_split_writes(self):
        import os
        os.write(self.fd, b"@q2 sta")
        time.sleep(0.15)
        out = self.exchange("tus\r\n", b"@q2 {")
        self.assertIn('"socPercent"', out)

    def test_human_mode_is_text(self):
        out = self.exchange("help\n", b"reset")
        self.assertIn("status ", out)
        self.assertNotIn("{", out.split("reset")[0])


@unittest.skipUnless(have_pty() and have_pyserial(), "needs a pty and pyserial")
class VirtualPortSerial(unittest.TestCase):

    def test_update_over_the_virtual_port(self):
        link = Link(virtual="normal")
        try:
            self.assertTrue(link.connect(), link.last_error)
            self.assertEqual(link.device.name, link.virtual.port)
            img = firmware.read_image(Images.write(Images(), Images.uf2(b"\x03" * 5000)))
            lines = []
            result = update.run(img, request=lambda c: link.request(c, timeout=10),
                                reconnect=link.reconnect, bootloader=link.bootloader,
                                flash_drive=lambda i, d: link.flash_drive(i, d, lambda t: lines.append(("info", t))),
                                log=lambda level, text: lines.append((level, text)))
            self.assertTrue(result.ok, lines)
            self.assertEqual(link.virtual.flashed, [("abc1234", DEMO_LAYOUT)])
            self.assertEqual(link.request("info")["firmware"], "abc1234")
            self.assertTrue(any(t.startswith("Trip unchanged") for _, t in lines), lines)
        finally:
            link.shutdown()

    def test_restart_drops_and_comes_back(self):
        link = Link(virtual="normal")
        try:
            self.assertTrue(link.connect())
            r = link.request("reboot", timeout=5)
            self.assertEqual(r["counter"], "kept")
            with self.assertRaises(DeviceError):
                link.request("status", timeout=1.0)       # silent while restarting
            self.assertTrue(link.reconnect(15))
            self.assertTrue(link.request("status").ok)
        finally:
            link.shutdown()


class Verdicts(unittest.TestCase):
    def test_all_good_only_without_warnings(self):
        base = {"socValid": True, "synced": True, "stale": False, "tempValid": True,
                "clockValid": True, "blockReason": "none"}
        self.assertEqual(verdicts.verdicts(base)[0], ("ok", "No faults"))
        crit = verdicts.verdicts(dict(base, chargeWhileCritical=True, bypassClosed=True))
        self.assertEqual(crit[0][0], "bad")
        self.assertFalse(any(l == "ok" for l, _ in crit))
        self.assertFalse(any("Bypass switch closed" in t for _, t in crit))
        self.assertEqual(verdicts.verdicts(dict(base, stale=True))[0][0], "warn")


class Buttons(unittest.TestCase):
    def test_simple_buttons_exist_and_send_known_commands(self):
        import re
        from t4diag import texts
        src = (ROOT / "diagnostics/t4diag/app.py").read_text()
        ids = set(re.findall(r'Button\("[^"]*", id="([\w-]+)"', src))
        table = src[src.index("SIMPLE = {"):src.index("    }", src.index("SIMPLE = {"))]
        rows = re.findall(r'"([\w-]+)": dict\(cmd="([^"]+)"[^\n]*?(?:confirm="(\w+)")?[^\n]*\),', table)
        self.assertGreater(len(rows), 10)
        for bid, cmd, confirm in rows:
            self.assertIn(bid, ids)
            self.assertIn(cmd.split()[0], protocol.COMMANDS)
            if confirm:
                self.assertIn(confirm, texts.CONFIRM)


class BenchRun(unittest.TestCase):
    def test_quick_checks_pass_on_the_demo_device(self):
        from t4diag.bench import Bench, FAIL
        link = Link(demo="normal")
        b = Bench(link, None)
        self.assertTrue(link.connect())
        try:
            b.t2_1()
            b.t2_2()
            b.t2_3()
            b.t2_16()
            b.t2_20()
        finally:
            link.shutdown()
        self.assertEqual([r for r in b.results if r[1] == FAIL], [])
        self.assertEqual([r[0] for r in b.results], ["T2.1", "T2.2", "T2.3", "T2.16", "T2.20"])

    def test_report_written_after_every_result(self):
        from t4diag.bench import Bench, PASS
        b = Bench(Link(demo="normal"), None)
        with tempfile.TemporaryDirectory() as d:
            b.report_path, b.running = pathlib.Path(d) / "bench.md", True
            b.note("T2.1", PASS, "first")
            text = b.report_path.read_text()
            self.assertIn("| T2.1 | pass | first |", text)
            self.assertIn("**Running:** 1 so far", text)
            b.running, b.left = False, 2
            b.save()
            self.assertIn("stopped with 2 steps left", b.report_path.read_text())

    def test_operator_steps_first_soak_last(self):
        from unittest import mock
        from t4diag import bench
        order = []
        names = [n for n in dir(bench.Bench) if n.startswith("t2_")]
        with contextlib.ExitStack() as st:
            for n in names:
                st.enter_context(mock.patch.object(bench.Bench, n, lambda self, *a, n=n: order.append(n)))
            st.enter_context(mock.patch.object(bench.Bench, "save", lambda self: None))
            st.enter_context(contextlib.redirect_stdout(io.StringIO()))
            link = Link(demo="normal")
            try:
                bench.run(link, None, False, 60, True, answer=lambda q: "y")
            finally:
                link.shutdown()
        asked = {"t2_7a", "t2_13"}
        last_ask = max(order.index(n) for n in asked)
        self.assertTrue(all(n in asked or i > last_ask for i, n in enumerate(order) if n != "t2_1"), order)
        self.assertEqual(order[-1], "t2_4")

    def test_fault_run_before_the_soak_portal_step_after(self):
        from unittest import mock
        from t4diag import bench, faults
        order = []
        with contextlib.ExitStack() as st:
            for n in [n for n in dir(bench.Bench) if n.startswith("t2_")]:
                st.enter_context(mock.patch.object(bench.Bench, n, lambda self, *a, n=n: order.append(n)))
            for n in ("run", "on_the_portal", "t3_10"):
                st.enter_context(mock.patch.object(faults.Faults, n, lambda self, n=n: order.append(n)))
            st.enter_context(mock.patch.object(bench.Bench, "save", lambda self: None))
            st.enter_context(contextlib.redirect_stdout(io.StringIO()))
            link = Link(demo="normal")
            try:
                bench.run(link, None, False, 60, True, answer=lambda q: "y", faults=object())
            finally:
                link.shutdown()
        self.assertEqual(order[-4:], ["run", "t2_4", "on_the_portal", "t3_10"])

    def test_yes_no_asks_again_until_y_or_n(self):
        from t4diag.bench import Bench
        answers = iter(["", "x", "Y"])
        b = Bench(Link(demo="normal"), None, answer=lambda q: next(answers))
        self.assertEqual(b.ask("  ok? [y/n]"), "y")
        b.answer = lambda q: ""
        self.assertEqual(b.ask("  Enter when ready (s skips)"), "")

    def test_guide_board_runs_the_long_steps_after_every_question(self):
        from t4diag.guide import board_steps
        steps = board_steps()
        refs = [st.ref for st in steps]
        start, faults = refs.index("#18"), refs.index("#51 #52 #56 #57")
        self.assertEqual(refs[start:faults + 1], ["#18", "T3.3 #46", "T3.47", "#51 #52 #56 #57"])
        for st in steps[start + 1:faults + 1]:
            self.assertFalse(st.do or st.ask or st.measure or st.setup, st.ref)

    def test_soak_shows_progress(self):
        import contextlib
        import io
        from t4diag.bench import Bench, PASS
        link = Link(demo="normal")
        b = Bench(link, None)
        self.assertTrue(link.connect())
        out = io.StringIO()
        try:
            with contextlib.redirect_stdout(out):
                b.t2_4(0.15, every_s=4.0)
        finally:
            link.shutdown()
        self.assertEqual(b.results[-1][:2], ("T2.4", PASS))
        self.assertGreaterEqual(out.getvalue().count("  T2.4: "), 2, out.getvalue())

    def test_soak_reopens_a_closed_port(self):
        import contextlib
        import io
        from t4diag.bench import Bench, FAIL
        link = Link(demo="normal")
        b = Bench(link, None)
        self.assertTrue(link.connect())
        req, calls = b.req, []

        def drop_once(cmd, timeout=5.0):
            calls.append(cmd)
            if calls.count("status") == 1:
                link.close()
            return req(cmd, timeout)
        b.req = drop_once
        try:
            with contextlib.redirect_stdout(io.StringIO()):
                b.t2_4(0.15, every_s=60.0)
        finally:
            link.shutdown()
        tid, result, detail = b.results[-1]
        self.assertEqual((tid, result), ("T2.4", FAIL))
        self.assertIn("1 unanswered", detail)
        self.assertIn("port reopened 1 times", detail)
        self.assertGreater(calls.count("status"), 1)


class NightRun(unittest.TestCase):
    def test_trend_fails_a_leak_and_passes_flat(self):
        from t4diag.night import Night, slope, FAIL, PASS
        self.assertAlmostEqual(slope([(0, 100), (1, 90), (2, 80)]), -10.0)
        for drop, want in ((0, PASS), (2000, FAIL)):            # bytes per hour
            n = Night.__new__(Night)
            n.results, n.restarts, n.missed, n.polls, n.portal_closed, n.http = [], 0, 0, 0, [], False
            n.samples = [{"h": m / 60, "heap": 300000 - drop * m / 60, "uptime": m * 60, "portal": True}
                         for m in range(12 * 60)]
            n.note = lambda tid, r, d, n=n: n.results.append((tid, r, d))
            n.judge(12)
            self.assertEqual(n.results[0][1], want, n.results[0])

    def test_running_log_against_the_demo_device(self):
        from t4diag.night import Night
        link = Link(demo="normal")
        n = Night(link, answer=lambda p: "s")
        self.assertTrue(link.connect())
        with tempfile.TemporaryDirectory() as d:
            n.trail = pathlib.Path(d) / "night.csv"
            try:
                n.run(0.001)
            finally:
                link.shutdown()
            events = [l.split(",")[1] for l in n.trail.read_text().splitlines()]
        self.assertEqual((events[0], events[-1]), ("sample", "end"), events)


class Picotool(unittest.TestCase):
    def test_arduino_picos_own_without_one_on_path(self):
        from unittest import mock
        with tempfile.TemporaryDirectory() as d:
            home = pathlib.Path(d)
            with mock.patch("shutil.which", return_value=None):
                self.assertIsNone(firmware.picotool(home))
                for v in ("2.1.0", "5.0.0-9576866"):
                    tool = home / ".arduino15/packages/rp2040/tools/pqt-picotool" / v / "picotool"
                    tool.parent.mkdir(parents=True)
                    tool.touch()
                self.assertTrue(firmware.picotool(home).endswith("5.0.0-9576866/picotool"))


class Upload(unittest.TestCase):

    def setUp(self):
        from unittest import mock
        sys.path.insert(0, str(ROOT / "tools"))
        import upload
        self.up, self.cli = upload, mock.Mock(returncode=0)
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.drive = pathlib.Path(tmp.name)
        (self.drive / "INFO_UF2.TXT").write_text("Board-ID: RP2350")
        self.ports, self.boot, self.copied = [], [], []

        def copy(image, drive, log):
            self.copied.append(drive)
            self.ports.append("/dev/cu.usbmodem1")

        for name, new in (("serial_ports", lambda: list(self.ports)),
                          ("boot_device", lambda: self.boot[0] if self.boot else None),
                          ("BACK_S", 0.1), ("print", lambda *a: None)):
            p = mock.patch.object(upload, name, new, create=name == "print")
            p.start()
            self.addCleanup(p.stop)
        for target, new in (("t4diag.firmware.read_image", mock.Mock()),
                            ("t4diag.firmware.copy_to_drive", copy),
                            ("subprocess.run", mock.Mock(return_value=self.cli))):
            p = mock.patch(target, new)
            p.start()
            self.addCleanup(p.stop)

    def test_the_boot_drive_is_enough(self):
        self.boot = [self.drive]
        self.up.check([])
        self.up.flash("fqbn", [])
        self.assertEqual(self.copied, [self.drive])

    def test_serial_goes_through_arduino_cli(self):
        self.ports = ["/dev/cu.usbmodem1"]
        self.up.flash("fqbn", self.ports)
        self.assertEqual(self.copied, [])

    def test_bootsel_pressed_during_the_build(self):
        self.cli.returncode, self.boot = 1, [self.drive]
        self.up.flash("fqbn", ["/dev/cu.usbmodem1"])
        self.assertEqual(self.copied, [self.drive])

    def test_no_pico_or_several_stop(self):
        for ports in ([], ["/dev/cu.usbmodem1", "/dev/cu.usbmodem2"]):
            with self.assertRaises(SystemExit):
                self.up.check(ports)


class FaultRows(unittest.TestCase):
    def test_flood_shows_progress(self):
        from t4diag.faults import Faults

        class B:
            left = [300, 200, 100, 0]
            def req(self, cmd, timeout=5.0):
                return {"logLeft": self.left.pop(0)}
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            Faults(B(), None, None).flood("T3.16", "logLeft", 400, 60, every_s=0.0)
        self.assertIn("T3.16: 100 of 400 written", out.getvalue())
        self.assertIn("T3.16: 300 of 400 written", out.getvalue())

    def test_portal_step_opens_the_portal_and_compares_the_csv(self):
        from unittest import mock
        from t4diag import faults as faults_module
        from t4diag.bench import Bench
        from t4diag.faults import Faults
        link = Link(demo="normal")
        sent, asked = [], []
        answers = iter(["", "", "y"])
        b = Bench(link, None, answer=lambda q: asked.append((q, list(sent))) or next(answers))
        req = b.req
        b.req = lambda cmd, timeout=5.0: sent.append(cmd) or req(cmd, timeout)
        self.assertTrue(link.connect())

        def csv(url, timeout):
            n = len(req("log", 15.0).items)
            return contextlib.closing(io.BytesIO(("head\n" + "row\n" * n).encode()))
        try:
            with mock.patch.object(faults_module.urllib.request, "urlopen", csv):
                Faults(b, None, None).on_the_portal()
        finally:
            link.shutdown()
        join = [s for q, s in asked if "WiFi" in q][0]
        self.assertIn("portal on", join)
        self.assertEqual([r[:2] for r in b.results], [("T3.16", "pass"), ("T3.28", "pass")])

    def test_portal_step_fails_when_entries_went_missing(self):
        from unittest import mock
        from t4diag import faults as faults_module
        from t4diag.bench import Bench
        from t4diag.faults import Faults
        link = Link(demo="normal")
        answers = iter(["", "", "y"])
        b = Bench(link, None, answer=lambda q: next(answers))
        self.assertTrue(link.connect())
        n = len(b.req("log", 15.0).items)

        def csv(url, timeout):
            return contextlib.closing(io.BytesIO(("head\n" + "row\n" * n).encode()))
        f = Faults(b, None, None)
        f.full = n + 63
        try:
            with mock.patch.object(faults_module.urllib.request, "urlopen", csv):
                f.on_the_portal()
        finally:
            link.shutdown()
        self.assertEqual(b.results[0][:2], ("T3.16", "FAIL"))
        self.assertIn("%d after the fault run" % (n + 63), b.results[0][2])

    def test_make_passes_absolute_files(self):
        import re
        # t4rry-diag starts in diagnostics/.
        make = (ROOT / "Makefile").read_text()
        for arg in re.findall(r"--(?:faults|image) (\S+)", make):
            self.assertTrue(arg.startswith("$(CURDIR)/"), arg)

    def test_every_row_exists_and_the_firmware_knows_each_fault(self):
        import re
        src = (ROOT / "diagnostics/t4diag/faults.py").read_text()
        plan = (ROOT / "documentation/test-plan.md").read_text()
        for tid in set(re.findall(r'"(T3\.\d+)"', src)):
            self.assertRegex(plan, r"\n\| %s \|" % re.escape(tid))
        fw = (ROOT / "t4rryos/src/tasks/Faults.cpp").read_text()
        for kind in re.findall(r'"fault (\w+)', src):
            self.assertIn('"%s"' % kind, fw)


class GuideSteps(unittest.TestCase):
    def test_every_step_names_rows_that_exist(self):
        import re
        from t4diag import guide
        plan = (ROOT / "documentation/test-plan.md").read_text()
        hw = (ROOT / "documentation/hardware.md").read_text()
        hw2 = (ROOT / "documentation/hardware2.md").read_text()
        power, new = (hw2.split("\n## %s" % h)[1].split("\n## ")[0]
                      for h in ("First power", "Tests of the new functions"))
        steps = [st for rev in (1, 2) for st in guide.board_steps(rev) + guide.van_steps(rev)]
        for st in steps:
            for ref in st.ref.split():
                if ref.startswith("#"):
                    self.assertRegex(hw, r"\n\| %s \|" % ref[1:], st.title)
                elif ref[0] in "PN":
                    self.assertRegex(power if ref[0] == "P" else new, r"\n\| %s \|" % ref[1:], st.title)
                else:
                    self.assertRegex(plan, r"\n\| %s \|" % re.escape(ref), st.title)

    def test_io_terminals(self):
        link = Link(demo="solar")
        try:
            link.connect()
            ports = link.request("io").items
            self.assertEqual([p["role"] for p in ports], ["charge_other", "voltage", "contact", "alarm"])
            readings = {r["key"]: r["text"] or r["value"] for r in link.request("readings").items}
            self.assertEqual((readings["PPV"], readings["CS"], readings["contact"]), (87, "Bulk", "an"))
            link.fake.set_scenario("normal")
            self.assertEqual(link.request("io").data["count"], 0)
            self.assertEqual(link.request("readings").data["count"], 0)
        finally:
            link.shutdown()

    def test_io_configuration(self):
        import config

        def load(text):
            with tempfile.TemporaryDirectory() as d:
                p = pathlib.Path(d) / "t4rryos.conf"
                p.write_text(text)
                return config.load(p)

        c = load("[board]\nversion = 2\n[io]\nio1 = charge_other\nio2 = voltage\n")
        self.assertIn("{IoRole::ChargeOther, IoRole::Voltage, IoRole::None, IoRole::None}", config.header(c, "x"))
        self.assertIn("SERIAL_ADAPTERS[SERIAL_PORTS] = {nullptr};", config.header(c, "x"))
        c = load("[board]\nversion = 2\n[adapters]\nvedirect1 = victron\n")
        self.assertIn("{&victronAdapter};", config.header(c, "x"))
        for bad in ("[adapters]\nvedirect1 = victron\n", "[board]\nversion = 2\n[adapters]\nvedirect1 = missing\n",
                    "[board]\nversion = 2\n[adapters]\nvedirect1 = ../victron\n", "[io]\nio1 = contact\n", "[board]\nversion = 2\n[io]\nio3 = voltage\n",
                    "[board]\nversion = 2\n[io]\nio1 = charge_engine\n", "[board]\nversion = 2\n[io]\nio1 = loads\n"):
            with self.assertRaises(ValueError):
                load(bad)

    def test_hardware2_steps_name_no_hardware1_part(self):
        from t4diag import guide
        for st in guide.board_steps(2) + guide.van_steps(2):
            text = " ".join([st.title, st.do, st.ask, st.measure.what if st.measure else ""])
            self.assertNotRegex(text, r"J1|pin [13]\b|EIN/AUS|module|1N5819", st.title)

    def test_a_step_runs_against_the_demo_device(self):
        from t4diag import guide
        from t4diag.bench import PASS
        link = Link(demo="normal")
        g = guide.Guide(link, answer=lambda p: "y" if "[y/n]" in p else "")
        self.assertTrue(link.connect())
        try:
            g.info = g.req("info").data
            st = next(s for s in guide.board_steps() if s.title == "Own WiFi password")
            g.step(st)
        finally:
            link.shutdown()
        self.assertEqual(g.results[-1][1], PASS)


class BoardGuide(unittest.TestCase):
    def test_offline_readings_compare_with_earlier_ones(self):
        from t4diag import guide
        steps = [s for s in guide.board_steps() if s.ref in ("#3", "#4")]
        answers = iter(["", "12", "", "20"])            # #4 reads 8 mA more than #3
        g = guide.Guide(Link(demo="normal"), answer=lambda p: next(answers))
        for st in steps:
            g.step(st)
        self.assertEqual([r[1] for r in g.results], ["pass", "FAIL"])

    def test_console_clear_against_the_demo_device(self):
        from t4diag import guide
        link = Link(demo="normal")
        g = guide.Guide(link, answer=lambda p: "")
        self.assertTrue(link.connect())
        try:
            g.t3_35()
        finally:
            link.shutdown()
        self.assertEqual(g.results[-1][1], "pass", g.results[-1])


class Commissioning(unittest.TestCase):
    def test_a_step_is_done_only_when_all_its_rows_passed(self):
        from t4diag import commissioning as cm
        steps = cm.steps()
        self.assertIn("T3.27", steps[56][1])
        lines = cm.tick([("T3.26", "pass", ""), ("T3.27", "FAIL", ""), ("T2.16", "pass", "")])
        self.assertTrue(any(l.startswith("| 1 | ✓") for l in lines))
        self.assertTrue(any(l.startswith("| 56 | ✗") for l in lines))
        part = cm.tick([("T3.24", "pass", "")])
        self.assertTrue(any(l.startswith("| 52 | open: T3.25") for l in part))
        board = cm.tick([], "board")
        self.assertTrue(any(l.startswith("| 2 | open") for l in board))
        self.assertFalse(any(l.startswith("| 22 |") for l in board))


class GuideRunner(unittest.TestCase):
    def test_measure_limits(self):
        from t4diag.guide import Measure
        m = Measure("meter", "A", 0.5, 1.5, field="currentA", pct=2)
        self.assertIsNone(m.judge(1.0, {"currentA": 1.01}))
        self.assertIn("device", m.judge(1.0, {"currentA": 1.05}))
        self.assertIn("outside", m.judge(2.0, {"currentA": 2.0}))
        self.assertIn("not reported", m.judge(1.0, {"currentA": None}))

    def test_stop_resume_and_skip_reason(self):
        import tempfile
        from t4diag import guide
        steps = [guide.Step("T2.1", "one", ask="ok?"), guide.Step("T2.2", "two", ask="ok?"),
                 guide.Step("T2.3", "three", do="act", measure=guide.Measure("v", "V", 1, 2))]
        with tempfile.TemporaryDirectory() as d:
            def go(answers):
                link = Link(demo="normal")
                it = iter(answers)
                try:
                    return guide.run(link, "board", answer=lambda p: next(it), steps=steps,
                                     out=pathlib.Path(d))
                finally:
                    link.shutdown()
            self.assertEqual(go(["", "y", "q"]), 1)
            self.assertTrue((pathlib.Path(d) / "guide-board.resume.json").exists())
            self.assertEqual(go(["", "", "y", "s", "probe missing"]), 1)   # resume; skip needs a reason
            self.assertFalse((pathlib.Path(d) / "guide-board.resume.json").exists())
            report = sorted(pathlib.Path(d).glob("guide-board-*.md"))[-1].read_text()
            self.assertIn("Not passed:** 0 failed, 1 skipped of 3", report)
            self.assertIn("probe missing", report)


if __name__ == "__main__":
    unittest.main()
