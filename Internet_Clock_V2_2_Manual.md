# Internet Clock V2.0 / V2.1 / V2.2 Manual

This manual applies to both Internet Clock V2.0 sensor builds:

- **Internet Clock V2.0 VL53L0X build:** VL53L0X distance sensor
- **Internet Clock V2.0 VL6180X build:** VL6180X distance sensor

The V2.1 and V2.2 secure sketches use the same hardware and display behavior but add encrypted credential storage and a unique setup password. Their filenames are `Internet_Clock_V2_2_VL53L0X.ino` and `Internet_Clock_V2_2_VL6180X.ino`.

The display, SD-card artwork, Wi-Fi setup, time service, and screen behavior are otherwise the same.

## Wiring

The V2.0 sketches use an ESP8266 Thing Dev-style board, an SPI ILI9341 display, an SPI microSD card, and one I²C time-of-flight sensor. The VL53L0X and VL6180X use the same wiring.

### ILI9341 display

| ILI9341 pin | ESP8266 Thing Dev connection | Sketch setting |
|---|---|---|
| VCC / VIN | 3.3 V or the breakout's regulated input | Display power |
| GND | GND | Ground |
| SCK / CLK | GPIO14 | Hardware SPI clock |
| MOSI / SDI | GPIO13 | Hardware SPI data out |
| MISO / SDO | GPIO12 | Hardware SPI data in |
| CS | GPIO5 | `TFT_CS` |
| DC / D-C | GPIO0 | `TFT_DC` |
| RST | Thing Dev RST | `TFT_RST = -1` |
| LED / backlight | Follow the display breakout's requirements | Backlight |

The sketch assumes the display reset line is connected to the Thing Dev reset line. If the display breakout has its own reset circuit, it may be held high according to that board's documentation, but the sketch does not drive a separate GPIO for TFT reset.

### microSD card

| microSD pin | ESP8266 Thing Dev connection | Sketch setting |
|---|---|---|
| VCC | 3.3 V | SD power |
| GND | GND | Ground |
| SCK / CLK | GPIO14 | Shared SPI clock |
| MOSI / DI | GPIO13 | Shared SPI data out |
| MISO / DO | GPIO12 | Shared SPI data in |
| CS | GPIO16 | `SD_CS` |

The TFT and microSD card share SCK, MOSI, and MISO. They must have separate chip-select lines: GPIO5 for the TFT and GPIO16 for the microSD card.

### VL53L0X or VL6180X sensor

| Sensor pin | ESP8266 Thing Dev connection |
|---|---|
| VIN / VCC | 3.3 V, or the breakout's supported regulated input |
| GND | GND |
| SDA | GPIO2 |
| SCL | GPIO4 |

The sensor is connected through I²C. VL53L0X uses the VL53L0X library and VL6180X uses the VL6180X library; the SDA and SCL wiring is identical.

### Wiring precautions

- Connect all grounds together.
- Use a regulated 3.3 V supply for ESP8266 signal connections.
- Do not connect 5 V logic directly to ESP8266 GPIO pins.
- Confirm the breakout board's VIN/VCC requirements before applying power.
- Keep the SPI wires short, especially SCK, MOSI, and MISO.
- Make sure the TFT CS and SD CS lines are not accidentally tied together.

## 1. Prepare the microSD card

Format the card so the ESP8266 SD library can read it, then copy all required `.bmp` files into the card's root directory. Do not put the images inside another folder.

The filenames are case-sensitive on some systems. Copy these exact files into the root of the microSD card:

```text
Connected.bmp
Connecting.bmp

Days_friday.bmp
Days_monday.bmp
Days_saturday.bmp
Days_sunday.bmp
Days_thursday.bmp
Days_tuesday.bmp
Days_wednesday.bmp

Months_Apr.bmp
Months_Aug.bmp
Months_Dec.bmp
Months_Feb.bmp
Months_Jan.bmp
Months_Jul.bmp
Months_Jun.bmp
Months_Mar.bmp
Months_May.bmp
Months_Nov.bmp
Months_Oct.bmp
Months_Sep.bmp

Num_B_0.bmp
Num_B_1.bmp
Num_B_2.bmp
Num_B_3.bmp
Num_B_4.bmp
Num_B_5.bmp
Num_B_6.bmp
Num_B_7.bmp
Num_B_8.bmp
Num_B_9.bmp

Num_SM_0.bmp
Num_SM_1.bmp
Num_SM_2.bmp
Num_SM_3.bmp
Num_SM_4.bmp
Num_SM_5.bmp
Num_SM_6.bmp
Num_SM_7.bmp
Num_SM_8.bmp
Num_SM_9.bmp

Punct_AM.bmp
Punct_PM.bmp
Punct_colon.bmp
```

If an image is missing or has an unsupported format, the clock may show an incomplete display and will print a `Missing bitmap` or bitmap error message to the serial monitor.

## 2. First-time Wi-Fi setup

The sketches do not contain fixed Wi-Fi credentials. On first startup, or whenever no usable credentials are stored, the clock opens its setup access point.

