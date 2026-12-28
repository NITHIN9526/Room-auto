# Smart Room Controller

An ESP32 room controller with four relays, touch switches, an OLED display, a web dashboard and an Android app. It is controlled over your local Wi-Fi.

## Features

- 4 relay channels: Room Light, Fan, Terrace Light, Plug
- Touch switches, with a separate pad to change OLED screens
- OLED screens for clock, climate, switches and network
- Temperature and humidity from a DHT11
- Auto fan mode based on temperature
- Daily on/off timers for each switch
- Hourly chime
- Web dashboard and Android app, including Quick Settings tiles

## Hardware

- ESP32 development board
- HW-316 4-channel relay module (active LOW)
- 5 × TTP223 touch sensors
- 1.3" SH1106 OLED, 128×64, I2C
- DHT11 sensor
- Active buzzer

### Wiring

| Part | ESP32 pin |
|---|---|
| Relay 1 (Room Light) | GPIO 25 |
| Relay 2 (Fan) | GPIO 26 |
| Relay 3 (Terrace Light) | GPIO 27 |
| Relay 4 (Plug) | GPIO 33 |
| Touch pads 1–4 | GPIO 5, 16, 17, 18 |
| Screen touch pad | GPIO 19 |
| DHT11 data | GPIO 4 |
| Buzzer | GPIO 23 |
| OLED SDA | GPIO 21 |
| OLED SCL | GPIO 22 |

> **Warning:** Relays that switch mains voltage can cause electric shock or fire. Use an enclosure and get help from a qualified electrician.

## Firmware setup

1. Install [VS Code](https://code.visualstudio.com/) with the PlatformIO extension.
2. Clone this repository and open the folder.
3. Set `WIFI_SSID` and `WIFI_PASS` in `src/main.cpp`. Use a 2.4 GHz network, and don't commit your real password.
4. Connect the ESP32 and click **Upload**.
5. Open the Serial Monitor at 115200 baud to find the IP address. It is also shown on the OLED network screen.

## Web dashboard

On the same Wi-Fi network, open `http://<ESP32-IP>` in a browser.

## Android app

Requires Android 7.0 or newer.

1. Download the APK from [Releases](https://github.com/NITHIN9526/Room-auto/releases/latest).
2. Install it, allowing installs from unknown sources if asked.
3. Tap **Set ESP32 address** and enter the IP address.
4. To add tiles, edit your phone's Quick Settings panel.

To build it yourself, open the `android-app` folder in Android Studio.

## Security note

The controller has no login. Use it only on a trusted network, and don't forward its port to the internet.
