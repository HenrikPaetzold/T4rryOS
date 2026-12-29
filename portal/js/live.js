function drawLive() {
  var age = lastOk ? Math.round((Date.now() - lastOk) / 1000) : -1;
  var hold = paused || exportBusy, intro = q("head").classList.contains("intro");
  var on = !hold && !actionFailed && age >= 0 && age < STALE_S;
  var off = !hold && !on && !intro &&
    (actionFailed || ((failed || lastOk > 0) && Date.now() - resumedAt > STALE_S * 1000));
  var stale = !hold && !on && !off && !intro && lastOk > 0 && Date.now() - resumedAt > RESUME_GRACE_MS;

  liveOn = on;
  q("live").className = "live" + (on ? " on" : "");
  q("liveT").textContent = exportBusy ? T.live.exporting : paused ? T.live.paused : on ? T.live.live
    : off ? T.live.off : T.live.connecting;
  document.body.classList.toggle("off", off);
  document.body.classList.toggle("stale", stale);
  if (off) { q("state").textContent = T.pill.offline; q("state").className = "pill"; }
  if (wasOff && on) {
    if (!Object.keys(dirty).length && !tripDirty && PIN === null) {
      try { sessionStorage.setItem("reconnected", "1"); } catch (e) {}
      location.reload();
      return;
    }
    banner(true, T.live.reconnected);
  }
  wasOff = off;
  drawInfo();
}

// null without a reading.
function settingsOnDevice() {
  var dev = { sQf: S.quietFromHour, sQt: S.quietToHour };
  for (var j = 0; j < SPEC.length; j++) {
    var sp = SPEC[j];
    if (S[sp.key] == null) return null;
    dev[sp.key] = sp.zeroOff && !(S[sp.key] > 0) ? null : S[sp.key];
  }
  if (S.quietOn != null && q("sQon").checked !== !!S.quietOn) return false;
  for (var i = 0; i < FIELDS.length; i++) {
    var id = FIELDS[i], v = val(id).trim();
    if (dev[id] === undefined) continue;
    if (dev[id] === null) { if (v !== "") return false; continue; }
    if (v === "" || isNaN(parseFloat(v)) || Math.abs(parseFloat(v) - dev[id]) > 0.001) return false;
  }
  return true;
}

function drawInfo() {
  if (!infoOpen) return;
  var age = lastOk ? Math.round((Date.now() - lastOk) / 1000) : -1;
  var fresh = !paused && age >= 0 && age < STALE_S, rows = [], facts = [];

  // ok: true green, false red, null no dot
  function row(ok, label, value) {
    var cells = '<span>' + label + '</span><b>' + value + '</b></div>';
    if (ok === null) (label === T.info.connection ? rows : facts).push('<div class="ir n">' + cells);
    else rows.push('<div class="ir"><i class="' + (ok ? "g" : "r") + '"></i>' + cells);
  }

  if (paused) {
    row(null, T.info.connection, T.info.connPaused);
    if (lastOk) row(null, T.info.lastData, hhmm(lastOk));
  } else if (!lastOk) {
    row(false, T.info.connection, failed ? T.info.connNone : T.info.connBuilding);
  } else if (!fresh) {
    row(false, T.info.connection, t(T.info.connGone, { span: span(age) }));
    row(null, T.info.lastData, hhmm(lastOk));
  } else {
    row(true, T.info.connection, T.info.connLive);
    if (S.ignitionOn != null) row(null, T.info.ignition, S.ignitionOn ? T.info.on : T.info.off);
    if (S.uptimeS != null) row(null, T.info.uptime, span(S.uptimeS));

    if (S.clockValid === false) row(false, T.info.clock, T.info.clockUnset);
    else if (S.clockValid === true && S.unixTime) {
      var drift = Math.abs(Math.round(devNow() - Date.now() / 1000));
      row(drift <= 30, T.info.clock, drift <= 30 ? T.info.clockOk : t(T.info.clockDrift, { span: span(drift) }));
    }

    if (S.socValid === false) row(null, T.info.soc, T.info.socNoShunt);
    else if (S.socValid === true) row(!S.stale && !S.implausible, T.info.soc,
      S.implausible ? T.info.socUnsure : S.socUnknown ? T.info.socUnknown
        : S.stale ? T.info.socEstimated : T.info.socSynced);

    // 0 = unknown.
    if (S.socValid === true && typeof S.lastSyncUnix === "number") {
      if (S.lastSyncUnix === 0) row(null, T.info.lastFull, S.synced ? T.info.lastFullUnknown : T.info.lastFullNever);
      else if (S.clockValid === true && S.unixTime >= S.lastSyncUnix) {
        var dd = Math.floor((S.unixTime - S.lastSyncUnix) / DAY);
        row(dd < 30, T.info.lastFull, dd === 0 ? T.info.today : dd === 1 ? T.info.yesterday : t(T.info.daysAgo, { n: dd }));
      }
    }
  }

  if (clockSetAt) row(true, T.info.clockFromPhone, hhmm(clockSetAt));

  var onDev = fresh ? settingsOnDevice() : null;
  if (onDev === false) row(false, T.info.settings, T.info.unsaved);
  else if (onDev === true) row(true, T.info.settings, T.info.onDevice);
  else if (Object.keys(dirty).length) row(false, T.info.settings, T.info.unsaved);

  if (tripDirty) row(false, T.info.trip, T.info.tripUnsaved);
  else if (fresh && S.tripDays != null) row(running() ? true : null, T.info.trip, running() ? T.info.tripRunning : T.info.tripNone);

  q("info").innerHTML = '<b class="it">' + T.info.title + '</b>' + rows.concat(facts).join("");
}

function toggleInfo(e) {
  e.stopPropagation();
  infoOpen = !infoOpen;
  q("info").hidden = !infoOpen;
  q("live").classList.toggle("open", infoOpen);
  drawInfo();
}

document.addEventListener("click", function (e) {
  if (infoOpen && !q("info").contains(e.target)) {
    infoOpen = false;
    q("info").hidden = true;
    q("live").classList.remove("open");
  }
});
