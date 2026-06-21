<?php
$conn = new mysqli("localhost", "root", "", "garden_db");
$latest = $conn->query("SELECT * FROM sensor_readings ORDER BY id DESC LIMIT 1")->fetch_assoc();

// Mode Calculation
$secondsAgo = time() - strtotime($latest['reading_time']);
$mode = "SLEEP"; $color = "#ff1744";

if ($latest['pump_status'] == 2) { $mode = "SLEEP"; $color = "#ff1744"; }
elseif ($latest['pump_status'] == 1) { $mode = "ACTIVE"; $color = "#00e676"; }
elseif ($secondsAgo < 20) { $mode = "IDLE"; $color = "#ffea00"; }

// Fetch Graph Data
$res = $conn->query("SELECT * FROM sensor_readings ORDER BY id DESC LIMIT 20");
$soil = []; $bat = []; $rain = []; $labs = [];
while($row = $res->fetch_assoc()) {
    $soil[] = (int)$row['soil_value'];
    $bat[]  = (int)$row['battery'];
    $rain[] = (int)$row['is_raining']; // Ensure this is selected
    $labs[] = date("H:i", strtotime($row['reading_time']));
}

echo json_encode([
    "latest" => $latest,
    "mode"   => $mode,
    "color"  => $color,
    "soil"   => array_reverse($soil),
    "bat"    => array_reverse($bat),
    "rain"   => array_reverse($rain),
    "labels" => array_reverse($labs)
]);
?>