<?php
/* =========================================
   BACKEND: DATA FETCHING & LOGIC
   ========================================= */
$servername = "localhost"; $username = "root"; $password = ""; $dbname = "garden_db";
$file = 'pump_command.txt';

$conn = new mysqli($servername, $username, $password, $dbname);
if ($conn->connect_error) { die("Connection failed: " . $conn->connect_error); }

// Handle Pump Toggle
if (isset($_POST['toggle'])) {
    $current = file_exists($file) ? trim(file_get_contents($file)) : '0';
    file_put_contents($file, ($current == '1' ? '0' : '1'));
    header("Location: index.php"); exit();
}

$status = file_exists($file) ? trim(file_get_contents($file)) : '0';
$latest = $conn->query("SELECT * FROM sensor_readings ORDER BY id DESC LIMIT 1")->fetch_assoc();

/* --- THE BULLETPROOF BATTERY FILTER --- */
// We look at the last 50 readings and find the absolute LOWEST one.
// This prevents the "Voltage Recovery" jump from ever reaching the UI.
$history = $conn->query("SELECT MIN(battery) as true_low FROM (SELECT battery FROM sensor_readings ORDER BY id DESC LIMIT 50) as sub");
$lowRow = $history->fetch_assoc();
$displayBattery = $latest ? $lowRow['true_low'] : 0;
/* -------------------------------------- */

// Initial Mode & Rain Calculation for first load
$sysMode = "OFFLINE"; $modeColor = "#bdbdbd";
$rainStatus = "CLEAR"; $rainColor = "#b0bec5";

if ($latest) {
    $secondsAgo = time() - strtotime($latest['reading_time']);
    
    // System Mode Logic
    if ($latest['pump_status'] == 2) { $sysMode = "SLEEP"; $modeColor = "#ff1744"; }
    elseif ($latest['pump_status'] == 1) { $sysMode = "ACTIVE"; $modeColor = "#00e676"; }
    elseif ($secondsAgo < 20) { $sysMode = "IDLE"; $modeColor = "#ffea00"; }
    else { $sysMode = "SLEEP"; $modeColor = "#ff1744"; }

    // Rain Status Logic
    if ($latest['is_raining'] == 1) { $rainStatus = "RAINING"; $rainColor = "#C1F6ED"; }
}
?>

