<?php
$file = 'pump_command.txt';

// Handle button click
if (isset($_POST['toggle'])) {
    $current = file_exists($file) ? file_get_contents($file) : '0';
    $newStatus = ($current == '1') ? '0' : '1';
    file_put_contents($file, $newStatus);
}

$status = file_exists($file) ? file_get_contents($file) : '0';
?>

<!DOCTYPE html>
<html>
<head>
    <title>Garden Control</title>
    <style>
        .btn { padding: 20px; font-size: 20px; cursor: pointer; color: white; border: none; border-radius: 10px; }
        .on { background-color: #ff4444; }
        .off { background-color: #44bb44; }
    </style>
</head>
<body>
    <h1>Garden Remote Control</h1>
    <p>Pump Status: <strong><?php echo ($status == '1') ? 'MANUAL ON' : 'AUTOMATIC'; ?></strong></p>
    
    <form method="post">
        <button type="submit" name="toggle" class="btn <?php echo ($status == '1') ? 'on' : 'off'; ?>">
            <?php echo ($status == '1') ? 'Switch to AUTO' : 'Force PUMP ON'; ?>
        </button>
    </form>
</body>
</html>