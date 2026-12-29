// Loaded last. The portal times out once polling stops.

function polling() { return document.visibilityState === "visible" && !paused && !exportBusy; }

function schedule() {
  clearInterval(pollTimer);
  pollTimer = null;
  if (polling()) pollTimer = setInterval(tick, POLL_MS);
}

function resume() {
  lastUse = Date.now();
  if (exportBusy || document.visibilityState !== "visible" || (!paused && pollTimer)) return;
  paused = false;
  resumedAt = Date.now();
  tick();
  schedule();
  drawLive();
}

["pointerdown", "keydown", "touchstart", "scroll"].forEach(function (ev) {
  addEventListener(ev, function () {
    lastUse = Date.now();
    if (paused) resume();
  }, { passive: true });
});

document.addEventListener("visibilitychange", function () {
  if (document.visibilityState === "visible") resume();
  else { schedule(); drawLive(); }
});

try {
  if (sessionStorage.getItem("reconnected")) {
    sessionStorage.removeItem("reconnected");
    banner(true, T.live.reconnected);
  }
} catch (e) {}

tick();
schedule();

setInterval(function () {
  if (polling() && Date.now() - lastUse > IDLE_MS) { paused = true; schedule(); }
  drawLive();
  if (S.unixTime && liveOn) drawTrip();
  if (liveOn && (S.blockReason === "delay" || S.blockReason === "minoff")) drawPill();
}, 1000);
