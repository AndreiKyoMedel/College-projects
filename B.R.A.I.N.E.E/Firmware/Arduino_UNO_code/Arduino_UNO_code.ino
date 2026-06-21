#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <SoftwareSerial.h>
#include <DFRobotDFPlayerMini.h>

/* =========================
   PIN ASSIGNMENTS (UNO)
   ========================= */
const uint8_t PIN_PIR        = 2;    // PIR OUT -> D2
const uint8_t PIN_RELAY_FAN  = 5;    // Relay IN2 -> D5
const uint8_t PIN_RELAY_LAMP = 6;    // Relay IN1 -> D6

const uint8_t PIN_LDR        = A0;   // LDR divider midpoint -> A0
const uint8_t PIN_LM35       = A1;   // LM35 OUT -> A1

// DFPlayer serial (UNO <-> DFPlayer)
const uint8_t PIN_DF_RX = 8;         // Arduino RX  (from DF TX)
const uint8_t PIN_DF_TX = 9;         // Arduino TX  (to DF RX) via 1k resistor

// NodeMCU serial link (UNO <-> ESP8266)
const uint8_t PIN_ESP_RX = 10;       // Arduino RX  (from ESP TX)
const uint8_t PIN_ESP_TX = 11;       // Arduino TX  (to ESP RX) via divider

/* =========================
   SYSTEM MODES (DEFINE EARLY)
   ========================= */
enum SystemMode { IDLE, STUDY, BREAKMODE, WAIT_RETURN };
SystemMode mode = IDLE;

/* =========================
   RELAY LOGIC
   =========================
   Many relay modules are ACTIVE-LOW:
   - IN LOW  -> relay ON
   - IN HIGH -> relay OFF
*/
const bool RELAY_ACTIVE_LOW = true;

void setRelay(uint8_t pin, bool on) {
  digitalWrite(pin, RELAY_ACTIVE_LOW ? !on : on);
}

/* =========================
   LCD (I2C)
   ========================= */
LiquidCrystal_I2C lcd(0x27, 16, 2);  // If yours is 0x3F, change to 0x3F

/* =========================
   SERIAL PORTS
   ========================= */
SoftwareSerial dfSerial(PIN_DF_RX, PIN_DF_TX);      // RX, TX
SoftwareSerial espSerial(PIN_ESP_RX, PIN_ESP_TX);   // RX, TX
DFRobotDFPlayerMini dfPlayer;

/* =========================
   DFPLAYER TRACK NUMBERS
   ========================= */
const int TRACK_STUDY_BEGIN = 1;
const int TRACK_STUDY_END   = 2;
const int TRACK_BREAK_BEGIN = 3;
const int TRACK_BREAK_END   = 4;

const int MUSIC_MIN_TRACK = 101;
const int MUSIC_MAX_TRACK = 120;

bool musicWanted = false;
int  musicTrack  = MUSIC_MIN_TRACK;
bool loopTrack   = false;

/* ===== Prompt timing (adjust for your recorded voice lengths) ===== */
const unsigned long PROMPT_MS_STUDY_BEGIN = 2500;
const unsigned long PROMPT_MS_STUDY_END   = 2500;
const unsigned long PROMPT_MS_BREAK_BEGIN = 2500;
const unsigned long PROMPT_MS_BREAK_END   = 3000;

struct PromptState {
  bool active = false;
  unsigned long endMs = 0;
  bool resumeWanted = false;
  int resumeTrack = MUSIC_MIN_TRACK;
} prompt;

void dfSelect()  { dfSerial.listen(); }
void espSelect() { espSerial.listen(); }

void dfPlay(int track) { dfSelect(); dfPlayer.play(track); espSelect(); }
void dfStop()          { dfSelect(); dfPlayer.stop();      espSelect(); }
void dfLoop(int track) { dfSelect(); dfPlayer.loop(track); espSelect(); }
void dfVolume(uint8_t v){ dfSelect(); dfPlayer.volume(v);  espSelect(); }

void playMusicNow() {
  if (!musicWanted) return;
  if (musicTrack < MUSIC_MIN_TRACK) musicTrack = MUSIC_MIN_TRACK;
  if (musicTrack > MUSIC_MAX_TRACK) musicTrack = MUSIC_MIN_TRACK;

  if (loopTrack) dfLoop(musicTrack);
  else dfPlay(musicTrack);
}

