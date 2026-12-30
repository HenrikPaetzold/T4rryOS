function showSoc(v, prefix) {
  var el = q("soc"), from = socShown, t0 = performance.now();
  socShown = v;
  if (Math.abs(v - from) < 1) { el.textContent = prefix + Math.round(v); return; }
  (function frame(t) {
    var k = Math.min(1, (t - t0) / 700);
    k = 1 - Math.pow(1 - k, 3);
    el.textContent = prefix + Math.round(from + (v - from) * k);
    if (k < 1) requestAnimationFrame(frame);
  })(t0);
}

function drawPill() {
  var s = S, a = s.currentA, charging = false;
  var why = s.blockReason;
  // The device holds back only the engine's charger.
  var shore = s.chargeSource === "shore" && (why === "storage" || why === "ignition");
  if (shore) why = "shore";
  else if (why === "storage" && !running()) why = "parked";
  var st = t(T.pill[why] || "–",
             { s: Math.max(0, s.waitRemainingS - Math.floor((Date.now() - fetchedAt) / 1000)) });
  if (s.blockReason === "none" && a != null) {
    charging = a > 0.5;   // above noise and float trickle
    st += charging ? T.pill.flowing : T.pill.notFlowing;
  }
  q("state").textContent = st;
  q("state").className = "pill " + (KIND[why] || "") + (charging || shore ? " charging" : "");
}

function drawStatus(s) {
  var known = s.socValid && !s.socUnknown;
  if (known) showSoc(s.socPercent, s.stale ? "~" : "");
  else q("soc").textContent = "--";
  q("sync").textContent = !s.socValid ? T.battery.noShunt : s.socUnknown ? T.battery.unknown
    : s.stale ? T.battery.estimated : T.battery.synced;

  var bar = q("bar");
  bar.style.width = (known ? s.socPercent : 0) + "%";
  var inReserve = known && s.reservePct != null && s.socPercent <= s.reservePct;
  var level = known && s.bpWarning ? "bad" : inReserve ? "warn" : "accent";
  bar.style.background = "var(--" + level + ")";
  bar.style.opacity = known ? 1 : 0.25;

  q("days").firstChild.textContent = !s.socValid ? T.battery.noSoc
    : s.socUnknown ? T.battery.unknownSoc
    : level === "bad" ? (s.currentA > 0.5 ? T.battery.nearCutoffCharging : T.battery.nearCutoff)
    : inReserve ? (s.currentA > 0.5 ? T.battery.reserveCharging : T.battery.inReserve)
    : s.daysLeft < 1 ? T.battery.lastsUnder1
    : t(T.battery.lasts, { days: dayWord(s.daysLeft) });
  q("days").firstChild.className = level === "bad" ? "pill bad" : level === "warn" ? "pill wait" : "";
  q("src").textContent = known
    ? (T.battery.source[s.dailySource] || "") + " · " + fmt(s.dailyAh, 1, T.battery.perDay)
    : "";

  q("volt").textContent = fmt(s.busV, 2, "V");
  var a = s.currentA;
  q("ampL").textContent = a == null ? T.battery.current : a > 0.2 ? T.battery.charging
    : a < -0.2 ? T.battery.discharging : T.battery.resting;
  q("amp").textContent = fmt(a == null ? a : Math.abs(a), 1, "A");
  q("temp").textContent = s.tempValid ? fmt(s.tempC, 1, "°C") : T.battery.noSensor;

  drawPill();

  q("nCrit").hidden = !s.chargeWhileCritical;
  q("nCrit").textContent = t(T.notice.critical, { temp: fmt(s.tempC, 1, "°C"),
    action: s.bypassClosed ? T.notice.criticalBypass : T.notice.criticalShore });
  q("nByp").hidden = !(s.bypassClosed && !s.chargeWhileCritical);
  q("nFw").hidden = !s.firmwareAlarm;
  if (logClearWait && (s.logClear === "done" || s.logClear === "failed")) {
    banner(s.logClear === "done", s.logClear === "done" ? T.banner.action[logClearWait] : T.banner.logClearFailed);
    logClearWait = "";
    if (q("logCard").open) loadLog();
  }
  drawNotices(s);
  q("nBp").hidden = !s.bpWarning;
  q("nBp").textContent = T.notice.lowBattery;
  q("nImp").hidden = !s.implausible;
  // Without a trip the parked card says it.
  q("nEst").hidden = !(s.socValid && s.stale && !s.implausible) || !running();
  q("nEst").textContent = s.socUnknown ? T.notice.unknown : T.notice.estimated;

  q("clk").textContent = s.clockValid ? new Date(s.unixTime * 1000).toLocaleString("de-DE") : T.settings.clockUnset;
  q("cap").textContent = s.capacityAh != null ? s.capacityAh : "–";
  q("active").hidden = !s.socValid;
  q("active").textContent = t(T.trip.active, { pct: Math.round(s.targetPercent) });
}

function tick() {
  return getJSON("/api/status").then(function (s) {
    S = s;
    fetchedAt = lastOk = Date.now();
    failed = actionFailed = false;
    drawLive();
    document.body.classList.remove("ld");
    drawStatus(s);
    if (!tripDirty && s.tripDays > 0) days = s.tripDaysLeft || s.tripDays;
    drawTrip();
    drawPin();
    populate(s);
    syncClockOnce(s);
    loadReadings();
  }).catch(function () {
    failed = true;
    drawLive();
  });
}

// Winter offset in minutes, EU summer time assumed.
function phoneZone() {
  var y = new Date().getFullYear();
  var jan = -new Date(y, 0, 15).getTimezoneOffset(), jul = -new Date(y, 6, 15).getTimezoneOffset();
  return { tz: Math.min(jan, jul), eu: jan !== jul };
}

// Off by over a minute: at once; less: at most every 10 min.
var QUIET_SYNC_MS = 600000, LOUD_SYNC_MS = 60000, quietSyncAt = 0, loudSyncAt = {};
function syncClockOnce(s) {
  var mine = Math.floor(Date.now() / 1000), z = phoneZone(), now = Date.now();
  var off = s.clockValid ? Math.abs(mine - s.unixTime) : Infinity;
  var zoneDiffers = s.tzOffsetMin != null && (s.tzOffsetMin !== z.tz || !!s.tzEu !== z.eu);
  var loud = off > 60 || zoneDiffers, why = off > 60 ? "clock" : "zone";
  if (loud ? (loudSyncAt[why] && now - loudSyncAt[why] < LOUD_SYNC_MS)
           : (off <= 2 || (quietSyncAt && now - quietSyncAt < QUIET_SYNC_MS))) return;
  if (loud) loudSyncAt[why] = now;
  else quietSyncAt = now;
  post("/api/time", "unix=" + mine + "&tz=" + z.tz + "&eu=" + (z.eu ? 1 : 0) + (loud ? "" : "&quiet=1"))
    .then(function (r) {
      if (r.ok) clockSetAt = Date.now();
      else banner(false, t(T.banner.clockFailed, { err: errText(r.error) }));
    });
}
