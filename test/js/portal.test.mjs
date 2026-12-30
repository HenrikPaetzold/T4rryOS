import test from "node:test";
import assert from "node:assert/strict";
import { loadPortal, status } from "./portal.mjs";

// "label: value (dot)"
function info(p) {
  p.run("infoOpen = true; drawInfo()");
  const html = p.el("info").innerHTML;
  return [...html.matchAll(/<div class="ir[^"]*">(?:<i class="(\w*)"><\/i>)?<span>([^<]*)<\/span><b>([^<]*)<\/b>/g)]
    .map((m) => `${m[2]}: ${m[3]} (${m[1] || "ohne"})`);
}

async function online(p, over) {
  await p.respond("/api/status", status(over));
}

test("numbers use a decimal comma, the device gets a point", () => {
  const p = loadPortal();
  assert.equal(p.run('fmt(13.237, 2, "V")'), "13,24 V");
  assert.equal(p.run('fmt(null, 1, "A")'), "-- A");
  p.el("bpCutoffV").value = "11,9";
  assert.equal(p.run('val("bpCutoffV")'), "11.9");
});

test("durations and day words", () => {
  const p = loadPortal();
  assert.equal(p.run("dayWord(1)"), "1 Tag");
  assert.equal(p.run("dayWord(3)"), "3 Tage");
  assert.equal(p.run("span(42)"), "42 s");
  assert.equal(p.run("span(3 * 3600 + 120)"), "3 Std 2 Min");
});

test("big number, days left and the charge pill", async () => {
  const p = loadPortal();
  await online(p);
  assert.equal(p.el("days").firstChild.textContent, "reicht noch ~2 Tage");
  assert.equal(p.el("state").textContent, "Laden freigegeben · kein Ladestrom");
  assert.ok(!p.el("state").className.includes("charging"));

  p.run("tick()");
  await online(p, { currentA: 18.6, daysLeft: 0 });
  assert.equal(p.el("state").textContent, "Laden freigegeben · lädt");
  assert.ok(p.el("state").className.includes("charging"));
  assert.equal(p.el("days").firstChild.textContent, "reicht noch < 1 Tag");
  assert.equal(p.el("ampL").textContent, "Laden");

  p.run("tick()");
  await online(p, { blockReason: "cold", tempC: 3.1, currentA: 0 });
  assert.equal(p.el("state").textContent, "Laden pausiert: zu kalt");
  assert.equal(p.el("state").className.trim(), "pill cold");

  p.run("tick()");
  await online(p, { currentA: null, socValid: false });
  assert.equal(p.el("state").textContent, "Laden freigegeben");   // no shunt, no measurement
});

test("the reserve has its own text and colour", async () => {
  const p = loadPortal();
  await online(p, { reservePct: 20, socPercent: 21 });
  assert.equal(p.el("bar").style.background, "var(--accent)");
  assert.equal(p.el("days").firstChild.textContent, "reicht noch ~2 Tage");
  assert.equal(p.el("days").firstChild.className, "");

  p.run("tick()");
  await online(p, { reservePct: 20, socPercent: 16, daysLeft: 0 });
  assert.equal(p.el("days").firstChild.className, "pill wait");
  assert.equal(p.el("days").firstChild.textContent, "Reserve, bitte laden");
  assert.equal(p.el("bar").style.background, "var(--warn)");

  p.run("tick()");
  await online(p, { reservePct: 20, socPercent: 16, daysLeft: 0, currentA: 9 });
  assert.equal(p.el("days").firstChild.textContent, "Reserve, lädt");

  p.run("tick()");
  await online(p, { reservePct: 20, socPercent: 9, daysLeft: 0, bpWarning: true });
  assert.equal(p.el("bar").style.background, "var(--bad)");
  assert.equal(p.el("days").firstChild.className, "pill bad");
  assert.equal(p.el("days").firstChild.textContent, "Schaltet bald ab, bitte laden");
});

test("popover never claims device facts without a current reading", async () => {
  const p = loadPortal();
  p.run("failed = true");
  assert.deepEqual(info(p), ["Verbindung: keine (r)"]);

  await online(p);
  assert.deepEqual(info(p), [
    "Verbindung: live (g)",
    "Gerätezeit: stimmt (g)",
    "Ladezustand: synchron (g)",
    "Zuletzt voll: vor 2 Tagen (g)",
    "Einstellungen: auf dem Gerät (g)",
    "Gerät läuft seit: 1 Std 0 Min (ohne)",
    "Fahrt: keine geplant (ohne)",
  ]);

  // A stale reading.
  p.run("lastOk = Date.now() - 60000");
  const rows = info(p);
  assert.equal(rows[0], "Verbindung: weg seit 1 Min (r)");
  assert.ok(rows[1].startsWith("Letzte Daten: "));
  assert.equal(rows.length, 2);

  p.el("reservePct").value = "25";
  p.run('markDirty("reservePct")');
  assert.ok(info(p).includes("Einstellungen: nicht gespeichert (r)"));
});

test("last full charge: only from a stored time and a valid clock", async () => {
  const p = loadPortal();
  await online(p, { lastSyncUnix: 0, synced: false, stale: true });
  assert.ok(info(p).includes("Zuletzt voll: noch nicht erkannt (ohne)"));

  p.run("tick()");
  await online(p, { lastSyncUnix: 0, synced: true });
  assert.ok(info(p).includes("Zuletzt voll: Zeitpunkt unbekannt (ohne)"));

  p.run("tick()");
  await online(p, { clockValid: false });
  assert.ok(!info(p).some((r) => r.startsWith("Zuletzt voll")));
  assert.ok(info(p).includes("Gerätezeit: nicht gestellt (r)"));
});

test("settings count as on the device only when every value matches", async () => {
  const p = loadPortal();
  await online(p);
  assert.equal(p.run("settingsOnDevice()"), true);

  p.el("reservePct").value = "25";
  assert.equal(p.run("settingsOnDevice()"), false);
  p.el("reservePct").value = "20";                    // typed back
  assert.equal(p.run("settingsOnDevice()"), true);

  p.el("manualDailyAh").value = "14";                    // own figure while the device uses automatic
  assert.equal(p.run("settingsOnDevice()"), false);
});

test("steppers: comma, whole numbers, own daily figure down to automatic", async () => {
  const p = loadPortal();
  await online(p);
  p.run('stepF("bpCutoffV", 1)');
  assert.equal(p.el("bpCutoffV").value, "11,9");
  p.run('stepF("reservePct", 1)');
  assert.equal(p.el("reservePct").value, "25");
  p.run('stepF("manualDailyAh", 1)');                  // from empty: the measured figure, rounded
  assert.equal(p.el("manualDailyAh").value, "14");
  p.el("manualDailyAh").value = "0,5";
  p.run('stepF("manualDailyAh", -1)');
  assert.equal(p.el("manualDailyAh").value, "");         // back to automatic
  assert.equal(p.run("dirty.manualDailyAh"), true);
});

test("save dialog lists only what changed", async () => {
  const p = loadPortal();
  await online(p);
  assert.equal(p.run("changes().length"), 0);
  p.run('stepF("reservePct", 1)');
  p.el("manualDailyAh").value = "";
  p.el("sQon").checked = true;
  assert.deepEqual(Array.from(p.run("changes()")), ["Nachtruhe: aus → an", "Reserve (%): 20 → 25"]);
});

test("log clear with critical entries: banner, then the Portal Wake verdict", async () => {
  const p = loadPortal();
  await online(p);
  p.run('PIN = "1234"; act("clearlog")');
  await p.respond("/api/action", { ok: true, wait: true });
  assert.equal(p.el("banner").textContent, "Lösche Fehlerspeicher …");
  const poll = async (over) => { p.run("tick()"); await online(p, over); };
  await poll({ logClear: "waiting" });
  assert.equal(p.el("banner").textContent, "Lösche Fehlerspeicher …");
  await poll({ logClear: "failed" });
  assert.equal(p.el("banner").textContent, "Löschen fehlgeschlagen");
  await poll({ logClear: "failed" });
  assert.equal(p.run("logClearWait"), "");
});

test("wipe: its own banner, then the restart notice", async () => {
  const p = loadPortal();
  await online(p);
  p.run('PIN = "1234"; act("wipe")');
  await p.respond("/api/action", { ok: true, wait: true });
  assert.equal(p.el("banner").textContent, "Setze zurück …");
  p.run("tick()");
  await online(p, { logClear: "done" });
  assert.match(p.el("banner").textContent, /Gerät startet neu/);
});

test("power: no polling while hidden or idle", async () => {
  const p = loadPortal();
  await online(p);
  assert.equal(p.run("polling()"), true);

  p.ctx.document.visibilityState = "hidden";
  assert.equal(p.run("polling()"), false);
  p.run("schedule()");
  assert.equal(p.run("pollTimer"), null);

  p.ctx.document.visibilityState = "visible";
  p.run("paused = true; schedule()");
  assert.equal(p.run("polling()"), false);
  p.run("drawLive()");
  assert.equal(p.el("liveT").textContent, "pausiert");
  assert.ok(!p.ctx.document.body.classList.contains("off"));   // paused is not offline
});

test("a CSV export holds polling, shows itself in the button and reports the rows", async () => {
  const p = loadPortal();
  await online(p);
  const btn = p.el("csvBtn");
  btn.dataset = { csv: "/api/log.csv", file: "t4rry-log.csv" };
  btn.textContent = "Fehlerspeicher als CSV";
  p.ctx.btn = btn;
  p.run("exportCsv(btn); lastOk = Date.now() - 60000; drawLive()");
  assert.ok(btn.innerHTML.includes("Export läuft"));
  assert.ok(p.ctx.document.body.classList.contains("exporting"));
  assert.ok(!p.ctx.document.body.classList.contains("off"));
  assert.equal(p.run("polling()"), false);
  await p.respond("/api/log.csv", "id,time\n1,a\n2,b\n");
  assert.equal(p.el("banner").textContent, "Exportiert: 2 Einträge");
  assert.equal(btn.textContent, "Fehlerspeicher als CSV");
  assert.ok(!p.ctx.document.body.classList.contains("exporting"));
  assert.equal(p.run("exportBusy"), false);
});

test("trip preview: the target comes from the device", async () => {
  const p = loadPortal();
  await online(p);
  await p.respond("/api/target?days=3", { targetPercent: 100 });
  assert.equal(p.el("prev").textContent, "Ladeziel: 100 %, reicht für 3 Tage plus Reserve");
  p.run("bump(1)");
  await p.respond("/api/target?days=4", { targetPercent: 76 });
  assert.equal(p.el("prev").textContent, "Ladeziel: 76 %, reicht für 4 Tage plus Reserve");
});

test("offline greys the page out, a reading brings it back", async () => {
  const p = loadPortal();
  await online(p);
  p.run("tick()");
  await p.fail("/api/status");
  p.run("lastOk = Date.now() - 60000; resumedAt = 0; drawLive()");
  assert.ok(p.ctx.document.body.classList.contains("off"));
  assert.equal(p.el("liveT").textContent, "keine Verbindung");

  p.run("tick()");
  await online(p);
  assert.equal(p.ctx.location.reloads, 1);
});

test("one lost poll changes nothing; overdue, pill and greying come together", async () => {
  const p = loadPortal();
  await online(p);
  const pill = p.el("state").textContent;
  p.run("tick()");
  await p.fail("/api/status");
  assert.ok(!p.ctx.document.body.classList.contains("off"));
  assert.equal(p.el("state").textContent, pill);

  p.run("lastOk = Date.now() - 60000; resumedAt = 0; drawLive()");
  assert.ok(p.ctx.document.body.classList.contains("off"));
  assert.equal(p.el("state").textContent, "Keine Verbindung");
});

test("a failed action: pill and greying at once, a reading clears both", async () => {
  const p = loadPortal();
  await online(p);
  p.run("dirty.reservePct = true");   // keeps the page from reloading
  p.run("post('/api/action', 'a=x')");
  await p.fail("/api/action");
  assert.ok(p.ctx.document.body.classList.contains("off"));
  assert.equal(p.el("state").textContent, "Keine Verbindung");

  p.run("tick()");
  await online(p);
  assert.ok(!p.ctx.document.body.classList.contains("off"));
  assert.notEqual(p.el("state").textContent, "Keine Verbindung");
});

test("reconnecting with an old reading: inert at once, no notice, no reload", async () => {
  const p = loadPortal();
  await online(p);
  // The resumed poll has not answered yet.
  p.run("lastOk = Date.now() - 60000; resumedAt = Date.now() - 3000; drawLive()");
  const body = p.ctx.document.body.classList;
  assert.ok(body.contains("stale"));
  assert.ok(!body.contains("off"));
  assert.equal(p.el("liveT").textContent, "verbinde …");
  assert.equal(p.run("liveOn"), false);

  p.run("resumedAt = Date.now(); drawLive()");
  assert.ok(!body.contains("stale"));

  p.run("tick()");
  await online(p);
  assert.ok(!body.contains("stale"));
  assert.equal(p.run("liveOn"), true);
  assert.equal(p.ctx.location.reloads, 0);
});

test("a reconnect keeps unsaved edits instead of reloading", async () => {
  const p = loadPortal();
  await online(p);
  p.run("dirty.reservePct = true");
  p.run("tick()");
  await p.fail("/api/status");
  p.run("lastOk = Date.now() - 60000; resumedAt = 0; drawLive()");
  assert.ok(p.ctx.document.body.classList.contains("off"));

  p.run("tick()");
  await online(p);
  assert.equal(p.ctx.location.reloads, 0);
  assert.ok(!p.ctx.document.body.classList.contains("off"));
  assert.equal(p.el("banner").textContent, "Wieder verbunden");
});

test("the status popover lists the ignition, only when it is sensed", async () => {
  const p = loadPortal();
  await online(p, { ignitionOn: true });
  p.run("infoOpen = true; drawInfo()");
  assert.match(p.el("info").innerHTML, /<span>Zündung<\/span><b>an<\/b>/);

  p.run("tick()");
  await online(p, { ignitionOn: false });
  p.run("drawInfo()");
  assert.match(p.el("info").innerHTML, /<span>Zündung<\/span><b>aus<\/b>/);

  p.run("tick()");
  await online(p, { ignitionOn: null });
  p.run("drawInfo()");
  assert.doesNotMatch(p.el("info").innerHTML, /Zündung/);
  assert.equal(p.el("liveT").textContent, "live");
});

test("facts sit below the verdicts, without a dot", async () => {
  const p = loadPortal();
  await online(p, { ignitionOn: true });
  p.run("infoOpen = true; drawInfo()");
  const html = p.el("info").innerHTML;
  assert.ok(html.indexOf("Gerätezeit") < html.indexOf("Zündung"));
  assert.ok(html.indexOf("Ladezustand") < html.indexOf("Gerät läuft seit"));
  assert.match(html, /<div class="ir n"><span>Zündung<\/span>/);
  assert.match(html, /<div class="ir"><i class="g"><\/i><span>Verbindung<\/span>/);
});

test("clock: set without a banner, a failure shows one", async () => {
  for (const ok of [true, false]) {
    const p = loadPortal();
    p.el("banner").hidden = true;
    await online(p, { clockValid: false });
    await p.respond("/api/time", ok ? { ok: true } : { ok: false, error: "busy" });
    assert.equal(p.el("banner").hidden, ok);
    if (!ok) assert.match(p.el("banner").textContent, /^Uhr stellen fehlgeschlagen/);
  }
});

test("offline waits for the logo intro", async () => {
  const p = loadPortal();
  const body = p.ctx.document.body.classList;
  await p.respond("/api/status", status());
  p.el("head").classList.add("intro");
  p.run('post("/api/action", "")');
  await p.fail("/api/action");
  assert.ok(!body.contains("off") && !body.contains("stale"));
  p.el("head").classList.remove("intro");
  p.run("introDone()");
  assert.ok(body.contains("off"));
});

test("a banner waits for the logo intro", () => {
  const p = loadPortal();
  p.el("banner").hidden = true;
  p.el("head").classList.add("intro");
  p.run('banner(true, "A"); banner(true, "B")');
  assert.equal(p.el("banner").hidden, true);
  p.el("head").classList.remove("intro");
  p.run("introDone()");
  assert.equal(p.el("banner").hidden, false);
  assert.equal(p.el("banner").textContent, "B");
});

test("a banner moves the page only while the header is in view", () => {
  const p = loadPortal();
  const room = () => p.run('document.body.style["--room"]');
  p.el("head").offsetHeight = 94;
  p.el("toasts").offsetHeight = 48;
  p.run("scrollY = 400; makeRoom()");
  assert.equal(room(), undefined);
  assert.equal(p.run("scrollY"), 400);

  p.run("scrollY = 0; makeRoom()");
  assert.equal(room(), "64px");
  assert.equal(p.run("scrollY"), 0);

  p.el("toasts").offsetHeight = 0;
  p.run("scrollY = 400; makeRoom()");
  assert.equal(room(), "0px");
  assert.equal(p.run("scrollY"), 336);
});

test("connector readings: shown when present, asked rarely while empty", async () => {
  const p = loadPortal();
  const asked = () => p.requests.filter((r) => r.url === "/api/readings").length;
  await online(p);
  await p.respond("/api/readings", []);
  assert.equal(p.el("readCard").hidden, true);
  p.run("tick()");
  await online(p);
  assert.equal(asked(), 0);

  p.run("readsAt = 0; tick()");
  await online(p);
  await p.respond("/api/readings", [
    { port: "vedirect1", key: "PPV", label: "Solar", value: 87, decimals: 0, unit: "W", text: null },
    { port: "vedirect1", key: "CS", label: "Zustand", value: 3, decimals: 0, unit: "", text: "Bulk" },
  ]);
  assert.equal(p.el("readCard").hidden, false);
  assert.match(p.el("reads").innerHTML, /Solar<\/small><b>87 W<.*Zustand<\/small><b>Bulk</);
  p.run("tick()");
  await online(p);
  assert.equal(asked(), 1);
});

const shown = (p) => p.el("notices").innerHTML;
const buttons = (p) => [...shown(p).matchAll(/onclick="([^"]+)">([^<]+)</g)].map((m) => ({ tap: m[1], text: m[2] }));
const tap = (p, text) => p.run(buttons(p).find((b) => b.text === text).tap);

test("a trip about to end: OK answers, + 1 Tag moves the end", async () => {
  const p = loadPortal();
  const noon = new Date(2026, 5, 10, 12).getTime() / 1000, end = noon + 20 * 3600;
  const soon = { unixTime: noon, tripDays: 3, tripEndUnix: end, tripDaysLeft: 1, notices: "tripSoon" };
  await online(p, { ...soon, notices: "" });
  assert.equal(shown(p), "");

  p.run("tick()");
  await online(p, soon);
  assert.match(shown(p), /<strong>Morgen endet die Fahrt</);
  assert.deepEqual(buttons(p).map((b) => b.text), ["OK", "+ 1 Tag"]);
  assert.equal(p.el("days").firstChild.textContent, "reicht noch ~2 Tage");

  tap(p, "OK");
  assert.equal(p.requests.find((r) => r.url === "/api/notice").opts.body, "name=tripSoon");
  await p.respond("/api/notice", { ok: true });
  p.elapse(400);
  await online(p, { ...soon, tripDays: 1, notices: "" });
  assert.equal(shown(p), "");

  p.run("tick()");
  await online(p, { ...soon, unixTime: end - 3600 });
  assert.match(shown(p), /<strong>Heute endet die Fahrt</);
  tap(p, "+ 1 Tag");
  assert.equal(p.requests.find((r) => r.url === "/api/trip").opts.body, "endUnix=" + (end + 86400));
});

test("a trip that is over: Neue Fahrt answers too, then leads to the empty trip card", async () => {
  const p = loadPortal();
  const now = Math.floor(Date.now() / 1000);
  const over = { tripDays: 3, tripEndUnix: now - 3 * 86400, notices: "tripOver" };
  p.ctx.confirm = () => { throw new Error("asked"); };
  await online(p, over);
  assert.match(shown(p), /<strong>Die Fahrt ist vorbei<.*abstellen oder gleich weiterfahren/);
  assert.deepEqual(buttons(p).map((b) => b.text), ["Einlagern", "Neue Fahrt"]);
  assert.doesNotMatch(shown(p), /Einlagerungsmodus/);     // the choice first

  tap(p, "Neue Fahrt");
  assert.equal(p.requests.find((r) => r.url === "/api/notice").opts.body, "name=tripOver");
  await p.respond("/api/notice", { ok: true });
  assert.ok(!p.el("tripCard").scrolledTo);
  p.elapse(400);
  await online(p, { notices: "" });
  assert.doesNotMatch(shown(p), /vorbei/);
  assert.equal(p.el("tTitle").textContent, "Neue Fahrt planen");
  assert.equal(p.el("tSave").textContent, "Fahrt starten");
  assert.ok(p.el("tripCard").scrolledTo);

  // Einlagern stays where it is; a refusal keeps the notice.
  const r = loadPortal();
  await online(r, over);
  tap(r, "Einlagern");
  await r.respond("/api/notice", { ok: false, error: "busy" }, false);
  assert.match(shown(r), /Die Fahrt ist vorbei/);
  assert.ok(!r.el("tripCard").scrolledTo);
});

test("notices: several at once, an unknown one is left out, a poll does not redraw", async () => {
  const p = loadPortal();
  const s = { tripDays: 3, tripEndUnix: 1, notices: "tripSoon,later,tripOver" };
  await online(p, s);
  assert.equal(shown(p).match(/note ask/g).length, 2);
  p.el("notices").innerHTML = "kept";
  p.run("tick()");
  await online(p, s);
  assert.equal(shown(p), "kept");
});

test("+ 1 Tag updates the whole page: trip first, then the charge target", async () => {
  const p = loadPortal();
  const now = Math.floor(Date.now() / 1000), end = now + 20 * 3600;
  await online(p, { tripDays: 3, tripEndUnix: end, tripDaysLeft: 1, notices: "tripSoon", targetPercent: 55 });
  tap(p, "+ 1 Tag");
  await p.respond("/api/trip", { ok: true });
  assert.ok(!p.requests.some((r) => r.url === "/api/status"));   // too early: still the old trip

  const longer = { tripDays: 2, tripEndUnix: end + 86400, tripDaysLeft: 2, notices: "" };
  p.elapse(400);
  await online(p, { ...longer, targetPercent: 55 });
  assert.equal(shown(p), "");
  assert.match(p.el("tLeft").textContent, /^noch 1 Tag /);
  assert.ok(p.requests.some((r) => r.url === "/api/target?days=2"));

  p.elapse(1200);
  await online(p, { ...longer, targetPercent: 60 });
  assert.equal(p.el("active").textContent, "Gerade eingestellt: Ladeziel 60 %");
});

test("after a trip the notice goes by the state of charge", async () => {
  const p = loadPortal();
  const say = (over) => {
    p.ctx.given = status({ notices: "tripOver", ...over });
    return p.run("parkingText(given).join(' ')");
  };
  for (const soc of [40, 55, 70]) assert.match(say({ socPercent: soc }), /4 Wochen.*Hauptschalter.*T4rry Life Support/);
  assert.match(say({ socPercent: 39.9 }), /zu niedrig.*Motor oder Landstrom/);
  assert.match(say({ socPercent: 88 }), /zu hoch.*noch etwa 2 Tage, höchstens 3 Tage\./);
  assert.match(say({ socPercent: 100 }), /noch etwa 3 Tage, höchstens 4 Tage\./);
  assert.match(say({ socPercent: 71, dailyAh: 30 }), /noch etwa 12 Stunden, höchstens 1 Tag\./);
  assert.match(say({ socPercent: 71, dailyAh: 16 }), /noch höchstens 1 Tag\./);
  // The range follows the storage target, the floor stays.
  assert.match(say({ socPercent: 38, storagePct: 40 }), /4 Wochen/);
  assert.match(say({ socPercent: 34, storagePct: 40 }), /zu niedrig/);
  // No number without a trusted counter and measured use.
  for (const over of [{ stale: true }, { synced: false }, { implausible: true }, { dailySource: "fallback" },
                      { dailySource: "manual" }, { dailyAh: 0 }]) {
    assert.match(say({ socPercent: 88, ...over }), /zu hoch.*Kühlbox\. Morgen/);
  }
  const blind = { socUnknown: true, synced: false, stale: true };
  assert.match(say({ ...blind, busV: 13.04 }), /zu niedrig/);
  assert.match(say({ ...blind, busV: 13.05 }), /4 Wochen/);
  assert.match(say({ ...blind, busV: 13.9, currentA: 20 }), /nicht bekannt/);
  assert.match(say({ socValid: false, busV: null, currentA: null }), /nicht bekannt/);
});

test("running the loads for the time given never leaves the charge too low", async () => {
  const p = loadPortal();
  const days = (x) => { const [, n, u] = x.match(/(\d+) (Tag|Stunde)/); return u === "Tag" ? +n : n / 24; };
  for (let soc = 71; soc <= 100; soc++) for (const storagePct of [40, 55, 80]) for (const dailyAh of [3, 14.2, 40, 90]) {
    if (soc <= storagePct + 15) continue;
    p.ctx.given = status({ socPercent: soc, storagePct, dailyAh });
    const said = p.run("parkingText(given)[1]").match(/noch (?:etwa|höchstens) (.*?)(?:, höchstens (.*?))?\./);
    const last = said[2] || said[1];
    assert.ok(soc - days(last) * dailyAh >= Math.max(35, storagePct - 15) - 1e-6, [soc, storagePct, dailyAh, last].join());
  }
});

test("a trip ended by hand: the question and the notice", async () => {
  const p = loadPortal();
  const asked = [];
  p.ctx.confirm = (q) => { asked.push(q); return true; };
  const trip = { tripDays: 3, tripEndUnix: Math.floor(Date.now() / 1000) + 2 * 86400, tripDaysLeft: 2 };
  await online(p, trip);
  p.run("endTrip()");
  assert.equal(p.requests.find((r) => r.url === "/api/trip").opts.body, "days=0");
  await p.respond("/api/trip", { ok: true });
  p.elapse(400);
  await online(p, { notices: "tripEnded", tripEndUnix: 1 });
  assert.match(shown(p), /<strong>Die Fahrt ist beendet</);
  assert.equal(p.el("tTitle").textContent, "Neue Fahrt planen");
  assert.deepEqual(buttons(p).map((b) => b.text), ["Einlagern", "Neue Fahrt"]);

  // Not synced it charges to 100 %, so no word of the storage target.
  p.run("tick()");
  await online(p, { ...trip, synced: false, notices: "tripSoon" });
  assert.doesNotMatch(shown(p), /Ladeziel/);
  p.run("endTrip()");
  assert.match(asked[0], /Ladeziel/);
  assert.equal(asked[1], "Fahrt jetzt beenden?");

  // The same while the firmware does not cap.
  p.run("tick()");
  await online(p, { ...trip, capping: false, notices: "tripSoon" });
  assert.doesNotMatch(shown(p), /Ladeziel/);
  p.run("endTrip()");
  assert.equal(asked[2], "Fahrt jetzt beenden?");
});

test("without a trip no second notice asks for a full charge", async () => {
  const p = loadPortal();
  const blind = { socUnknown: true, synced: false, stale: true };
  for (const notices of ["tripOver", "poweredOn", ""]) {
    await online(p, { ...blind, notices });
    assert.equal(p.el("nEst").hidden, true);
    p.run("tick()");
  }
  await online(p, { ...blind, tripDays: 3, tripEndUnix: Math.floor(Date.now() / 1000) + 86400 });
  assert.equal(p.el("nEst").hidden, false);
});

test("without a trip: the card stays, by the state of charge and what charges", async () => {
  const p = loadPortal();
  const say = async (over) => {
    p.run("tick()");
    await online(p, over);
    return shown(p).replace(/<\/?b>/g, "");
  };
  let html = await say({ targetPercent: 55 });
  assert.match(html, /<strong>Einlagerungsmodus<.*nur bis 55\s%.*4 Wochen/);
  assert.deepEqual(buttons(p).map((b) => b.text), ["Neue Fahrt", "OK"]);
  tap(p, "Neue Fahrt");
  assert.ok(p.el("tripCard").scrolledTo);
  assert.ok(!p.requests.some((r) => r.url === "/api/notice"));

  // Not capped, for whatever reason.
  assert.match(await say({ targetPercent: 100 }), /lädt der Motor die Batterie bis 100\s%/);

  const low = { socPercent: 31, targetPercent: 55 };
  html = await say(low);
  assert.match(html, /zu niedrig.*erst mit Motor oder Landstrom laden/);
  assert.deepEqual(buttons(p).map((b) => b.text), ["Neue Fahrt"]);
  html = await say({ ...low, currentA: 15.2, chargeSource: "shore", chargeLeftMin: 95 });
  assert.match(html, /zu niedrig.*Landstrom lädt mit 15 A, noch etwa 1 Std 35 Min\. Gerät so lange anlassen/);
  assert.doesNotMatch(html, /erst mit Motor/);
  assert.match(await say({ ...low, currentA: 25, chargeSource: "engine", chargeLeftMin: 57 }), /Der Motor lädt mit 25 A, noch etwa 1 Stunde\./);
  assert.match(await say({ ...low, currentA: 9, chargeSource: "unknown", chargeLeftMin: 118 }), /Das Ladegerät lädt mit 9 A, noch etwa 2 Stunden\./);
  assert.match(await say({ ...low, currentA: 9, chargeSource: "solar", chargeLeftMin: 1 }), /Das Ladegerät lädt mit 9 A, noch etwa 5 Min\./);

  const shore = { currentA: 12, chargeSource: "shore", targetPercent: 55 };
  assert.match(await say({ ...shore, socPercent: 60 }), /Landstrom lädt mit 12 A\. Vor dem Ausschalten abstecken.*4 Wochen/);
  html = await say({ ...shore, socPercent: 88 });
  assert.match(html, /zu hoch.*Abstecken und Verbraucher/);
  assert.doesNotMatch(html, /Kühlbox/);

  // Gone only with a trip.
  assert.equal(await say({ tripDays: 3, tripEndUnix: Math.floor(Date.now() / 1000) + 86400 }), "");
});

test("OK on the card saves the charge, then says so", async () => {
  const p = loadPortal();
  await online(p, { targetPercent: 55 });
  tap(p, "OK");
  assert.equal(p.requests.find((r) => r.url === "/api/action").opts.body, "do=save");
  assert.doesNotMatch(shown(p), /gespeichert/);
  await p.respond("/api/action", { ok: false, error: "busy" }, false);
  assert.doesNotMatch(shown(p), /gespeichert/);
  tap(p, "OK");
  await p.respond("/api/action", { ok: true });
  assert.match(shown(p), /Ladestand gespeichert/);
  assert.deepEqual(buttons(p).map((b) => b.text), ["Neue Fahrt"]);
  // Another state of charge starts over.
  for (const socPercent of [88, 55]) {
    p.run("tick()");
    await online(p, { targetPercent: 55, socPercent });
  }
  assert.doesNotMatch(shown(p), /gespeichert/);
});

test("back on: how long it was off, the full charge, the trip", async () => {
  const p = loadPortal();
  const est = { synced: true, stale: true, targetPercent: 100, notices: "poweredOn" };
  await online(p, { ...est, offDays: 43 });
  assert.match(shown(p), /<strong>Willkommen zurück<.*43 Tage abgeschaltet\. Beim Fahren lädt.*einmal voll.*Wie lange fährst du/);
  assert.doesNotMatch(shown(p), /Einlagerungsmodus/);
  assert.deepEqual(buttons(p).map((b) => b.text), ["Fahrt planen", "Weiter einlagern"]);
  tap(p, "Fahrt planen");
  assert.equal(p.requests.find((r) => r.url === "/api/notice").opts.body, "name=poweredOn");
  await p.respond("/api/notice", { ok: true });
  p.elapse(400);
  await online(p, { ...est, notices: "" });
  assert.ok(p.el("tripCard").scrolledTo);
  assert.match(shown(p), /Einlagerungsmodus/);

  p.run("tick()");
  await online(p, { ...est, stale: false });
  assert.doesNotMatch(shown(p), /abgeschaltet|einmal voll/);
});

test("shore power to unplug: a notice above the card", async () => {
  const p = loadPortal();
  await online(p, { socPercent: 56, targetPercent: 55, currentA: 12, chargeSource: "shore", notices: "unplugShore" });
  assert.match(shown(p), /<strong>Landstrom abstecken<.*<strong>Einlagerungsmodus</);
  tap(p, "OK");
  assert.equal(p.requests.find((r) => r.url === "/api/notice").opts.body, "name=unplugShore");
});

test("target reached reads differently without a trip", async () => {
  const p = loadPortal();
  const at = { blockReason: "storage", targetPercent: 55 };
  await online(p, at);
  assert.equal(p.el("state").textContent, "Batterie wird geschont, Laden pausiert");
  // Shore power charges past every block, but a harmful temperature stays in front.
  for (const [blockReason, text] of [["storage", "Landstrom lädt"], ["ignition", "Landstrom lädt"], ["cold", "Laden pausiert: zu kalt"]]) {
    p.run("tick()");
    await online(p, { ...at, blockReason, currentA: 15, chargeSource: "shore" });
    assert.equal(p.el("state").textContent, text);
  }
  p.run("tick()");
  await online(p, { ...at, tripDays: 1, tripEndUnix: Math.floor(Date.now() / 1000) + 3600 });
  assert.equal(p.el("state").textContent, "Ladeziel erreicht, Laden pausiert");
});
