// Runs the portal scripts in a Node vm with a minimal DOM.

import fs from "node:fs";
import path from "node:path";
import vm from "node:vm";
import { fileURLToPath } from "node:url";

const PAGE = path.join(path.dirname(fileURLToPath(import.meta.url)), "../../portal");

class ClassList {
  constructor() { this.set = new Set(); }
  add(c) { this.set.add(c); }
  remove(c) { this.set.delete(c); }
  contains(c) { return this.set.has(c); }
  toggle(c, on) { if (on === undefined) on = !this.set.has(c); on ? this.set.add(c) : this.set.delete(c); return on; }
}

class Element {
  constructor(id) {
    this.id = id;
    this.textContent = "";
    this.innerHTML = "";
    this.value = "";
    this.hidden = false;
    this.open = false;
    this.className = "";
    this.style = { setProperty(k, v) { this[k] = v; } };
    this.offsetHeight = 0;
    this.classList = new ClassList();
    this.firstChild = { textContent: "" };
    this.listeners = {};
  }
  addEventListener(ev, fn) { (this.listeners[ev] = this.listeners[ev] || []).push(fn); }
  click() { this.clicked = (this.clicked || 0) + 1; }
  remove() {}
  scrollIntoView() { this.scrolledTo = true; }
  appendChild() {}
  contains(el) { return el === this; }
  querySelector() { return new Element(""); }
  querySelectorAll() { return []; }
}

// Settle fetch() calls with respond() or fail().
export function loadPortal() {
  const els = {};
  const el = (id) => (els[id] = els[id] || new Element(id));
  const requests = [];
  const document = {
    visibilityState: "visible",
    body: new Element("body"),
    activeElement: null,
    getElementById: el,
    createElement: () => new Element(""),
    querySelectorAll: () => [],
    addEventListener() {},
  };
  const timers = [];
  const ctx = {
    document,
    window: {},
    console,
    Date, Math, JSON, Object, String, Number, isNaN, parseFloat, encodeURIComponent, Promise, Error,
    Blob: class { constructor(parts) { this.parts = parts; } },
    URL: { createObjectURL: () => "blob:csv", revokeObjectURL() {} },
    performance: { now: () => 0 },
    requestAnimationFrame: () => 0,
    matchMedia: () => ({ matches: false }),
    addEventListener() {},
    scrollY: 0,
    scrollBy: (x, y) => { ctx.scrollY += y; },
    ResizeObserver: class { observe() {} },
    setTimeout: (fn, ms) => { timers.push({ fn, ms }); return timers.length; },
    clearTimeout() {},
    setInterval: () => 1,
    clearInterval() {},
    confirm: () => true,
    location: { reloads: 0, reload() { this.reloads++; } },
    fetch: (url, opts) => new Promise((resolve, reject) => requests.push({ url, opts, resolve, reject })),
  };
  ctx.window = ctx;
  vm.createContext(ctx);

  const html = fs.readFileSync(path.join(PAGE, "index.html"), "utf8");
  for (const m of html.matchAll(/<script src="([^"]+)"><\/script>/g)) {
    vm.runInContext(fs.readFileSync(path.join(PAGE, m[1]), "utf8"), ctx, { filename: m[1] });
  }

  async function respond(url, body, ok = true) {
    const i = requests.findIndex((r) => r.url === url);
    if (i < 0) throw new Error("no pending request for " + url);
    const [r] = requests.splice(i, 1);
    r.resolve({ ok, status: ok ? 200 : 500, json: async () => body,
                text: async () => (typeof body === "string" ? body : JSON.stringify(body)) });
    await new Promise((res) => setImmediate(res));
    await new Promise((res) => setImmediate(res));
  }
  async function fail(url) {
    const i = requests.findIndex((r) => r.url === url);
    const [r] = requests.splice(i, 1);
    r.reject(new Error("offline"));
    await new Promise((res) => setImmediate(res));
    await new Promise((res) => setImmediate(res));
  }
  const run = (code) => vm.runInContext(code, ctx);
  // Runs the timers set with exactly this delay.
  function elapse(ms) {
    const due = timers.filter((t) => t.ms === ms);
    for (const t of due) timers.splice(timers.indexOf(t), 1);
    for (const t of due) t.fn();
  }
  return { ctx, el, run, requests, respond, fail, elapse };
}

// A healthy /api/status reading.
export function status(over = {}) {
  const now = Math.floor(Date.now() / 1000);
  return Object.assign({
    socPercent: 62.4, socValid: true, remainingAh: 62.4, daysLeft: 2, synced: true, stale: false,
    busV: 13.24, currentA: -4.2, tempC: 18.5, tempValid: true, chargeEnabled: true,
    blockReason: "none", waitRemainingS: 0, chargeWhileCritical: false, bypassClosed: false,
    bpWarning: false, implausible: false, targetPercent: 63, tripDays: 0, tripEndUnix: 0,
    tripDaysLeft: 0, notices: "", offDays: 0, capping: true, chargeSource: "none", chargeLeftMin: 0, pinSet: false, capacityAh: 100, dailyAh: 14.2, dailySource: "measured",
    reservePct: 20, storagePct: 55, manualDailyAh: 0, bpCutoffV: 11.8,
    quietOn: false, quietFromHour: 21, quietToHour: 6,
    logClear: "idle",
    clockValid: true, unixTime: now, uptimeS: 3600, lastSyncUnix: now - 2 * 86400,
  }, over);
}
