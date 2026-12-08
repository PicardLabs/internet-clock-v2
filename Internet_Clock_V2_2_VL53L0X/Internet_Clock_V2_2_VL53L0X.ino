// Internet Clock V2.2 - ILI9341 / microSD / VL53L0X
// Copyright (c) 2026 Dane Picard
// MIT License. See LICENSE in the project repository.
// AI-assisted development: OpenAI Codex.
// Native-size 320x240 landscape layout.

#include <SPI.h>
#include <SD.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <Adafruit_VL53L0X.h>
#include <ESP8266WiFi.h>
#include <WiFiUdp.h>
#include <NTPClient.h>
#include <TimeLib.h>
#include <Timezone.h>
#include "ClockProvisioningSecure_V2_2.h"

// ----------------------------- Hardware ----------------------------------
constexpr uint8_t TFT_CS = 5;
constexpr uint8_t TFT_DC = 0;
constexpr int8_t TFT_RST = -1;       // TFT RESET is connected to Thing Dev RST.
constexpr uint8_t SD_CS = 16;

// GPIO14 is SPI clock, so the VL53L0X uses alternate software I2C pins.
constexpr uint8_t SENSOR_SDA = 2;
constexpr uint8_t SENSOR_SCL = 4;

constexpr uint8_t CLOCK_INSTANCE = 1; // Set each physical clock to 1 through 5.
constexpr uint32_t SERIAL_BAUD = 115200UL;
constexpr uint32_t NTP_INTERVAL_MS = 600000UL;
constexpr uint32_t SCREEN_OFF_DELAY_MS = 20000UL;
constexpr uint16_t PRESENCE_THRESHOLD_MM = 229; // approximately 9 inches.
constexpr uint16_t PRESENCE_EXIT_THRESHOLD_MM = 260; // hysteresis release distance
constexpr uint32_t PRESENCE_CONFIRM_MS = 250UL;
constexpr uint32_t ABSENCE_CONFIRM_MS = 750UL;
constexpr uint32_t RANGE_ERROR_CLEAR_MS = 1000UL;

// Native-size 320x240 landscape layout from the smaller layout8 composition.
constexpr int16_t LAYOUT_X = 0;
constexpr int16_t LAYOUT_Y = 0;
constexpr uint8_t AMPM_X = 24;
constexpr uint8_t AMPM_Y = 75;
constexpr uint8_t DAY_X = 24;
constexpr uint8_t DAY_Y = 111;
constexpr uint8_t MONTH_X = 24;
constexpr uint8_t MONTH_Y = 148;
constexpr uint8_t DAY_TENS_X = 96;
constexpr uint8_t DAY_ONES_X = 116;
constexpr uint8_t TIME_TENS_X = 87;
constexpr uint8_t TIME_ONES_X = 126;
constexpr uint8_t COLON_X = 165;
constexpr uint8_t MINUTE_TENS_X = 184;
constexpr uint8_t MINUTE_ONES_X = 223;
constexpr uint8_t TIME_Y = 46;
constexpr uint8_t STATUS_X = 107;
constexpr uint8_t STATUS_Y = 205;
// 8x8 motion indicator. Its position is calculated from the active display
// dimensions so it remains in the lower-right corner for any rotation.
constexpr uint8_t MOTION_SIZE = 8;

Adafruit_ILI9341 tft(TFT_CS, TFT_DC, TFT_RST);
Adafruit_VL53L0X vl53l0x;
bool displayReady = false;
bool sensorReady = false;
bool sdReady = false;

WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "pool.ntp.org", 0, NTP_INTERVAL_MS);
TimeChangeRule usPDT = {"PDT", Second, Sun, Mar, 2, -420};
TimeChangeRule usPST = {"PST", First, Sun, Nov, 2, -480};
Timezone usPacific(usPDT, usPST);

