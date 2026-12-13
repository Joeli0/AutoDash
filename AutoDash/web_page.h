// AUTO DASH - the web setup page, served by the dash itself (no internet needed).
#pragma once
static const char WEB_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Auto Dash setup</title>
<style>
:root{--bg:#0b0d10;--card:#15191e;--line:#262c33;--btn:#1e242b;--text:#f2f4f5;--muted:#9aa3ad;--amber:#f5b301;--green:#22c55e;--red:#ef4444;--blue:#3b9eff}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--text);font:16px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
header{position:sticky;top:0;z-index:5;background:var(--bg);border-bottom:1px solid var(--line);padding:12px 16px;display:flex;flex-wrap:wrap;gap:12px;align-items:center}
header h1{font-size:20px;margin:0 auto 0 0}
.pill{font-size:13px;padding:4px 10px;border-radius:99px;background:var(--btn);color:var(--muted)}
.pill.ok{color:var(--green)}.pill.warn{color:var(--amber)}.pill.bad{color:var(--red)}
.layout{display:grid;grid-template-columns:200px 1fr;max-width:1100px;margin:0 auto}
nav{position:sticky;top:61px;align-self:start;padding:16px 8px 16px 16px;display:flex;flex-direction:column;gap:4px}
nav button{text-align:left;background:none;border:0;border-radius:10px;color:var(--muted);font-weight:600;padding:0 14px;min-height:44px}
nav button:hover{background:var(--btn);color:var(--text)}
nav button.on{background:var(--btn);color:var(--amber);box-shadow:inset 3px 0 0 var(--amber)}
main{padding:16px;display:grid;gap:16px;align-content:start;min-width:0}
.pane{display:none;gap:16px}.pane.on{display:grid}
@media (max-width:720px){
  .layout{grid-template-columns:1fr}
  nav{top:61px;z-index:4;background:var(--bg);flex-direction:row;overflow-x:auto;padding:8px 12px;border-bottom:1px solid var(--line)}
  nav button{flex:0 0 auto;white-space:nowrap}
  nav button.on{box-shadow:inset 0 -3px 0 var(--amber)}
  main .trow{grid-template-columns:1fr 1fr;padding-bottom:8px;border-bottom:1px solid var(--line)}
  main .trow > span:empty{display:none}
}
section{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:16px}
section h2{font-size:15px;letter-spacing:.06em;text-transform:uppercase;color:var(--muted);margin:0 0 4px}
section p.hint{color:var(--muted);font-size:14px;margin:0 0 12px}
.grid{display:grid;gap:10px 14px;grid-template-columns:repeat(auto-fill,minmax(210px,1fr))}
label{display:flex;flex-direction:column;gap:4px;font-size:14px;color:var(--muted)}
label.check{flex-direction:row;align-items:center;gap:8px;color:var(--text)}
input,select{font:inherit;color:var(--text);background:var(--bg);border:1px solid #333a42;border-radius:8px;padding:9px 10px;min-height:42px;width:100%}
input[type=checkbox]{width:20px;height:20px;min-height:0;accent-color:var(--amber)}
input:focus,select:focus{outline:2px solid var(--blue);outline-offset:1px}
.row{display:grid;grid-template-columns:28px 1fr auto;gap:10px;align-items:center;padding:6px 0;border-top:1px solid var(--line)}
.row:first-of-type{border-top:0}
.row .n{color:var(--muted);font-size:14px}
.live{display:grid;grid-template-columns:repeat(auto-fill,minmax(130px,1fr));gap:10px}
.live div{background:var(--bg);border-radius:10px;padding:10px}
.live b{display:block;font-size:24px}
.live span{color:var(--muted);font-size:13px}
.bar{position:sticky;bottom:0;background:var(--bg);border-top:1px solid var(--line);padding:12px 16px;display:flex;flex-wrap:wrap;gap:10px;align-items:center}
button{font:inherit;font-weight:600;min-height:44px;padding:0 18px;border-radius:10px;border:1px solid #333a42;background:var(--btn);color:var(--text);cursor:pointer}
button.primary{background:var(--amber);border-color:var(--amber);color:#111}
button:disabled{opacity:.5;cursor:default}
#msg{flex:1 1 240px;font-size:15px}
#msg.ok{color:var(--green)}#msg.err{color:var(--red)}
.actions{display:flex;flex-wrap:wrap;gap:10px;margin-top:8px}
.liveline{background:var(--bg);border-radius:10px;padding:10px 12px;margin:10px 0;font-size:15px}
.liveline b{color:var(--amber)}
.liveline.off{color:var(--muted)}
.liveline.bad{color:var(--red)}
.sub{margin-top:12px}
.sub h3{font-size:14px;color:var(--muted);margin:0 0 8px;font-weight:600}
.trow{display:grid;grid-template-columns:1fr 1fr auto auto;gap:8px;align-items:end;margin-bottom:8px}
.arow{display:flex;flex-wrap:wrap;gap:8px 12px;align-items:end;padding:10px 0;border-bottom:1px solid var(--line)}
.arow label{flex:1 1 120px}.arow label.check{flex:0 0 auto;padding-bottom:10px}
.colsel{display:flex;align-items:center;gap:8px}.colsel select{flex:1}
.swatch{width:18px;height:18px;border-radius:50%;flex:0 0 auto;border:1px solid var(--line)}
.iorow{display:flex;flex-wrap:wrap;gap:8px 12px;align-items:end;padding:8px 0;border-top:1px solid var(--line)}
.iorow:first-of-type{border-top:0}
.iorow .name{flex:1 1 140px;font-weight:600;padding-bottom:10px}
.iorow label{flex:0 0 110px}
.iorow label.check{flex:0 0 auto;padding-bottom:10px}
.iorow .state{flex:0 0 60px;padding-bottom:10px;color:var(--muted)}
.iorow .state.on{color:var(--green);font-weight:700}
button.small{min-height:42px;padding:0 12px;font-weight:500}
label.wide{grid-column:1/-1}
</style>
</head>
<body>
<header>
  <h1>Auto Dash setup</h1>
  <span class="pill" id="ver">-</span>
  <span class="pill" id="eng">-</span>
</header>
<div class="layout">
<nav id="nav" aria-label="Setup sections"></nav>
<main id="main">
  <div class="pane" id="pane-live">
    <section>
      <h2>Live readings</h2>
      <div class="live" id="live"><div><b>-</b><span>Loading</span></div></div>
    </section>
  </div>
  <p id="loading">Loading settings...</p>
</main>
</div>
<div class="bar">
  <span id="msg"></span>
  <button id="reload" type="button">Undo changes</button>
  <button id="save" class="primary" type="button" disabled>Save to dash</button>
</div>
<script>
const COLORS = ["green","blue","amber","red"];
let cfg = null, dirty = false, engineRunning = false;
const $ = s => document.querySelector(s);

function el(tag, attrs, ...kids) {
  const e = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs || {})) {
    if (k === "text") e.textContent = v;
    else if (k.startsWith("on")) e.addEventListener(k.slice(2), v);
    else if (v === true) e.setAttribute(k, "");
    else if (v !== false && v != null) e.setAttribute(k, v);
  }
  for (const k of kids) if (k != null) e.append(k);
  return e;
}
function msg(text, kind) { const m = $("#msg"); m.textContent = text || ""; m.className = kind || ""; }
function markDirty() { dirty = true; $("#save").disabled = engineRunning; msg("Unsaved changes"); }

// The dash serves one request at a time, so requests wait their turn here,
// and a dropped connection is retried a couple of times before giving up.
let queue = Promise.resolve();
function api(path, opts) {
  const run = async () => {
    let lastErr;
    for (let i = 0; i < 3; i++) {
      try {
        const r = await fetch(path, Object.assign({ cache: "no-store" }, opts));
        const t = await r.text();
        if (!r.ok) throw Object.assign(new Error(t || ("HTTP " + r.status)), { fromDash: true });
        return t ? JSON.parse(t) : {};
      } catch (e) {
        if (e.fromDash) throw e;                       // the dash answered with an error: don't retry
        lastErr = e;
        await new Promise(res => setTimeout(res, 400 * (i + 1)));
      }
    }
    throw new Error("The dash didn't answer (" + lastErr.message + "). Check it's still in web setup.");
  };
  const p = queue.then(run, run);
  queue = p.catch(() => {});
  return p;
}

// --- input helpers bound to a path inside cfg
function get(path) { return path.split(".").reduce((o, k) => o[k], cfg); }
function set(path, v) { const ks = path.split("."); const last = ks.pop(); ks.reduce((o, k) => o[k], cfg)[last] = v; markDirty(); }
function num(text, path, step, unit) {
  return el("label", {}, text + (unit ? " (" + unit + ")" : ""),
    el("input", { type: "number", step: step || "any", value: get(path), oninput: e => set(path, parseFloat(e.target.value)) }));
}
function txt(text, path, max) {
  return el("label", {}, text, el("input", { type: "text", maxlength: max, value: get(path), oninput: e => set(path, e.target.value) }));
}
function section(title, hint, ...body) {
  return el("section", {}, el("h2", { text: title }), hint ? el("p", { class: "hint", text: hint }) : null, ...body);
}

const PANES = [["live","Live"],["io","Inputs & outputs"],["switches","Switch panel"],["indicators","Indicators"],
               ["gauges","Gauge limits"],["climate","Climate"],["settings","Settings"]];
let currentPane = PANES.some(p => "#" + p[0] === location.hash) ? location.hash.slice(1) : "live";
function showPane(id) {
  currentPane = id;
  document.querySelectorAll(".pane").forEach(p => p.classList.toggle("on", p.id === "pane-" + id));
  document.querySelectorAll("#nav button").forEach(b => {
    const on = b.dataset.pane === id; b.classList.toggle("on", on);
    if (on) b.setAttribute("aria-current", "page"); else b.removeAttribute("aria-current");
  });
  if (location.hash !== "#" + id) history.replaceState(null, "", "#" + id);
}
$("#nav").append(...PANES.map(([id, name]) =>
  el("button", { type: "button", "data-pane": id, text: name, onclick: () => { showPane(id); window.scrollTo(0, 0); } })));
showPane(currentPane);

// ---------------------------------------------------------------- inputs & outputs
const GAUGE_IN = [
  { key: "oil",     name: "Oil pressure", unit: "psi" },
  { key: "coolant", name: "Coolant temperature", unit: "°F" },
  { key: "volts",   name: "Battery voltage", unit: "V" },
  { key: "fuel",    name: "Fuel level", unit: "%" },
];
const PRESETS = {
  oil: [
    ["0.5-4.5 V sensor, 0-100 psi", { kind: "linear", mv1: 500, val1: 0, mv2: 4500, val2: 100, faultLow: 250, faultHigh: 4800 }],
    ["0.5-4.5 V sensor, 0-150 psi", { kind: "linear", mv1: 500, val1: 0, mv2: 4500, val2: 150, faultLow: 250, faultHigh: 4800 }],
    ["0.5-4.5 V sensor, 0-200 psi", { kind: "linear", mv1: 500, val1: 0, mv2: 4500, val2: 200, faultLow: 250, faultHigh: 4800 }],
    ["VDO-style sender 10-184 ohm, 0-80 psi (100 ohm pull-up)", { kind: "resistive", pullup: 100, supply: 5000, table: [[10, 0], [184, 80]], faultLow: 0, faultHigh: 4900 }],
  ],
  coolant: [
    ["GM 2-wire sensor 12146312 style (1k ohm pull-up)", { kind: "resistive", pullup: 1000, supply: 5000,
      table: [[132, 230], [177, 212], [241, 194], [332, 176], [667, 140], [1459, 104], [3520, 68], [9420, 32]], faultLow: 100, faultHigh: 4900 }],
    ["VDO-style 120 °C sender (100 ohm pull-up)", { kind: "resistive", pullup: 100, supply: 5000,
      table: [[23, 248], [38, 212], [51, 194], [70, 176], [134, 140], [291, 104]], faultLow: 0, faultHigh: 4900 }],
  ],
  volts: [
    ["3:1 divider (20k + 10k), reads up to 30 V", { kind: "linear", mv1: 0, val1: 0, mv2: 5000, val2: 15, faultLow: 0, faultHigh: 0 }],
    ["2:1 divider (10k + 10k), reads up to 20 V", { kind: "linear", mv1: 0, val1: 0, mv2: 5000, val2: 10, faultLow: 0, faultHigh: 0 }],
  ],
  fuel: [
    ["240-33 ohm sender (US standard), 100 ohm pull-up", { kind: "resistive", pullup: 100, supply: 5000, table: [[33, 100], [240, 0]], faultLow: 0, faultHigh: 4900 }],
    ["0-90 ohm sender (GM), 100 ohm pull-up", { kind: "resistive", pullup: 100, supply: 5000, table: [[0, 0], [90, 100]], faultLow: 0, faultHigh: 4900 }],
    ["73-10 ohm sender (Ford), 100 ohm pull-up", { kind: "resistive", pullup: 100, supply: 5000, table: [[10, 100], [73, 0]], faultLow: 0, faultHigh: 4900 }],
  ],
};
let lastStatus = null;

// Same maths as the dash, so the preview follows unsaved edits.
function convert(x, mv) {
  if (mv == null) return { val: null };
  if (x.faultLow > 0 && mv < x.faultLow) return { val: null, why: "below the fault limit (broken wire?)" };
  if (x.faultHigh > 0 && mv > x.faultHigh) return { val: null, why: "above the fault limit (open circuit?)" };
  if (x.kind === "linear") {
    if (x.mv1 === x.mv2) return { val: null, why: "the two points need different mV" };
    return { val: x.val1 + (mv - x.mv1) * (x.val2 - x.val1) / (x.mv2 - x.mv1) };
  }
  const sup = (cfg.io.ref5v.fix && lastStatus?.io?.refMv != null) ? lastStatus.io.refMv : x.supply;
  if (mv >= sup - 1) return { val: null, why: "open circuit" };
  const ohm = x.pullup * mv / (sup - mv);
  const t = x.table.filter(r => r[0] != null && r[1] != null && !isNaN(r[0]) && !isNaN(r[1])).sort((a, b) => a[0] - b[0]);
  if (t.length < 2) return { val: null, ohm, why: "the table needs 2 or more rows" };
  let val = t[t.length - 1][1];
  if (ohm <= t[0][0]) val = t[0][1];
  else for (let k = 1; k < t.length; k++) if (ohm <= t[k][0]) { val = t[k - 1][1] + (ohm - t[k - 1][0]) * (t[k][1] - t[k - 1][1]) / (t[k][0] - t[k - 1][0]); break; }
  return { val, ohm };
}

function chSelect(text, obj, prefix) {
  return el("label", {}, text, el("select", { onchange: e => { obj.ch = +e.target.value; markDirty(); updateLive(); } },
    ...[1, 2, 3, 4, 5, 6, 7, 8].map(n => el("option", { value: n, selected: n === obj.ch, text: prefix + n }))));
}
function addrInput(obj) {
  return el("label", {}, "Board address (0 = none)",
    el("input", { type: "number", min: 0, max: 247, step: 1, value: obj.addr,
                  oninput: e => { obj.addr = parseInt(e.target.value) || 0; markDirty(); updateLive(); } }));
}
function onum(text, obj, key, step) {
  return el("label", {}, text, el("input", { type: "number", step: step || "any", value: obj[key],
    oninput: e => { obj[key] = parseFloat(e.target.value); markDirty(); updateLive(); } }));
}

const ALERT_COLORS = [["red", "#EF4444"], ["orange", "#F97316"], ["amber", "#F5B301"], ["green", "#4ADE80"],
                      ["blue", "#60A5FA"], ["purple", "#C084FC"], ["white", "#E5E7EB"]];
const ALERT_SENSORS = [
  { key: "oil", name: "Oil pressure", unit: "psi", step: 1 }, { key: "coolant", name: "Coolant temperature", unit: "°F", step: 1 },
  { key: "volts", name: "Battery voltage", unit: "V", step: 0.1 }, { key: "fuel", name: "Fuel level", unit: "%", step: 1 },
  { key: "cab", name: "Cab temperature", unit: "°F", step: 1 }];
function alertSection(g) {
  cfg.alerts = cfg.alerts || {};
  const list = cfg.alerts[g.key] = cfg.alerts[g.key] || [];
  const body = el("div");
  const draw = () => {
    body.replaceChildren();
    if (!list.length) body.append(el("p", { class: "hint", text: "No warnings: the gauge always shows its normal colour." }));
    list.forEach((r, k) => {
      const dot = el("span", { class: "swatch" });
      const paint = () => dot.style.background = (ALERT_COLORS.find(c => c[0] === r.color) || ALERT_COLORS[2])[1];
      paint();
      body.append(el("div", { class: "arow" },
        el("label", {}, "When", el("select", { onchange: e => { r.above = e.target.value === "1"; markDirty(); } },
          el("option", { value: "0", selected: !r.above, text: "below" }), el("option", { value: "1", selected: r.above, text: "above" }))),
        el("label", {}, g.unit, el("input", { type: "number", step: g.step, value: r.val,
          oninput: e => { r.val = parseFloat(e.target.value); markDirty(); } })),
        el("label", {}, "Colour", el("span", { class: "colsel" }, dot, el("select", { onchange: e => { r.color = e.target.value; paint(); markDirty(); } },
          ...ALERT_COLORS.map(([c]) => el("option", { value: c, selected: c === r.color, text: c }))))),
        el("label", {}, "Banner", el("select", { onchange: e => { r.banner = +e.target.value; markDirty(); } },
          ...[[0, "None (colour only)"], [1, "Warning"], [2, "Alarm (flashing red)"]].map(([v, t]) =>
            el("option", { value: v, selected: v === r.banner, text: t })))),
        el("label", {}, "Banner text", el("input", { type: "text", maxlength: 19, placeholder: "automatic", value: r.text || "",
          oninput: e => { r.text = e.target.value.toUpperCase(); markDirty(); } })),
        el("label", { class: "check" }, el("input", { type: "checkbox", checked: r.run,
          onchange: e => { r.run = e.target.checked; markDirty(); } }), "Only with engine running"),
        el("button", { type: "button", class: "small", text: "Remove", onclick: () => { list.splice(k, 1); draw(); markDirty(); } })));
    });
    body.append(el("button", { type: "button", class: "small", text: "Add warning", disabled: list.length >= 4,
      onclick: () => { list.push({ above: g.key === "coolant" || g.key === "cab", val: 0, color: "amber", banner: 1, run: g.key === "oil", text: "" }); draw(); markDirty(); } }));
  };
  draw();
  return section(g.name + " warnings", "Up to 4. When more than one matches, the one with the strongest banner wins, then the most extreme value.", body);
}
function gaugeInputSection(g, idx) {
  const x = cfg.io.inputs[g.key];
  const body = el("div");
  const live = el("div", { class: "liveline", id: "live-" + g.key, text: "-" });
  const draw = () => {
    body.replaceChildren();
    const liveMv = () => lastStatus?.io?.inputs?.[idx]?.mv;
    const useLive = (fn) => el("button", { type: "button", class: "small", text: "Use reading now",
      onclick: () => { const mv = liveMv(); if (mv == null) { msg("No reading from this channel yet", "err"); return; } fn(mv); draw(); markDirty(); updateLive(); } });
    if (x.kind === "linear") {
      body.append(el("div", { class: "sub" }, el("h3", { text: "Calibration: two points" }),
        el("div", { class: "trow" }, onum("Point 1 (mV)", x, "mv1"), onum("= " + g.unit, x, "val1"), useLive(mv => x.mv1 = mv), el("span")),
        el("div", { class: "trow" }, onum("Point 2 (mV)", x, "mv2"), onum("= " + g.unit, x, "val2"), useLive(mv => x.mv2 = mv), el("span"))));
    } else {
      const rows = el("div");
      x.table.forEach((r, k) => rows.append(el("div", { class: "trow" },
        el("label", {}, "Sender ohms", el("input", { type: "number", step: "any", value: r[0], oninput: e => { r[0] = parseFloat(e.target.value); markDirty(); updateLive(); } })),
        el("label", {}, "= " + g.unit, el("input", { type: "number", step: "any", value: r[1], oninput: e => { r[1] = parseFloat(e.target.value); markDirty(); updateLive(); } })),
        el("button", { type: "button", class: "small", text: "Use reading now", onclick: () => {
          const c = convert(x, liveMv()); if (c.ohm == null) { msg("No ohms reading from this channel yet", "err"); return; }
          r[0] = Math.round(c.ohm * 10) / 10; draw(); markDirty(); updateLive(); } }),
        el("button", { type: "button", class: "small", text: "Remove", disabled: x.table.length <= 2,
          onclick: () => { x.table.splice(k, 1); draw(); markDirty(); updateLive(); } }))));
      body.append(el("div", { class: "grid sub" }, onum("Pull-up resistor (ohms)", x, "pullup"), onum("Pull-up supply (mV)", x, "supply", 1)),
        el("div", { class: "sub" }, el("h3", { text: "Sender ohms to " + g.unit }), rows,
          el("button", { type: "button", class: "small", text: "Add row", disabled: x.table.length >= 8,
            onclick: () => { x.table.push([0, 0]); draw(); markDirty(); } })));
    }
    body.append(el("div", { class: "grid sub" },
      onum("Fault if below (mV, 0 = off)", x, "faultLow", 1), onum("Fault if above (mV, 0 = off)", x, "faultHigh", 1)));
  };
  draw();
  const presets = el("select", { onchange: e => {
      const p = PRESETS[g.key][+e.target.value]; e.target.value = "";
      if (!p) return;
      Object.assign(x, JSON.parse(JSON.stringify(p[1])));
      kind.value = x.kind; draw(); markDirty(); updateLive(); msg("Loaded preset: " + p[0]); } },
    el("option", { value: "", text: "Load a preset..." }),
    ...PRESETS[g.key].map((p, i) => el("option", { value: i, text: p[0] })));
  const kind = el("select", { onchange: e => {
      x.kind = e.target.value;
      if (x.kind === "resistive" && (!x.table || x.table.length < 2)) x.table = [[0, 0], [100, 100]];
      draw(); markDirty(); updateLive(); } },
    el("option", { value: "linear", selected: x.kind === "linear", text: "Voltage / linear" }),
    el("option", { value: "resistive", selected: x.kind === "resistive", text: "Resistive sender" }));
  return section(g.name + " sensor", null,
    el("div", { class: "grid" }, addrInput(x), chSelect("Analog channel", x, "AI"),
      el("label", {}, "Sensor type", kind), el("label", {}, "Preset", presets)),
    live, body);
}

function ioPane() {
  const ind = el("div");
  cfg.io.indicators.forEach((p, i) => ind.append(el("div", { class: "iorow" },
    el("span", { class: "name", text: cfg.indicators[i].label }), addrInput(p), chSelect("Input", p, "DI"),
    el("label", { class: "check" }, el("input", { type: "checkbox", checked: p.invert, onchange: e => { p.invert = e.target.checked; markDirty(); } }), "Invert"),
    el("span", { class: "state", id: "ind-" + i, text: "-" }))));
  const sw = el("div");
  cfg.io.switches.forEach((p, i) => sw.append(el("div", { class: "iorow" },
    el("span", { class: "name", text: cfg.switches[i].label }), addrInput(p), chSelect("Relay", p, "Relay ")))); 
  return [
    section("Data source", "Use the RS485 bus test on the dash (Settings) to see which board addresses are connected.",
      el("label", { class: "check" }, el("input", { type: "checkbox", checked: cfg.io.demo,
        onchange: e => { cfg.io.demo = e.target.checked; markDirty(); } }),
        "Show demo data on the dash (turn off once your sensors are set up)"),
      el("p", { class: "hint sub", text: "Real channels are read either way, so you can calibrate below while demo data is on. Relays are only switched when demo data is off." })),
    section("5V sensor supply", "Wire the 5V rail to a spare analog channel (AI8) to watch it here. Readings outside 4-6 V are ignored.",
      el("div", { class: "grid" }, addrInput(cfg.io.ref5v), chSelect("Analog channel", cfg.io.ref5v, "AI")),
      el("label", { class: "check sub" }, el("input", { type: "checkbox", checked: cfg.io.ref5v.fix,
        onchange: e => { cfg.io.ref5v.fix = e.target.checked; markDirty(); updateLive(); } }),
        "Use the measured voltage for the coolant and fuel readings (instead of each sensor's 'pull-up supply')"),
      el("div", { class: "liveline", id: "live-ref5v", text: "-" })),
    ...GAUGE_IN.map(gaugeInputSection),
    section("Cab temperature sensor", "SHT30 RS485 probe on the bus. It ships at address 1: move it to 3 with the RS485 bus test (Change address) with only the sensor connected.",
      el("div", { class: "grid" },
        el("label", {}, "Sensor address (0 = none)", el("input", { type: "number", min: 0, max: 247, step: 1, value: cfg.io.cab.addr,
          oninput: e => { cfg.io.cab.addr = parseInt(e.target.value) || 0; markDirty(); updateLive(); } })),
        el("label", {}, "Reading scale", el("select", { onchange: e => { cfg.io.cab.div = +e.target.value; markDirty(); updateLive(); } },
          ...[[0, "Automatic"], [10, "Divide by 10"], [100, "Divide by 100"]].map(([v, t]) =>
            el("option", { value: v, selected: v === cfg.io.cab.div, text: t }))))),
      el("div", { class: "liveline", id: "live-cab", text: "-" })),
    section("Indicator inputs", "Which digital input lights each indicator. 'Invert' for switches that connect to ground when on.", ind),
    section("Switch outputs", "Which relay each switch tile drives.", sw),
  ];
}

function updateLive() {
  if (!cfg) return;
  const io = lastStatus?.io;
  GAUGE_IN.forEach((g, i) => {
    const box = document.getElementById("live-" + g.key); if (!box) return;
    const x = cfg.io.inputs[g.key];
    if (!x.addr) { box.className = "liveline off"; box.textContent = "Not connected (board address 0). The gauge shows --- and raises no alarm."; return; }
    const r = io?.inputs?.[i];
    if (!r || r.mv == null) { box.className = "liveline bad"; box.textContent = "No reading from board " + x.addr + " channel AI" + x.ch + ". Saved yet? Board powered and at that address?"; return; }
    const c = convert(x, r.mv);
    box.className = "liveline";
    box.replaceChildren("Reading now: " + r.mv + " mV" + (c.ohm != null ? " = " + c.ohm.toFixed(1) + " ohms" : "") + "  →  ",
      c.val == null ? el("span", { style: "color:var(--red)", text: "fault: " + (c.why || "no value") })
                    : el("b", { text: c.val.toFixed(g.unit === "V" ? 2 : 1) + " " + g.unit }));
  });
  const rb = document.getElementById("live-ref5v");
  if (rb) {
    const r = cfg.io.ref5v;
    if (!r.addr) { rb.className = "liveline off"; rb.textContent = "Not monitored (board address 0). Coolant and fuel use each sensor's 'pull-up supply' value."; }
    else if (io?.refMv == null) { rb.className = "liveline bad"; rb.textContent = "No reading between 4 and 6 V on board " + r.addr + " AI" + r.ch + ". Saved yet? 5V wired to that channel?"; }
    else { rb.className = "liveline"; rb.replaceChildren("Reading now: ", el("b", { text: (io.refMv / 1000).toFixed(3) + " V" }), r.fix ? "  (used for coolant and fuel)" : ""); }
  }
  const cb = document.getElementById("live-cab");
  if (cb) {
    const c = io?.cab;
    if (!cfg.io.cab.addr) { cb.className = "liveline off"; cb.textContent = "No cab sensor. Auto climate runs the blower at a fixed speed."; }
    else if (!c || c.f == null) { cb.className = "liveline bad"; cb.textContent = "No reading from address " + cfg.io.cab.addr + (c?.raw ? " (raw " + c.raw.join(" / ") + ")" : "") + ". Saved yet? Sensor powered and at that address?"; }
    else { cb.className = "liveline"; cb.replaceChildren("Reading now: ", el("b", { text: c.f.toFixed(1) + " °F, " + c.rh + " % humidity" }), "  (raw " + c.raw.join(" / ") + ")"); }
  }
  (io?.ind || []).forEach((v, i) => {
    const s = document.getElementById("ind-" + i); if (!s) return;
    const p = cfg.io.indicators[i];
    s.textContent = !p.addr ? "-" : v == null ? "no data" : (v ? "ON" : "off");
    s.className = "state" + (v ? " on" : "");
  });
}

function render() {
  const main = $("#main");
  main.querySelectorAll(".pane.cfg").forEach(s => s.remove());
  $("#loading")?.remove();

  const sw = el("div");
  cfg.switches.forEach((s, i) => sw.append(el("div", { class: "row" },
    el("span", { class: "n", text: i + 1 }),
    el("input", { type: "text", maxlength: 24, value: s.label, "aria-label": "Switch " + (i + 1) + " name",
                  oninput: e => { s.label = e.target.value; markDirty(); } }),
    el("label", { class: "check" }, el("input", { type: "checkbox", checked: s.momentary,
                  onchange: e => { s.momentary = e.target.checked; markDirty(); } }), "Hold only"))));

  const ind = el("div");
  cfg.indicators.forEach((s, i) => ind.append(el("div", { class: "row" },
    el("span", { class: "n", text: i + 1 }),
    el("input", { type: "text", maxlength: 16, value: s.label, "aria-label": "Indicator " + (i + 1) + " name",
                  oninput: e => { s.label = e.target.value; markDirty(); } }),
    el("select", { "aria-label": "Indicator " + (i + 1) + " color", onchange: e => { s.color = e.target.value; markDirty(); } },
      ...COLORS.map(c => el("option", { value: c, selected: c === s.color, text: c }))))));

  const panes = [
    ["io", ioPane()],
    ["switches", [
      section("Switch panel", "Names of the 8 relay switches. 'Hold only' = on while your finger is on it (horn).", sw)]],
    ["indicators", [
      section("Indicator lights", "Names and colors of the 6 indicator lights on the engine page. Shown exactly as typed, e.g. \"<< Left\" or \"Right >>\".", ind)]],
    ["gauges", [
      ...ALERT_SENSORS.map(alertSection),
      section("Gauge ranges", "Start and end of each gauge's arc.",
      el("div", { class: "grid" },
        num("Oil min", "gauges.oil.min", 1, "psi"), num("Oil max", "gauges.oil.max", 1, "psi"),
        num("Coolant min", "gauges.coolant.min", 1, "°F"), num("Coolant max", "gauges.coolant.max", 1, "°F"),
        num("Battery min", "gauges.volts.min", 0.1, "V"), num("Battery max", "gauges.volts.max", 0.1, "V"))),
      section("Engine running detection", "The engine counts as running above this voltage (charging) or oil pressure. Lower 'running' to about 13.0 V for an old generator.",
      el("div", { class: "grid" },
        num("Running above", "engine.runningVolts", 0.1, "V"), num("Stopped below", "engine.stoppedVolts", 0.1, "V"),
        num("Or oil pressure above", "engine.runningPsi", 1, "psi")))]],
    ["climate", [
      section("Climate", null,
      el("div", { class: "grid" },
        num("Default set temperature", "climate.setpoint", 1, "°F"), num("Minimum blower speed", "climate.fanMin", 1, "%"),
        num("Auto: hold blower low until coolant reaches", "climate.warmup", 1, "°F")),
      el("label", { class: "check sub" }, el("input", { type: "checkbox", checked: cfg.climate.useCoolant !== false,
        onchange: e => { cfg.climate.useCoolant = e.target.checked; markDirty(); } }),
        "Auto: use engine coolant temperature for the warm-up hold (untick if no coolant sensor)"),
      el("div", { class: "grid sub" }, el("label", {}, "Climate at power-on",
        el("select", { onchange: e => { cfg.climate.start = +e.target.value; markDirty(); } },
          ...[[0, "Auto at the default set temperature"], [1, "Off"], [2, "Same as when switched off"]].map(([v, t]) =>
            el("option", { value: v, selected: v === (cfg.climate.start || 0), text: t }))))),
      el("div", { class: "sub" }, el("h3", { text: "Auto strength" }),
        el("div", { class: "colsel" },
          el("span", { class: "hint", text: "Gentle" }),
          el("input", { type: "range", min: 1, max: 10, step: 1, value: cfg.climate.strength, style: "flex:1",
            oninput: e => { cfg.climate.strength = +e.target.value; $("#strengthVal").textContent = e.target.value; markDirty(); } }),
          el("span", { class: "hint", text: "Aggressive" }),
          el("b", { id: "strengthVal", text: String(cfg.climate.strength) })),
        el("p", { class: "hint", text: "How hard Auto runs the blower when the cab is below the set temperature. Higher also builds up extra blower speed faster if the cab stalls short of the set temperature. Also adjustable on the dash: in Auto, the blower − / + buttons change it." })),
      el("label", { class: "check sub" }, el("input", { type: "checkbox", checked: cfg.climate.autoOff,
        onchange: e => { cfg.climate.autoOff = e.target.checked; markDirty(); } }),
        "Auto: turn the blower fully off when the cab gets warm enough"),
      el("div", { class: "grid" }, num("Off when the cab is this much above the set temperature", "climate.autoOffAbove", 0.5, "°F")),
      el("p", { class: "hint", text: "Without this, Auto never goes below the minimum blower speed. With it, the blower stops at the set temperature plus this amount and starts again (at minimum) once the cab cools back to the set temperature." }))]],
    ["settings", [
      section("System", "Update source: the GitHub repo the dash downloads firmware from. Only use repos you trust.",
      el("div", { class: "grid" },
        txt("Update source (owner/repo)", "system.repo", 63), txt("Network name (name.local)", "system.name", 23))),
      section("Login", "Change the password for this page (6 or more characters).",
      el("div", { class: "grid" }, el("label", {}, "New password", el("input", { id: "pw", type: "password", minlength: 6, autocomplete: "new-password" }))),
      el("div", { class: "actions" }, el("button", { type: "button", onclick: changePassword, text: "Change password" }))),
      section("Backup", "Download all settings as a file, or load a file you saved earlier.",
      el("div", { class: "actions" },
        el("button", { type: "button", onclick: () => location.href = "/api/backup", text: "Download backup" }),
        el("label", { class: "check" }, el("input", { id: "restoreFile", type: "file", accept: ".json,application/json", onchange: restore })),
        el("button", { type: "button", onclick: resetDefaults, text: "Reset to defaults" })))]],
  ];
  panes.forEach(([id, secs]) => main.append(el("div", { class: "pane cfg", id: "pane-" + id }, ...secs)));
  showPane(currentPane);
  updateLive();
}

async function loadConfig() {
  try { cfg = await api("/api/config"); dirty = false; render(); $("#save").disabled = true; msg(""); }
  catch (e) { msg("Couldn't load settings: " + e.message + " Tap 'Undo changes' to try again.", "err"); }
}

async function save() {
  $("#save").disabled = true; msg("Saving...");
  try { cfg = await api("/api/config", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(cfg) });
        dirty = false; render(); msg("Saved. The dash is using the new settings.", "ok"); }
  catch (e) { msg(e.message, "err"); $("#save").disabled = false; }
}

async function changePassword() {
  const pw = $("#pw").value;
  if (pw.length < 6) { msg("Password needs at least 6 characters", "err"); return; }
  try { await api("/api/password", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ password: pw }) });
        msg("Password changed. Your browser will ask you to log in again.", "ok"); $("#pw").value = ""; }
  catch (e) { msg(e.message, "err"); }
}

