// One row per row of NOTICES in logic/Notices.h, which decides when it stands and how it chimes.
// Texts: T.notices.<name>. title: key of another title. The first button sits beside the title.
// Every button answers the notice, then runs `then`; `run` replaces the answer.
var NOTICES = {
  tripSoon: {
    title: function (s) {
      var day = function (unix) { return new Date(unix * 1000).toDateString(); };
      return day(s.unixTime) === day(s.tripEndUnix) ? "today" : "title";
    },
    buttons: [
      { text: "ok" },
      { text: "extend", run: function () {
        sendChange("/api/trip", "endUnix=" + (S.tripEndUnix + DAY), T.trip.changed, T.trip.notApplied);
      } }
    ]
  },
  tripOver: {
    buttons: [
      { text: "ok" },
      { text: "next", then: function () { q("tripCard").scrollIntoView({ behavior: "smooth", block: "center" }); } }
    ]
  }
};

function noticeHtml(name, s) {
  var n = NOTICES[name], x = T.notices[name];
  var btns = n.buttons.map(function (b, i) {
    return "<button" + (i ? "" : ' class="p"') + " onclick=\"tapNotice('" + name + "'," + i + ')">' +
      (x[b.text] || T.notices[b.text]) + "</button>";
  });
  return '<div class="note ask"><div class="ttl"><strong>' + x[n.title ? n.title(s) : "title"] + "</strong>" +
    (btns[0] || "") + "</div>" + x.text.map(function (p) { return "<p>" + p + "</p>"; }).join("") +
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
