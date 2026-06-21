<?php
$conn = new mysqli("localhost", "root", "", "garden_db");

if ($conn->connect_error) { die("Connection failed"); }

$soil = $_POST['soil'];
$pump = $_POST['pump'];
$rain = $_POST['rain'];
$bat  = $_POST['battery'];

// Assuming reading_time is set to CURRENT_TIMESTAMP in MySQL, 
// we don't need to manually insert it.
$sql = "INSERT INTO sensor_readings (soil_value, pump_status, is_raining, battery) 
        VALUES ('$soil', '$pump', '$rain', '$bat')";

if ($conn->query($sql) === TRUE) { echo "Success"; }
$conn->close();
?>