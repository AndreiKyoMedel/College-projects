/*
  B.R.A.I.N.E.E. Smart Study Environment System
  ESP8266 NodeMCU: Arduino UART Receiver -> PHP/MySQL Backend Uploader

  UPDATED PINS (per user):
    NodeMCU ESP_RX -> D7
    NodeMCU ESP_TX -> D6

  Everything else unchanged.
*/

#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClient.h>
#include <SoftwareSerial.h>
#include <time.h>

#include "brain_types.h"

/* =========================
   USER CONFIG (EDIT THESE)
   ========================= */
static const char* WIFI_SSID = "test";
static const char* WIFI_PASS = "tset";

static const char* API_URL = "http://IP here/brainee_simple_site/api.php?action=ingest";
static const char* BOOTSTRAP_URL_PREFIX = "http://IP here/brainee_simple_site/api.php?action=bootstrap&device_id=";
static const char* INGEST_URL           = "http://IP here/brainee_simple_site/api.php?action=ingest";

// Device identity (auto-filled from ESP chip ID)
String deviceId = "";
String gApiKey  = "";    // optional (server also accepts device_id-only ingest)

static const uint32_t BOOT_RETRY_MS = 10000;
uint32_t lastBootAttempt = 0;
/* =========================
   UART from Arduino
   ========================= */
static const uint32_t UART_BAUD = 115200;

// NodeMCU pins (as requested)
// ESP_RX = D7 (GPIO13)  <- Arduino D10 (TX) via divider/level-shift
// ESP_TX = D6 (GPIO12)  -> Arduino D11 (RX) optional
static const uint8_t ARD_RX_PIN = D7; // ESP RX
static const uint8_t ARD_TX_PIN = D6; // ESP TX

SoftwareSerial arduinoSerial(ARD_RX_PIN, ARD_TX_PIN); // RX, TX

/* =========================
   Queue + retry control
   ========================= */
static const uint8_t QUEUE_MAX = 10;
String queueBuf[QUEUE_MAX];
uint8_t qHead = 0, qTail = 0, qCount = 0;

static const uint32_t WIFI_RETRY_MS = 10000;
static const uint32_t HTTP_RETRY_MS = 5000;
static const uint32_t HTTP_TIMEOUT_MS = 6000;

uint32_t lastWifiAttempt = 0;
uint32_t lastHttpAttempt = 0;

/* =========================
   RX line buffer
   ========================= */
String rxLine;

/* =========================
   Helpers
   ========================= */
static bool enqueue(const String& payload) {
  if (qCount >= QUEUE_MAX) {
    qHead = (qHead + 1) % QUEUE_MAX;
    qCount--;
  }
  queueBuf[qTail] = payload;
  qTail = (qTail + 1) % QUEUE_MAX;
  qCount++;
  return true;
}

static bool peek(String& out) {
  if (qCount == 0) return false;
  out = queueBuf[qHead];
  return true;
}

static void pop() {
  if (qCount == 0) return;
  qHead = (qHead + 1) % QUEUE_MAX;
  qCount--;
}

static inline uint8_t hexToNibble(char c) {
  if (c >= '0' && c <= '9') return (uint8_t)(c - '0');
  if (c >= 'A' && c <= 'F') return (uint8_t)(10 + (c - 'A'));
  if (c >= 'a' && c <= 'f') return (uint8_t)(10 + (c - 'a'));
  return 0xFF;
}

static bool parseHexByte(const String& s, uint8_t& out) {
  if (s.length() < 2) return false;
  uint8_t hi = hexToNibble(s[0]);
  uint8_t lo = hexToNibble(s[1]);
  if (hi == 0xFF || lo == 0xFF) return false;
  out = (uint8_t)((hi << 4) | lo);
  return true;
}

static uint8_t xorChecksum(const String& s) {
  uint8_t cs = 0;
  for (size_t i = 0; i < s.length(); i++) cs ^= (uint8_t)s[i];
  return cs;
}

