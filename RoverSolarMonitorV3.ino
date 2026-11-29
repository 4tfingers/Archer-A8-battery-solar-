#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <ArduinoOTA.h>
#include <time.h>
#include <ModbusMaster.h>
#include "webpage.h"

// --- Wi-Fi & Static IP Configuration ---
const char* ssid     = "YOUR_WIFI_SSID";
const char* password = "YOUR_WIFI_PASSWORD";
const char* otaPass  = "solar1234";

IPAddress local_IP(10, 0, 250, 52);
IPAddress gateway(10, 0, 250, 1);
IPAddress subnet(255, 255, 255, 0);
IPAddress primaryDNS(10, 0, 250, 1);
IPAddress secondaryDNS(1, 1, 1, 1);

// --- NTP Time (NSW / Sydney AEST/AEDT) ---
const char* ntpServer = "au.pool.ntp.org";
const char* tzInfo    = "AEST-10AEDT,M10.1.0,M4.1.0/3";

// --- RS485 UART Pins on ESP32-S3 ---
#define RS485_RX_PIN 18
#define RS485_TX_PIN 17
#define RENOGY_SLAVE_ID 1

// --- Renogy Modbus Registers ---
const uint16_t REG_BATTERY_VOLTS  = 0x0101;
const uint16_t REG_CHARGE_CURRENT = 0x0102;
const uint16_t REG_SOLAR_VOLTS    = 0x0107;
const uint16_t REG_SOLAR_WATTS    = 0x0109;
const uint16_t REG_BOOST_VOLTAGE  = 0xE008;

// --- Default LiFePO4 Voltage Targets (scaled x10) ---
const uint16_t DEFAULT_DAILY_RAW      = 134;      // 13.4V default daily cap
const uint16_t TARGET_BALANCE_RAW     = 144;      // 14.4V monthly top-balance
const unsigned long MANUAL_TIMEOUT_S  = 86400UL;  // 24 hours auto-revert

ModbusMaster node;
WebServer server(80);
Preferences prefs;

// --- Live & Persistent State ---
uint16_t dailyCapRaw      = DEFAULT_DAILY_RAW;
float    liveBattV        = 0.0;
float    liveChargeA      = 0.0;
float    liveSolarV       = 0.0;
uint16_t liveSolarW       = 0;
float    activeCapV       = 13.4;
bool     modbusOnline     = false;
bool     manualOverride   = false;
uint32_t manualStartEpoch = 0;
unsigned long manualStartMs = 0;
String   lastBalanceTime  = "Never";

// --- Daily Min/Max Stats ---
float    dailyMinBattV  = 99.0;
float    savedMinBattV  = 99.0;
uint16_t dailyMaxSolarW = 0;
int      trackedDay     = -1;

unsigned long lastPoll       = 0;
unsigned long lastWiFiCheck  = 0;
int lastConfiguredDay        = -1;

bool isTimeValid(struct tm* timeinfo) {
  return getLocalTime(timeinfo, 10) && (timeinfo->tm_year >= (2025 - 1900));
}

String getFormattedTimestamp() {
  struct tm timeinfo;
  if (!isTimeValid(&timeinfo)) {
    return "Pending NTP";
  }
  char buf[24];
  strftime(buf, sizeof(buf), "%d/%m/%Y %H:%M", &timeinfo);
  return String(buf);
}

void recordBalanceRun() {
  String ts = getFormattedTimestamp();
  if (ts != "Pending NTP") {
    lastBalanceTime = ts;
    prefs.putString("lastBal", lastBalanceTime);
  }
}

void clearManualOverride() {
  manualOverride   = false;
  manualStartEpoch = 0;
  manualStartMs    = 0;
  lastConfiguredDay = -1;
  prefs.putBool("manual", false);
  prefs.putUInt("manStart", 0);
}

void loadPreferences() {
  prefs.begin("solar-mon", false);
  dailyCapRaw      = prefs.getUShort("dailyCap", DEFAULT_DAILY_RAW);
  if (dailyCapRaw < 130 || dailyCapRaw > 142) dailyCapRaw = DEFAULT_DAILY_RAW;
  activeCapV       = dailyCapRaw * 0.1;
  manualOverride   = prefs.getBool("manual", false);
  manualStartEpoch = prefs.getUInt("manStart", 0);
  if (manualOverride) manualStartMs = millis();
  lastBalanceTime  = prefs.getString("lastBal", "Never");
  dailyMinBattV    = prefs.getFloat("minBattV", 99.0);
  savedMinBattV    = dailyMinBattV;
  dailyMaxSolarW   = prefs.getUShort("maxSolarW", 0);
  trackedDay       = prefs.getInt("trackedDay", -1);
}

