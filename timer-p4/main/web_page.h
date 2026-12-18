// web page served at http://marax-display.local, polls /api/status every second and /api/history every 10 s while visible;
// Settings shows /api/settings (the widget on the display, the time zone), loaded with the page and when opened;
// the Beans section lists /api/beans and, for the beans stored on the display, adds, renames and deletes them
const char WEB_PAGE[] = R"html(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="theme-color" content="#f6f1eb" media="(prefers-color-scheme: light)">
<meta name="theme-color" content="#15100c" media="(prefers-color-scheme: dark)">
<title>MaraX</title>
<style>
:root {
  --bg: #f6f1eb; --card: #fffaf5; --line: #eadfd3; --text: #2b1d14; --muted: #8a7768;
  --accent: #b5651d; --steam: #9c8b7e; --band: rgba(63, 154, 90, .12);
  --ready: #3f9a5a; --heating: #d9822b; --cooling: #4a8fd1; --off: #a89a8f; --alert: #d64532;
}
@media (prefers-color-scheme: dark) {
  :root {
    --bg: #15100c; --card: #201812; --line: #33281f; --text: #f3e9df; --muted: #a8978a;
    --accent: #e0995a; --steam: #8d7d71; --band: rgba(90, 190, 120, .12);
  }
}
* { box-sizing: border-box; }
body {
  margin: 0; background: var(--bg); color: var(--text);
  font: 16px/1.4 -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
  -webkit-font-smoothing: antialiased;
}
main { max-width: 560px; margin: 0 auto; padding: 20px 16px 32px; }
header { display: flex; align-items: center; justify-content: space-between; margin-bottom: 16px; }
h1 { font-size: 22px; margin: 0; letter-spacing: -.02em; }
.pill {
  display: inline-flex; align-items: center; gap: 8px; padding: 6px 12px; border-radius: 999px;
  background: var(--card); border: 1px solid var(--line); font-size: 13px; font-weight: 600; letter-spacing: .04em;
}
.dot { width: 9px; height: 9px; border-radius: 50%; border: 2px solid currentColor; }
.dot.on { background: currentColor; }
.card { background: var(--card); border: 1px solid var(--line); border-radius: 16px; padding: 16px; margin-bottom: 12px; }
.grid { display: grid; grid-template-columns: 1fr 1fr; gap: 12px; margin-bottom: 12px; }
.grid .card { margin: 0; }
.label { color: var(--muted); font-size: 13px; }
.value { font-size: 40px; font-weight: 650; letter-spacing: -.03em; font-variant-numeric: tabular-nums; line-height: 1.15; }
.value small { font-size: 18px; color: var(--muted); font-weight: 500; margin-left: 2px; }
.sub { color: var(--muted); font-size: 13px; font-variant-numeric: tabular-nums; }
.bar { position: relative; height: 10px; border-radius: 5px; background: var(--line); overflow: hidden; margin-top: 10px; }
.fill { height: 100%; background: var(--accent); border-radius: 5px; transition: width .9s linear; }
.zone { position: absolute; top: 0; bottom: 0; background: var(--ready); opacity: .35; }
.row { display: flex; justify-content: space-between; align-items: baseline; }
#brew .value { font-size: 72px; }
#warmup.blink .fill { animation: blink 1s steps(2) infinite; }
@keyframes blink { 50% { opacity: .3; } }
svg { display: block; width: 100%; height: auto; }
svg text { fill: var(--muted); font-size: 10px; }
.legend { display: flex; gap: 14px; font-size: 13px; color: var(--muted); }
.legend span::before { content: ""; display: inline-block; width: 10px; height: 3px; border-radius: 2px; margin-right: 6px; vertical-align: middle; background: var(--c); }
details summary { cursor: pointer; color: var(--muted); font-size: 14px; }
form { display: flex; gap: 8px; margin-top: 6px; flex-wrap: wrap; align-items: center; }
#settings .label { margin-top: 14px; }
.pw { width: 100%; margin-top: 12px; }
.bag { border-top: 1px solid var(--line); padding: 10px 0; }
.bag .row { gap: 8px; align-items: center; }
.bag .row > span { flex: 1; min-width: 0; }
.tag { color: var(--ready); font-size: 13px; font-weight: 600; }
button.small { background: none; color: var(--accent); padding: 2px 8px; font-size: 13px; }
select { font: inherit; padding: 8px; border-radius: 10px; border: 1px solid var(--line); background: var(--bg); color: var(--text); flex: 1 0 100%; }
#recipeForm input:not([name=name]) { flex: 1 1 60px; }
input, button {
  font: inherit; padding: 8px 12px; border-radius: 10px; border: 1px solid var(--line);
  background: var(--bg); color: var(--text); min-width: 0; flex: 1;
}
button { background: var(--accent); border-color: var(--accent); color: var(--bg); font-weight: 600; flex: 0 0 auto; }
footer { text-align: center; color: var(--muted); font-size: 13px; margin-top: 20px; }
.hidden { display: none; }
</style>
</head>
<body>
<main>
  <header>
    <h1>MaraX</h1>
    <span class="pill" id="status"><span class="dot" id="heater"></span><span id="statusText">…</span></span>
  </header>

  <div class="card hidden" id="brew">
    <div class="row"><span class="label">Brewing</span><span class="sub" id="brewTarget"></span></div>
    <div class="value" id="brewTime">0<small>s</small></div>
    <div class="bar"><div class="fill" id="brewBar"></div><div class="zone" id="brewZone"></div></div>
  </div>

  <div class="card hidden" id="warmup">
    <div class="row"><span class="label">Warming up</span><span class="sub" id="warmupLeft"></span></div>
    <div class="bar"><div class="fill" id="warmupBar"></div></div>
  </div>

  <div class="grid">
    <div class="card"><div class="label">Coffee</div><div class="value" id="hx">–</div><div class="sub" id="hxRange"></div></div>
    <div class="card"><div class="label">Steam</div><div class="value" id="steam">–</div><div class="sub" id="steamTarget"></div></div>
    <div class="card"><div class="label">Last shot</div><div class="value" id="last">–</div><div class="sub" id="session"></div></div>
    <div class="card"><div class="label">Shots</div><div class="value" id="count">–</div><div class="sub" id="mode"></div></div>
  </div>

  <div class="card">
    <div class="row"><span class="label">Last hour</span>
      <span class="legend"><span style="--c: var(--accent)">Coffee</span><span style="--c: var(--steam)">Steam</span></span></div>
    <svg id="chart" viewBox="0 0 340 170" role="img" aria-label="Temperature chart"></svg>
  </div>

  <div class="card">
    <details id="settings">
      <summary>Settings</summary>
      <input class="pw" type="password" placeholder="OTA password" autocomplete="current-password">
      <div class="label">Ready between (°C)</div>
      <form data-path="/api/brew-range">
        <input name="min" type="number" inputmode="numeric" required> – <input name="max" type="number" inputmode="numeric" required>
        <button>Save</button>
      </form>
      <div class="sub"></div>
      <div class="label">Steam minimum (°C, empty or 0 for off)</div>
      <form data-path="/api/brew-range">
        <input name="steam_min" id="steamMin" type="number" min="0" max="150" inputmode="numeric" placeholder="off">
        <button>Save</button>
      </form>
      <div class="sub"></div>
      <div class="sub">For a flush before the first shot: below it, the display shows FLUSH FIRST instead of READY.</div>
      <div class="label">Shot count</div>
      <form data-path="/api/shot-count">
        <input name="count" type="number" min="0" inputmode="numeric" required>
        <button>Save</button>
      </form>
      <div class="sub"></div>
      <div class="label">Next to the temperatures on the display</div>
      <form data-path="/api/settings">
        <select name="widget" id="widget" disabled></select>
        <button id="widgetSave" disabled>Save</button>
      </form>
      <div class="sub"></div>
      <div class="label">Time zone (POSIX TZ, empty for the default)</div>
      <form data-path="/api/settings">
        <input name="timezone" id="timezone" autocomplete="off" spellcheck="false">
        <button>Save</button>
      </form>
      <div class="sub"></div>
      <div class="sub" id="clockNote"></div>
    </details>
  </div>

  <div class="card">
    <details id="beans">
      <summary>Beans</summary>
      <input class="pw" type="password" placeholder="OTA password" autocomplete="current-password">
      <div class="sub" id="beansNote"></div>
      <div id="bags"></div>
      <div class="sub" id="beansMsg"></div>
      <div id="beanForms">
        <div class="label" id="bagTitle">Add a bag</div>
        <form id="bagForm" data-path="/api/beans">
          <input type="hidden" name="id"><input name="roaster" placeholder="Roaster"><input name="name" placeholder="Bean" required>
          <button>Save</button>
        </form>
        <div class="label" id="recipeTitle">Add a recipe</div>
        <form id="recipeForm" data-path="/api/recipes">
          <input type="hidden" name="id"><select name="bean"></select><input name="name" placeholder="Recipe" required>
          <input name="dose" type="number" step="any" placeholder="In g" required><input name="yield" type="number" step="any" placeholder="Out g" required>
          <input name="grind" type="number" step="any" placeholder="Grind" required><input name="time" type="number" step="1" placeholder="Time s" required>
          <button>Save</button>
        </form>
      </div>
    </details>
  </div>

  <footer id="footer">MaraX Display</footer>