static String urlEncode(const String& s) {
  const char* hex = "0123456789ABCDEF";
  String out;
  out.reserve(s.length() * 2);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if ((c >= 'a' && c <= 'z') ||
        (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') ||
        c == '-' || c == '_' || c == '.' || c == '~') {
      out += c;
    } else if (c == ' ') {
      out += '+';
    } else {
      out += '%';
      out += hex[(c >> 4) & 0x0F];
      out += hex[c & 0x0F];
    }
  }
  return out;
}

static uint32_t getEpochOrZero() {
  time_t now = time(nullptr);
  if ((uint32_t)now < 1600000000UL) return 0;
  return (uint32_t)now;
}

static void ensureWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;

  uint32_t nowMs = millis();
  if (nowMs - lastWifiAttempt < WIFI_RETRY_MS) return;

  lastWifiAttempt = nowMs;

  Serial.printf("[WiFi] Connecting to %s ...\n", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.persistent(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
}

static bool httpPostForm(const String& formBody, int& httpCode, String& respBody) {
  httpCode = -1;
  respBody = "";

  if (WiFi.status() != WL_CONNECTED) return false;

  WiFiClient client;
  HTTPClient http;
  http.setTimeout(HTTP_TIMEOUT_MS);

  if (!http.begin(client, INGEST_URL)) {
    respBody = "http.begin() failed";
    return false;
  }

  http.addHeader("Content-Type", "application/x-www-form-urlencoded");

  httpCode = http.POST((uint8_t*)formBody.c_str(), formBody.length());
  respBody = http.getString();
  http.end();

  return (httpCode == 200);
}


static bool parseBrainLine(const String& lineIn, ParsedPacket& out) {
  String line = lineIn;
  line.trim();
  if (line.length() < 8) return false;
  if (line[0] != '$') return false;

  int starPos = line.indexOf('*');
  if (starPos < 0) return false;

  String payload = line.substring(1, starPos);
  String csHex = line.substring(starPos + 1);
  csHex.trim();
  if (csHex.length() < 2) return false;
  csHex = csHex.substring(0, 2);

  uint8_t sentCs = 0;
  if (!parseHexByte(csHex, sentCs)) return false;

  uint8_t calc = xorChecksum(payload);
  if (calc != sentCs) {
    Serial.printf("[UART] Checksum fail: calc=%02X sent=%02X\n", calc, sentCs);
    return false;
  }

  char buf[180];
  payload.toCharArray(buf, sizeof(buf));
  char* tok = strtok(buf, ",");
  if (!tok) return false;
  if (strcmp(tok, "BRAIN") != 0) return false;

  char* tPresence = strtok(nullptr, ",");
  char* tTemp     = strtok(nullptr, ",");
  char* tLux      = strtok(nullptr, ",");
  char* tLamp     = strtok(nullptr, ",");
  char* tFan      = strtok(nullptr, ",");
  char* tSpeaker  = strtok(nullptr, ",");
  char* tUptime   = strtok(nullptr, ",");
  char* tSeq      = strtok(nullptr, ",");

  if (!tPresence || !tTemp || !tLux || !tLamp || !tFan || !tSpeaker || !tUptime || !tSeq) return false;

  out.presence = (uint8_t)atoi(tPresence);

  float tempVal = atof(tTemp);
  if (tempVal <= -900.0f) tempVal = NAN;
  out.tempC = tempVal;

  out.lux = (uint16_t)atoi(tLux);
  out.lamp = (uint8_t)atoi(tLamp);
  out.fan = (uint8_t)atoi(tFan);
  out.speaker = (uint8_t)atoi(tSpeaker);
  out.uptimeMs = (uint32_t)strtoul(tUptime, nullptr, 10);
  out.seq = (uint32_t)strtoul(tSeq, nullptr, 10);

  return true;
}

static String buildFormBody(const ParsedPacket& p) {
  String body;
  body.reserve(240);

  // Identify device (server can map device_id -> user automatically)
  body += "device_id=" + urlEncode(deviceId);
  // If bootstrap returned api_key, include it too (backward compatible)
  if (gApiKey.length() > 0) body += "&api_key=" + urlEncode(gApiKey);
  body += "&presence=" + String((int)p.presence);

  if (isnan(p.tempC)) body += "&temperature_c=";
  else body += "&temperature_c=" + String(p.tempC, 2);

  body += "&ambient_lux=" + String((int)p.lux);
  body += "&lamp_on=" + String((int)p.lamp);
  body += "&fan_on=" + String((int)p.fan);
  body += "&speaker_on=" + String((int)p.speaker);

  body += "&client_epoch=" + String(getEpochOrZero());
  body += "&source_uptime_ms=" + String(p.uptimeMs);
  body += "&source_seq=" + String(p.seq);

  return body;
}

static void setupNTP() {
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");
}


static bool bootstrapFromServer() {
  if (gApiKey.length() > 0) return true; // already have it
  if (WiFi.status() != WL_CONNECTED) return false;

  uint32_t nowMs = millis();
  if (lastBootAttempt != 0 && (nowMs - lastBootAttempt < BOOT_RETRY_MS)) return false;
  lastBootAttempt = nowMs;

  WiFiClient client;
  HTTPClient http;
  http.setTimeout(HTTP_TIMEOUT_MS);

  String url = String(BOOTSTRAP_URL_PREFIX) + deviceId;

  if (!http.begin(client, url)) {
    Serial.println("[BOOT] http.begin(bootstrap) failed");
    return false;
  }

  int code = http.GET();
  String resp = http.getString();
  http.end();

  if (code != 200) {
    Serial.printf("[BOOT] fail http=%d resp=%s\n", code, resp.c_str());
    return false;
  }

  // Extract "api_key":"...." from JSON (no extra libraries)
  int k = resp.indexOf("\"api_key\"");
  if (k >= 0) {
    int colon = resp.indexOf(':', k);
    int q1 = resp.indexOf('\"', colon + 1);
    int q2 = resp.indexOf('\"', q1 + 1);
    if (q1 > 0 && q2 > q1) {
      gApiKey = resp.substring(q1 + 1, q2);
      gApiKey.trim();
    }
  }

  Serial.printf("[BOOT] OK device=%s api_key_len=%u\n", deviceId.c_str(), gApiKey.length());
  return true;
}

/* =========================
   Setup
   ========================= */
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("[BRAIN] ESP8266 uploader starting...");

  deviceId = String(ESP.getChipId(), HEX);
  deviceId.toUpperCase();
  Serial.printf("[BOOT] device_id=%s\n", deviceId.c_str());

  arduinoSerial.begin(UART_BAUD);
  rxLine.reserve(220);

  setupNTP();
  ensureWiFi();
  bootstrapFromServer();
}

