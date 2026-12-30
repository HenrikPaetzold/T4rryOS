// One row per row of NOTICES in logic/Notices.h, which decides when it stands and how it chimes.
// Texts: T.notices.<name>. title: key of another title; text: the paragraphs.
// The first button sits beside the title, with `choice` all below the text.
// Every button answers the notice, then runs `then`; `run` replaces the answer.
var NOTICES = {
  poweredOn: {
    choice: true,
    text: function (s) {
      var x = T.notices.poweredOn, first = [];
      if (s.offDays >= 1) first.push(t(x.off, { days: dayWord(s.offDays) }));
      if (s.socValid && !counterTrusted(s)) first.push(x.full);
      return (first.length ? [first.join(" ")] : []).concat(x.text);
    },
    buttons: [{ text: "plan", then: showTripCard }, { text: "park" }]
  },
  unplugShore: { text: function () { return [T.notices.unplugShore.text]; }, buttons: [{ text: "ok" }] },
  tripSoon: {
    title: function (s) {
      var day = function (unix) { return new Date(unix * 1000).toDateString(); };
      return day(s.unixTime) === day(s.tripEndUnix) ? "today" : "title";
    },
    text: function (s) { return s.capping && counterTrusted(s) ? [T.notices.tripSoon.text] : []; },
    buttons: [
      { text: "ok" },
      { text: "extend", run: function () {
        sendChange("/api/trip", "endUnix=" + (S.tripEndUnix + DAY), T.trip.changed, T.trip.notApplied);
      } }
    ]
  },
  tripOver: { choice: true, text: afterTrip, buttons: [{ text: "park" }, { text: "next", then: showTripCard }] },
  tripEnded: { choice: true, text: afterTrip, buttons: [{ text: "park" }, { text: "next", then: showTripCard }] }
};

function afterTrip() { return [T.notices.afterTrip]; }
function showTripCard() { q("tripCard").scrollIntoView({ behavior: "smooth", block: "center" }); }

// Off for months: the storage target give or take PARK_BAND, never below PARK_MIN.
// PARK_LOW_V: OCV_TRUST_LOW_V in Config.h.
var PARK_BAND = 15, PARK_MIN = 35, PARK_LOW_V = 13.05;

function parkingText(s) {
  var x = T.parking, lowest = Math.max(PARK_MIN, s.storagePct - PARK_BAND);
  if (!s.socValid || (s.socUnknown && s.currentA > 0.5)) return x.unknown;
  if (s.socUnknown) return s.busV < PARK_LOW_V ? x.low : x.ready;
  if (s.socPercent < lowest) return x.low;
  if (s.socPercent <= s.storagePct + PARK_BAND) return x.ready;

  // Down to the storage target on the strongest day's use, so weaker days end above it.
  if (!counterTrusted(s) || s.dailySource !== "measured" || !(s.dailyAh > 0)) return [x.high, x.runOpen];
  var perDay = s.dailyAh / s.capacityAh * 100;
  var time = runTime((s.socPercent - s.storagePct) / perDay), max = runTime((s.socPercent - lowest) / perDay);
  return [x.high, t(time === max ? x.runSame : x.run, { time: time, max: max })];
}

// Rounded down.
function runTime(d) {
  if (d >= 1) return dayWord(Math.floor(d));
  var h = Math.max(1, Math.floor(d * 24));
  return t(h === 1 ? T.unit.hour : T.unit.hours, { n: h });
}

// "Landstrom +15 A noch etwa 1 Std 35 Min", with the dot of the live badge. Empty while not charging.
function chargingHtml(s) {
  if (!s.chargeSource || s.chargeSource === "none") return "";
  var x = T.parking;
  return '<p class="now"><i></i>' + (x.source[s.chargeSource] || x.source.unknown) +
    " <b>" + t(x.amps, { a: Math.round(s.currentA) }) + "</b>" +
    (s.chargeLeftMin > 0 ? " <span>" + t(x.left, { time: chargeTime(s.chargeLeftMin) }) + "</span>" : "") + "</p>";
}

// Rounded up to 5 minutes.
function chargeTime(min) {
  var m = Math.ceil(min / 5) * 5;
  return m % 60 || m >= 1440 ? span(m * 60) : t(m === 60 ? T.unit.hour : T.unit.hours, { n: m / 60 });
}

// Without a trip, until one starts. No notice of the firmware: nothing to answer, no chime.
var chargeSaved = false;
function parkedHtml(s) {
  var x = T.parking, text = parkingText(s), ready = text === x.ready, shore = s.chargeSource === "shore";
  var now = chargingHtml(s), lines = [s.targetPercent < 100 ? t(x.spared, { pct: Math.round(s.storagePct) }) : x.full];
  if (text === x.low && now) lines.push(x.low[0]);
  else if (text[0] === x.high && shore) lines.push(x.high, x.unplugRun);
  else lines = lines.concat(text, ready && shore ? [x.unplugOff] : []);
  if (!ready) chargeSaved = false;
  if (chargeSaved) lines.push("<b>" + x.saved + "</b>");
  return noteHtml(x.title, '<button onclick="showTripCard()">' + x.next + "</button>", lines,
    now, ready && !chargeSaved ? '<button class="p" onclick="saveCharge()">' + T.notices.ok + "</button>" : "");
}

function saveCharge() {
  post("/api/action", "do=save").then(function (r) {
    chargeSaved = r.ok;
    if (!r.ok) banner(false, t(T.banner.failed, { err: errText(r.error) }));
    drawNotices(S);
  });
}

function noteHtml(title, beside, lines, now, below) {
  return '<div class="note ask"><div class="ttl"><strong>' + title + "</strong>" + beside + "</div>" +
    lines.map(function (p) { return "<p>" + p + "</p>"; }).join("") + now +
    (below ? '<div class="acts">' + below + "</div>" : "") + "</div>";
}

function noticeHtml(name, s) {
  var n = NOTICES[name], x = T.notices[name];
  var btns = n.buttons.map(function (b, i) {
    return "<button" + (i ? "" : ' class="p"') + " onclick=\"tapNotice('" + name + "'," + i + ')">' +
      (x[b.text] || T.notices[b.text]) + "</button>";
  });
  var beside = n.choice ? "" : btns.shift();
  return noteHtml(x[n.title ? n.title(s) : "title"], beside, n.text(s), "", btns.join(""));
}

var noticesShown = "";
function drawNotices(s) {
  var names = (s.notices || "").split(",").filter(function (n) { return NOTICES[n]; });
  var html = names.map(function (n) { return noticeHtml(n, s); }).join("");
  // First the choice, then the card.
  if (!running() && !names.some(function (n) { return NOTICES[n].choice; })) html += parkedHtml(s);
  if (html !== noticesShown) q("notices").innerHTML = noticesShown = html;
}

function tapNotice(name, i) {
  var b = NOTICES[name].buttons[i];
  if (b.run) b.run();
  else sendChange("/api/notice", "name=" + name, "", T.banner.failed, b.then);
}
