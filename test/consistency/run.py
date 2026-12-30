#!/usr/bin/env python3
"""Firmware, console, page, page-dev and manuals agree."""

import itertools
import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import serve_page  # noqa: E402

failures = []


def check(ok, what):
    if not ok:
        failures.append(what)


cases = []
for days, reserve, storage, manual, measured in itertools.product(
        [0, 1, 2, 3, 5, 10, 30], [5, 20, 40], [40, 55, 80], [0, 7.5, 30], [0, 9, 14]):
    cases.append(dict(days=days, reserve=reserve, storage=storage, manual=manual,
                      measured=measured, usable=1, force=0, since=2))
for days, usable, force, since in [(3, 0, 0, 2), (3, 1, 1, 2), (4, 1, 0, 14), (4, 1, 0, 13), (0, 1, 0, 14),
                                  (3, 1, 0, 14), (3, 1, 0, 16), (3, 1, 0, 17), (1, 1, 0, 17), (0, 1, 0, 17)]:
    cases.append(dict(days=days, reserve=20, storage=55, manual=0, measured=14,
                      usable=usable, force=force, since=since))

with tempfile.TemporaryDirectory() as tmp:
    exe = os.path.join(tmp, "target_cases")
    cxx = os.environ.get("CXX", "g++")
    subprocess.run([cxx, "-std=c++17", "-DT4_DEFAULTS", "-I" + str(ROOT / "test" / "fakes"),
                    str(ROOT / "test" / "consistency" / "target_cases.cpp"), "-o", exe], check=True)
    lines = "\n".join("%d %g %g %g %d %d %d %d" % (c["days"], c["reserve"], c["storage"], c["manual"],
                                                    c["measured"], c["usable"], c["force"], c["since"])
                      for c in cases)
    out = subprocess.run([exe], input=lines, capture_output=True, text=True, check=True).stdout.split("\n")
    for c, line in zip(cases, out):
        fw, daily, c["fwWhy"] = line.split()
        c["fw"], c["daily"] = float(fw), float(daily)

day = serve_page.DAY
for c in cases:
    serve_page.settings.update(tripDays=c["days"], tripEndUnix=0, reservePct=c["reserve"],
                               storagePct=c["storage"], manualDailyAh=c["manual"],
                               forceFull=bool(c["force"]))
    serve_page.clock.update(valid=True, offset=0)
    s = dict(socValid=True, synced=bool(c["usable"]), stale=not c["usable"], implausible=False,
             dailyAh=c["measured"] or 20.0, capacityAh=100.0,
             dailySource="measured" if c["measured"] else "fallback",
             lastSyncUnix=serve_page.now() - c["since"] * day)
    c["dev"] = serve_page.target_percent(s)
    c["devWhy"] = serve_page.full_reason(s)

for c in cases:
    tag = "days=%(days)s reserve=%(reserve)s storage=%(storage)s manual=%(manual)s measured=%(measured)s " \
          "usable=%(usable)s force=%(force)s since=%(since)s" % c
    check(abs(c["fw"] - c["dev"]) < 0.01, "page-dev %.2f != firmware %.2f  (%s)" % (c["dev"], c["fw"], tag))
    check(c["fwWhy"] == c["devWhy"], "page-dev %s != firmware %s  (%s)" % (c["devWhy"], c["fwWhy"], tag))

notice_now, notices = 1800000000, []
for days, left, clocked, on, shore in itertools.product(
        [0, 1, 2, 7], [None, -90000, -1, 0, 1, day - 1, day, day + 1, 5 * day], [True, False], [0, 1], [0, 1]):
    notices.append((days, 0 if left is None else notice_now + left, notice_now if clocked else 0, on, shore))
with tempfile.TemporaryDirectory() as tmp:
    exe = os.path.join(tmp, "notice_cases")
    subprocess.run([cxx, "-std=c++17", "-DT4_DEFAULTS", "-I" + str(ROOT / "test" / "fakes"),
                    str(ROOT / "test" / "consistency" / "notice_cases.cpp"), "-o", exe], check=True)
    fw_notices = subprocess.run([exe], input="\n".join("%d %d %d %d %d" % n for n in notices),
                                capture_output=True, text=True, check=True).stdout.split()