const char *const dayFiles[] = {
  "/Days_sunday.bmp", "/Days_monday.bmp", "/Days_tuesday.bmp",
  "/Days_wednesday.bmp", "/Days_thursday.bmp", "/Days_friday.bmp",
  "/Days_saturday.bmp"
};
const char *const monthFiles[] = {
  "/Months_Jan.bmp", "/Months_Feb.bmp", "/Months_Mar.bmp",
  "/Months_Apr.bmp", "/Months_May.bmp", "/Months_Jun.bmp",
  "/Months_Jul.bmp", "/Months_Aug.bmp", "/Months_Sep.bmp",
  "/Months_Oct.bmp", "/Months_Nov.bmp", "/Months_Dec.bmp"
};
const char *const bigDigitFiles[] = {
  "/Num_B_0.bmp", "/Num_B_1.bmp", "/Num_B_2.bmp",
  "/Num_B_3.bmp", "/Num_B_4.bmp", "/Num_B_5.bmp",
  "/Num_B_6.bmp", "/Num_B_7.bmp", "/Num_B_8.bmp",
  "/Num_B_9.bmp"
};
const char *const smallDigitFiles[] = {
  "/Num_SM_0.bmp", "/Num_SM_1.bmp", "/Num_SM_2.bmp",
  "/Num_SM_3.bmp", "/Num_SM_4.bmp", "/Num_SM_5.bmp",
  "/Num_SM_6.bmp", "/Num_SM_7.bmp", "/Num_SM_8.bmp",
  "/Num_SM_9.bmp"
};

bool screenOn = true;
bool presenceDetected = false;
bool rawPresenceDetected = false;
uint32_t rawPresenceChangedMs = 0;
bool permanentPresenceLockout = false;
uint16_t distanceMm = 0;
uint32_t lastValidRangeMs = 0;
uint32_t lastPresenceMs = 0;
uint32_t continuousPresenceStartMs = 0;
uint32_t lastColonMs = 0;
bool colonVisible = true;
time_t lastValidLocal = 0;
time_t lastDrawnLocal = 0;
bool drawnPresence = false;

uint16_t bmpPixels[200 * 60];
uint16_t bmpPalette[256];
uint16_t bmpWidth = 0;
uint16_t bmpHeight = 0;

// ----------------------------- Forward declarations ----------------------
uint16_t readLE16(File &file);
uint32_t readLE32(File &file);
uint16_t rgb565(uint8_t red, uint8_t green, uint8_t blue);
bool loadBmp(const char *path);
bool drawBmp(const char *path, int16_t x, int16_t y);
void drawSetupMessage(const char *apName, const char *url,
                      const char *apPassword);
void drawStatusText(const __FlashStringHelper *message, uint16_t color);
void updateSensor();
void drawClock(time_t local);
bool clockDataChanged(time_t local);
void drawMotionIndicator(bool visible);
void updateColon();
void drawColon(bool visible);
void setScreen(bool on, time_t local);

// ----------------------------- Setup -------------------------------------
void setup() {
  Serial.begin(SERIAL_BAUD);
  Serial.println();
  Serial.println(F("Internet Clock V2.2 - VL53L0X"));

  pinMode(TFT_CS, OUTPUT);
  pinMode(SD_CS, OUTPUT);
  digitalWrite(TFT_CS, HIGH);
  digitalWrite(SD_CS, HIGH);

  tft.begin();
  tft.setRotation(1); // 320x240 landscape.
  tft.fillScreen(ILI9341_BLACK);
  displayReady = true;

  sdReady = SD.begin(SD_CS);
  Serial.println(sdReady ? F("microSD detected") : F("microSD not detected"));
  if (sdReady) drawBmp("/Connecting.bmp", STATUS_X, STATUS_Y);
  else drawStatusText(F("microSD ERROR"), ILI9341_RED);

  Wire.begin(SENSOR_SDA, SENSOR_SCL);
  Wire.setClock(100000);
  delay(50);
  sensorReady = vl53l0x.begin();
  Serial.println(sensorReady ? F("VL53L0X detected") : F("VL53L0X not detected"));

  timeClient.begin();
  ClockProvisioningSecure::setSetupDisplayCallback(drawSetupMessage);

  String apName = String("TravelClock-") + CLOCK_INSTANCE + "-Setup";
  String hostName = String("travelclock-") + CLOCK_INSTANCE;
  String buildName = String("Internet Clock V2.2 - VL53L0X #") + CLOCK_INSTANCE;
  ClockProvisioningSecure::begin(apName.c_str(), buildName.c_str(), hostName.c_str());

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print(F("Connected to WiFi at "));
    Serial.println(WiFi.localIP());
    if (sdReady) drawBmp("/Connected.bmp", STATUS_X, STATUS_Y);
  } else {
    Serial.println(F("Wi-Fi connection timed out"));
  }

  lastPresenceMs = millis();
}

