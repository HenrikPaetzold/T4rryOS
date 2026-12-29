var calmMotion = matchMedia("(prefers-reduced-motion:reduce)").matches;

function resizeSmooth(el, change) {
  var d = el.closest("details");
  var from = el.getBoundingClientRect().height, fade = +getComputedStyle(el).opacity;
  change();
  if (!d.open || d.classList.contains("closing")) return;
  // The end handler only lifts the click guard.
  el.getAnimations().forEach(function (a) { a.cancel(); });
  delete d.dataset.busy;
  var to = el.scrollHeight;
  if (calmMotion || Math.abs(to - from) < 1) return;
  el.animate({ height: [from + "px", to + "px"], opacity: [fade, 1] },
    { duration: 240, easing: "cubic-bezier(.2,.7,.2,1)" });
}

document.querySelectorAll("details").forEach(function (d) {
  var content = d.querySelector(".acc");

  d.querySelector("summary").addEventListener("click", function (e) {
    e.preventDefault();
    if (d.dataset.busy) return;
    var closing = d.open;
    d.dataset.busy = 1;
    if (closing) d.classList.add("closing");
    else d.open = true;

    if (!closing && d.id === "logCard") loadLog();

    var h = content.scrollHeight + "px";
    var anim = content.animate(
      { height: closing ? [h, "0px"] : ["0px", h], opacity: closing ? [1, 0] : [0, 1] },
      { duration: calmMotion ? 0 : 280, easing: "cubic-bezier(.2,.7,.2,1)" });
    anim.onfinish = function () {
      if (closing) { d.open = false; d.classList.remove("closing"); }
      delete d.dataset.busy;
    };
  });
});
