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
    .sched { background: #1e293b; border: 1px solid #334155; border-radius: 10px; padding: 10px 14px; margin-top: 12px; font-size: 0.81rem; color: #cbd5e1; display: flex; flex-direction: column; gap: 5px; }
    .sched-row { display: flex; justify-content: space-between; align-items: center; flex-wrap: wrap; gap: 6px; }
    .cap-edit { display: flex; align-items: center; gap: 6px; margin-top: 12px; background: #1e293b; border: 1px solid #334155; border-radius: 10px; padding: 10px 14px; font-size: 0.84rem; }
    .cap-edit input { width: 64px; padding: 6px 8px; border-radius: 6px; border: 1px solid #475569; background: #0f172a; color: #f8fafc; font-size: 0.9rem; font-weight: 600; }
    .cap-edit button { flex: 0 0 auto; padding: 7px 12px; background: #475569; color: #f8fafc; font-size: 0.8rem; }
    .actions { margin-top: 12px; display: flex; gap: 10px; }
    button { flex: 1; padding: 12px; border: none; border-radius: 8px; font-weight: 600; cursor: pointer; font-size: 0.88rem; transition: opacity 0.15s; }
    button:disabled { opacity: 0.55; cursor: wait; }
    .btn-80 { background: #10b981; color: #052e16; }
    .btn-100 { background: #3b82f6; color: #eff6ff; }
    .btn-rst { background: #334155; color: #cbd5e1; margin-top: 10px; width: 100%; padding: 9px; font-size: 0.82rem; }
    .footer { text-align: center; color: #64748b; font-size: 0.78rem; margin-top: 14px; }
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

    <div class="sched">
      <div class="sched-row">
        <span>Schedule: <strong>1st of Month (14.4V)</strong></span>
        <span>ESP32 Clock: <strong id="nowtime">--</strong></span>
      </div>
      <div class="sched-row">
        <span>Last Top-Balance: <strong id="lastbal">--</strong></span>
        <span style="color:#94a3b8;">Manual auto-exits after 24h</span>
      </div>
    </div>

    <div class="cap-edit">
      <span style="flex:1;">Daily Longevity Cap (13.0–14.2V):</span>
      <input type="number" id="capInput" step="0.1" min="13.0" max="14.2" value="13.4">
      <button id="bcap" onclick="saveDailyCap()">Save</button>
    </div>

    <div class="actions">
      <button id="b80" class="btn-80" onclick="setMode('80')">Set Daily Cap (13.4V)</button>
      <button id="b100" class="btn-100" onclick="setMode('100')">Top-Balance (14.4V)</button>
    </div>
    <button id="brst" class="btn-rst" onclick="resetStats()">Reset Today's Min / Peak Stats</button>
    <div class="footer" id="comm">Polling RS485...</div>
  </div>
  <script>
    let inputDirty = false;
    const capInput = document.getElementById('capInput');
    capInput.addEventListener('input', () => { inputDirty = true; });

    function setBusy(busy) {
      ['b80', 'b100', 'brst', 'bcap'].forEach(id => document.getElementById(id).disabled = busy);
    }

    async function refresh() {
      try {
        const r = await fetch('/api');
        if (!r.ok) throw new Error('HTTP ' + r.status);
        const d = await r.json();
        document.getElementById('bv').textContent = d.battV.toFixed(2);
        document.getElementById('ca').textContent = d.chargeA.toFixed(2);
        document.getElementById('sw').textContent = d.solarW;
        document.getElementById('sv').textContent = d.solarV.toFixed(1);
        document.getElementById('cap').textContent = d.capV.toFixed(1);
        document.getElementById('lock').textContent = d.manual ? '(Locked 24h)' : '(Auto)';
        document.getElementById('nowtime').textContent = d.nowTime;
        document.getElementById('lastbal').textContent = d.lastBal;
        document.getElementById('b80').textContent = 'Set Daily Cap (' + d.dailyCapV.toFixed(1) + 'V)';
        if (!inputDirty) capInput.value = d.dailyCapV.toFixed(1);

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
      } catch (e) {
        document.getElementById('comm').textContent = 'ESP32 Unreachable • Retrying...';
      }
    }

    async function saveDailyCap() {
      const val = parseFloat(capInput.value);
      if (isNaN(val) || val < 13.0 || val > 14.2) return alert('Enter a voltage between 13.0V and 14.2V');
      setBusy(true);
      try {
        await fetch('/mode?cap=' + val.toFixed(1), { method: 'POST' });
        inputDirty = false;
      } finally { setBusy(false); refresh(); }
    }

    async function setMode(m) {
      setBusy(true);
      try { await fetch('/mode?target=' + m, { method: 'POST' }); } finally { setBusy(false); refresh(); }
    }

    async function resetStats() {
      if (!confirm("Reset today's minimum voltage and peak solar stats?")) return;
      setBusy(true);
      try { await fetch('/reset', { method: 'POST' }); } finally { setBusy(false); refresh(); }
    }

    refresh();
    setInterval(refresh, 5000);
  </script>
</body>
</html>
)rawliteral";
