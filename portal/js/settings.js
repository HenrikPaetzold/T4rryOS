SPEC.forEach(function (sp) { if (sp.zeroOff) q(sp.key).placeholder = T.settings.dailyAuto; });

function showSave(on) {
  q("saveBar").hidden = !on;
  document.body.classList.toggle("unsaved", on);
}

function markDirty(id) {
  dirty[id] = true;
  showSave(true);
}

FIELDS.forEach(function (id) {
  q(id).addEventListener("input", function () { markDirty(id); });
});
q("sQon").addEventListener("change", function () {
  markDirty("sQon");
  resizeSmooth(q("setCard").querySelector(".acc"), drawQuiet);
});

function drawQuiet() { q("quietBox").hidden = !q("sQon").checked; }

function stepH(id, d) {
  q(id).value = ((parseInt(val(id), 10) || 0) + d + 24) % 24;
  markDirty(id);
}

// zeroOff: below lo is empty.
function stepF(k, d) {
  var sp = specOf(k), raw = val(k), v;
  if (raw === "" && sp.zeroOff) v = Math.round((S.dailyAh || 20) / sp.step) * sp.step;
  else v = (parseFloat(raw) || 0) + d * sp.step;
  v = Math.min(sp.hi, v);
  if (v < sp.lo - 1e-6) v = sp.zeroOff ? 0 : sp.lo;
  q(k).value = sp.zeroOff && v <= 0 ? "" : num(+v.toFixed(sp.decimals));
  markDirty(k);
}

function populate(s) {
  var map = { sQf: s.quietFromHour, sQt: s.quietToHour };
  SPEC.forEach(function (sp) { map[sp.key] = sp.zeroOff && !(s[sp.key] > 0) ? "" : s[sp.key]; });
  if (!dirty.sQon) { q("sQon").checked = !!s.quietOn; drawQuiet(); }
  q("sManReplaced").hidden = !(s.manualDailyAh > 0 && s.dailySource === "measured");
  FIELDS.forEach(function (id) {
    var el = q(id);
    if (dirty[id] || document.activeElement === el) return;
    el.value = map[id] === "" ? "" : num(map[id]);
  });
  populated = true;
}

function changes() {
  var out = [];
  function n(v) { return v === "" || v == null || isNaN(parseFloat(v)) ? "" : num(+parseFloat(v).toFixed(1)); }
  function onOff(b) { return b ? T.settings.on : T.settings.off; }
  function daily(v) { return parseFloat(v) > 0 ? n(v) : T.settings.dailyAuto; }
  function add(label, from, to) {
    if (from !== to) out.push(t(T.settings.change, { label: label, from: from, to: to }));
  }
  var quiet = q("sQon").checked;
  add(T.settings.quiet, onOff(S.quietOn), onOff(quiet));
  if (quiet) {
    add(T.settings.quiet + " " + T.settings.quietFrom, n(S.quietFromHour), n(parseInt(val("sQf"), 10) || 0));
    add(T.settings.quiet + " " + T.settings.quietTo, n(S.quietToHour), n(parseInt(val("sQt"), 10) || 0));
  }
  SPEC.forEach(function (sp) {
    var f = sp.zeroOff ? daily : n;
    add(T.settings[sp.key], f(S[sp.key]), f(val(sp.key)));
  });
  return out;
}

function discardSet() {
  if (document.activeElement) document.activeElement.blur();
  dirty = {};
  showSave(false);
  populate(S);
}

function saveSet() {
  var c = changes();
  if (!c.length) { dirty = {}; showSave(false); return; }
  if (!confirm(T.settings.confirmSave + "\n\n" + c.join("\n"))) return;
  post("/api/settings", SPEC.map(function (sp) { return sp.key + "=" + (val(sp.key) || 0); }).join("&") +
    "&quiet=" + (q("sQon").checked ? 1 : 0) + "&quietFrom=" + (parseInt(val("sQf"), 10) || 0) +
    "&quietTo=" + (parseInt(val("sQt"), 10) || 0) +
    "&pin=" + encodeURIComponent(PIN || "")).then(function (r) {
    if (r.ok) {
      dirty = {};
      showSave(false);
      banner(true, T.banner.saved);
    } else {
      banner(false, t(T.banner.notSaved, { err: errText(r.error) }));
      pinRefused(r);
    }
    tick();
  });
}