// ----------------------------- Main loop ---------------------------------
void loop() {
  updateSensor();
  ClockProvisioningSecure::service();
  timeClient.update();

  const unsigned long epoch = timeClient.getEpochTime();
  if (epoch < 1000000000UL) {
    yield();
    return;
  }

  const time_t local = usPacific.toLocal((time_t)epoch);
  lastValidLocal = local;

  if (sensorReady) {
    if (presenceDetected) {
      if (continuousPresenceStartMs == 0) continuousPresenceStartMs = millis();
      if (!permanentPresenceLockout &&
          millis() - continuousPresenceStartMs >= SCREEN_OFF_DELAY_MS) {
        setScreen(false, local);
        permanentPresenceLockout = true;
      }
    } else {
      continuousPresenceStartMs = 0;
      permanentPresenceLockout = false;
    }

    if (screenOn && !presenceDetected &&
        millis() - lastPresenceMs >= SCREEN_OFF_DELAY_MS) {
      setScreen(false, local);
    }
  }

  if (screenOn && clockDataChanged(local)) {
    drawClock(local);
  }
  if (screenOn && millis() - lastColonMs >= 500UL) {
    lastColonMs = millis();
    colonVisible = !colonVisible;
    updateColon();
  }
  yield();
}

// ----------------------------- Sensor ------------------------------------
void updateSensor() {
  if (!sensorReady) return;

  const uint32_t now = millis();
  VL53L0X_RangingMeasurementData_t measurement;
  vl53l0x.rangingTest(&measurement, false);

  bool rawPresence = false;
  if (measurement.RangeStatus == 0) {
    lastValidRangeMs = now;
    distanceMm = measurement.RangeMilliMeter;
    Serial.print(F("Distance (mm): "));
    Serial.println(distanceMm);

    rawPresence = presenceDetected
        ? distanceMm <= PRESENCE_EXIT_THRESHOLD_MM
        : distanceMm <= PRESENCE_THRESHOLD_MM;
  } else {
    Serial.println(F("VL53L0X range error"));
    if (now - lastValidRangeMs < RANGE_ERROR_CLEAR_MS) return;
  }

  if (rawPresence != rawPresenceDetected) {
    rawPresenceDetected = rawPresence;
    rawPresenceChangedMs = now;
  }

  const uint32_t confirmTime = rawPresenceDetected
      ? PRESENCE_CONFIRM_MS
      : ABSENCE_CONFIRM_MS;

  if (rawPresenceDetected != presenceDetected &&
      now - rawPresenceChangedMs >= confirmTime) {
    presenceDetected = rawPresenceDetected;
    drawMotionIndicator(presenceDetected && screenOn);

    if (presenceDetected) lastPresenceMs = now;
  }

  if (presenceDetected) {
    lastPresenceMs = now;
    if (!screenOn && !permanentPresenceLockout && lastValidLocal != 0) {
      setScreen(true, lastValidLocal);
    }
  }
}

// ----------------------------- Display -----------------------------------
void drawClock(time_t local) {
  if (!sdReady) return;

  tft.fillScreen(ILI9341_BLACK);
  const uint8_t dayIndex = weekday(local) - 1;
  const uint8_t monthIndex = month(local) - 1;
  const uint8_t hour12 = hourFormat12(local);
  const uint8_t ampmIndex = isPM(local) ? 1 : 0;

  drawBmp(ampmIndex ? "/Punct_PM.bmp" : "/Punct_AM.bmp",
          LAYOUT_X + AMPM_X, LAYOUT_Y + AMPM_Y);
  drawBmp(dayFiles[dayIndex], LAYOUT_X + DAY_X, LAYOUT_Y + DAY_Y);
  drawBmp(monthFiles[monthIndex], LAYOUT_X + MONTH_X, LAYOUT_Y + MONTH_Y);

  const uint8_t dayNumber = day(local);
  if (dayNumber >= 10) {
    drawBmp(smallDigitFiles[dayNumber / 10], LAYOUT_X + DAY_TENS_X,
            LAYOUT_Y + MONTH_Y);
  }
  drawBmp(smallDigitFiles[dayNumber % 10], LAYOUT_X + DAY_ONES_X,
          LAYOUT_Y + MONTH_Y);

  if (hour12 >= 10) {
    drawBmp(bigDigitFiles[hour12 / 10], LAYOUT_X + TIME_TENS_X,
            LAYOUT_Y + TIME_Y);
  }
  drawBmp(bigDigitFiles[hour12 % 10], LAYOUT_X + TIME_ONES_X,
          LAYOUT_Y + TIME_Y);
  drawColon(colonVisible);
  drawBmp(bigDigitFiles[minute(local) / 10], LAYOUT_X + MINUTE_TENS_X,
          LAYOUT_Y + TIME_Y);
  drawBmp(bigDigitFiles[minute(local) % 10], LAYOUT_X + MINUTE_ONES_X,
          LAYOUT_Y + TIME_Y);
  // drawClock clears the whole layout, so force the indicator back onto it.
  drawnPresence = !presenceDetected;
  drawMotionIndicator(presenceDetected);
  lastDrawnLocal = local;
}

