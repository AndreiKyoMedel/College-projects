<?php
$file = 'pump_command.txt';
echo file_exists($file) ? trim(file_get_contents($file)) : "0";
?>