# Internet Clock V2.0

Internet Clock V2.0 is a bitmap-based, network-synchronized clock by Dane Picard for an ESP8266, an ILI9341 320×240 TFT display, a microSD card, and a time-of-flight distance sensor.

The clock is designed for an always-on wall or travel display while reducing LCD wear and image burn-in. A distance sensor watches the area in front of the clock. When nobody is present, the display blanks after the configured timeout. If an object is left permanently in the sensor's path, the clock recognizes the continuous obstruction, blanks the display after 20 seconds, and keeps it blank until the obstruction is removed. Once the path is clear, a later new presence event wakes the display.

The project also avoids hardcoded Wi-Fi credentials. On first startup, the clock creates its own protected setup network and displays setup instructions. An iPhone or other Wi-Fi device can join the setup network and open the local configuration page to enter the normal Wi-Fi name and password. The credentials are stored in ESP8266 memory for later boots. A reset URL allows the saved credentials to be erased and setup mode to be reopened without opening the enclosure.

This project is released under the MIT License. Development was AI-assisted with OpenAI Codex.

The project has two sensor builds:

| Build | Sensor | Arduino sketch |
|---|---|---|
| VL53L0X build | Adafruit VL53L0X | `Internet_Clock_V2_0_VL53L0X.ino` |
| VL6180X build | Adafruit VL6180X | `Internet_Clock_V2_0_VL6180X.ino` |

The V2.1 secure builds add AES-256-CTR encryption and HMAC-SHA256 authentication for stored Wi-Fi credentials, plus a unique setup password derived from each ESP8266 chip ID:

| Secure build | Sensor | Arduino sketch |
|---|---|---|
| V2.1 VL53L0X | Adafruit VL53L0X | `Internet_Clock_V2_1_VL53L0X.ino` |
| V2.1 VL6180X | Adafruit VL6180X | `Internet_Clock_V2_1_VL6180X.ino` |

The V2.2 secure sensor-stability builds add hysteresis, presence/absence confirmation timing, and range-error hold behavior:

| V2.2 VL53L0X | Adafruit VL53L0X | `Internet_Clock_V2_2_VL53L0X.ino` |
| V2.2 VL6180X | Adafruit VL6180X | `Internet_Clock_V2_2_VL6180X.ino` |

The Kitchen OLED V2.2 builds apply the same stable presence logic to the pulse-width sensor input:

- `KitchenClock_V10_Provisioned.ino`
- `KitchenClock_V10_ButtonProvisioned.ino`

The V2.0 builds use the original provisioning header. The V2.1 builds use the secure provisioning header. All builds use the same display layout, bitmap files, screen blanking behavior, and SD-card bitmap reader.

## Features

- NTP internet time with Pacific Time daylight-saving rules
- Native-size bitmap artwork loaded from microSD
- 320×240 landscape ILI9341 display
- Large time digits with a colon that blinks independently every half-second
- Day, month, date, and AM/PM bitmap artwork
- Blue 8×8 presence indicator in the lower-right corner
- Automatic screen blanking after 20 seconds without presence to reduce LCD burn-in and unnecessary display operation
- Permanent-obstruction lockout: a continuously detected object causes the screen to blank after 20 seconds and remain blank until the object is removed
- A later, new presence event wakes the display after an obstruction has been cleared
- Wi-Fi credentials entered through a local setup page instead of being compiled into the firmware
- Credentials stored in ESP8266 EEPROM and reused after restart
- Captive setup portal with per-clock setup names and mDNS hostnames
- Browser-based credential reset URL for installations where the enclosure has no accessible reset button
- Separate VL53L0X and VL6180X sensor builds
- V2.1 secure builds encrypt stored credentials and authenticate the encrypted record before use
- V2.1 setup networks use a unique per-device password derived from the ESP8266 chip ID

## Hardware

The sketches were developed for an ESP8266 Thing Dev-style board with:

- ILI9341 320×240 SPI TFT
- microSD card connected to SPI
- One of the supported Adafruit time-of-flight sensor breakouts

### Pin assignments

| Function | ESP8266 GPIO |
|---|---:|
| TFT chip select | GPIO5 |
| TFT data/command | GPIO0 |
| TFT reset | Board RST; sketch uses `-1` |
| microSD chip select | GPIO16 |
| Sensor SDA | GPIO2 |
| Sensor SCL | GPIO4 |

The display and SD card share the SPI bus. Their chip-select lines must remain separate, and inactive devices must be deselected during startup.

## Bitmap artwork

Copy the bitmap files into the root directory of the microSD card. The current sketches expect these names:

```text
Connected.bmp
Connecting.bmp
Days_sunday.bmp ... Days_saturday.bmp
Months_Jan.bmp ... Months_Dec.bmp
Num_B_0.bmp ... Num_B_9.bmp
Num_SM_0.bmp ... Num_SM_9.bmp
Punct_AM.bmp
Punct_PM.bmp
Punct_colon.bmp
```

The sketches draw images at their stored dimensions; they do not scale the artwork. The BMP reader supports uncompressed 4-bit, 8-bit, and 24-bit BMP files. The supplied artwork may therefore be converted to 4-bit or 8-bit indexed BMPs to reduce SD-card read time and storage size.

## Build requirements

Install the ESP8266 board package and these Arduino libraries:

- Adafruit GFX Library
- Adafruit ILI9341
- Adafruit VL53L0X for the VL53L0X build, or Adafruit VL6180X for the VL6180X build
- NTPClient
- TimeLib
- Timezone

Keep `ClockProvisioning.h` in the same Arduino sketch folder or otherwise available to the Arduino build. Open the desired `.ino` file in Arduino IDE, select the ESP8266 board, and upload it.

See [Internet_Clock_V2_1_Manual.md](Internet_Clock_V2_1_Manual.md) for setup and operation.

The V2.1 secure provisioning implementation is in `ClockProvisioningSecure.h`. The V2.2 sketches use `ClockProvisioningSecure_V2_2.h`.
