#pragma once
#include <pgmspace.h>

const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>Rover Elite Solar Monitor</title>
  <style>
    body { font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif; background: #0f172a; color: #f8fafc; margin: 0; padding: 16px; }
    .wrap { max-width: 540px; margin: 0 auto; }
    h1 { font-size: 1.3rem; margin: 0 0 4px 0; }
    .sub { color: #94a3b8; font-size: 0.85rem; margin-bottom: 16px; }
    .grid { display: grid; grid-template-columns: 1fr 1fr; gap: 12px; }
    .card { background: #1e293b; border-radius: 12px; padding: 16px; border: 1px solid #334155; }
    .label { color: #94a3b8; font-size: 0.78rem; text-transform: uppercase; letter-spacing: 0.05em; }
    .val { font-size: 1.75rem; font-weight: 700; margin-top: 6px; }
    .unit { font-size: 0.95rem; color: #94a3b8; font-weight: 400; }
    .badge { display: inline-block; padding: 4px 10px; border-radius: 999px; font-size: 0.76rem; font-weight: 600; margin-top: 8px; }
    .ok { background: #064e3b; color: #34d399; }
    .warn { background: #7f1d1d; color: #fca5a5; }
    .bal { background: #1e3a8a; color: #93c5fd; }
    .actions { margin-top: 16px; display: flex; gap: 10px; }
    button { flex: 1; padding: 12px; border: none; border-radius: 8px; font-weight: 600; cursor: pointer; font-size: 0.88rem; }
    .btn-80 { background: #10b981; color: #052e16; }
    .btn-100 { background: #3b82f6; color: #eff6ff; }
    .btn-rst { background: #334155; color: #cbd5e1; margin-top: 10px; width: 100%; padding: 9px; font-size: 0.82rem; }
    .footer { text-align: center; color: #64748b; font-size: 0.78rem; margin-top: 16px; }
  </style>
</head>
<body>
  <div class="wrap">
    <h1>Archer A8 Off-Grid Monitor</h1>
    <div class="sub">Renogy Rover Elite 20A &bull; 10.0.250.52</div>
    <div class="grid">
      <div class="card">
        <div class="label">Battery Voltage</div>
        <div class="val"><span id="bv">--</span> <span class="unit">V</span></div>
        <div id="bstatus" class="badge ok">Loading...</div>
      </div>
      <div class="card">
        <div class="label">Charge Current</div>
        <div class="val"><span id="ca">--</span> <span class="unit">A</span></div>
        <div class="sub" style="margin:8px 0 0 0;">Cap: <strong id="cap">--</strong> V <span id="lock"></span></div>
      </div>
      <div class="card">
        <div class="label">Solar Power</div>
        <div class="val"><span id="sw">--</span> <span class="unit">W</span></div>
      </div>
      <div class="card">
        <div class="label">Solar Panel</div>
        <div class="val"><span id="sv">--</span> <span class="unit">V</span></div>
      </div>
      <div class="card">
        <div class="label">Today Min Batt</div>
        <div class="val"><span id="minv">--</span> <span class="unit">V</span></div>
      </div>
      <div class="card">
        <div class="label">Today Peak Solar</div>
        <div class="val"><span id="maxw">--</span> <span class="unit">W</span></div>
      </div>
    </div>
    <div class="actions">
      <button class="btn-80" onclick="setMode('80')">Set 80% Cap (13.5V)</button>
      <button class="btn-100" onclick="setMode('100')">Top-Balance (14.4V)</button>
    </div>
    <button class="btn-rst" onclick="resetStats()">Reset Today's Min / Peak Stats</button>
    <div class="footer" id="comm">Polling RS485...</div>
  </div>
  <script>
    async function refresh() {
      try {
        const r = await fetch('/api');
        const d = await r.json();
        document.getElementById('bv').textContent = d.battV.toFixed(2);
        document.getElementById('ca').textContent = d.chargeA.toFixed(2);
        document.getElementById('sw').textContent = d.solarW;
        document.getElementById('sv').textContent = d.solarV.toFixed(1);
        document.getElementById('cap').textContent = d.capV.toFixed(1);
        document.getElementById('lock').textContent = d.manual ? '(Locked)' : '(Auto)';
        document.getElementById('minv').textContent = d.minBattV < 50 ? d.minBattV.toFixed(2) : '--';
        document.getElementById('maxw').textContent = d.maxSolarW;
        const bs = document.getElementById('bstatus');
        if (!d.online) { bs.textContent = 'RS485 Offline'; bs.className = 'badge warn'; }
        else if (d.battV <= 12.85 && d.solarW === 0) { bs.textContent = 'Near 30% Floor'; bs.className = 'badge warn'; }
        else if (d.capV >= 14.3) { bs.textContent = 'Top-Balance Mode'; bs.className = 'badge bal'; }
        else { bs.textContent = 'Healthy (30-80% Window)'; bs.className = 'badge ok'; }
        document.getElementById('comm').textContent = d.online
          ? 'RS485 Connected • NVS Saved • Auto-refresh 5s'
          : 'RS485 Read Error • Check RJ45 A+/B- wiring';
      } catch (e) {}
    }
    async function setMode(m) { await fetch('/mode?target=' + m, { method: 'POST' }); refresh(); }
    async function resetStats() { await fetch('/reset', { method: 'POST' }); refresh(); }
    refresh();
    setInterval(refresh, 5000);
  </script>
</body>
</html>
)rawliteral";
