<?php
// api.php — minimal endpoints for ESP8266 ingest + web dashboard polling
declare(strict_types=1);

header("Content-Type: application/json; charset=utf-8");
header("Access-Control-Allow-Origin: *");
header("Access-Control-Allow-Methods: GET, POST, OPTIONS");
header("Access-Control-Allow-Headers: Content-Type");

if ($_SERVER["REQUEST_METHOD"] === "OPTIONS") {
  http_response_code(204);
  exit;
}

require_once __DIR__ . "/db.php";

function json_ok(array $data = []): void {
  echo json_encode(["ok" => true] + $data, JSON_UNESCAPED_SLASHES);
  exit;
}
function json_err(string $msg, int $code = 400, array $extra = []): void {
  http_response_code($code);
  echo json_encode(["ok" => false, "error" => $msg] + $extra, JSON_UNESCAPED_SLASHES);
  exit;
}

function req_all(): array {
  $req = array_merge($_GET, $_POST);
  $raw = file_get_contents("php://input");
  if ($raw) {
    $j = json_decode($raw, true);
    if (is_array($j)) $req = array_merge($req, $j);
  }
  return $req;
}

function to_int_or_null($v): ?int {
  if ($v === null) return null;
  if ($v === "") return null;
  if (!is_numeric($v)) return null;
  return (int)$v;
}
function to_float_or_null($v): ?float {
  if ($v === null) return null;
  if ($v === "") return null;
  if (!is_numeric($v)) return null;
  return (float)$v;
}
function to_bool01($v): int {
  // Accepts: 1/0, true/false, "on"/"off"
  if ($v === null) return 0;
  if (is_bool($v)) return $v ? 1 : 0;
  $s = strtolower(trim((string)$v));
  if ($s === "1" || $s === "true" || $s === "on" || $s === "yes") return 1;
  return 0;
}

$pdo = db();
$req = req_all();
$action = (string)($req["action"] ?? $_GET["action"] ?? "");

// --------- PING / HEALTH ---------
if ($action === "ping") {
  json_ok(["server_now" => date("Y-m-d H:i:s")]);
}

// --------- INGEST (ESP8266 -> server) ---------
if ($action === "ingest") {
  // These match your ESP form body (typical BRAIN fields)
  $device_id = trim((string)($req["device_id"] ?? "DEV1"));   // optional, default DEV1
  $api_key   = trim((string)($req["api_key"] ?? ""));         // optional in this simplified version

  $presence  = to_bool01($req["presence"] ?? 0);
  $temp_c    = to_float_or_null($req["temperature_c"] ?? null);
  $lux       = to_int_or_null($req["ambient_lux"] ?? null);

  $lamp_on   = to_bool01($req["lamp_on"] ?? 0);
  $fan_on    = to_bool01($req["fan_on"] ?? 0);
  $buzzer_on = to_bool01($req["speaker_on"] ?? 0); // kept name "speaker_on" for compatibility

  $client_epoch      = to_int_or_null($req["client_epoch"] ?? null);
  $source_uptime_ms  = to_int_or_null($req["source_uptime_ms"] ?? null);
  $source_seq        = to_int_or_null($req["source_seq"] ?? null);

  // Basic safety: require at least *something* to store
  if ($temp_c === null && $lux === null && $presence === 0 && $lamp_on === 0 && $fan_on === 0 && $buzzer_on === 0) {
    json_err("Nothing to ingest (all empty/zero).", 422);
  }

  // Track device last-seen
  $pdo->prepare("
    INSERT INTO devices (device_id, api_key, last_seen_at)
    VALUES (?, ?, NOW())
    ON DUPLICATE KEY UPDATE api_key=VALUES(api_key), last_seen_at=NOW()
  ")->execute([$device_id, $api_key]);

  // Insert reading
  $st = $pdo->prepare("
    INSERT INTO sensor_logs
      (device_id, presence, temperature_c, ambient_lux, lamp_on, fan_on, buzzer_on,
       client_epoch, source_uptime_ms, source_seq, created_at)
    VALUES
      (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, NOW())
  ");
  $st->execute([
    $device_id,
    $presence,
    $temp_c,
    $lux,
    $lamp_on,
    $fan_on,
    $buzzer_on,
    $client_epoch,
    $source_uptime_ms,
    $source_seq
  ]);

  json_ok(["insert_id" => (int)$pdo->lastInsertId(), "server_now" => date("Y-m-d H:i:s")]);
}

// --------- LATEST (dashboard polling) ---------
if ($action === "latest") {
  $device_id = trim((string)($req["device_id"] ?? "DEV1"));

  $dev = $pdo->prepare("SELECT device_id, last_seen_at FROM devices WHERE device_id=?");
  $dev->execute([$device_id]);
  $devRow = $dev->fetch() ?: null;

  $st = $pdo->prepare("
    SELECT *
    FROM sensor_logs
    WHERE device_id=?
    ORDER BY id DESC
    LIMIT 1
  ");
  $st->execute([$device_id]);
  $row = $st->fetch() ?: null;

  json_ok([
    "server_now" => date("Y-m-d H:i:s"),
    "device" => $devRow,
    "latest" => $row
  ]);
}

json_err("Unknown action. Use ?action=ingest, ?action=latest, or ?action=ping", 404);
