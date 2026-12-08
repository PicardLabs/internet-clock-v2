#pragma once

// Internet Clock V2.2 secure provisioning
// Copyright (c) 2026 Dane Picard
// MIT License. See LICENSE in the project repository.
// AI-assisted development: OpenAI Codex.

// Internet Clock V2.2 credential provisioning.
// Credentials are encrypted with AES-256-CTR and authenticated with HMAC-SHA256.
// The encryption key is derived from the ESP8266 chip ID, so each clock has a
// different key. This improves flash-at-rest protection but is not a substitute
// for a hardware secure element against a determined physical attacker.

#include <Arduino.h>
#include <EEPROM.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <DNSServer.h>
#include <ESP8266mDNS.h>
#include <Crypto.h>
#include <bearssl/bearssl_block.h>

namespace ClockProvisioningSecure {

constexpr uint32_t MAGIC = 0x434C4B32UL; // CLK2
constexpr uint16_t EEPROM_SIZE = 256;
constexpr uint8_t MAX_CYCLES = 3;
constexpr uint32_t STABLE_MS = 60000UL;
constexpr uint32_t BUTTON_HOLD_MS = 5000UL;
constexpr uint8_t NONCE_LENGTH = 12;
constexpr uint8_t TAG_LENGTH = 32;

struct CredentialPlaintext {
  char ssid[33];
  char password[65];
};

struct StoredData {
  uint32_t magic;
  uint8_t nonce[NONCE_LENGTH];
  uint8_t ciphertext[sizeof(CredentialPlaintext)];
  uint8_t tag[TAG_LENGTH];
  uint8_t bootCycles;
};

static StoredData data;
static CredentialPlaintext credentials;
static uint8_t deviceKey[32];
static String setupApName;
static String buildName;
static String mdnsName;
static String setupPassword;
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

inline void deriveDeviceKey() {
  uint8_t material[24] = {
    'I', 'n', 't', 'e', 'r', 'n', 'e', 't', ' ',
    'C', 'l', 'o', 'c', 'k', ' ', 'V', '2', '.', '1',
    ' ', 'k', 'e', 'y', 0
  };
  const uint32_t chipId = ESP.getChipId();
  material[20] = (uint8_t)(chipId >> 24);
  material[21] = (uint8_t)(chipId >> 16);
  material[22] = (uint8_t)(chipId >> 8);
  material[23] = (uint8_t)chipId;
  experimental::crypto::SHA256::hash(material, sizeof(material), deviceKey);
}

inline void makeSetupPassword() {
  char password[9];
  snprintf(password, sizeof(password), "IC%06lX",
           (unsigned long)(ESP.getChipId() & 0xFFFFFFUL));
  setupPassword = password;
}

inline void cryptBuffer(uint8_t *buffer, size_t length,
                        const uint8_t nonce[NONCE_LENGTH]) {
  br_aes_big_ctr_keys aes;
  br_aes_big_ctr_init(&aes, deviceKey, sizeof(deviceKey));
  br_aes_big_ctr_run(&aes, nonce, 0, buffer, length);
}

inline void makeTag(const uint8_t nonce[NONCE_LENGTH],
                    const uint8_t *ciphertext, size_t length,
                    uint8_t tag[TAG_LENGTH]) {
  uint8_t authenticated[NONCE_LENGTH + sizeof(CredentialPlaintext)];
  memcpy(authenticated, nonce, NONCE_LENGTH);
  memcpy(authenticated + NONCE_LENGTH, ciphertext, length);
  experimental::crypto::SHA256::hmac(authenticated, NONCE_LENGTH + length,
                                     deviceKey, sizeof(deviceKey), tag, TAG_LENGTH);
  memset(authenticated, 0, sizeof(authenticated));
}

inline bool constantTimeEqual(const uint8_t *a, const uint8_t *b,
                              size_t length) {
  uint8_t difference = 0;
  for (size_t i = 0; i < length; ++i) difference |= a[i] ^ b[i];
  return difference == 0;
}

inline void save() {
  memset(&data, 0, sizeof(data));
  data.magic = MAGIC;
  for (uint8_t i = 0; i < NONCE_LENGTH; ++i) data.nonce[i] = (uint8_t)ESP.random();
  memcpy(data.ciphertext, &credentials, sizeof(credentials));
  cryptBuffer(data.ciphertext, sizeof(data.ciphertext), data.nonce);
  makeTag(data.nonce, data.ciphertext, sizeof(data.ciphertext), data.tag);
  data.bootCycles = 0;
  EEPROM.put(0, data);
  EEPROM.commit();
}

inline bool load() {
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.get(0, data);
  if (data.magic != MAGIC) {
    memset(&data, 0, sizeof(data));
    memset(&credentials, 0, sizeof(credentials));
    data.magic = MAGIC;
    EEPROM.put(0, data);
    EEPROM.commit();
    return false;
  }

  uint8_t expectedTag[TAG_LENGTH];
  makeTag(data.nonce, data.ciphertext, sizeof(data.ciphertext), expectedTag);
  if (!constantTimeEqual(expectedTag, data.tag, TAG_LENGTH)) {
    memset(&credentials, 0, sizeof(credentials));
    return false;
  }

  memcpy(&credentials, data.ciphertext, sizeof(credentials));
  cryptBuffer(reinterpret_cast<uint8_t *>(&credentials), sizeof(credentials),
              data.nonce);
  credentials.ssid[sizeof(credentials.ssid) - 1] = '\0';
  credentials.password[sizeof(credentials.password) - 1] = '\0';
  return credentials.ssid[0] != '\0';
}

inline void clearCredentials() {
  memset(&credentials, 0, sizeof(credentials));
  memset(&data, 0, sizeof(data));
  data.magic = MAGIC;
  EEPROM.put(0, data);
  EEPROM.commit();
}

inline bool countPowerCycles() {
  if (data.bootCycles < 255) ++data.bootCycles;
  EEPROM.put(0, data);
  EEPROM.commit();
  if (data.bootCycles >= MAX_CYCLES) {
    data.bootCycles = 0;
    EEPROM.put(0, data);
    EEPROM.commit();
    return true;
  }
  return false;
}

inline void markStable() {
  if (connectedAt != 0 && millis() - connectedAt >= STABLE_MS &&
      data.bootCycles != 0) {
    data.bootCycles = 0;
    EEPROM.put(0, data);
    EEPROM.commit();
  }
}

inline String htmlPage(const String &message = "") {
  String html = F("<!doctype html><html><meta name='viewport' content='width=device-width,initial-scale=1'>");
  html += F("<title>"); html += buildName; html += F(" Wi-Fi</title><body><h2>");
  html += buildName;
  html += F(" Wi-Fi setup</h2>");
  if (message.length()) { html += F("<p>"); html += message; html += F("</p>"); }
  html += F("<form method='POST' action='/save'>SSID:<br><input name='ssid' maxlength='32'><br>Password:<br><input name='password' type='password' maxlength='64'><br><br><button>Save and restart</button></form>");
  html += F("<p>Credentials are encrypted before being stored.</p></body></html>");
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
  memset(&credentials, 0, sizeof(credentials));
  ssid.toCharArray(credentials.ssid, sizeof(credentials.ssid));
  password.toCharArray(credentials.password, sizeof(credentials.password));
  save();
  server.send(200, "text/html", F("Saved securely. The clock will restart now."));
  delay(1000);
  ESP.restart();
}

inline void handleReset() {
  if (server.arg("pin") != setupPassword) {
    server.send(403, "text/plain", "Invalid reset token.");
    return;
  }
  clearCredentials();
  server.send(200, "text/plain", "Encrypted Wi-Fi credentials erased; restarting.");
  delay(1000);
  ESP.restart();
}

inline void beginPortal() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(setupApName.c_str(), setupPassword.c_str());
  dns.start(53, "*", WiFi.softAPIP());
  server.on("/", HTTP_GET, handleRoot);
  server.on("/generate_204", HTTP_GET, handleRoot);
  server.on("/hotspot-detect.html", HTTP_GET, handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.onNotFound(handleRoot);
  server.begin();
  Serial.print(F("Setup AP: ")); Serial.println(setupApName);
  Serial.print(F("Setup password: ")); Serial.println(setupPassword);
  Serial.print(F("Open http://")); Serial.println(WiFi.softAPIP());
  if (displayCallback) {
    String url = F("http://");
    url += WiFi.softAPIP().toString();
    url += '/';
    displayCallback(setupApName.c_str(), url.c_str(), setupPassword.c_str());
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
  deriveDeviceKey();
  makeSetupPassword();
  if (resetButtonPin != 255) pinMode(resetButtonPin, INPUT_PULLUP);

  bool haveCredentials = load();
  bool forcePortal = countPowerCycles();
  if (!forcePortal && haveCredentials) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(credentials.ssid, credentials.password);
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
      Serial.println(F("Reset button held; erasing encrypted Wi-Fi credentials"));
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

} // namespace ClockProvisioningSecure