function setClock() {
  var z = phoneZone();
  post("/api/time", "unix=" + Math.floor(Date.now() / 1000) + "&tz=" + z.tz + "&eu=" + (z.eu ? 1 : 0)).then(function (r) {
    if (r.ok) clockSetAt = Date.now();
    banner(r.ok, r.ok ? T.banner.clockSynced : t(T.banner.clockFailed, { err: errText(r.error) }));
    tick();
  });
}

function drawPin() {
  var open = PIN !== null;
  q("pinBox").hidden = open;
  q("setBody").hidden = !open;
  if (open) return;
  q("pinLbl").textContent = S.pinSet ? T.settings.pin : T.settings.pinNew;
  q("pinRep").hidden = !!S.pinSet;
  q("pinBtn").textContent = S.pinSet ? T.settings.unlock : T.settings.pinSet;
}

function lock() {
  PIN = null;
  q("pinIn").value = "";
  q("pinIn2").value = "";
  drawPin();
}

function pinRefused(r) { if (!r.ok && /pin/.test(r.error)) lock(); }

function pinBad(p) {
  if (p.length >= 4 && p.length <= 8) return false;
  banner(false, p.length < 4 ? T.banner.pinTooShort : T.banner.pinTooLong);
  return true;
}

function pinGo() {
  var p = q("pinIn").value;
  if (!S.pinSet) {
    if (pinBad(p)) return;
    if (p !== q("pinIn2").value) { banner(false, T.banner.pinMismatch); return; }
    post("/api/pin", "new=" + encodeURIComponent(p)).then(function (r) {
      if (r.ok) { PIN = p; drawPin(); banner(true, T.banner.pinSet); }
      else banner(false, t(T.banner.pinNotSet, { err: errText(r.error) }));
      tick();
    });
    return;
  }
  pinCheck(p);
}

function pinCheck(p, then) {
  post("/api/pin", "pin=" + encodeURIComponent(p)).then(function (r) {
    if (!r.ok) { banner(false, errText(r.error)); pinRefused(r); return; }
    PIN = p;
    drawPin();
    if (then) then();
  });
}

function svcLock() {
  q("svcBody").hidden = true;
  q("svcPinBox").hidden = false;
  q("svcPin").value = "";
}

function svcUnlock() {
  pinCheck(q("svcPin").value, function () {
    q("svcPinBox").hidden = true;
    q("svcBody").hidden = false;
  });
}

// Without a PIN set, a dialog confirms.
function pinAsk(a) {
  if (!S.pinSet) {
    if (confirm(T.settings.confirmClearLog)) act(a);
    return;
  }
  q(a + "Btn").hidden = true;
  q(a + "Ask").hidden = false;
  q(a + "Pin").focus();
}

function pinCancel(a) {
  q(a + "Pin").value = "";
  q(a + "Ask").hidden = true;
  q(a + "Btn").hidden = false;
}

function pinDo(a) {
  pinCheck(q(a + "Pin").value, function () {
    pinCancel(a);
    act(a);
  });
}

function pinChange() {
  var n = q("pinNew").value;
  if (pinBad(n)) return;
  post("/api/pin", "pin=" + encodeURIComponent(PIN) + "&new=" + encodeURIComponent(n)).then(function (r) {
    if (r.ok) { PIN = n; q("pinNew").value = ""; banner(true, T.banner.pinChanged); }
    else { banner(false, t(T.banner.pinNotChanged, { err: errText(r.error) })); pinRefused(r); }
  });
}

// As wifiPasswordWellFormed().

function wifiSend(body, done) {
  post("/api/wifi", "pin=" + encodeURIComponent(PIN || "") + "&" + body).then(function (r) {
    if (r.ok) done();
    else { banner(false, t(T.banner.notChanged, { err: errText(r.error) })); pinRefused(r); }
  });
}