bool clockDataChanged(time_t local) {
  if (lastDrawnLocal == 0) return true;
  return hour(local) != hour(lastDrawnLocal) ||
         minute(local) != minute(lastDrawnLocal) ||
         day(local) != day(lastDrawnLocal) ||
         month(local) != month(lastDrawnLocal) ||
         year(local) != year(lastDrawnLocal) ||
         isPM(local) != isPM(lastDrawnLocal);
}

void drawMotionIndicator(bool visible) {
  if (!screenOn) {
    drawnPresence = visible;
    return;
  }
  if (visible == drawnPresence && lastDrawnLocal != 0) return;
  const int16_t x = tft.width() - MOTION_SIZE;
  const int16_t y = tft.height() - MOTION_SIZE;
  tft.fillRect(x, y, MOTION_SIZE, MOTION_SIZE,
               visible ? ILI9341_BLUE : ILI9341_BLACK);
  drawnPresence = visible;
}

void setScreen(bool on, time_t local) {
  if (on == screenOn) {
    if (on) drawClock(local);
    return;
  }
  if (on) {
    screenOn = true;
    lastDrawnLocal = 0;
    lastColonMs = millis();
    colonVisible = true;
    drawClock(local);
  } else {
    tft.fillScreen(ILI9341_BLACK);
    screenOn = false;
  }
}

void updateColon() {
  drawColon(colonVisible);
}

void drawColon(bool visible) {
  const int16_t x = LAYOUT_X + COLON_X;
  const int16_t y = LAYOUT_Y + TIME_Y;
  if (visible) {
    drawBmp("/Punct_colon.bmp", x, y);
  } else {
    tft.fillRect(x, y, 20, 56, ILI9341_BLACK);
  }
}

void drawSetupMessage(const char *apName, const char *url,
                      const char *apPassword) {
  tft.fillScreen(ILI9341_BLACK);
  tft.setTextColor(ILI9341_WHITE);
  tft.setTextSize(2);
  tft.setCursor(8, 12);
  tft.println(F("WIFI SETUP"));
  tft.print(F("JOIN: ")); tft.println(apName);
  tft.print(F("PASS: ")); tft.println(apPassword);
  tft.println(F("OPEN: 192.168.4.1"));
  tft.print(F("RESET: travelclock-"));
  tft.print(CLOCK_INSTANCE);
  tft.println(F(".local"));
  tft.print(F("/reset-wifi?pin="));
  tft.println(apPassword);
}

void drawStatusText(const __FlashStringHelper *message, uint16_t color) {
  tft.fillScreen(ILI9341_BLACK);
  tft.setTextColor(color);
  tft.setTextSize(2);
  tft.setCursor(8, 12);
  tft.println(message);
}

// ----------------------------- BMP reader --------------------------------
uint16_t readLE16(File &file) {
  uint16_t value = file.read();
  value |= (uint16_t)file.read() << 8;
  return value;
}

uint32_t readLE32(File &file) {
  uint32_t value = file.read();
  value |= (uint32_t)file.read() << 8;
  value |= (uint32_t)file.read() << 16;
  value |= (uint32_t)file.read() << 24;
  return value;
}

uint16_t rgb565(uint8_t red, uint8_t green, uint8_t blue) {
  return ((uint16_t)(red & 0xF8) << 8) |
         ((uint16_t)(green & 0xFC) << 3) |
         (blue >> 3);
}

