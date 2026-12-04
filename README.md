# WS2811 LED Controller: Flutter client + ESP8266 web server

Control a WS2811 LED strip from your phone over your local network. A Flutter app sends HTTP requests to a NodeMCU (ESP8266) running a small web server, and the board drives the strip with the Adafruit NeoPixel library. There is no cloud service, account, or broker involved. The phone and the board only need to be on the same Wi-Fi network.

> **Status:** this is the v1 codebase from 2021, built with Flutter 2.2.3 and the Arduino ESP8266 core. The app doesn't build on current Flutter without changes. A v2 rewrite is planned; see the [v2 Modernization Notice](#v2-modernization-notice).

## How it works

```
Flutter app ── POST http://<board-ip>/luces?state=Rainbow ──► NodeMCU (ESP8266WebServer, port 80) ──► WS2811 strip
```

- The app sends `POST /luces` with its parameters in the query string: always `state`, plus `red`, `green`, `blue` (0–255) for effects that take a color. It waits up to 5 seconds and reports success if the board answers with HTTP 200.
- The firmware keeps the current effect in a global `state` string. Each animated effect is a `while (true)` loop that calls `getRequests()` (which runs `server.handleClient()`) between frames, and breaks out as soon as `state` changes. That's how a new request can interrupt a running animation without a non-blocking effect engine:

```cpp
void handleXmas() {
  while (true) {
    for (int x = 0; x < strip.numPixels(); x++) {
      int flicker = random(0, 5);
      strip.setPixelColor(x, xmasColors[flicker]);
    }
    strip.show();
    delay(700);
    getRequests();               // keep serving HTTP between frames
    if (state != "Xmas") break;  // leave the loop when the effect changes
  }
}
```

The catch is that the board only notices a new request between frames, so how quickly it reacts depends on each effect's `delay()`. Removing that limitation is the main goal of the v2 firmware.

### Effects

| In the app | `state` value | Takes a color | What the firmware does |
| --- | --- | --- | --- |
| Rainbow | `Rainbow` | No | Rainbow cycle moving along the strip |
| Color Puro | `ColorPuro` | Yes | Fills the whole strip with one color |
| Fade | `Fade` | No | Continuous fade through three colors |
| Color Wipe | `ColorWipe` | No | Fills the strip pixel by pixel, cycling through 9 preset colors |
| Fire | `Fire` | Yes | Random flicker around the chosen color |
| Side Fill | `SideFill` | Yes | Fills from both ends toward the middle, then clears from the middle out |
| Xmas | `Xmas` | No | Random 5-color Christmas palette, redrawn every 700 ms |
| Modo Oculto | `ModoOculto` | No | Hidden "secret" mode: a slow two-tone fade |
| Power button (app bar) | `TurnOff` | – | Turns all LEDs off |

### App features

- Effect list. Effects that take a color open a color picker; the others ask for confirmation.
- Settings:
  - **Change IP**: the board address used for every request. It's validated as IPv4 and saved with `shared_preferences` (default `192.168.1.200`). Switching IPs is also how you control more than one board.
  - **Change primary color**: the app's theme color.
  - **Change language**: English or Spanish, via `easy_localization` (strings in `assets/langs/`).
  - **Dark mode**.

Screenshots (early 2021):

<img src="https://i.ibb.co/H4yK3D1/Screenshot-1609695242.png" alt="Effects page" width="280"> <img src="https://i.ibb.co/rQR363V/Screenshot-1609695247.png" alt="Settings page" width="280">

## Repository structure