/* =========================
   Loop
   ========================= */
void loop() {
  ensureWiFi();
  bootstrapFromServer();

  while (arduinoSerial.available() > 0) {
    char c = (char)arduinoSerial.read();
    if (c == '\r') continue;

    if (c == '\n') {
      if (rxLine.length() > 0) {
        ParsedPacket pkt;
        if (parseBrainLine(rxLine, pkt)) {
          enqueue(buildFormBody(pkt));
          Serial.printf("[UART] queued q=%u pres=%u lamp=%u fan=%u buzz=%u\n",
                        qCount, pkt.presence, pkt.lamp, pkt.fan, pkt.speaker);
        }
      }
      rxLine = "";
    } else {
      if (rxLine.length() < 200) rxLine += c;
    }
  }

  if (qCount > 0) {
    uint32_t nowMs = millis();
    if (nowMs - lastHttpAttempt >= HTTP_RETRY_MS) {
      lastHttpAttempt = nowMs;

      String payload;
      if (peek(payload)) {
        int code = -1;
        String resp;
        bool ok = httpPostForm(payload, code, resp);

        if (ok) {
          pop();
          Serial.printf("[HTTP] OK remaining=%u\n", qCount);
        } else {
          if (code == 401 || code == 403) {
            Serial.printf("[HTTP] Auth fail (%d) drop payload\n", code);
            Serial.printf("[HTTP] Resp: %s\n", resp.c_str());
            pop();
          } else {
            Serial.printf("[HTTP] Fail (%d) retry. Resp: %s\n", code, resp.c_str());
          }
        }
      }
    }
  }

  delay(5);
}