real_now = serve_page.now
seen = set()
for (d, end, t, on, shore), fw in zip(notices, fw_notices):
    serve_page.settings.update(tripDays=d, tripEndUnix=end)
    serve_page.facts.update(poweredOn=bool(on), unplugShore=bool(shore))
    serve_page.now = lambda t=t: t
    names = serve_page.standing_notices()
    for n in names:
        serve_page.answer_notice(n)
    seen.update(names)
    dev = "%s|%d|%d|%d%d" % (",".join(names), serve_page.settings["tripDays"], serve_page.settings["tripEndUnix"],
                             serve_page.facts["poweredOn"], serve_page.facts["unplugShore"])
    check(dev == fw, "notices: page-dev %s, firmware %s (days=%d end=%d now=%d on=%d shore=%d)"
          % (dev, fw, d, end, t, on, shore))
serve_page.now = real_now
serve_page.facts.update(poweredOn=False, unplugShore=False)
sources = re.findall(r'^  \{"(\w+)", feeds', (ROOT / "t4rryos/src/logic/ChargeSource.h").read_text(), re.M)
parking_src = (ROOT / "portal/js/texts.js").read_text().split("\n  parking: {")[1]
source_row = re.search(r"source: \{(.*?)\}", parking_src).group(1)
check(["none"] + re.findall(r"(\w+): ", source_row) == sources, "charge sources: firmware %s, texts.js %s" % (sources, source_row))
for amps, ign, bypass, other in itertools.product([None, 0.5, 9.0], [None, False, True], [False, True], [False, True]):
    got = serve_page.charge_source(dict(currentA=amps, ignitionOn=ign, bypassClosed=bypass), other)
    check(got in sources, "page-dev names an unknown charge source %s" % got)
notice_names = re.findall(r'\{"(\w+)"', (ROOT / "t4rryos/src/logic/Notices.h").read_text())
js_rows = (ROOT / "portal/js/notices.js").read_text()
js_rows = re.findall(r"^  (\w+): \{", js_rows[:js_rows.index("function noticeHtml")], re.M)
texts_src = (ROOT / "portal/js/texts.js").read_text()
texts_src = texts_src[texts_src.index("\n  notices: {"):]
text_rows = re.findall(r"^    (\w+): \{", texts_src[:texts_src.index("\n  },")], re.M)
check(len(fw_notices) == len(notices) and seen == set(notice_names), "notice cases miss one: only %s" % sorted(seen))
low_v = re.search(r"OCV_TRUST_LOW_V\s*= ([\d.]+)f", (ROOT / "t4rryos/src/Config.h").read_text()).group(1)
check("PARK_LOW_V = %s;" % low_v in (ROOT / "portal/js/notices.js").read_text(), "PARK_LOW_V is not OCV_TRUST_LOW_V")
for what, got in (("page-dev", list(serve_page.NOTICES)), ("notices.js", js_rows), ("texts.js", text_rows)):
    check(got == notice_names, "notices: firmware %s, %s %s" % (notice_names, what, got))

api_src = (ROOT / "t4rryos/src/api/Status.cpp").read_text()
handler = api_src[api_src.index("void writeStatus"):api_src.index("void writeInfo")]
# w.num("socPercent", ...), w.null("ignitionOn") ...
api = set(re.findall(r'\bw\.\w+\("(\w+)"', handler))
import settings_spec  # noqa: E402
SPECS = settings_spec.specs()
check(len(SPECS) == len(re.findall(r'^\s*\{"\w+", "\w+",', (ROOT / "t4rryos/src/Settings.h").read_text(), re.M)),
      "settings_spec.py does not parse every SETTING_SPECS row")
sys.path.insert(0, str(ROOT / "portal"))
import build as page_build  # noqa: E402
config = page_build.config
check((config.SRC / "DefaultConfig.h").read_text() == config.header(config.load(config.EXAMPLE), config.EXAMPLE.name),
      "DefaultConfig.h is stale: run `make config`")