void saveDailyStats() {
  prefs.putFloat("minBattV", dailyMinBattV);
  savedMinBattV = dailyMinBattV;
  prefs.putUShort("maxSolarW", dailyMaxSolarW);
  prefs.putInt("trackedDay", trackedDay);
}

bool setBoostVoltage(uint16_t targetRaw) {
  if (node.readHoldingRegisters(REG_BOOST_VOLTAGE, 1) == node.ku8MBSuccess) {
    uint16_t current = node.getResponseBuffer(0);
    if (current == targetRaw) {
      activeCapV = current * 0.1;
      return true;
    }
    delay(50);
    if (node.writeSingleRegister(REG_BOOST_VOLTAGE, targetRaw) == node.ku8MBSuccess) {
      activeCapV = targetRaw * 0.1;
      return true;
    }
  }
  return false;
}

void checkScheduleAndMidnightReset() {
  struct tm timeinfo;
  bool validTime = isTimeValid(&timeinfo);
  time_t nowEpoch = time(nullptr);

  // Check 24-hour auto-revert if manual Top-Balance is active
  if (manualOverride) {
    if (validTime) {
      if (manualStartEpoch == 0) {
        // Stamp epoch now if manual mode started before NTP synced
        manualStartEpoch = (uint32_t)nowEpoch;
        prefs.putUInt("manStart", manualStartEpoch);
      } else if ((uint32_t)nowEpoch - manualStartEpoch >= MANUAL_TIMEOUT_S) {
        clearManualOverride();
      }
    } else if (millis() - manualStartMs >= (MANUAL_TIMEOUT_S * 1000UL)) {
      clearManualOverride();
    }
  }

  if (!validTime) {
    setBoostVoltage(manualOverride ? TARGET_BALANCE_RAW : dailyCapRaw);
    return;
  }

  // Upgrade "Pending NTP" timestamp once clock syncs
  if (lastBalanceTime == "Pending NTP" && (manualOverride || timeinfo.tm_mday == 1)) {
    recordBalanceRun();
  }

  if (trackedDay != timeinfo.tm_yday) {
    trackedDay     = timeinfo.tm_yday;
    dailyMinBattV  = (liveBattV > 5.0) ? liveBattV : 99.0;
    dailyMaxSolarW = liveSolarW;
    saveDailyStats();
  }

  if (manualOverride) {
    setBoostVoltage(TARGET_BALANCE_RAW);
    return;
  }

  if (timeinfo.tm_mday != lastConfiguredDay) {
    uint16_t target = (timeinfo.tm_mday == 1) ? TARGET_BALANCE_RAW : dailyCapRaw;
    if (setBoostVoltage(target)) {
      lastConfiguredDay = timeinfo.tm_mday;
      if (target == TARGET_BALANCE_RAW) {
        recordBalanceRun();
      }
    }
  }
}

void pollRenogy() {
  if (node.readHoldingRegisters(REG_BATTERY_VOLTS, 9) == node.ku8MBSuccess) {
    modbusOnline = true;
    liveBattV    = node.getResponseBuffer(0) * 0.1;
    liveChargeA  = node.getResponseBuffer(1) * 0.01;
    liveSolarV   = node.getResponseBuffer(6) * 0.1;
    liveSolarW   = node.getResponseBuffer(8);

    bool saveNeeded = false;
    if (liveBattV > 5.0 && liveBattV < dailyMinBattV) {
      dailyMinBattV = liveBattV;
      if (savedMinBattV > 50.0 || (savedMinBattV - dailyMinBattV) >= 0.05) {
        saveNeeded = true;
      }
    }
    if (liveSolarW > dailyMaxSolarW) {
      dailyMaxSolarW = liveSolarW;
      saveNeeded = true;
    }
    if (saveNeeded) saveDailyStats();
  } else {
    modbusOnline = false;
  }

  delay(50);

  if (node.readHoldingRegisters(REG_BOOST_VOLTAGE, 1) == node.ku8MBSuccess) {
    activeCapV = node.getResponseBuffer(0) * 0.1;
  }
}