```
.
├── ProyectoLuces/
│   ├── ProyectoLuces.ino         # ESP8266 firmware (Arduino sketch)
│   ├── config.example.h          # settings template; copy to config.h (git-ignored)
│   └── platformio.ini            # PlatformIO build with pinned versions
├── lib/
│   ├── main.dart                 # entry point: localization, preferences, theme providers
│   ├── models/
│   │   ├── luzModel.dart         # effect model (name, description, needs a color picker)
│   │   └── streamValidator.dart  # IPv4 validation stream for the settings dialog
│   ├── pages/
│   │   ├── homePage.dart         # effect list and power-off button
│   │   └── settingsPage.dart     # IP, theme color, language, dark mode
│   ├── prefs/preferences.dart    # shared_preferences wrapper
│   ├── provider/
│   │   ├── postRequests.dart     # HTTP POST to /luces
│   │   └── themeChanger.dart     # ChangeNotifier for switching themes at runtime
│   └── widgets/                  # effect dialog, IP text field, picked-color holder
├── assets/
│   ├── langs/                    # en.json, es.json
│   ├── flags/                    # language picker icons
│   └── images/logo.png
├── android/  ios/  web/          # Flutter platform runners
├── test/widget_test.dart         # default Flutter template test, not adapted to this app
├── pubspec.yaml
├── LICENSE
├── MIGRATION_NOTES.md            # v1 dependencies and their v2 replacements
└── ROADMAP.md
```

## Hardware