</main>
<script>
const $ = id => document.getElementById(id);
const colors = { READY: 'var(--ready)', 'FLUSH FIRST': 'var(--heating)', PREPARING: 'var(--heating)', 'NO WATER': 'var(--alert)', HEATING: 'var(--heating)', COOLING: 'var(--cooling)' };
const deg = v => v + '<small>°C</small>';
const clock = s => Math.floor(s / 60) + ':' + String(s % 60).padStart(2, '0');
let last = null;

function render(s) {
  last = s;
  prefillSettings();
  const data = s.status !== 'NO DATA';
  $('statusText').textContent = s.status;
  $('status').style.color = colors[s.status] || 'var(--off)';
  $('heater').className = 'dot' + (data && s.heating ? ' on' : '');
  $('heater').style.visibility = data ? 'visible' : 'hidden';
  $('hx').innerHTML = data ? deg(s.hxTemp) : '–';
  $('hxRange').textContent = 'ready at ' + s.brewTempMin + '–' + s.brewTempMax + ' °C';
  $('steam').innerHTML = data ? deg(s.steamTemp) : '–';
  $('steamTarget').textContent = data ? 'target ' + s.targetSteamTemp + ' °C' + (s.steamTempMin ? ' · ready from ' + s.steamTempMin + ' °C' : '') : '';
  $('last').innerHTML = s.lastShotSeconds ? s.lastShotSeconds + '<small>s</small>' : '–';
  $('count').textContent = s.shotCount.toLocaleString('en');
  $('session').textContent = s.shotsSinceStart + ' since switching on';
  $('mode').textContent = { C: 'coffee priority', V: 'steam priority' }[s.mode] || '';
  $('footer').textContent = 'MaraX Display · up ' + clock(Math.floor(s.uptime / 60)).replace(':', 'h ') + 'm';

  $('brew').classList.toggle('hidden', !s.pumpRunning);
  if (s.pumpRunning) {
    const seconds = s.brewMillis / 1000;
    $('brewTime').innerHTML = Math.floor(seconds) + '<small>s</small>';
    $('brewTarget').textContent = 'target ' + s.targetShotMin + '–' + s.targetShotMax + ' s';
    $('brewBar').style.width = Math.min(100, seconds / s.progressBarSeconds * 100) + '%';
    $('brewZone').style.left = s.targetShotMin / s.progressBarSeconds * 100 + '%';
    $('brewZone').style.width = (s.targetShotMax - s.targetShotMin) / s.progressBarSeconds * 100 + '%';
  }

  $('warmup').classList.toggle('hidden', !s.warmingUp);
  if (s.warmingUp) {
    const left = s.warmupSeconds - s.warmupElapsed;
    $('warmupLeft').textContent = left > 0 ? clock(left) + ' left' : 'almost ready';
    $('warmupBar').style.width = Math.min(100, s.warmupElapsed / s.warmupSeconds * 100) + '%';
    $('warmup').classList.toggle('blink', left <= 0);
  }
}