check((ROOT / "portal/js/spec.js").read_text() == page_build.spec_js(), "portal/js/spec.js is stale: run `make page`")
if "SETTING_SPECS" in handler:
    api |= {sp["key"] for sp in SPECS}
dev = set(serve_page.status("normal").keys())
portal = set()
for f in (ROOT / "portal/js").glob("*.js"):
    portal |= set(re.findall(r"\bS\.(\w+)", f.read_text()))
portal |= set(re.findall(r"\bs\.(\w+)", (ROOT / "portal/js/status.js").read_text()))

check(dev == api, "page-dev fields differ from the firmware: only page-dev %s, only firmware %s"
      % (sorted(dev - api), sorted(api - dev)))
check(portal <= api, "portal reads fields the firmware does not send: %s" % sorted(portal - api))

sys.path.insert(0, str(ROOT / "diagnostics"))
from t4diag import protocol as console  # noqa: E402
from t4diag import CODENAME  # noqa: E402
check('T4_FW_CODENAME "%s"' % CODENAME in api_src, "console codename %s is not the firmware's" % CODENAME)
from t4diag.fake import FakeDevice  # noqa: E402

src = ROOT / "t4rryos/src/logic"
fw_cmds = re.findall(r'^\s*\{"(\w+)",', (src / "SerialProtocol.cpp").read_text(), re.M)
demo_cmds = sorted(n[4:] for n in dir(FakeDevice) if n.startswith("cmd_"))
check(fw_cmds == console.COMMANDS, "serial commands: firmware %s, console %s" % (fw_cmds, console.COMMANDS))
fw_help = {n: (a, s_, w == "true") for n, a, s_, w in re.findall(
    r'^\s*\{"(\w+)",\s*"([^"]*)",\s*"([^"]*)",\s*(true|false)\}', (src / "SerialProtocol.cpp").read_text(), re.M)}
check(fw_help == console.HELP, "help texts differ between firmware and console: %s"
      % sorted(k for k in set(fw_help) | set(console.HELP) if fw_help.get(k) != console.HELP.get(k)))
sc_src = (ROOT / "t4rryos/src/tasks/SerialCommands.cpp").read_text()
fw_handled = sorted(re.findall(r'^\s*\{"(\w+)", \w+, \w+\},', sc_src[sc_src.index("COMMANDS[] = {"):], re.M))
check(fw_handled == sorted(fw_cmds), "serial commands: table %s, handled %s" % (sorted(fw_cmds), fw_handled))
check(sorted(fw_cmds) == demo_cmds, "serial commands: firmware %s, demo device %s" % (sorted(fw_cmds), demo_cmds))

manual = (ROOT / "documentation/Serviceanleitung/Serviceanleitung.typ").read_text()
manual_cmds = re.findall(r'cmdrow\("(\w+)"', manual)
check(manual_cmds == fw_cmds, "Serviceanleitung command table: %s, firmware %s" % (manual_cmds, fw_cmds))

chime_src = (src / "ChimePattern.cpp").read_text()
fw_chimes = re.findall(r'"(\w+)"', chime_src[chime_src.index("kChimeNames[] = {"):chime_src.index("};", chime_src.index("kChimeNames[] = {"))])
check(fw_chimes == console.CHIMES, "chime names: firmware %s, console %s" % (fw_chimes, console.CHIMES))

feat_src = (src / "Features.cpp").read_text()
fw_feats = re.findall(r'"(\w+)"', feat_src[feat_src.index("kFeatureNames[] = {"):feat_src.index("};", feat_src.index("kFeatureNames[] = {"))])
check(fw_feats == console.FEATURES, "feature names: firmware %s, console %s" % (fw_feats, console.FEATURES))