Defaults, as set in `config.example.h` (see [Configure](#configure)):

| Item | Default | Where to change it |
| --- | --- | --- |
| Board | NodeMCU or another ESP8266 board (uses `ESP8266WiFi` and `ESP8266WebServer`) | – |
| LED protocol | WS2811/WS281x, 800 kHz (`NEO_KHZ800`) | `LED_TYPE` in `config.h` |
| Data pin | GPIO12, labeled **D6** on a NodeMCU | `LED_PIN` in `config.h` |
| LED count | 50 | `LED_COUNT` in `config.h` |
| Brightness | 255 (full) | `LED_BRIGHTNESS` in `config.h` |
| Color order | Declared `NEO_GRB`, but user-picked colors are passed as `strip.Color(green, red, blue)` | `LED_TYPE` in `config.h`, and the `strip.Color(...)` calls in the sketch |
| Network | Static IP `192.168.1.200`, gateway `192.168.1.1`, mask `255.255.255.0` | `STATIC_IP`, `GATEWAY_IP`, `SUBNET_MASK` in `config.h` |
| HTTP | Port 80, route `/luces` | `server` and `server.on(...)` in the sketch |

Wiring:

| Strip wire | Connect to |
| --- | --- |
| DIN (data) | NodeMCU **D6** (GPIO12) |
| GND | NodeMCU **GND** and the power supply's GND (common ground) |
| +V | An external supply at the strip's rated voltage (WS2811 strips are commonly 5 V or 12 V), sized for the LED count |

General practice, not something the code depends on:

- Don't power the strip from the NodeMCU's 3V3 pin.
- The ESP8266 outputs 3.3 V logic. Many WS2811 strips accept it over a short data wire. If you see flicker or random colors, add a level shifter (for example a 74AHCT125) and a small resistor (around 330 Ω) in series with the data line.
- If red and green come out swapped, your strip's color order differs from the one the sketch was written for. Change `LED_TYPE` in `config.h` (for example to `NEO_RGB + NEO_KHZ800`) or the argument order in the `strip.Color(...)` calls.

## Firmware

The sketch is `ProyectoLuces/ProyectoLuces.ino`. It sits in a folder with the same name because the Arduino IDE requires that. The file was dropped from the repository in commit `0bf7c84` and restored from its last version in `3d31a33`.

### Configure

Wi-Fi credentials and hardware settings live in `ProyectoLuces/config.h`. That file is git-ignored, so your credentials never get committed. Create it from the template:

```bash
cp ProyectoLuces/config.example.h ProyectoLuces/config.h
```

Then edit `config.h`:

- `WIFI_SSID`, `WIFI_PASSWORD`: your Wi-Fi network.
- `STATIC_IP`, `GATEWAY_IP`, `SUBNET_MASK`: a free address on your network. If you change `STATIC_IP`, set the same address in the app.
- `LED_PIN`, `LED_COUNT`, `LED_TYPE`, `LED_BRIGHTNESS`: your strip.

If `config.h` is missing, the build fails with an error that points to it.

### Build and flash with PlatformIO

`ProyectoLuces/platformio.ini` pins the ESP8266 platform (Arduino core 3.1.2) and Adafruit NeoPixel, so every build uses the same versions. Install PlatformIO Core (for example `pipx install platformio`, or the PlatformIO extension for VS Code), then run these from the repository root.

Build:

```bash
pio run -d ProyectoLuces
```

Build and flash over USB:

```bash
pio run -d ProyectoLuces -t upload
```

Open the serial monitor:

```bash
pio device monitor -d ProyectoLuces
```

The first build downloads the toolchain and libraries into `~/.platformio`. Build output goes to `ProyectoLuces/.pio/`, which is git-ignored.

### Build and flash with the Arduino IDE

1. Install the ESP8266 core: add `https://arduino.esp8266.com/stable/package_esp8266com_index.json` under **File → Preferences → Additional boards manager URLs**, then install **esp8266** from the Boards Manager.
2. Install **Adafruit NeoPixel** from the Library Manager.
3. Open `ProyectoLuces/ProyectoLuces.ino`. The IDE shows `config.h` as a tab next to the sketch.
4. Select **NodeMCU 1.0 (ESP-12E Module)** and the board's serial port, then upload.

The IDE installs whatever versions are current, so its builds aren't pinned like the PlatformIO ones.

### Test

From any machine on the same network. The board replies `changed`:

```bash
curl -X POST "http://192.168.1.200/luces?state=Rainbow"
```

```bash
curl -X POST "http://192.168.1.200/luces?state=ColorPuro&red=255&green=80&blue=0"
```

```bash
curl -X POST "http://192.168.1.200/luces?state=TurnOff"
```

## Flutter app

### Toolchain

The app targets Flutter 2.x with sound null safety (`sdk: ">=2.12.0 <3.0.0"`; `.metadata` records Flutter 2.2.3 stable). It doesn't build as-is on current Flutter 3 releases: the committed `pubspec.lock` no longer resolves, `flutter analyze` fails on the removed `TextTheme.bodyText1`, and the Android project uses Gradle 6.7, Android Gradle Plugin 4.1.0, and Kotlin 1.3.50. Updating all of that is part of v2; [MIGRATION_NOTES.md](MIGRATION_NOTES.md) lists every item.

To build v1 today, pin the old SDK, for example with [FVM](https://fvm.app):

```bash
fvm install 2.2.3
```

```bash
fvm use 2.2.3
```

```bash
fvm flutter pub get
```

```bash
fvm flutter run
```

Use JDK 11 for Android builds; Gradle 6.7 doesn't run on recent JDKs.

### Connect to the board

1. Put the phone on the same Wi-Fi network as the board.
2. Open **Settings → Change IP** and enter the board's address (the default, `192.168.1.200`, matches the sketch).
3. Pick an effect from the list.

Android and iOS are the intended targets. The `web/` folder is the default Flutter web runner. A web build won't work against the board as-is: the firmware sends no CORS headers, so the browser won't let the app read its responses.

## v2 Modernization Notice

v1 stays in this repository as a working reference, but it's showing its age: effects run in blocking loops, Wi-Fi credentials and the IP address are compiled into the sketch, the app is on a Flutter 2 toolchain, and the firmware is ESP8266-only. The plan for v2:

- Move the app to current Flutter and Dart 3, use a single state-management approach, and find boards with mDNS instead of typing IP addresses.
- Rewrite the firmware around a non-blocking effect engine with WebSocket and MQTT control and OTA updates, building for both ESP8266 and ESP32.
- Integrate locally with Home Assistant (MQTT discovery) and, on ESP32, Matter.

The details, a list of known v1 issues, and open questions are in [ROADMAP.md](ROADMAP.md). The exact SDK constraints, packages, and libraries v1 uses, with their v2 replacements, are in [MIGRATION_NOTES.md](MIGRATION_NOTES.md).

## Credits

The rainbow cycle and color wipe effects follow the examples in Tweaking4All's [Arduino LED strip effects](https://www.tweaking4all.com/hardware/arduino/adruino-led-strip-effects/) article, which also has videos of both.

## License

[MIT](LICENSE) © 2021 eyDev
