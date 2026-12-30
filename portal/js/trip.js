function devNow() {
  return S.clockValid ? S.unixTime + Math.floor((Date.now() - fetchedAt) / 1000) : 0;
}

function running() { return S.tripDays > 0 && (!S.tripEndUnix || devNow() < S.tripEndUnix); }
function counting() { return running() && S.tripEndUnix > 0 && devNow() > 0; }
function pendingEnd() { return S.tripEndUnix + shift * DAY; }

var MAX_DAYS = 365, LONG_DAYS = 30;

// GET /api/target
var prevKey = "", prevPct = null;
function previewText(d) {
  var key = [d, S.dailyAh, S.reservePct, S.storagePct, S.manualDailyAh, S.synced,
             S.stale, S.implausible, S.socUnknown, S.lastSyncUnix, S.targetPercent].join("|");
  if (key !== prevKey) {
    prevKey = key;
    fetch("/api/target?days=" + d).then(function (r) { return r.json(); }).then(function (j) {
      if (prevKey !== key) return;
      prevPct = j.targetPercent;
      q("prev").textContent = t(T.trip.preview, { pct: Math.round(prevPct), days: dayWord(d) });
    }).catch(function () {});
  }
  return prevPct == null ? "" : t(T.trip.preview, { pct: Math.round(prevPct), days: dayWord(d) });
}

function bump(d) {
  if (counting()) {
    var e = pendingEnd() + d * DAY, now = devNow();
    if (e - now < 3600 || e - now > MAX_DAYS * DAY) return;   // shorter: "Fahrt beenden"
    shift += d;
    tripDirty = shift !== 0;
  } else {
    days = Math.max(1, Math.min(MAX_DAYS, days + d));
    tripDirty = true;
  }
  drawTrip();
}

function drawTrip() {
  var run = running(), cnt = counting();
  if (wasRunning !== null && run !== wasRunning) { shift = 0; tripDirty = false; }
  wasRunning = run;

  q("tTitle").textContent = run ? T.trip.running : T.trip.next;
  q("tRun").hidden = !run;
  q("tStop").hidden = !run;

  if (cnt) {
    var left = S.tripEndUnix - devNow(), d = Math.floor(left / DAY), r = left % DAY;
    var hms = [Math.floor(r / 3600), Math.floor(r % 3600 / 60), r % 60]
      .map(function (v) { return (v < 10 ? "0" : "") + v; }).join(":");
    q("tLeft").textContent = t(T.trip.left, { time: (d > 0 ? dayWord(d) + " " : "") + hms });
    var e = pendingEnd(), rem = Math.ceil((e - devNow()) / DAY);
    q("tEnd").textContent = t(shift ? T.trip.newEnd : T.trip.ends, { date: new Date(e * 1000).toLocaleString("de-DE",
      { weekday: "short", day: "2-digit", month: "2-digit", hour: "2-digit", minute: "2-digit" }) });
    q("dLbl").textContent = shift === 0 ? T.trip.moveEnd : (shift > 0 ? "+" : "−") + dayWord(Math.abs(shift));
    q("prev").textContent = previewText(rem);
    q("tSave").textContent = T.trip.applyChange;
    q("tSave").disabled = shift === 0;
  } else {
    if (run) {
      q("tLeft").textContent = t(T.trip.planned, { days: dayWord(S.tripDays) });
      q("tEnd").textContent = T.trip.noClock;
    }
    q("dLbl").textContent = dayWord(days);
    q("prev").textContent = previewText(days);
    q("tSave").textContent = run ? T.trip.apply : T.trip.start;
    q("tSave").disabled = false;
  }
  q("prev").hidden = !S.socValid;     // no shunt: no target
}

function drawTripNote(s) {
  var over = s.tripNotice === "over";
  q("nTrip").hidden = !over && s.tripNotice !== "soon";
  if (q("nTrip").hidden) return;
  var today = new Date(s.unixTime * 1000).toDateString() === new Date(s.tripEndUnix * 1000).toDateString();
  q("ntTitle").textContent = over ? T.tripNote.over : today ? T.tripNote.today : T.tripNote.tomorrow;
  q("ntText").textContent = over ? T.tripNote.overText : T.tripNote.soonText;
  q("ntOff").hidden = q("ntNew").hidden = !over;
}

// The device stores the trip first, then sets the charge target.
var TRIP_STORED_MS = 400, TRIP_TARGET_MS = 1200;
function sendTrip(body, done, failText) {
  post("/api/trip", body).then(function (r) {
    if (!r.ok) {
      banner(false, t(failText, { err: errText(r.error) }));
      tick();
      return;
    }
    if (done) banner(true, done);
    setTimeout(function () {
      tripDirty = false;
      shift = 0;
      tick();
    }, TRIP_STORED_MS);
    setTimeout(tick, TRIP_TARGET_MS);
  });
}

function saveTrip() {
  var cnt = counting(), body = cnt ? "endUnix=" + pendingEnd() : "days=" + days;
  var n = cnt ? Math.ceil((pendingEnd() - devNow()) / DAY) : days;
  if (n > LONG_DAYS && !confirm(t(T.trip.confirmLong, { days: dayWord(n) }))) return;
  sendTrip(body, cnt ? T.trip.changed : T.trip.started, T.trip.notApplied);
}

function endTrip() {
  if (confirm(T.trip.confirmStop)) sendTrip("days=0", T.trip.stopped, T.trip.notStopped);
}

// The same end again: the device then counts one day and drops the notice.
function ackTrip() {
  if (S.tripNotice === "over") sendTrip("days=0", T.trip.stopped, T.trip.notStopped);
  else sendTrip("endUnix=" + S.tripEndUnix, "", T.trip.notApplied);
}

function extendTrip() {
  sendTrip("endUnix=" + (Math.max(S.tripEndUnix, devNow()) + DAY), T.trip.changed, T.trip.notApplied);
}