function chart(h) {
  const W = 340, H = 170, L = 30, R = 4, T = 8, B = 18;
  const span = h.samples * h.interval, n = h.hx.length;
  const values = h.hx.concat(h.steam).filter(v => v > 0);
  const lo = Math.floor(Math.min(85, ...values) / 10) * 10, hi = Math.ceil(Math.max(130, ...values) / 10) * 10;
  const x = age => L + (1 - age / span) * (W - L - R);
  const y = v => T + (hi - v) / (hi - lo) * (H - T - B);
  const line = (samples, color) => {
    let d = '', pen = 'M';
    samples.forEach((v, i) => {
      if (!v) { pen = 'M'; return; }
      d += pen + x((n - 1 - i) * h.interval).toFixed(1) + ' ' + y(v).toFixed(1);
      pen = 'L';
    });
    return `<path d="${d}" fill="none" stroke="${color}" stroke-width="2" stroke-linejoin="round" stroke-linecap="round"/>`;
  };
  // brew range, half a degree wider on each side since the machine reports whole degrees
  const top = (last ? last.brewTempMax : 94) + .5, bottom = (last ? last.brewTempMin : 93) - .5;
  let svg = `<rect x="${L}" y="${y(top)}" width="${W - L - R}" height="${y(bottom) - y(top)}" fill="var(--band)"/>`;
  for (let v = lo, step = hi - lo > 60 ? 20 : 10; v <= hi; v += step) {
    svg += `<line x1="${L}" x2="${W - R}" y1="${y(v)}" y2="${y(v)}" stroke="var(--line)"/>` +
           `<text x="${L - 6}" y="${y(v) + 4}" text-anchor="end">${v}°</text>`;
  }
  for (let m = 0; m <= span / 60; m += 15) {
    svg += `<text x="${x(m * 60)}" y="${H - 4}" text-anchor="${m ? (m * 60 >= span ? 'start' : 'middle') : 'end'}">${m ? '−' + m + ' min' : 'now'}</text>`;
  }
  h.shots.filter(s => s.age < span).forEach(s => {
    const sx = x(s.age);
    svg += `<line x1="${sx}" x2="${sx}" y1="${T}" y2="${H - B}" stroke="var(--accent)" stroke-dasharray="3 3" opacity=".6"/>` +
           `<text x="${sx + 3}" y="${H - B - 4}">${s.seconds}s</text>`;
  });
  $('chart').innerHTML = svg + line(h.steam, 'var(--steam)') + line(h.hx, 'var(--accent)');
}

