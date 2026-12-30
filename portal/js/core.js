var S = {};                 // last /api/status
var fetchedAt = 0;          // ms
var lastOk = 0;             // ms, 0 = none yet
var failed = false;
var actionFailed = false;   // an action got no answer: offline at once
var PIN = null;             // only in this page, never stored

var days = 3, shift = 0, tripDirty = false, wasRunning = null;
var dirty = {}, populated = false;
var clockSetAt = 0;
var logClearWait = "";   // "clearlog" or "wipe" while the result is pending
var socShown = 0, wasOff = false, liveOn = false, infoOpen = false;

var DAY = 86400;
var FIELDS = SPEC.map(function (sp) { return sp.key; }).concat(["sQf", "sQt"]);

// STALE_S: age of a lost reading. IDLE_MS without a touch pauses polling.
var POLL_MS = 4000, STALE_S = 10, IDLE_MS = 180000;
var RESUME_GRACE_MS = 2000;
var pollTimer = null, paused = false, lastUse = Date.now(), resumedAt = Date.now();
var exportBusy = false;   // no polling during a download

var KIND = { none: "ok", cold: "cold", hot: "bad", sensor: "bad", delay: "wait", minoff: "wait", storage: "", ignition: "", shore: "ok" };

function q(id) { return document.getElementById(id); }
function errText(e) { return T.err[e] || t(T.err.unknown, { code: e }); }

function fmt(v, d, unit) {
  return v == null || isNaN(v) ? "-- " + unit : v.toFixed(d).replace(".", ",") + " " + unit;
}
function num(v) { return String(v).replace(".", ","); }
function val(id) { return q(id).value.replace(",", "."); }

function dayWord(n) { return t(n === 1 ? T.unit.day : T.unit.days, { n: n }); }
function span(sec) {
  var d = Math.floor(sec / DAY), h = Math.floor(sec % DAY / 3600), m = Math.floor(sec % 3600 / 60);
  return d ? t(T.unit.daysHours, { days: dayWord(d), h: h }) : h ? t(T.unit.hoursMinutes, { h: h, m: m })
    : m ? t(T.unit.minutes, { m: m }) : t(T.unit.seconds, { s: sec });
}
function hhmm(ms) {
  return new Date(ms).toLocaleTimeString("de-DE", { hour: "2-digit", minute: "2-digit" });
}

// Resolves to {ok,error,wait}, never rejects.
function post(url, body) {
  return fetch(url, {
    method: "POST",
    headers: { "Content-Type": "application/x-www-form-urlencoded" },
    body: body
  }).then(function (r) {
    return r.json().catch(function () { return {}; }).then(function (j) {
      return { ok: r.ok && j.ok !== false, error: j.error || ("HTTP " + r.status), wait: !!j.wait };
    });
  }).catch(function () {
    actionFailed = true;
    drawLive();
    return { ok: false, error: "keine Verbindung" };
  });
}

function getJSON(url) {
  var c = window.AbortController ? new AbortController() : null;
  var t = setTimeout(function () { if (c) c.abort(); }, 4000);
  return fetch(url, { cache: "no-store", signal: c ? c.signal : undefined }).then(
    function (r) { clearTimeout(t); return r.json(); },
    function (e) { clearTimeout(t); throw e; });
}