For V2.0, the setup password is the shared password documented below. For V2.1 and V2.2, the setup password is unique to each ESP8266 and is printed to the serial monitor and shown on the display during setup. V2.1 and V2.2 store credentials encrypted with AES-256-CTR and verify them with HMAC-SHA256 before using them.

The default identity for `CLOCK_INSTANCE = 1` is:

```text
Setup network: TravelClock-1-Setup
Setup password: clocksetup
Setup page:    http://192.168.4.1
mDNS name:     travelclock-1.local
```

The setup identity changes when `CLOCK_INSTANCE` is changed. For example, instance 2 uses `TravelClock-2-Setup` and `travelclock-2.local`.

On an iPhone:

1. Open Wi-Fi settings.
2. Join the clock's `TravelClock-n-Setup` network.
3. Enter the setup password shown above.
4. Open `http://192.168.4.1` if the captive page does not appear automatically.
5. Enter the local Wi-Fi network name and password.
6. Press **Save and restart**.

The clock stores the entered information in ESP8266 EEPROM and restarts. The setup access point is not used during normal operation.

## 3. Reopen setup mode

When the clock is connected to the normal Wi-Fi network, open this URL from a device on the same network:

```text
http://travelclock-1.local/reset-wifi?pin=clock
```

Replace `1` with the clock's configured instance number. If `.local` does not resolve, use the clock's current IP address instead:

```text
http://CLOCK_IP_ADDRESS/reset-wifi?pin=clock
```

The clock erases its stored credentials and restarts in setup mode.

If the hostname and IP address are unavailable, the provisioning code also enters setup mode after three unsuccessful power cycles. Allow the clock to boot and fail normally between power cycles so each cycle is recorded.

## 4. Normal display behavior

After Wi-Fi connects, the display briefly shows `Connecting.bmp` and then `Connected.bmp`. The normal clock face replaces that message.

The clock face consists of:

- AM or PM bitmap
- Hour digits
- Blinking colon
- Minute digits
- Weekday bitmap
- Month bitmap
- Small date digits

The full clock face is redrawn only when the displayed time/date information changes. The colon is updated separately, so the entire screen does not redraw every second.

## 5. Presence sensing and blanking

The sensor is read continuously while the sketch runs. Presence is determined by comparing the measured distance with the threshold in the selected sketch:

| Build | Threshold in sketch |
|---|---:|
| Internet Clock V2.0 VL53L0X | 229 mm, approximately 9 inches |
| Internet Clock V2.0 VL6180X | 200 mm, near the practical range of the sensor |
| Internet Clock V2.2 VL53L0X | 229 mm detection / 260 mm release hysteresis; errors clear after 1 second |
| Internet Clock V2.2 VL6180X | 200 mm detection / 220 mm release hysteresis; errors clear after 1 second |

The Kitchen OLED V2.2 builds use the pulse-width sensor input with the same 229 mm detection, 260 mm release hysteresis, and 250/750 ms confirmation timing. Invalid pulse readings are not interpreted as a zero-distance object.

When presence is detected, the blue 8×8 square appears in the lower-right corner of the display. When presence is absent, the square disappears.

If no presence is detected for 20 seconds, the display blanks. A later detected presence wakes the display.

### Permanent obstruction behavior

If an object remains continuously within the presence threshold for 20 seconds, the clock treats it as a permanent obstruction:

1. The screen blanks.
2. The screen stays blank while the obstruction remains.
3. Removing the obstruction clears the lockout but does not immediately wake the screen.
4. The next new presence event wakes the display normally.

This prevents a permanently placed object from keeping the display on indefinitely.

## 6. Serial diagnostics

Open the Arduino serial monitor at:

```text
115200 baud
```

Useful messages include:

```text
microSD detected
VL53L0X detected
VL6180X detected
Connected to WiFi at ...
Distance (mm): ...
```

The sensor-specific detection and range-status messages identify which sensor build is running.

## 7. Changing clock identity

To build more than one clock, change this line in the selected sketch before uploading:

```cpp
constexpr uint8_t CLOCK_INSTANCE = 1;
```

Use a different value for each physical clock, such as `1` through `5`. This changes the setup network name, mDNS hostname, and setup-page title. It does not change the sensor, display, or bitmap layout.

## 8. Common problems

### Screen remains black

- Confirm the ILI9341 wiring and power supply.
- Confirm `TFT_CS`, `TFT_DC`, and the shared SPI wiring.
- Confirm the SD card is detected.
- Confirm all bitmap filenames and capitalization.
- Confirm the BMP files are 4-bit, 8-bit, or 24-bit and uncompressed.

### Clock shows the connection bitmap permanently

The connection bitmap is intended only as a startup message. Confirm that the sketch is the current V2.0 or V2.1 version and that `Connected.bmp` is not being called from `drawClock()`.

### Sensor is not detected

- Confirm SDA and SCL are connected to GPIO2 and GPIO4.
- Confirm the correct sensor library is installed for the selected build.
- Upload VL53L0X or VL6180X.
- Confirm the sensor has the correct supply voltage and ground.

### Wi-Fi setup page does not appear

Join the `TravelClock-n-Setup` network manually and open `http://192.168.4.1`. Some phones do not automatically open captive pages when cellular data or a VPN is active.