async function poll(path, handler) {
  try { handler(await (await fetch(path)).json()); }
  catch (e) { $('statusText').textContent = 'OFFLINE'; $('status').style.color = 'var(--off)'; }
}
const pollStatus = () => poll('/api/status', render);
const pollHistory = () => poll('/api/history', chart);
// polling stops while the tab is hidden, so background tabs don't keep the ESP busy
let timers = [];
function startPolling() {
  pollStatus(); pollHistory();
  timers = [setInterval(pollStatus, 1000), setInterval(pollHistory, 10000)];
}
document.addEventListener('visibilitychange', () => {
  timers.forEach(clearInterval);
  timers = [];
  if (!document.hidden) startPolling();
});
startPolling();

// empty settings fields are prefilled with the current values, the forms share the password field;
// the steam minimum stays empty while off, and once edited, so it can be cleared to turn it off
function prefillSettings() {
  if (!last) return;
  const values = { min: last.brewTempMin, max: last.brewTempMax, count: last.shotCount };
  if (last.steamTempMin) values.steam_min = last.steamTempMin;
  document.querySelectorAll('#settings form input').forEach(input => {
    if (!input.value && input.name in values && !input.dataset.edited) input.value = values[input.name];
  });
}
$('steamMin').addEventListener('input', () => $('steamMin').dataset.edited = '1');
// the widget and the time zone, from /api/settings with the page and whenever Settings opens;
// the widget can't be saved before its list has come
async function loadSettings() {
  let s;
  try { s = await (await fetch('/api/settings')).json(); } catch (e) { return; }
  $('widget').innerHTML = '<option value="auto">Automatic: Bean</option>' +
    s.widgets.map(w => `<option value="${w.key}">${w.name}</option>`).join('');
  $('widget').value = s.widgetSetting;
  $('widget').disabled = $('widgetSave').disabled = false;
  if (document.activeElement !== $('timezone')) $('timezone').value = s.timezone === s.timezoneDefault ? '' : s.timezone;
  $('timezone').placeholder = s.timezoneDefault;
  $('clockNote').textContent = s.localTime ? 'The display\'s clock: ' + s.localTime : 'The display doesn\'t have the time from the network yet.';
}
loadSettings();
$('settings').addEventListener('toggle', () => { if ($('settings').open) loadSettings(); });
// the password fields share what's typed into either
const pws = document.querySelectorAll('.pw');
pws.forEach(p => p.addEventListener('input', () => pws.forEach(q => q.value = p.value)));
async function post(path, body) {
  body.set('password', pws[0].value);
  const response = await fetch(path, { method: 'POST', body });
  return [response.ok, await response.text(), response.status];
}
document.querySelectorAll('#settings form').forEach(form => form.addEventListener('submit', async e => {
  e.preventDefault();
  const [ok, text, status] = await post(form.dataset.path, new URLSearchParams(new FormData(form)));
  form.nextElementSibling.textContent = text;
  // 500 is set but not stored; a refused save keeps what was typed next to its error
  if (form.dataset.path === '/api/settings' && (ok || status === 500)) loadSettings();
  if (ok) { pollStatus(); pollHistory(); }
}));