bool loadBmp(const char *path) {
  File file = SD.open(path, FILE_READ);
  if (!file) {
    Serial.print(F("Missing bitmap: "));
    Serial.println(path);
    return false;
  }

  if (readLE16(file) != 0x4D42) { file.close(); return false; }
  readLE32(file); readLE16(file); readLE16(file);
  const uint32_t dataOffset = readLE32(file);
  const uint32_t dibSize = readLE32(file);
  if (dibSize < 40) { file.close(); return false; }

  const int32_t rawWidth = (int32_t)readLE32(file);
  const int32_t rawHeight = (int32_t)readLE32(file);
  const uint16_t planes = readLE16(file);
  const uint16_t bitsPerPixel = readLE16(file);
  const uint32_t compression = readLE32(file);
  readLE32(file); readLE32(file); readLE32(file); readLE32(file); readLE32(file);

  if (planes != 1 || rawWidth <= 0 || rawHeight == 0 ||
      rawWidth > 200 || abs(rawHeight) > 60 ||
      (bitsPerPixel != 4 && bitsPerPixel != 8 && bitsPerPixel != 24) ||
      (compression != 0 && !(compression == 1 && bitsPerPixel == 8))) {
    file.close();
    return false;
  }

  bmpWidth = rawWidth;
  bmpHeight = abs(rawHeight);
  const bool topDown = rawHeight < 0;
  const uint16_t colors = bitsPerPixel == 4 ? 16 : 256;
  if (bitsPerPixel <= 8) {
    const uint32_t paletteOffset = 14UL + dibSize;
    file.seek(paletteOffset);
    for (uint16_t i = 0; i < colors; ++i) {
      uint8_t blue = file.read();
      uint8_t green = file.read();
      uint8_t red = file.read();
      file.read();
      bmpPalette[i] = rgb565(red, green, blue);
    }
  }

  memset(bmpPixels, 0, sizeof(bmpPixels));
  if (compression == 0) {
    const uint16_t rowBytes = ((bmpWidth * bitsPerPixel + 31) / 32) * 4;
    uint8_t row[600];
    for (uint16_t fileRow = 0; fileRow < bmpHeight; ++fileRow) {
      file.seek(dataOffset + (uint32_t)fileRow * rowBytes);
      for (uint16_t i = 0; i < rowBytes; ++i) row[i] = file.read();
      const uint16_t y = topDown ? fileRow : bmpHeight - 1 - fileRow;
      for (uint16_t x = 0; x < bmpWidth; ++x) {
        if (bitsPerPixel == 24) {
          const uint16_t offset = x * 3;
          bmpPixels[y * bmpWidth + x] = rgb565(row[offset + 2],
                                               row[offset + 1], row[offset]);
        } else {
          const uint8_t index = bitsPerPixel == 8
              ? row[x]
              : ((x & 1) ? (row[x / 2] & 0x0F) : (row[x / 2] >> 4));
          bmpPixels[y * bmpWidth + x] = bmpPalette[index];
        }
      }
    }
  } else {
    int16_t x = 0;
    int16_t y = bmpHeight - 1;
    while (file.available() && y >= 0) {
      const uint8_t count = file.read();
      const uint8_t value = file.read();
      if (count) {
        for (uint8_t i = 0; i < count && x < bmpWidth; ++i) {
          bmpPixels[y * bmpWidth + x++] = bmpPalette[value];
        }
      } else if (value == 0) {
        x = 0; --y;
      } else if (value == 1) {
        break;
      } else if (value == 2) {
        x += file.read();
        y -= file.read();
      } else {
        for (uint8_t i = 0; i < value; ++i) {
          uint8_t index = file.read();
          if (x < bmpWidth && y >= 0) bmpPixels[y * bmpWidth + x] = bmpPalette[index];
          ++x;
        }
        if (value & 1) file.read();
      }
    }
  }
  file.close();
  return true;
}

bool drawBmp(const char *path, int16_t x, int16_t y) {
  if (!displayReady || !sdReady || !loadBmp(path)) return false;
  if (x < 0 || y < 0 || x + bmpWidth > 320 || y + bmpHeight > 240) return false;

  tft.startWrite();
  tft.setAddrWindow(x, y, bmpWidth, bmpHeight);
  for (uint32_t i = 0; i < (uint32_t)bmpWidth * bmpHeight; ++i) {
    tft.pushColor(bmpPixels[i]);
  }
  tft.endWrite();
  return true;
}



