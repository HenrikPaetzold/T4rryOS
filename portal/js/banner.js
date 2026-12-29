var bTimer = null, held = null;   // held: waits for the intro
var room = 0;                     // px the page is moved down

// ms: default 4 s, 8 s for a failure.
function banner(ok, text, ms) {
  if (q("head").classList.contains("intro")) { held = [ok, text, ms]; return; }
  var b = q("banner");
  b.textContent = text;
  b.className = "banner " + (ok ? "ok" : "bad");
  b.hidden = false;
  clearTimeout(bTimer);
  bTimer = setTimeout(function () { b.hidden = true; }, ms || (ok ? 4000 : 8000));
}

function introDone() {
  if (held) banner.apply(null, held);
  held = null;
  drawLive();
}

// Scrolled down: keep the content still under the finger.
function makeRoom() {
  var h = q("toasts").offsetHeight, top = scrollY < q("head").offsetHeight + room;
  var want = h && (top || room) ? h + 16 : 0, by = want - room;
  if (!by) return;
  room = want;
  document.body.classList.toggle("jump", !top);
  document.body.style.setProperty("--room", want + "px");
  if (!top) scrollBy(0, by);
}
new ResizeObserver(makeRoom).observe(q("toasts"));
addEventListener("scroll", makeRoom, { passive: true });
