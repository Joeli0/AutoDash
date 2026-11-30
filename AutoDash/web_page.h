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

const PANES = [["live","Live"],["switches","Switch panel"],["indicators","Indicators"],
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
    ["switches", [
      section("Switch panel", "Names of the 8 relay switches. 'Hold only' = on while your finger is on it (horn).", sw)]],
    ["indicators", [
      section("Indicator lights", "Names and colors of the 6 indicator lights on the engine page. Shown exactly as typed, e.g. \"<< Left\" or \"Right >>\".", ind)]],
    ["gauges", [
      section("Warning limits", "When gauges turn yellow (warning) or red and flash (alarm).",
      el("div", { class: "grid" },
        num("Oil alarm below", "limits.oilAlarm", 1, "psi"), num("Oil warning below", "limits.oilWarn", 1, "psi"),
        num("Coolant cold below", "limits.tempCold", 1, "°F"), num("Coolant warning at", "limits.tempWarn", 1, "°F"),
        num("Coolant alarm at", "limits.tempAlarm", 1, "°F"),
        num("Battery critical below", "limits.voltCrit", 0.1, "V"), num("Battery low below", "limits.voltLow", 0.1, "V"),
        num("Battery high above", "limits.voltHigh", 0.1, "V"), num("'Not charging' below", "limits.notCharging", 0.1, "V"),
        num("Fuel warning at", "limits.fuelWarn", 1, "%"), num("Fuel critical at", "limits.fuelCrit", 1, "%"))),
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
        num("Auto: hold blower low until coolant reaches", "climate.warmup", 1, "°F")))]],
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
