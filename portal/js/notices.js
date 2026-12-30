// One row per row of NOTICES in logic/Notices.h, which decides when it stands and how it chimes.
// Texts: T.notices.<name>. title: key of another title; text: the paragraphs.
// The first button sits beside the title.
// Every button answers the notice, then runs `then`; `run` replaces the answer.
var NOTICES = {
  tripSoon: {
    title: function (s) {
      var day = function (unix) { return new Date(unix * 1000).toDateString(); };
      return day(s.unixTime) === day(s.tripEndUnix) ? "today" : "title";
    },
    text: function (s) { return counterTrusted(s) ? [T.notices.tripSoon.text] : []; },
    buttons: [
      { text: "ok" },
      { text: "extend", run: function () {
        sendChange("/api/trip", "endUnix=" + (S.tripEndUnix + DAY), T.trip.changed, T.trip.notApplied);
      } }
    ]
  },
  tripOver: { text: parkingText, buttons: [{ text: "ok" }, { text: "next", then: showTripCard }] },
  tripEnded: { text: parkingText, buttons: [{ text: "ok" }, { text: "next", then: showTripCard }] }
};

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

function noticeHtml(name, s) {
  var n = NOTICES[name], x = T.notices[name];
  var btns = n.buttons.map(function (b, i) {
    return "<button" + (i ? "" : ' class="p"') + " onclick=\"tapNotice('" + name + "'," + i + ')">' +
      (x[b.text] || T.notices[b.text]) + "</button>";
  });
  return '<div class="note ask"><div class="ttl"><strong>' + x[n.title ? n.title(s) : "title"] + "</strong>" +
    (btns[0] || "") + "</div>" + n.text(s).map(function (p) { return "<p>" + p + "</p>"; }).join("") +
    (btns.length > 1 ? '<div class="acts">' + btns.slice(1).join("") + "</div>" : "") + "</div>";
}

var noticesShown = "";
function drawNotices(s) {
  var html = (s.notices || "").split(",").filter(function (n) { return NOTICES[n]; })
    .map(function (n) { return noticeHtml(n, s); }).join("");
  if (html !== noticesShown) q("notices").innerHTML = noticesShown = html;
}

function tapNotice(name, i) {
  var b = NOTICES[name].buttons[i];
  if (b.run) b.run();
  else sendChange("/api/notice", "name=" + name, "", T.banner.failed, b.then);
}
