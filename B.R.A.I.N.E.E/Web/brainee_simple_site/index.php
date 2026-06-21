<?php
// index.php — ultra-simple live dashboard (polls latest every 1s)
?><!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8"/>
  <meta name="viewport" content="width=device-width, initial-scale=1"/>
  <title>B.R.A.I.N.E.E. Simple Live Dashboard</title>
  <link rel="stylesheet" href="style.css"/>
</head>
<body>
  <div class="wrap">
    <header class="card">
      <h1>B.R.A.I.N.E.E. — Simple Live Dashboard</h1>
      <div class="row">
        <label>Device ID</label>
        <input id="deviceId" value="DEV1" />
        <button id="apply">Apply</button>
      </div>
      <div class="small muted">
        This page polls <code>api.php?action=latest</code> every 1 second and updates the UI.
      </div>
    </header>

    <main class="grid">
      <section class="card">
        <h2>Status</h2>
        <div class="kv"><span>Server time</span><b id="serverNow">—</b></div>
        <div class="kv"><span>Device last seen</span><b id="lastSeen">—</b></div>
        <div class="kv"><span>Online?</span><b id="online">—</b></div>
        <div class="kv"><span>Latest row time</span><b id="rowTime">—</b></div>
      </section>

      <section class="card">
        <h2>Sensor Readings</h2>
        <div class="kv"><span>Presence</span><b id="presence">—</b></div>
        <div class="kv"><span>Temperature (°C)</span><b id="temp">—</b></div>
        <div class="kv"><span>Light (lux/raw)</span><b id="lux">—</b></div>
      </section>

      <section class="card">
        <h2>Actuators</h2>
        <div class="kv"><span>Lamp</span><b id="lamp">—</b></div>
        <div class="kv"><span>Fan</span><b id="fan">—</b></div>
        <div class="kv"><span>Buzzer</span><b id="buzz">—</b></div>
      </section>

      <section class="card">
        <h2>Debug</h2>
        <pre id="raw">Waiting…</pre>
      </section>
    </main>

    <footer class="small muted center">
      Tip: If you can see rows in phpMyAdmin but the page doesn’t update, check browser cache and open DevTools → Network.
    </footer>
  </div>

<script>
let deviceId = "DEV1";
const qs = (s)=>document.querySelector(s);
const setText = (id, v)=>{ const el=qs(id); if(el) el.textContent = v; };

function fmtBool(v){ return (String(v)==="1" || v===1) ? "ON" : "OFF"; }
function fmtPresence(v){ return (String(v)==="1" || v===1) ? "PRESENT" : "ABSENT"; }

function parseServerDate(s){
  // expects "YYYY-MM-DD HH:MM:SS" from PHP
  if(!s) return null;
  const t = s.replace(" ", "T") + "Z"; // treat as UTC-ish for age calc; it's okay for rough "online" check
  const d = new Date(t);
  if (isNaN(d.getTime())) return null;
  return d;
}

async function poll(){
  try{
    const url = `api.php?action=latest&device_id=${encodeURIComponent(deviceId)}&t=${Date.now()}`;
    const r = await fetch(url, {cache:"no-store"});
    const j = await r.json();
    setText("#serverNow", j.server_now || "—");
    setText("#raw", JSON.stringify(j, null, 2));

    const dev = j.device || null;
    const latest = j.latest || null;

    setText("#lastSeen", dev && dev.last_seen_at ? dev.last_seen_at : "—");
    setText("#rowTime", latest && latest.created_at ? latest.created_at : "—");

    // Online heuristic: last_seen within 10 seconds
    let online = "—";
    if (dev && dev.last_seen_at && j.server_now){
      const a = parseServerDate(j.server_now);
      const b = parseServerDate(dev.last_seen_at);
      if (a && b){
        const ageSec = Math.max(0, (a.getTime() - b.getTime())/1000);
        online = ageSec <= 10 ? `YES (${ageSec.toFixed(1)}s ago)` : `NO (${ageSec.toFixed(1)}s ago)`;
      }
    }
    setText("#online", online);

    if (latest){
      setText("#presence", fmtPresence(latest.presence));
      setText("#temp", latest.temperature_c ?? "—");
      setText("#lux", latest.ambient_lux ?? "—");
      setText("#lamp", fmtBool(latest.lamp_on));
      setText("#fan", fmtBool(latest.fan_on));
      setText("#buzz", fmtBool(latest.buzzer_on));
    } else {
      setText("#presence","—"); setText("#temp","—"); setText("#lux","—");
      setText("#lamp","—"); setText("#fan","—"); setText("#buzz","—");
    }
  }catch(err){
    setText("#raw", "Error: " + err.message);
  }
}

qs("#apply").addEventListener("click", ()=>{
  deviceId = (qs("#deviceId").value || "DEV1").trim() || "DEV1";
});

poll();
setInterval(poll, 1000);
</script>
</body>
</html>
