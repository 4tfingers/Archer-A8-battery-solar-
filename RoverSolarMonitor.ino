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

// --- 30%-80% LiFePO4 Targets ---
const uint16_t TARGET_80_PCT_RAW  = 135;    // 13.5V (~80% SoC)
const uint16_t TARGET_BALANCE_RAW = 144;    // 14.4V (Monthly top-balance)

ModbusMaster node;
WebServer server(80);
Preferences prefs;

// --- Live & Persistent State ---
float    liveBattV      = 0.0;
float    liveChargeA    = 0.0;
float    liveSolarV     = 0.0;
uint16_t liveSolarW     = 0;
float    activeCapV     = 13.5;
bool     modbusOnline   = false;
bool     manualOverride = false;

// --- Daily Min/Max Stats ---
float    dailyMinBattV  = 99.0;
uint16_t dailyMaxSolarW = 0;
int      trackedDay     = -1;

unsigned long lastPoll  = 0;
int lastConfiguredDay   = -1;

void loadPreferences() {
  prefs.begin("solar-mon", false);
  manualOverride = prefs.getBool("manual", false);
  dailyMinBattV  = prefs.getFloat("minBattV", 99.0);
  dailyMaxSolarW = prefs.getUShort("maxSolarW", 0);
  trackedDay     = prefs.getInt("trackedDay", -1);
}

void saveDailyStats() {
  prefs.putFloat("minBattV", dailyMinBattV);
  prefs.putUShort("maxSolarW", dailyMaxSolarW);
  prefs.putInt("trackedDay", trackedDay);
}

void setBoostVoltage(uint16_t targetRaw) {
  if (node.readHoldingRegisters(REG_BOOST_VOLTAGE, 1) == node.ku8MBSuccess) {
    uint16_t current = node.getResponseBuffer(0);
    if (current != targetRaw) {
      if (node.writeSingleRegister(REG_BOOST_VOLTAGE, targetRaw) == node.ku8MBSuccess) {
        activeCapV = targetRaw / 10.0;
      }
    } else {
      activeCapV = current / 10.0;
    }
  }
}

void checkScheduleAndMidnightReset() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) return;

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
    lastConfiguredDay = timeinfo.tm_mday;
    uint16_t target = (timeinfo.tm_mday == 1) ? TARGET_BALANCE_RAW : TARGET_80_PCT_RAW;
    setBoostVoltage(target);
  }
}

void pollRenogy() {
  if (node.readHoldingRegisters(REG_BATTERY_VOLTS, 9) == node.ku8MBSuccess) {
    modbusOnline = true;
    liveBattV    = node.getResponseBuffer(0) * 0.1;
    liveChargeA  = node.getResponseBuffer(1) * 0.01;
    liveSolarV   = node.getResponseBuffer(6) * 0.1;
    liveSolarW   = node.getResponseBuffer(8);

    bool changed = false;
    if (liveBattV > 5.0 && liveBattV < dailyMinBattV) {
      dailyMinBattV = liveBattV;
      changed = true;
    }
    if (liveSolarW > dailyMaxSolarW) {
      dailyMaxSolarW = liveSolarW;
      changed = true;
    }
    if (changed) saveDailyStats();
  } else {
    modbusOnline = false;
  }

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
  json += "\"manual\":" + String(manualOverride ? "true" : "false") + ",";
  json += "\"minBattV\":" + String(dailyMinBattV, 2) + ",";
  json += "\"maxSolarW\":" + String(dailyMaxSolarW);
  json += "}";
  server.send(200, "application/json", json);
}

void handleMode() {
  if (server.hasArg("target")) {
    String t = server.arg("target");
    if (t == "100") {
      manualOverride = true;
      prefs.putBool("manual", true);
      setBoostVoltage(TARGET_BALANCE_RAW);
    } else if (t == "80") {
      manualOverride = false;
      prefs.putBool("manual", false);
      lastConfiguredDay = -1;
      setBoostVoltage(TARGET_80_PCT_RAW);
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

  WiFi.config(local_IP, gateway, subnet, primaryDNS, secondaryDNS);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) delay(500);

  setupOTA();
  configTzTime(tzInfo, ntpServer);

  server.on("/", HTTP_GET, handleRoot);
  server.on("/api", HTTP_GET, handleApi);
  server.on("/mode", HTTP_POST, handleMode);
  server.on("/reset", HTTP_POST, handleReset);
  server.begin();

  pollRenogy();
  if (manualOverride) setBoostVoltage(TARGET_BALANCE_RAW);
}

void loop() {
  ArduinoOTA.handle();
  server.handleClient();

  if (millis() - lastPoll >= 5000) {
    lastPoll = millis();
    checkScheduleAndMidnightReset();
    pollRenogy();
  }
}