void handleRoot() { server.send_P(200, "text/html", INDEX_HTML); }

void handleApi() {
  String json = "{";
  json += "\"online\":" + String(modbusOnline ? "true" : "false") + ",";
  json += "\"battV\":" + String(liveBattV, 2) + ",";
  json += "\"chargeA\":" + String(liveChargeA, 2) + ",";
  json += "\"solarV\":" + String(liveSolarV, 1) + ",";
  json += "\"solarW\":" + String(liveSolarW) + ",";
  json += "\"capV\":" + String(activeCapV, 1) + ",";
  json += "\"dailyCapV\":" + String(dailyCapRaw * 0.1, 1) + ",";
  json += "\"manual\":" + String(manualOverride ? "true" : "false") + ",";
  json += "\"nowTime\":\"" + getFormattedTimestamp() + "\",";
  json += "\"lastBal\":\"" + lastBalanceTime + "\",";
  json += "\"minBattV\":" + String(dailyMinBattV, 2) + ",";
  json += "\"maxSolarW\":" + String(dailyMaxSolarW);
  json += "}";
  server.send(200, "application/json", json);
}

void handleMode() {
  if (server.hasArg("cap")) {
    float newCap = server.arg("cap").toFloat();
    uint16_t raw = (uint16_t)round(newCap * 10.0);
    if (raw >= 130 && raw <= 142) {
      dailyCapRaw = raw;
      prefs.putUShort("dailyCap", dailyCapRaw);
      if (!manualOverride) {
        lastConfiguredDay = -1;
        setBoostVoltage(dailyCapRaw);
      }
    }
  }
  if (server.hasArg("target")) {
    String t = server.arg("target");
    if (t == "100") {
      manualOverride = true;
      manualStartMs  = millis();
      struct tm timeinfo;
      manualStartEpoch = isTimeValid(&timeinfo) ? (uint32_t)time(nullptr) : 0;
      prefs.putBool("manual", true);
      prefs.putUInt("manStart", manualStartEpoch);
      if (setBoostVoltage(TARGET_BALANCE_RAW)) {
        String ts = getFormattedTimestamp();
        lastBalanceTime = ts;
        if (ts != "Pending NTP") {
          prefs.putString("lastBal", lastBalanceTime);
        }
      }
    } else if (t == "80") {
      clearManualOverride();
      setBoostVoltage(dailyCapRaw);
    }
  }
  server.send(200, "text/plain", "OK");
}

void handleReset() {
  dailyMinBattV  = (liveBattV > 5.0) ? liveBattV : 99.0;
  dailyMaxSolarW = liveSolarW;
  saveDailyStats();
  server.send(200, "text/plain", "OK");
}

void setupOTA() {
  ArduinoOTA.setHostname("rover-solar-monitor");
  ArduinoOTA.setPassword(otaPass);
  ArduinoOTA.begin();
}

void setup() {
  Serial.begin(115200);
  loadPreferences();

  Serial1.begin(9600, SERIAL_8N1, RS485_RX_PIN, RS485_TX_PIN);
  node.begin(RENOGY_SLAVE_ID, Serial1);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.config(local_IP, gateway, subnet, primaryDNS, secondaryDNS);
  WiFi.begin(ssid, password);

  unsigned long wifiStart = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - wifiStart < 15000) {
    delay(250);
  }

  setupOTA();
  configTzTime(tzInfo, ntpServer);

  server.on("/", HTTP_GET, handleRoot);
  server.on("/api", HTTP_GET, handleApi);
  server.on("/mode", HTTP_POST, handleMode);
  server.on("/reset", HTTP_POST, handleReset);
  server.begin();

  pollRenogy();
  setBoostVoltage(manualOverride ? TARGET_BALANCE_RAW : dailyCapRaw);
}

void loop() {
  ArduinoOTA.handle();
  server.handleClient();

  if (millis() - lastWiFiCheck >= 30000) {
    lastWiFiCheck = millis();
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.reconnect();
    }
  }

  if (millis() - lastPoll >= 5000) {
    lastPoll = millis();
    checkScheduleAndMidnightReset();
    pollRenogy();
  }
}
