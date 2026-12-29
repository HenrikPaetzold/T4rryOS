// data-set: a SPEC key; data-hour; data-pin; data-ask with data-label, data-do, data-hint.

function specOf(key) { return SPEC.filter(function (sp) { return sp.key === key; })[0]; }

function each(sel, fn) { [].forEach.call(document.querySelectorAll(sel), fn); }

function pinField(id) {
  return "<label>" + T.settings.pin + '</label><input id="' + id +
    '" type="password" inputmode="numeric" pattern="[0-9]*" autocomplete="off">';
}

function stepper(box, id, mode, step) {
  box.innerHTML = '<button type="button">−</button><input id="' + id + '" inputmode="' + mode +
    '"><button type="button">+</button>';
  box.firstChild.onclick = function () { step(-1); };
  box.lastChild.onclick = function () { step(1); };
}

each("[data-set]", function (box) {
  var k = box.getAttribute("data-set");
  stepper(box, k, specOf(k).decimals ? "decimal" : "numeric", function (d) { stepF(k, d); });
});

each("[data-hour]", function (box) {
  var id = box.getAttribute("data-hour");
  stepper(box, id, "numeric", function (d) { stepH(id, d); });
});

each("[data-pin]", function (box) { box.outerHTML = pinField(box.getAttribute("data-pin")); });

each("[data-ask]", function (box) {
  var a = box.getAttribute("data-ask"), hint = box.getAttribute("data-hint"),
      label = tk(box.getAttribute("data-label")), go = tk(box.getAttribute("data-do") || box.getAttribute("data-label"));
  box.innerHTML = '<button class="wide bad" id="' + a + 'Btn" onclick="pinAsk(\'' + a + '\')">' + label + "</button>" +
    (hint ? '<p class="hint">' + tk(hint) + "</p>" : "") +
    '<div id="' + a + 'Ask" hidden>' + pinField(a + "Pin") + '<div class="pair gap">' +
    '<button onclick="pinCancel(\'' + a + '\')">' + T.settings.cancel + "</button>" +
    '<button class="p bad" onclick="pinDo(\'' + a + '\')">' + go + "</button></div></div>";
});

each('input[pattern="[0-9]*"]', function (el) {
  el.addEventListener("input", function () {
    var v = this.value.replace(/[^0-9]/g, "");
    if (v !== this.value) this.value = v;
  });
});