roles_src = (src / "IoRoles.cpp").read_text()
fw_roles = re.findall(r'"(\w+)"', re.search(r"kIoRoleNames\[\] = \{(.*?)\}", roles_src, re.S).group(1))
enum_roles = re.search(r"enum class IoRole : uint8_t \{(.*?), Count", (src / "IoRoles.h").read_text(), re.S).group(1)
check(dict(zip(fw_roles, re.findall(r"\w+", enum_roles))) == config.IO_ROLES,
      "IO roles: firmware %s, tools/config.py %s" % (fw_roles, list(config.IO_ROLES)))
io_fields = re.findall(r'\bw\.\w+\("(\w+)"', api_src[api_src.index("void writeIo("):api_src.index("void writeStatus")])
check(io_fields == list(serve_page.io_ports("solar")[0]), "io fields: firmware %s, demo %s"
      % (io_fields, list(serve_page.io_ports("solar")[0])))

readings_src = (ROOT / "t4rryos/src/api/Readings.cpp").read_text()
demo_readings = serve_page.readings("solar")
fields = list(dict.fromkeys(re.findall(r'\bw\.\w+\("(\w+)"', readings_src)))
check(fields == list(demo_readings[0]), "readings fields: firmware %s, demo %s" % (fields, list(demo_readings[0])))
victron = {(k, l, u, int(d)) for k, l, u, d in re.findall(
    r'\{"(\w+)", "([^"]+)", "([^"]*)", (\d), \w+\}', (ROOT / "t4rryos/src/adapters/victron.cpp").read_text())}
for r in demo_readings:
    if r["port"] == "vedirect1":
        check((r["key"], r["label"], r["unit"], r["decimals"]) in victron, "demo reading %s is not victron.cpp's" % r["key"])

fw_ranges = {}
for group, key, lo, hi in re.findall(r'g == Feature::(\w+) && sameName\(key, "(\w+)"\)\) \{\s*if \(!\(err = whole\(value, (\d+), (\d+)', feat_src):
    fw_ranges[(group.lower(), key)] = (int(lo), int(hi))
console_ranges = {(g, k): (lo, hi) for g, keys in console.FEATURE_KEYS.items() for k, (lo, hi, _u) in keys.items()}
check(fw_ranges == console_ranges, "feature timings: firmware %s, console %s" % (fw_ranges, console_ranges))

fw_set = {sp["key"]: (0 if sp["zeroOff"] else sp["lo"], sp["hi"]) for sp in SPECS}
console_set = {k: (lo, hi) for k, (lo, hi, _u) in console.SETTINGS_KEYS.items()}
check(fw_set == console_set, "setting ranges: firmware %s, console %s" % (fw_set, console_set))

from t4diag import fake as demo  # noqa: E402
info_src = api_src[api_src.index("void writeInfo"):]
fw_info = set(re.findall(r'\bw\.\w+\("(\w+)"', info_src))
demo_src = (ROOT / "diagnostics/t4diag/fake.py").read_text()
demo_info_call = demo_src[demo_src.index("def cmd_info"):demo_src.index("def cmd_status")]
demo_info = set(re.findall(r"(\w+)=", demo_info_call)) - {"ident"}
check(fw_info == demo_info, "info fields: firmware %s, demo device %s" % (sorted(fw_info), sorted(demo_info)))
fw_switches = sorted(g.lower() for g in re.findall(r'case Feature::(\w+):\s+w\.boolean\("enabled"', feat_src))
demo_switches = sorted(list(demo.SWITCH) + ["critical", "firmware"])   # mute only
check(fw_switches == demo_switches, "feature switches: firmware %s, demo device %s" % (fw_switches, demo_switches))
manual_groups = re.findall(r'^\s*`(\w+)`, \[', manual[manual.index("Pieps-Gruppen"):manual.index("#sec[Steuern")], re.M)
check(manual_groups == fw_feats, "Serviceanleitung feature table: %s, firmware %s" % (manual_groups, fw_feats))