function wifiChange() {
  var n = q("wifiNew").value;
  if (!/^[\x21-\x7e]{8,63}$/.test(n)) { banner(false, errText("bad wifi password")); return; }
  wifiSend("new=" + encodeURIComponent(n), function () {
    q("wifiNew").value = "";
    banner(true, T.banner.wifiChanged);
  });
}

function wifiDefault() {
  wifiSend("default=1", function () { banner(true, T.banner.wifiDefault); });
}

q("setCard").addEventListener("toggle", function () { if (!q("setCard").open) lock(); });

function act(a) {
  var guarded = ["sync", "clearlog", "forget", "wipe"].indexOf(a) >= 0;
  post("/api/action", "do=" + a + (guarded ? "&pin=" + encodeURIComponent(PIN || "") : "")).then(function (r) {
    if (r.wait) {
      logClearWait = a;
      banner(true, T.banner.waiting[a], 12000);
      setTimeout(tick, 10500);
    } else banner(r.ok, r.ok ? T.banner.action[a] : t(T.banner.failed, { err: errText(r.error) }));
    if (guarded) pinRefused(r);
    tick();
    if (q("logCard").open) loadLog();
  });
}

var LOG = [], LOG_GROUP = "";

function renderLog() {
  q("log").innerHTML = LOG.length
    ? LOG.map(function (e) {
        return "<tr" + (e.crit ? ' class="crit"' : "") + "><td>" + e.when + "</td><td>" + (T.log.cat[e.cat] || e.cat) + "</td><td>" + e.detail + "</td></tr>";
      }).join("")
    : "<tr><td>" + T.log.empty + "</td></tr>";
}

function loadLog() {
  var log = q("log");
  if (!log.innerHTML) log.innerHTML = '<tr><td class="hint">' + T.log.loading + '</td></tr>';
  fetch("/api/log" + (LOG_GROUP ? "?grp=" + LOG_GROUP : "")).then(function (r) { return r.json(); }).then(function (l) {
    LOG = l;
    resizeSmooth(q("logCard").querySelector(".acc"), renderLog);
  }).catch(function () {});
}

q("logTabs").addEventListener("click", function (ev) {
  var b = ev.target.closest("button");
  if (!b) return;
  LOG_GROUP = b.getAttribute("data-g");
  [].forEach.call(this.children, function (c) { c.classList.toggle("on", c === b); });
  loadLog();
});

function exportCsv(btn) {
  if (exportBusy) return;
  exportBusy = true;
  clearInterval(pollTimer);
  pollTimer = null;
  var label = btn.textContent;
  btn.classList.add("busy");
  btn.innerHTML = '<span class="spin"></span>' + T.log.exporting;
  document.body.classList.add("exporting");
  drawLive();
  return fetch(btn.dataset.csv).then(function (r) {
    if (!r.ok) throw new Error("HTTP " + r.status);
    return r.text();
  }).then(function (text) {
    var a = document.createElement("a");
    a.href = URL.createObjectURL(new Blob([text], { type: "text/csv" }));
    a.download = btn.dataset.file;
    document.body.appendChild(a);
    a.click();
    a.remove();
    setTimeout(function () { URL.revokeObjectURL(a.href); }, 10000);
    lastOk = Date.now();
    // Log rows start with their id, diag records with "rec,".
    var n = text.split("\n").filter(function (l) { return /^(\d|rec,)/.test(l); }).length;
    banner(true, n === 1 ? T.log.exportedOne : t(T.log.exported, { n: n }));
  }).catch(function () {
    banner(false, T.log.exportFailed);
  }).then(function () {
    exportBusy = false;
    btn.classList.remove("busy");
    btn.textContent = label;
    document.body.classList.remove("exporting");
    resumedAt = Date.now();
    tick();
    schedule();
    drawLive();
  });
}

[].forEach.call(document.querySelectorAll("[data-csv]"), function (b) {
  b.addEventListener("click", function () { exportCsv(b); });
});