void requestPrompt(int track, unsigned long durationMs) {
  if (prompt.active) return; // keep it simple: ignore if already speaking
  prompt.active = true;
  prompt.endMs = millis() + durationMs;

  prompt.resumeWanted = musicWanted;
  prompt.resumeTrack  = musicTrack;

  if (musicWanted) dfStop();
  dfPlay(track);
}

void updatePrompt() {
  if (!prompt.active) return;
  if ((long)(millis() - prompt.endMs) >= 0) {
    prompt.active = false;
    if (prompt.resumeWanted) playMusicNow();
  }
}

/* =========================
   THRESHOLDS
   ========================= */
const float FAN_ON_C  = 30.0;
const float FAN_OFF_C = 28.0;

const int LDR_DARK   = 300;
const int LDR_BRIGHT = 400;

/* =========================
   POMODORO TIMERS
   ========================= */
const unsigned long STUDY_MS = 25UL * 60UL * 1000UL;
const unsigned long BREAK_MS =  5UL * 60UL * 1000UL;

const unsigned long PRESENCE_CONFIRM_MS = 15000;
const unsigned long ABSENCE_ALLOW_MS    = 15000;
const unsigned long REMIND_REPEAT_MS    = 15000;

unsigned long modeEndMs = 0;
unsigned long lastMotionMs = 0;
unsigned long presenceTrueSinceMs = 0;
unsigned long nextRemindMs = 0;

bool presence = false;
bool fanOn = false;
bool lampOn = false;

float tempC = 0;
int ldrVal = 0;

bool getPresence() {
  int raw = digitalRead(PIN_PIR);
  if (raw == HIGH) lastMotionMs = millis();
  return (millis() - lastMotionMs) <= ABSENCE_ALLOW_MS;
}

float readLM35C() {
  int a = analogRead(PIN_LM35);
  float v = a * (5.0 / 1023.0);
  return v * 100.0;
}

void updateFanControl() {
  bool systemActive = (mode != IDLE);
  if (!systemActive) {
    fanOn = false;
    setRelay(PIN_RELAY_FAN, false);
    return;
  }

  if (!fanOn && tempC >= FAN_ON_C) fanOn = true;
  if (fanOn && tempC <= FAN_OFF_C) fanOn = false;

  setRelay(PIN_RELAY_FAN, fanOn);
}

void updateLampControl() {
  bool systemActive = (mode != IDLE);
  if (!systemActive) {
    lampOn = false;
    setRelay(PIN_RELAY_LAMP, false);
    return;
  }

  if (!lampOn && ldrVal <= LDR_DARK) lampOn = true;
  if (lampOn && ldrVal >= LDR_BRIGHT) lampOn = false;

  setRelay(PIN_RELAY_LAMP, lampOn);
}

const char* modeName(SystemMode m) {
  switch (m) {
    case IDLE:        return "IDLE";
    case STUDY:       return "STUDY";
    case BREAKMODE:   return "BREAK";
    case WAIT_RETURN: return "WAIT";
  }
  return "UNK";
}

void updatePomodoro() {
  unsigned long now = millis();
  presence = getPresence();

  if (presence) {
    if (presenceTrueSinceMs == 0) presenceTrueSinceMs = now;
  } else {
    presenceTrueSinceMs = 0;
  }

  switch (mode) {
    case IDLE:
      if (presence && (now - presenceTrueSinceMs >= PRESENCE_CONFIRM_MS)) {
        mode = STUDY;
        modeEndMs = now + STUDY_MS;
        requestPrompt(TRACK_STUDY_BEGIN, PROMPT_MS_STUDY_BEGIN);
      }
      break;

    case STUDY:
      if ((long)(now - modeEndMs) >= 0 || !presence) {
        mode = BREAKMODE;
        modeEndMs = now + BREAK_MS;
        requestPrompt(TRACK_STUDY_END, PROMPT_MS_STUDY_END);
        // small delay between prompts (simple approach): next prompt happens after speech ends
      }
      break;

    case BREAKMODE:
      if ((long)(now - modeEndMs) >= 0) {
        mode = WAIT_RETURN;
        nextRemindMs = now;
        requestPrompt(TRACK_BREAK_END, PROMPT_MS_BREAK_END);
      }
      break;

    case WAIT_RETURN:
      if (presence && (now - presenceTrueSinceMs >= PRESENCE_CONFIRM_MS)) {
        mode = STUDY;
        modeEndMs = now + STUDY_MS;
        requestPrompt(TRACK_STUDY_BEGIN, PROMPT_MS_STUDY_BEGIN);
      } else {
        if ((long)(now - nextRemindMs) >= 0) {
          requestPrompt(TRACK_BREAK_END, PROMPT_MS_BREAK_END);
          nextRemindMs = now + REMIND_REPEAT_MS;
        }
      }
      break;
  }
}