diag_hdr = (src / "DiagCode.h").read_text()
diag_enum = diag_hdr[diag_hdr.index("enum class DiagCode"):diag_hdr.index("};", diag_hdr.index("enum class DiagCode"))]
diag_num = {n: int(v) for n, v in re.findall(r"^\s*(\w+)\s*=\s*(\d+),", diag_enum, re.M)}
sev = {"I": "info", "W": "warn", "F": "fault"}
fw_diag = [(diag_num[e], n, sev[s_], a, b) for e, n, s_, a, b in re.findall(
    r'\{DiagCode::(\w+),\s*"(\w+)",\s*([IWF]),\s*"([^"]*)",\s*"([^"]*)"\}', (src / "DiagCode.cpp").read_text())]
check(sorted(c for c, *_ in fw_diag) == sorted(diag_num.values()),
      "DIAG_CODES rows and DiagCode values differ: %s"
      % sorted(set(diag_num.values()) ^ set(c for c, *_ in fw_diag)))
doc = (ROOT / "documentation/documentation.md").read_text()
doc_diag = [(int(c), n, s_, a, b) for c, n, s_, a, b in re.findall(
    r"^\| (\d{3}) \| `(\w+)` \| (\w+) \| ([^|]*) \| ([^|]*) \|$", doc, re.M)]
check(doc_diag == fw_diag, "documentation.md diagnostic codes differ from DIAG_CODES: %s"
      % sorted(set(doc_diag) ^ set(fw_diag)))

# CHARGE is the counter: never reset the INA228.
fw_all = "\n".join(p.read_text() for p in (ROOT / "t4rryos").rglob("*.[ch]*")
                   if p.name != "PageAsset.h")
for pattern, what in [(r"\bina\.reset\s*\(", "ina.reset()"), (r"setAccumulation\s*\(", "setAccumulation()"),
                      (r"INA228_CFG_RST", "a CONFIG reset bit"), (r"beginTransmission\(\s*0(x0+)?\s*\)", "an I2C general call")]:
    check(not re.search(pattern, fw_all), "firmware resets the INA228: %s" % what)

log_src = (ROOT / "t4rryos/src/tasks/EventLog.cpp").read_text()
fw_cats = re.findall(r'case EventCategory::\w+:\s+return "([A-Z ]+)";', log_src)
texts_js = ROOT / "portal/js/texts.js"
T = json.loads(subprocess.run(
    ["node", "-e", "const vm=require('vm');const c={document:{querySelectorAll:()=>[]}};vm.createContext(c);"
     "vm.runInContext(require('fs').readFileSync(process.argv[1],'utf8')+';this.T=T',c);"
     "process.stdout.write(JSON.stringify(c.T))", str(texts_js)],
    check=True, capture_output=True, text=True).stdout)


def t_path(path):
    node = T
    for k in path.split("."):
        if not isinstance(node, dict) or k not in node:
            return None
        node = node[k]
    return node


page_dir = ROOT / "portal"
used = set(re.findall(r'data-th?="([\w.]+)"', (page_dir / "index.html").read_text()))
for f in (page_dir / "js").glob("*.js"):
    if f.name != "texts.js":
        used |= set(re.findall(r'\bT\.([A-Za-z]\w*(?:\.[A-Za-z]\w*)*)', f.read_text()))
used |= set(re.findall(r'\bT\.([A-Za-z]\w*(?:\.[A-Za-z]\w*)*)', (page_dir / "index.html").read_text()))
missing = sorted(p for p in used if t_path(p) is None)
check(not missing, "page texts used but not in texts.js: %s" % missing)

api_errors = set(re.findall(r'respondFail\(server, \d+, "([^"]+)"\)', api_handlers := (ROOT / "t4rryos/src/portal/Api.cpp").read_text()))
api_errors |= {"bad wifi password", "no reading", "no shunt fitted", "not full", "not resting", "out of range"}  # via actions
check(api_errors <= set(T["err"]), "error codes without German text: %s" % sorted(api_errors - set(T["err"])))

portal_cats = set(T["log"]["cat"]) - {"SOC UNSYNC"}
check(set(fw_cats) == portal_cats, "log categories: firmware %s, portal %s" % (sorted(fw_cats), sorted(portal_cats)))
eg_src = (ROOT / "t4rryos/src/logic/EventCategory.h").read_text()
cat_names = dict(re.findall(r'case EventCategory::(\w+):\s+return "([A-Z ]+)";', log_src))
fw_groups = {}
for block, grp in re.findall(r'((?:\s*case EventCategory::\w+:)+)\s*return "(\w+)";',
                             eg_src[eg_src.index("categoryGroup"):]):
    for enum in re.findall(r'EventCategory::(\w+)', block):
        fw_groups[cat_names[enum]] = grp