<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0, user-scalable=no">
    <title>Garden Pro Dashboard</title>
    <link href="https://fonts.googleapis.com/css2?family=Poppins:wght@300;400;500;600&display=swap" rel="stylesheet">
    <link href="https://cdnjs.cloudflare.com/ajax/libs/font-awesome/6.4.0/css/all.min.css" rel="stylesheet">
    <link href="https://cdn.jsdelivr.net/npm/bootstrap@5.3.0/dist/css/bootstrap.min.css" rel="stylesheet">
    <script src="https://cdn.jsdelivr.net/npm/chart.js"></script>

    <style>
        :root {
            --bg-gradient: linear-gradient(135deg, #02353C, #0f2027); 
            --card-bg: rgba(255, 255, 255, 0.04);
            --card-border: rgba(255, 255, 255, 0.08);
            --text-main: #ffffff;
            --accent: <?php echo $modeColor; ?>;
            --rain-accent: <?php echo $rainColor; ?>;
        }

        body { background: var(--bg-gradient); background-attachment: fixed; color: var(--text-main); font-family: 'Poppins', sans-serif; min-height: 100vh; padding-bottom: 90px; }
        .glass-card { background: var(--card-bg); backdrop-filter: blur(12px); border: 1px solid var(--card-border); border-radius: 24px; padding: 22px; box-shadow: 0 12px 40px rgba(0, 0, 0, 0.4); margin-bottom: 20px; }

        /* Badges */
        .badge-group { display: flex; gap: 8px; }
        .status-badge { background: rgba(0,0,0,0.4); padding: 6px 14px; border-radius: 25px; border: 1px solid var(--accent); color: var(--accent); font-size: 0.8rem; font-weight: 600; box-shadow: 0 0 15px <?php echo $modeColor; ?>30; transition: all 0.3s ease; }
        .rain-badge { background: rgba(0,0,0,0.4); padding: 6px 14px; border-radius: 25px; border: 1px solid var(--rain-accent); color: var(--rain-accent); font-size: 0.8rem; font-weight: 600; transition: all 0.3s ease; }

        /* Alerts */
        .rain-alert { border-left: 5px solid #C1F6ED; display: none; margin-top: -10px; }
        .rain-alert.active { display: flex; animation: pulseRain 2s infinite; }
        @keyframes pulseRain { 0% { box-shadow: 0 0 0 0 rgba(193, 246, 237, 0.4); } 70% { box-shadow: 0 0 0 10px rgba(193, 246, 237, 0); } 100% { box-shadow: 0 0 0 0 rgba(193, 246, 237, 0); } }

        .power-btn { width: 95px; height: 95px; border-radius: 50%; border: none; font-size: 30px; color: white; display: flex; align-items: center; justify-content: center; margin: 0 auto; transition: transform 0.2s; }
        .btn-on { background: linear-gradient(145deg, #ff5252, #b71c1c); box-shadow: 0 0 25px rgba(255, 82, 82, 0.6); }
        .btn-off { background: linear-gradient(145deg, #00e676, #1b5e20); box-shadow: 0 0 25px rgba(0, 230, 118, 0.4); }

        .nav-bottom { position: fixed; bottom: 20px; left: 50%; transform: translateX(-50%); width: 92%; max-width: 420px; background: rgba(10, 25, 25, 0.95); backdrop-filter: blur(20px); border-radius: 35px; display: flex; justify-content: space-around; padding: 18px 0; box-shadow: 0 15px 40px rgba(0,0,0,0.6); z-index: 1000; }
        .nav-item { color: #546e7a; text-align: center; font-size: 0.75rem; cursor: pointer; flex: 1; transition: 0.3s; }
        .nav-item i { font-size: 1.5rem; display: block; margin-bottom: 5px; }
        .nav-item.active { color: #3FD0C9; text-shadow: 0 0 12px rgba(63, 208, 201, 0.5); }

        .app-section { display: none; } .active-section { display: block; }
    </style>
</head>
<body>

<div class="container pt-4 pb-2">
    <div class="d-flex justify-content-between align-items-center">
        <div><h4 class="mb-0 fw-bold">SoilGuard Pro</h4><small style="color: #3FD0C9;">Eco Dashboard</small></div>
        <div class="badge-group">
            <div class="rain-badge" id="rain-badge"><i class="fas fa-cloud-showers-heavy me-1"></i> <?php echo $rainStatus; ?></div>
            <div class="status-badge" id="status-badge"><i class="fas fa-signal me-1"></i> <?php echo $sysMode; ?></div>
        </div>
    </div>
</div>

<div class="container mt-3">

    <div id="sec-home" class="app-section active-section">
        
        <div class="glass-card align-items-center" id="low-power-alert" style="display: none; border-left: 5px solid #ff4d4d; background: rgba(255, 77, 77, 0.1); margin-top: -10px; margin-bottom: 20px;">
            <i class="fas fa-exclamation-triangle me-3 fs-4" style="color: #ff4d4d;"></i>
            <div>
                <h6 class="mb-0 text-white fw-bold">Low Power Lockout</h6>
                <small style="color: #ffb3b3;">Pump disabled to protect battery.</small>
            </div>
        </div>

        <div class="glass-card rain-alert align-items-center" id="rain-alert-card">
            <i class="fas fa-info-circle text-info me-3 fs-4"></i>
            <div>
                <h6 class="mb-0 text-white fw-bold">Rain Detected</h6>
                <small class="text-info">Watering is paused.</small>
            </div>
        </div>

        <div class="row g-3">
            <div class="col-6"><div class="glass-card text-center"><i class="fas fa-faucet-drip mb-2 fs-3" style="color: #3FD0C9;"></i><h6>Moisture</h6><h2 id="home-soil">--</h2></div></div>
            <div class="col-6"><div class="glass-card text-center"><i class="fas fa-battery-full mb-2 fs-3" style="color: #2EAF7D;"></i><h6>Power</h6><h2 id="home-bat">--%</h2></div></div>
        </div>

        <div class="glass-card text-center py-4">
            <h6 class="mb-4">Pump Switch</h6>
            <form method="post"><button type="submit" name="toggle" class="power-btn <?php echo ($status == '1') ? 'btn-on' : 'btn-off'; ?>"><i class="fas fa-power-off"></i></button></form>
            <div class="mt-3 small text-white-50">Current: <span class="text-white fw-bold"><?php echo ($status == '1') ? 'MANUAL' : 'AUTO'; ?></span></div>
        </div>
        
        <div class="glass-card p-3"><h6>Real-Time Flow</h6><canvas id="miniSoilChart" height="110"></canvas></div>
    </div>

    <div id="sec-reports" class="app-section">
        <div class="glass-card"><h6><i class="fas fa-water me-2" style="color: #3FD0C9;"></i>Soil History</h6><canvas id="mainSoilChart" height="210"></canvas></div>
        <div class="glass-card"><h6><i class="fas fa-cloud-rain me-2" style="color: #C1F6ED;"></i>Rain Activity</h6><canvas id="rainChart" height="130"></canvas></div>
    </div>

    <div id="sec-battery" class="app-section">
        <div class="glass-card text-center py-5">
            <h1 class="display-1 fw-bold text-white mb-0" id="bat-big">--%</h1>
            <div class="progress-container w-75 mx-auto" style="height:12px; background:rgba(255,255,255,0.05); border-radius:10px; margin-top:15px; overflow:hidden;">
                <div id="bat-bar" style="height:100%; width:0%; background:#2EAF7D; transition: width 0.8s;"></div>
            </div>
            <div class="row mt-4 pt-3 border-top border-secondary opacity-50">
                <div class="col-6 border-end"><h6>Cell Volts</h6><span class="fs-5 fw-bold" id="bat-volts">--</span></div>
                <div class="col-6"><h6>Health</h6><span class="fs-5 fw-bold text-success" id="bat-health">Good</span></div>
            </div>
        </div>
        <div class="glass-card">
            <h6>Discharge Log <small class="text-white-50 float-end" style="font-size: 0.7rem;">(Raw Data)</small></h6>
            <canvas id="batteryChart" height="160"></canvas>
        </div>
    </div>
</div>

<div class="nav-bottom">
    <div class="nav-item" id="nav-home" onclick="switchTab('home')"><i class="fas fa-th-large"></i> Home</div>
    <div class="nav-item" id="nav-reports" onclick="switchTab('reports')"><i class="fas fa-chart-area"></i> Data</div>
    <div class="nav-item" id="nav-battery" onclick="switchTab('battery')"><i class="fas fa-leaf"></i> Power</div>
</div>

<script>
let charts = {};
let pollingInterval = 5000;
let pollingTimer = null;

function switchTab(id) {
    document.querySelectorAll('.app-section').forEach(el => el.classList.remove('active-section'));
    document.querySelectorAll('.nav-item').forEach(el => el.classList.remove('active'));
    document.getElementById('sec-' + id).classList.add('active-section');
    document.getElementById('nav-' + id).classList.add('active');
    localStorage.setItem('activeGardenTab', id);
}

function createGradient(ctx, color) {
    const g = ctx.createLinearGradient(0, 0, 0, 400);
    g.addColorStop(0, color + '66'); g.addColorStop(1, color + '00');
    return g;
}

function startPolling(ms) {
    if (pollingTimer) clearInterval(pollingTimer);
    pollingInterval = ms;
    pollingTimer = setInterval(() => {
        fetch('fetch_data.php')
            .then(r => r.json())
            .then(updateUI)
            .catch(e => console.log("Connection lost..."));
    }, ms);
}

function updateUI(data) {
    const sBadge = document.getElementById('status-badge');
    const rBadge = document.getElementById('rain-badge');
    const rCard = document.getElementById('rain-alert-card');
    const lpCard = document.getElementById('low-power-alert');

    // Trust the database completely! No more localStorage filtering.
    let displayBat = parseInt(data.latest.battery);

    // Dynamic Polling Speed Adjustment
    if (data.mode === "ACTIVE" && pollingInterval !== 1000) {
        startPolling(1000); 
    } else if (data.mode === "SLEEP" && pollingInterval !== 10000) {
        startPolling(10000); 
    } else if (data.mode === "IDLE" && pollingInterval !== 5000) {
        startPolling(5000); 
    }

    // Low Power Lockout Check 
    let isLowPower = (displayBat <= 5);
    if (isLowPower) {
        data.mode = "LOW BATT";
        data.color = "#ff4d4d"; // Red alert
        lpCard.style.display = 'flex';
        document.getElementById('bat-health').innerText = "Critical";
        document.getElementById('bat-health').className = "fs-5 fw-bold text-danger";
    } else {
        lpCard.style.display = 'none';
        document.getElementById('bat-health').innerText = "Good";
        document.getElementById('bat-health').className = "fs-5 fw-bold text-success";
    }

    // Status UI Updates
    sBadge.innerHTML = `<i class="fas fa-signal me-1"></i> ${data.mode}`;
    sBadge.style.color = data.color;
    sBadge.style.borderColor = data.color;
    sBadge.style.boxShadow = `0 0 15px ${data.color}30`;

    // Rain UI Updates
    if (data.latest.is_raining == 1) {
        rBadge.innerHTML = `<i class="fas fa-cloud-showers-heavy me-1"></i> RAINING`;
        rBadge.style.color = "#C1F6ED"; rBadge.style.borderColor = "#C1F6ED";
        rCard.classList.add('active');
    } else {
        rBadge.innerHTML = `<i class="fas fa-sun me-1"></i> CLEAR`;
        rBadge.style.color = "#ffea00"; rBadge.style.borderColor = "rgba(255,255,255,0.1)";
        rCard.classList.remove('active');
    }

    // Value Updates
    document.getElementById('home-soil').innerText = data.latest.soil_value;
    
    // Push raw battery data to the screen
    document.getElementById('home-bat').innerText = displayBat + '%';
    document.getElementById('bat-big').innerText = displayBat + '%';
    document.getElementById('bat-bar').style.width = displayBat + '%';
    
    // Correct Voltage Math
    let calcVolts = (displayBat / 100 * 0.7) + 3.5;
    document.getElementById('bat-volts').innerText = calcVolts.toFixed(2) + 'V';

    // Graph Updates
    if(charts.soil) {
        charts.mini.data.labels = data.labels; charts.mini.data.datasets[0].data = data.soil; charts.mini.update('none');
        charts.soil.data.labels = data.labels; charts.soil.data.datasets[0].data = data.soil; charts.soil.update('none');
        charts.rain.data.labels = data.labels; charts.rain.data.datasets[0].data = data.rain; charts.rain.update('none');
        charts.bat.data.labels = data.labels; charts.bat.data.datasets[0].data = data.bat; charts.bat.update('none');
    }
}

function initDashboard() {
    fetch('fetch_data.php').then(r => r.json()).then(data => {
        const ctxS = document.getElementById('mainSoilChart').getContext('2d');
        const ctxR = document.getElementById('rainChart').getContext('2d');
        const ctxB = document.getElementById('batteryChart').getContext('2d');
        const ctxM = document.getElementById('miniSoilChart').getContext('2d');

        const opts = { responsive: true, animation: false, scales: { x: { display: false }, y: { grid: { color: 'rgba(255,255,255,0.03)' }, ticks: { color: '#80CBC4' } } }, plugins: { legend: { display: false } }, elements: { point: { radius: 0 } } };

        charts.mini = new Chart(ctxM, { type: 'line', data: { labels: data.labels, datasets: [{ data: data.soil, borderColor: '#3FD0C9', fill: true, backgroundColor: createGradient(ctxM, '#3FD0C9'), tension: 0.4 }] }, options: opts });
        charts.soil = new Chart(ctxS, { type: 'line', data: { labels: data.labels, datasets: [{ data: data.soil, borderColor: '#2EAF7D', fill: true, backgroundColor: createGradient(ctxS, '#2EAF7D'), tension: 0.4 }] }, options: opts });
        charts.rain = new Chart(ctxR, { type: 'line', data: { labels: data.labels, datasets: [{ data: data.rain, borderColor: '#C1F6ED', fill: true, backgroundColor: createGradient(ctxR, '#C1F6ED'), stepped: true }] }, options: { ...opts, scales: { x:{display:false}, y:{display:false, max:1.5} } } });
        charts.bat = new Chart(ctxB, { type: 'line', data: { labels: data.labels, datasets: [{ data: data.bat, borderColor: '#449342', fill: true, backgroundColor: createGradient(ctxB, '#449342'), tension: 0.3 }] }, options: { ...opts, scales: { x:{display:false}, y:{min:0, max:100} } } });
        
        updateUI(data);
        startPolling(5000); 
    });
}

window.onload = () => {
    switchTab(localStorage.getItem('activeGardenTab') || 'home');
    initDashboard();
};
</script>
</body>
</html>