void updateLCD() {
  static unsigned long lastLcdMs = 0;
  if (millis() - lastLcdMs < 500) return;
  lastLcdMs = millis();

  unsigned long rem = 0;
  if (mode == STUDY || mode == BREAKMODE) {
    rem = (millis() < modeEndMs) ? (modeEndMs - millis()) : 0;
  }

  unsigned long s = rem / 1000UL;
  unsigned long mm = s / 60UL;
  unsigned long ss = s % 60UL;

  char tbuf[6];
  sprintf(tbuf, "%02lu:%02lu", mm, ss);

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("T:");
  lcd.print((int)tempC);
  lcd.print(" F:");
  lcd.print(fanOn ? 1 : 0);
  lcd.print(" L:");
  lcd.print(lampOn ? 1 : 0);

  lcd.setCursor(0, 1);
  lcd.print(modeName(mode));
  lcd.print(" ");
  lcd.print((mode == STUDY || mode == BREAKMODE) ? tbuf : "--:--");
  lcd.print(" P:");
  lcd.print(presence ? 1 : 0);
}

void handleESPCommands() {
  espSelect();
  static String line = "";

  while (espSerial.available()) {
    char c = (char)espSerial.read();
    if (c == '\n' || c == '\r') {
      line.trim();
      if (line.startsWith("MP3:")) {
        String cmd = line.substring(4);
        cmd.trim();

        if (cmd == "PLAY") {
          musicWanted = true;
          if (!prompt.active) playMusicNow();
        } else if (cmd == "STOP") {
          musicWanted = false;
          dfStop();
        } else if (cmd == "NEXT") {
          musicTrack++;
          if (musicTrack > MUSIC_MAX_TRACK) musicTrack = MUSIC_MIN_TRACK;
          if (musicWanted && !prompt.active) playMusicNow();
        } else if (cmd == "PREV") {
          musicTrack--;
          if (musicTrack < MUSIC_MIN_TRACK) musicTrack = MUSIC_MAX_TRACK;
          if (musicWanted && !prompt.active) playMusicNow();
        } else if (cmd.startsWith("TRACK=")) {
          int t = cmd.substring(6).toInt();
          if (t > 0) musicTrack = t;
          if (musicWanted && !prompt.active) playMusicNow();
        } else if (cmd.startsWith("VOL=")) {
          int v = cmd.substring(4).toInt();
          if (v < 0) v = 0;
          if (v > 30) v = 30;
          dfVolume((uint8_t)v);
        } else if (cmd.startsWith("LOOP=")) {
          int x = cmd.substring(5).toInt();
          loopTrack = (x == 1);
          if (musicWanted && !prompt.active) playMusicNow();
        }
      }
      line = "";
    } else {
      line += c;
    }
  }
}

void setup() {
  pinMode(PIN_PIR, INPUT);

  pinMode(PIN_RELAY_FAN, OUTPUT);
  pinMode(PIN_RELAY_LAMP, OUTPUT);

  setRelay(PIN_RELAY_FAN, false);
  setRelay(PIN_RELAY_LAMP, false);

  espSerial.begin(9600);
  dfSerial.begin(9600);

  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.print("Smart Study");

  dfSelect();
  if (!dfPlayer.begin(dfSerial)) {
    espSelect();
    lcd.setCursor(0, 1);
    lcd.print("DFPlayer FAIL");
  } else {
    dfPlayer.volume(22);
    espSelect();
  }

  lastMotionMs = millis();
}

void loop() {
  handleESPCommands();

  tempC = readLM35C();
  ldrVal = analogRead(PIN_LDR);

  updatePomodoro();
  updatePrompt();

  updateFanControl();
  updateLampControl();

  updateLCD();
}