fw_groups = {c: fw_groups.get(c, "battery") for c in fw_cats}
dev_groups = {c: serve_page.group_of(c) for c in fw_cats}
check(fw_groups == dev_groups, "log groups: firmware %s, page-dev %s" % (fw_groups, dev_groups))
crit_block = eg_src[eg_src.index("isCriticalEvent"):eg_src.index("return true;", eg_src.index("isCriticalEvent"))]
fw_crit = {cat_names[e] for e in re.findall(r'EventCategory::(\w+)', crit_block)}
check(fw_crit == serve_page.CRITICAL, "critical categories: firmware %s, page-dev %s"
      % (sorted(fw_crit), sorted(serve_page.CRITICAL)))
fault_table = manual[manual.index("#sec[Fehlerspeicher (F4)]"):manual.index("#sec[Firmware aktualisieren")]
manual_cats = re.findall(r'^\s*`([A-Z ]+)`, \[', fault_table, re.M)
check(manual_cats == fw_cats, "Serviceanleitung fault table: %s, firmware %s" % (manual_cats, fw_cats))

# noqa: E402
import importlib.util  # noqa: E402
_spec = importlib.util.spec_from_file_location("repo_doctor", ROOT / "tools" / "doctor.py")
doctor = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(doctor)
ci = (ROOT / ".github/workflows/ci.yml").read_text()
ci_core = re.search(r"^\s*CORE: (\S+)$", ci, re.M).group(1)
ci_libs = re.search(r"^\s*LIBS: (.+)$", ci, re.M).group(1).split()
ci_index = re.search(r"^\s*INDEX: (\S+)$", ci, re.M).group(1)
check(ci_core == "%s@%s" % doctor.CORE, "core: ci.yml %s, tools/doctor.py %s@%s" % ((ci_core,) + doctor.CORE))
check(ci_libs == ["%s@%s" % l for l in doctor.LIBS], "libraries: ci.yml %s, tools/doctor.py %s" % (ci_libs, doctor.LIBS))
check(ci_index == doctor.CORE_INDEX, "core index URL differs between ci.yml and tools/doctor.py")

# noqa: E402
import csv  # noqa: E402
bom_refs = set()
with open(ROOT / "hardware/hardware1/pcb/BOM.csv") as f:
    for row in csv.DictReader(f):
        bom_refs |= {r.strip() for r in row["Reference"].split(",")}
with tempfile.TemporaryDirectory() as tmp:
    out = pathlib.Path(tmp) / "joints.md"
    subprocess.run([sys.executable, "-B", str(ROOT / "tools/joints.py"), str(out)],
                   check=True, capture_output=True)
    joint_refs = set(re.findall(r"^## (\S+) ·", out.read_text(), re.M))
want = bom_refs - {"J_INA1", "J_RTC1", "TP1", "TP2"}
check(joint_refs == want, "make joints: missing %s, extra %s"
      % (sorted(want - joint_refs), sorted(joint_refs - want)))

check((ROOT / "portal/css/logo-times.css").read_text() == serve_page.build.logo().page_files()["css/logo-times.css"],
      "css/logo-times.css is stale: run `make page`")

if failures:
    print("\n".join(failures[:20]))
    sys.exit("%d mismatches" % len(failures))
print("charge target agrees in %d cases; %d status fields match" % (len(cases), len(api)))
print("serial protocol: %d commands, %d chimes, %d feature groups, %d timings agree"
      % (len(fw_cmds), len(fw_chimes), len(fw_feats), len(fw_ranges)))
print("doctor pins match CI: %s, %d libraries; nothing resets the INA228" % (ci_core, len(ci_libs)))
print("%d diagnostic codes agree with documentation.md" % len(fw_diag))