// beans: everyone can pick; adding, renaming and deleting only the beans stored on the display
const esc = s => String(s).replace(/[&<>"]/g, c => '&#' + c.charCodeAt(0) + ';');
let beans = null;
async function loadBeans() {
  try { beans = await (await fetch('/api/beans')).json(); } catch (e) { return; }
  const local = beans.source === 'local', p = beans.picked;
  $('beanForms').classList.toggle('hidden', !local);
  $('beansNote').textContent = local
    ? `Stored on the display: up to ${beans.limits.bags} bags with ${beans.limits.recipes} recipes each.`
    : 'From Open Beans: add and change them there.';
  const button = (act, text, b, r) => `<button class="small" data-act="${act}" data-bean="${b}" data-recipe="${r || ''}">${text}</button>`;
  $('bags').innerHTML = beans.beans.map(b => `<div class="bag">
    <div class="row"><span><b>${esc(b.name)}</b> <span class="sub">${esc(b.roaster)}</span></span>${p.bean === b.id ? '' : button('use', 'Use', b.id)}
      ${local ? button('bag', 'Rename', b.id) + button('del', 'Delete', b.id) : ''}</div>
    ${b.recipes.map(r => `<div class="row"><span>${esc(r.name)} <span class="sub">${r.dose} → ${r.yield} g · grind ${r.grind} · ${r.time} s</span></span>
      ${p.bean === b.id && p.recipe === r.id ? '<span class="tag">in use</span>' : button('use', 'Use', b.id, r.id)}
      ${local ? button('recipe', 'Edit', b.id, r.id) + button('delr', 'Delete', b.id, r.id) : ''}</div>`).join('')}
    ${local && b.recipes.length < beans.limits.recipes ? button('add', 'Add recipe', b.id) : ''}</div>`).join('') || '<p class="sub">No bags yet.</p>';
  $('recipeForm').elements.bean.innerHTML = beans.beans.map(b => `<option value="${b.id}">${esc(b.name)}</option>`).join('');
}
$('beans').addEventListener('toggle', () => { if ($('beans').open) loadBeans(); });
// a hidden field keeps its value through reset()
const clear = form => { form.reset(); form.elements.id.value = ''; };
function fill(form, title, text, values) {
  clear(form);
  Object.entries(values).forEach(([k, v]) => form.elements[k].value = v);
  $(title).textContent = text;
  form.scrollIntoView({ behavior: 'smooth', block: 'center' });
}
$('bags').addEventListener('click', async e => {
  const d = e.target.dataset, bag = beans.beans.find(b => b.id == d.bean);
  const recipe = bag && bag.recipes.find(r => r.id == d.recipe);
  const body = new URLSearchParams();
  let path;
  if (d.act === 'use') { path = '/api/beans/pick'; body.set('bean', d.bean); if (d.recipe) body.set('recipe', d.recipe); }
  else if (d.act === 'del' && confirm(`Delete ${bag.name} and its recipes?`)) { path = '/api/beans/delete'; body.set('id', d.bean); }
  else if (d.act === 'delr' && confirm(`Delete the recipe ${recipe.name}?`)) { path = '/api/recipes/delete'; body.set('id', d.recipe); }
  else if (d.act === 'bag') fill($('bagForm'), 'bagTitle', 'Rename ' + bag.name, { id: bag.id, roaster: bag.roaster, name: bag.name });
  else if (d.act === 'add') fill($('recipeForm'), 'recipeTitle', 'Add a recipe', { bean: bag.id });
  else if (d.act === 'recipe') fill($('recipeForm'), 'recipeTitle', 'Edit ' + recipe.name, { ...recipe, bean: bag.id });
  if (!path) return;
  const [ok, text] = await post(path, body);
  $('beansMsg').textContent = text;
  if (ok) loadBeans();
});
['bagForm', 'recipeForm'].forEach(id => $(id).addEventListener('submit', async e => {
  e.preventDefault();
  const form = $(id), [ok, text] = await post(form.dataset.path, new URLSearchParams(new FormData(form)));
  $('beansMsg').textContent = text;
  if (!ok) return;
  clear(form);
  $('bagTitle').textContent = 'Add a bag';
  $('recipeTitle').textContent = 'Add a recipe';
  loadBeans();
}));
</script>
</body>
</html>
)html";
