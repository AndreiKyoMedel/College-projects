#include <WiFi.h>
#include <HTTPClient.h>

/* -------- WIFI & SERVER -------- */
const char* ssid = "test";
const char* password = "test";
const char* serverName = "http://your ip here/garden/save_data.php"; 
const char* toggleURL = "http://your ip here/garden/get_pump_status.php";

/* -------- PINS -------- */
#define BATTERY_PIN 32
#define SOIL_PIN 34
#define RAIN_PIN 35
#define PUMP_PIN 16
#define BUZZER_PIN 27
#define RED_LED 21
#define YELLOW_LED 22
#define GREEN_LED 23

/* -------- STATE & TIMERS -------- */
bool pumpActive = false;
bool manualOverride = false;
int currentBatPercent = 0;
float currentVoltage = 0.0;
unsigned long lastActivityMillis = 0;
unsigned long lastStreamMillis = 0; 
unsigned long lastBuzzerMillis = 0;  
int lastPumpStatus = -1;

void setLEDs(bool red, bool yellow, bool green) {
  digitalWrite(RED_LED, red);
  digitalWrite(YELLOW_LED, yellow);
  digitalWrite(GREEN_LED, green);
}

int readBatteryPercent() {
  static unsigned long lastBatRead = 0;
  static int lastPercent = 0;
  static float emaVoltage = -1.0; 
  
  // 1. Only do the heavy math once every 2 seconds
  if (millis() - lastBatRead >= 2000 || emaVoltage < 0) {
    
    // Hardware Sampling
    long total = 0;
    for (int i = 0; i < 50; i++) { 
      total += analogRead(BATTERY_PIN); 
      delay(1); 
    }
    float avgAdc = total / 50.0;
    float pinVoltage = (avgAdc / 4095.0) * 3.3;
    
    // Raw calculated voltage using your current multiplier
    float rawVoltage = pinVoltage * 7.15; 

    // 2. THE VOLTAGE EMA FILTER 
    float alpha = 0.05; // 5% trust in new reading, 95% trust in history
    if (emaVoltage < 0) {
      emaVoltage = rawVoltage; // First boot bypass
    } else {
      emaVoltage = (rawVoltage * alpha) + (emaVoltage * (1.0 - alpha));
    }
    
    // 3. Update the global variable so the Pump Safety Check uses SMOOTH data
    currentVoltage = emaVoltage; 

    // 4. Calculate Percentage based on the smooth voltage
    int percent = (int)(((currentVoltage - 3.5) / (4.2 - 3.5)) * 100);
    lastPercent = constrain(percent, 0, 100);
    
    lastBatRead = millis();
  }
  
  return lastPercent;
}

void sendUpdate(int soil, int pumpStatus, bool rain, int bat) {
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    http.begin(serverName);
    http.addHeader("Content-Type", "application/x-www-form-urlencoded");
    String data = "soil=" + String(soil) + "&pump=" + String(pumpStatus) + 
                  "&rain=" + String(rain ? 1 : 0) + "&battery=" + String(bat);
    http.POST(data);
    http.end();
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PUMP_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(YELLOW_LED, OUTPUT);
  pinMode(GREEN_LED, OUTPUT);
  pinMode(RAIN_PIN, INPUT);
  
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) { delay(500); }
  
  currentBatPercent = readBatteryPercent();
  lastActivityMillis = millis();
}

void loop() {
  unsigned long currentMillis = millis();
  
  // 1. Smooth the Soil Sensor (Ignore Motor Noise)
  long soilTotal = 0;
  for (int i = 0; i < 50; i++) { 
    soilTotal += analogRead(SOIL_PIN); 
    delay(1); 
  }
  int soilValue = soilTotal / 50;

  bool isRaining = (digitalRead(RAIN_PIN) == LOW);

  // 1. NON-BLOCKING TOGGLE CHECK
  static unsigned long lastToggleMillis = 0;
  if (currentMillis - lastToggleMillis > 2000) { 
    HTTPClient http;
    http.begin(toggleURL);
    if (http.GET() == 200) {
      String p = http.getString(); p.trim();
      manualOverride = (p == "1");
    }
    http.end();
    lastToggleMillis = currentMillis;
  }

  // 2. BATTERY SAFETY CHECK
  currentBatPercent = readBatteryPercent();
  bool batteryHealthy = (currentVoltage > 3.55);

  // 3. PUMP LOGIC
  if (manualOverride) pumpActive = true;
  else {
    if (soilValue > 2300) pumpActive = true;
    else if (soilValue < 2300) pumpActive = false;
  }

  bool pumpOn = (pumpActive && !isRaining && batteryHealthy);
  digitalWrite(PUMP_PIN, pumpOn);
  int currentPumpStatus = pumpOn ? 1 : 0;

  // 4. DATA STREAMING
  unsigned long streamInterval = pumpOn ? 5000 : 30000;
  if (currentPumpStatus != lastPumpStatus || (currentMillis - lastStreamMillis > streamInterval)) {
    sendUpdate(soilValue, currentPumpStatus, isRaining, currentBatPercent);
    lastPumpStatus = currentPumpStatus;
    lastStreamMillis = currentMillis;
    lastActivityMillis = currentMillis;
  }

  // 5. FEEDBACK
  if (!batteryHealthy && pumpActive) {
      setLEDs((currentMillis % 400 < 200), LOW, LOW); // Blink Red
  } else if (pumpOn) {
      setLEDs(LOW, LOW, HIGH); // Green
      if (currentMillis - lastBuzzerMillis >= 2000) {
        digitalWrite(BUZZER_PIN, HIGH); delay(50); digitalWrite(BUZZER_PIN, LOW);
        lastBuzzerMillis = currentMillis;
      }
  } else {
      setLEDs(LOW, HIGH, LOW); // Yellow
      digitalWrite(BUZZER_PIN, LOW);
  }

  // 6. AUTO-SLEEP
  if (!pumpOn && !manualOverride && (currentMillis - lastActivityMillis >= 15000)) {
    setLEDs(HIGH, LOW, LOW); // Red
    sendUpdate(soilValue, 2, isRaining, currentBatPercent);
    delay(500); 
    esp_sleep_enable_timer_wakeup(20 * 1000000ULL);
    esp_light_sleep_start();
    lastActivityMillis = millis(); 
    lastStreamMillis = millis();
    lastPumpStatus = -1; 
  }
}