async function restore(e) {
  const f = e.target.files[0]; if (!f) return;
  try { const body = await f.text(); JSON.parse(body);
        cfg = await api("/api/config", { method: "POST", headers: { "Content-Type": "application/json" }, body });
        dirty = false; render(); msg("Backup restored.", "ok"); }
  catch (err) { msg("Restore failed: " + err.message, "err"); }
}

async function resetDefaults() {
  if (!confirm("Reset every setting to the factory defaults? Your login password is kept.")) return;
  try { cfg = await api("/api/defaults", { method: "POST" }); dirty = false; render(); msg("Defaults restored.", "ok"); }
  catch (e) { msg(e.message, "err"); }
}

let polling = false;
async function poll() {
  if (polling) return;                                 // previous one still waiting
  polling = true;
  try {
    const s = await api("/api/status");
    lastStatus = s;
    updateLive();
    $("#ver").textContent = "v" + s.version;
    engineRunning = s.running && !s.sim;
    const eng = $("#eng");
    eng.textContent = s.sim ? "Demo data" : (s.running ? "Engine running - changes locked" : "Engine off");
    eng.className = "pill " + (engineRunning ? "bad" : "ok");
    $("#save").disabled = !dirty || engineRunning;
    const f = (v, d) => v == null ? "--" : v.toFixed(d);
    $("#live").replaceChildren(
      ...[["Oil", f(s.oil, 0), "psi"], ["Coolant", f(s.coolant, 0), "°F"], ["Battery", f(s.volts, 1), "V"],
          ["Fuel", f(s.fuel, 0), "%"], ["Cab", f(s.cab, 0), "°F"], ["Blower", String(s.fan), "%"]]
      .map(([n, v, u]) => el("div", {}, el("b", { text: v }), el("span", { text: n + " (" + u + ")" }))),
      el("div", {}, el("b", { text: s.banner, style: "font-size:16px" }), el("span", { text: "Status" })));
  } catch (e) { $("#eng").textContent = "Dash not responding"; $("#eng").className = "pill bad"; }
  finally { polling = false; }
}

$("#save").addEventListener("click", save);
$("#reload").addEventListener("click", () => { if (!dirty || confirm("Discard unsaved changes?")) loadConfig(); });
window.addEventListener("beforeunload", e => { if (dirty) { e.preventDefault(); e.returnValue = ""; } });
loadConfig().then(() => { poll(); setInterval(poll, 2000); });
</script>
</body>
</html>
)HTML";
