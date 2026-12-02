#pragma once

#include <Arduino.h>
#include <EEPROM.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <DNSServer.h>
#include <ESP8266mDNS.h>

// Credential provisioning for ESP8266 clocks.
// Each sketch supplies a different setup AP name and build name.
namespace ClockProvisioning {

constexpr uint32_t MAGIC = 0x434C4B31UL;
constexpr uint16_t EEPROM_SIZE = 256;
constexpr uint8_t MAX_CYCLES = 3;
constexpr uint32_t STABLE_MS = 60000UL;
constexpr uint32_t BUTTON_HOLD_MS = 5000UL;

struct StoredData {
  uint32_t magic;
  char ssid[33];
  char password[65];
  uint8_t bootCycles;
};

static StoredData data;
static String setupApName;
static String buildName;
static String mdnsName;
static ESP8266WebServer server(80);
static DNSServer dns;
static bool maintenanceActive = false;
static uint32_t connectedAt = 0;
static uint8_t resetButtonPin = 255;
using SetupDisplayCallback = void (*)(const char *, const char *, const char *);
static SetupDisplayCallback displayCallback = nullptr;

inline void setSetupDisplayCallback(SetupDisplayCallback callback) {
  displayCallback = callback;
}

inline void save() {
  EEPROM.put(0, data);
  EEPROM.commit();
}

inline bool load() {
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.get(0, data);
  if (data.magic != MAGIC) {
    memset(&data, 0, sizeof(data));
    data.magic = MAGIC;
    save();
    return false;
  }
  return data.ssid[0] != '\0';
}

inline void clearCredentials() {
  memset(data.ssid, 0, sizeof(data.ssid));
  memset(data.password, 0, sizeof(data.password));
  data.bootCycles = 0;
  data.magic = MAGIC;
  save();
}

inline bool countPowerCycles() {
  if (data.bootCycles < 255) ++data.bootCycles;
  save();
  if (data.bootCycles >= MAX_CYCLES) {
    data.bootCycles = 0;
    save();
    return true;
  }
  return false;
}

inline void markStable() {
  if (connectedAt != 0 && millis() - connectedAt >= STABLE_MS &&
      data.bootCycles != 0) {
    data.bootCycles = 0;
    save();
  }
}

inline String htmlPage(const String &message = "") {
  String html = F("<!doctype html><html><meta name='viewport' content='width=device-width,initial-scale=1'>");
  html += F("<title>"); html += buildName; html += F(" Wi-Fi</title><body><h2>");
  html += buildName;
  html += F(" Wi-Fi setup</h2>");
  if (message.length()) { html += F("<p>"); html += message; html += F("</p>"); }
  html += F("<form method='POST' action='/save'>SSID:<br><input name='ssid' maxlength='32'><br>Password:<br><input name='password' type='password' maxlength='64'><br><br><button>Save and restart</button></form>");
  html += F("<p>To erase saved Wi-Fi later, open <code>/reset-wifi?pin=clock</code> while connected.</p></body></html>");
  return html;
}

inline void handleRoot() { server.send(200, "text/html", htmlPage()); }

inline void handleSave() {
  String ssid = server.arg("ssid");
  String password = server.arg("password");
  ssid.trim();
  if (!ssid.length()) {
    server.send(400, "text/html", htmlPage(F("SSID is required.")));
    return;
  }
  memset(data.ssid, 0, sizeof(data.ssid));
  memset(data.password, 0, sizeof(data.password));
  ssid.toCharArray(data.ssid, sizeof(data.ssid));
  password.toCharArray(data.password, sizeof(data.password));
  data.bootCycles = 0;
  save();
  server.send(200, "text/html", F("Saved. The clock will restart now."));
  delay(1000);
  ESP.restart();
}

inline void handleReset() {
  if (server.arg("pin") != F("clock")) {
    server.send(403, "text/plain", "Use the reset PIN.");
    return;
  }
  clearCredentials();
  server.send(200, "text/plain", "Wi-Fi credentials erased; restarting.");
  delay(1000);
  ESP.restart();
}

inline void beginPortal() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(setupApName.c_str(), "clocksetup");
  dns.start(53, "*", WiFi.softAPIP());
  server.on("/", HTTP_GET, handleRoot);
  server.on("/generate_204", HTTP_GET, handleRoot);
  server.on("/hotspot-detect.html", HTTP_GET, handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.onNotFound(handleRoot);
  server.begin();
  Serial.print(F("Setup AP: ")); Serial.println(setupApName);
  Serial.print(F("Open http://")); Serial.println(WiFi.softAPIP());
  if (displayCallback) {
    String url = F("http://");
    url += WiFi.softAPIP().toString();
    url += '/';
    displayCallback(setupApName.c_str(), url.c_str(), "clocksetup");
  }
  while (true) {
    dns.processNextRequest();
    server.handleClient();
    yield();
  }
}

inline bool begin(const char *apName, const char *name, const char *hostName,
                 uint8_t buttonPin = 255,
                 uint32_t connectionTimeoutMs = 30000UL) {
  setupApName = apName;
  buildName = name;
  mdnsName = hostName;
  resetButtonPin = buttonPin;
  if (resetButtonPin != 255) {
    pinMode(resetButtonPin, INPUT_PULLUP);
  }
  bool haveCredentials = load();
  bool forcePortal = countPowerCycles();

  if (!forcePortal && haveCredentials) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(data.ssid, data.password);
    uint32_t started = millis();
    while (WiFi.status() != WL_CONNECTED &&
           millis() - started < connectionTimeoutMs) {
      delay(100);
      yield();
    }
  }

  if (forcePortal || WiFi.status() != WL_CONNECTED) beginPortal();

  Serial.print(F("Connected to WiFi at ")); Serial.println(WiFi.localIP());
  MDNS.begin(mdnsName.c_str());
  MDNS.addService("http", "tcp", 80);
  connectedAt = millis();
  maintenanceActive = true;
  server.on("/reset-wifi", HTTP_GET, handleReset);
  server.begin();
  return true;
}

inline void service() {
  static uint32_t buttonPressedAt = 0;
  if (resetButtonPin != 255 && digitalRead(resetButtonPin) == LOW) {
    if (buttonPressedAt == 0) buttonPressedAt = millis();
    if (millis() - buttonPressedAt >= BUTTON_HOLD_MS) {
      Serial.println(F("Reset button held; erasing Wi-Fi credentials"));
      clearCredentials();
      beginPortal();
    }
  } else {
    buttonPressedAt = 0;
  }

  if (maintenanceActive) server.handleClient();
  if (maintenanceActive) MDNS.update();
  markStable();
}

} // namespace ClockProvisioning
