#pragma once
#include <Arduino.h>

// Shared type used by parseBrainLine() + buildFormBody().
// Kept in a header to avoid Arduino IDE "auto-prototype" issues (ParsedPacket not declared).
struct ParsedPacket {
  uint8_t presence = 0;
  float tempC = 0;
  uint16_t lux = 0;
  uint8_t lamp = 0;
  uint8_t fan = 0;
  uint8_t speaker = 0; // represents buzzers enabled
  uint32_t uptimeMs = 0;
  uint32_t seq = 0;
};
