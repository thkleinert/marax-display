// web page served at http://marax-display.local, polls /api/status every second and /api/history every 10 s while visible
const char WEB_PAGE[] PROGMEM = R"html(<!doctype html>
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
  --ready: #3f9a5a; --heating: #d9822b; --cooling: #4a8fd1; --off: #a89a8f;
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
#password { width: 100%; margin-top: 12px; }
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
      <input id="password" type="password" placeholder="OTA password" autocomplete="current-password">
      <div class="label">Ready between (°C)</div>
      <form data-path="/api/brew-range">
        <input name="min" type="number" inputmode="numeric" required> – <input name="max" type="number" inputmode="numeric" required>
        <button>Save</button>
      </form>
      <div class="sub"></div>
      <div class="label">Shot count</div>
      <form data-path="/api/shot-count">
        <input name="count" type="number" min="0" inputmode="numeric" required>
        <button>Save</button>
      </form>
      <div class="sub"></div>
    </details>
  </div>

  <footer id="footer">marax-timer</footer>
</main>
<script>
const $ = id => document.getElementById(id);
const colors = { READY: 'var(--ready)', HEATING: 'var(--heating)', COOLING: 'var(--cooling)' };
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
  $('steamTarget').textContent = data ? 'target ' + s.targetSteamTemp + ' °C' : '';
  $('last').innerHTML = s.lastShotSeconds ? s.lastShotSeconds + '<small>s</small>' : '–';
  $('count').textContent = s.shotCount.toLocaleString('en');
  $('session').textContent = s.shotsSinceStart + ' since switching on';
  $('mode').textContent = { C: 'coffee priority', V: 'steam priority' }[s.mode] || '';
  $('footer').textContent = 'marax-timer · up ' + clock(Math.floor(s.uptime / 60)).replace(':', 'h ') + 'm';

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

// empty settings fields are prefilled with the current values, the forms share the password field
function prefillSettings() {
  if (!last) return;
  const values = [last.brewTempMin, last.brewTempMax, last.shotCount];
  document.querySelectorAll('#settings form input').forEach((input, i) => { if (!input.value) input.value = values[i]; });
}
document.querySelectorAll('#settings form').forEach(form => form.addEventListener('submit', async e => {
  e.preventDefault();
  const body = new URLSearchParams(new FormData(form));
  body.set('password', $('password').value);
  const response = await fetch(form.dataset.path, { method: 'POST', body });
  form.nextElementSibling.textContent = await response.text();
  if (response.ok) { pollStatus(); pollHistory(); }
}));
</script>
</body>
</html>
)html";
