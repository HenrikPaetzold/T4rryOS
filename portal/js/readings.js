var EMPTY_MS = 30000, readsAt = 0;

function drawReadings(rows) {
  q("readCard").hidden = !rows.length;
  q("reads").innerHTML = rows.map(function (r) {
    return "<div><small>" + r.label + "</small><b>" +
      (r.text !== null ? r.text : fmt(r.value, r.decimals, r.unit)) + "</b></div>";
  }).join("");
}

function loadReadings() {
  if (Date.now() < readsAt) return;
  getJSON("/api/readings").then(function (rows) {
    readsAt = rows.length ? 0 : Date.now() + EMPTY_MS;
    drawReadings(rows);
  }).catch(function () {});
}
