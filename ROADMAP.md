# Roadmap: v2

This is the plan for modernizing the project. It starts from what the v1 code actually does (see [README.md](README.md)). Nothing below is implemented yet. For the exact versions v1 depends on and what each one is replaced with, see [MIGRATION_NOTES.md](MIGRATION_NOTES.md).

## Where v1 stands

- **App:** Flutter 2.2.3, Dart 2.12+ with null safety. State is spread across two singletons (`UserPreferences`, `Colores`), a hand-written stream "bloc" for IP validation (`IPaddressBloc`), and a `provider` `ChangeNotifier` for the theme. It talks to one board at a time, addressed by an IP typed in by hand. Requests are one-way: the app never reads the board's current state.
- **Firmware:** a single Arduino sketch, `ProyectoLuces/ProyectoLuces.ino`. ESP8266-only, synchronous `ESP8266WebServer`, effects written as blocking `while`/`delay()` loops that poll the server between frames. Wi-Fi credentials, static IP, data pin, and LED count are compile-time constants in a git-ignored `config.h`.
- **Tooling:** no CI. The firmware builds with the Arduino IDE or with PlatformIO (`ProyectoLuces/platformio.ini`, `nodemcuv2` only). `test/widget_test.dart` is still Flutter's counter template and would fail against this app.

### Known v1 firmware issues

Things to fix, or at least not carry over, in the rewrite:

- `server.on("/luces", loop)` registers Arduino's `loop()` as the route handler. Effects end up running inside the HTTP handler and call `server.handleClient()` from within it, so the call stack depends on the order of requests. It works, but it's fragile.
- `handleFire()` breaks when `state != "ColorWipe"` instead of `"Fire"`. It leaves after every frame and only keeps animating because `loop()` calls it again, re-reading the color each time.
- `loop()` calls `handleState()`, which sends an HTTP reply, on every pass while a non-looping state (`ColorPuro`, `TurnOff`, and `Fire` because of the bug above) is active, not once per request.
- `handleSideFill()` writes pixel `numPixels() - i`, which is out of range when `i == 0` (NeoPixel ignores it), so the mirrored fill is off by one and one pixel near the middle never lights.
- Color order is handled by swapping arguments (`strip.Color(green, red, blue)`) in the user-color effects but not in the preset-color ones.
- The current effect isn't persisted. After a reset or power cut the strip stays dark until the app sends a new command.

## Goals

- Stay local. Everything works on a LAN with no internet connection and no vendor account.
- A new command takes effect within one frame, whatever effect is running.
- The app shows the board's actual state, and every connected client sees changes.
- One firmware codebase that builds for ESP8266 and ESP32.
- Fit into an existing home automation setup instead of replacing it.

Not goals: a cloud relay or hosted remote access (use a VPN into your LAN if you need that), and LED types other than single-wire WS281x strips, at least for now.

## Phase 0: Groundwork

- Tag the current state as `v1` before restructuring.
- Get the `esp32dev` environment in `ProyectoLuces/platformio.ini` building. It's there but commented out until the ESP8266-only includes are ported (see [MIGRATION_NOTES.md](MIGRATION_NOTES.md)). `nodemcuv2` already builds.
- Settle the layout. Proposal:

  ```
  app/        Flutter client
  firmware/   PlatformIO project
  docs/       device protocol, wiring
  ```

- Write the device protocol down (`docs/protocol.md`) before writing code on either side.
- CI with GitHub Actions: `flutter analyze`, `flutter test`, and `pio run` for both boards.
- Replace the template widget test with real ones.

## Phase 1: Flutter client

### Toolchain

- Move to current stable Flutter and Dart 3. Regenerate the `android/` and `ios/` runners instead of hand-patching Gradle 6.7, AGP 4.1.0, and Kotlin 1.3.50, and replace the `com.example.leds_remasterized` application ID.
- Fix what `flutter analyze` reports on current Flutter. The hard error is `TextTheme.bodyText1` (removed). Deprecations: `MaterialStateProperty`, `Color.red`/`green`/`blue`, `Color.withOpacity`, `ui.window`, and `SwitchListTile.activeColor`.
- Update dependencies. `provider`, `http`, `flutter_colorpicker`, and `flutter_easyloading` are each one major version behind. Consider Flutter's built-in `gen-l10n` (ARB files) instead of `easy_localization`: one fewer dependency, and translation keys are checked at compile time.

### State management

- Use one approach everywhere. Riverpod is the suggestion: devices, connection state, and settings become providers that are easy to override in tests, and the `UserPreferences`/`Colores` singletons go away. Staying on `provider` with `ChangeNotifier` is also reasonable for an app this size; what matters is having one pattern.
- Separate the layers: a device repository for transport (HTTP and WebSocket), a controller for state, and the UI. Widgets shouldn't build their own network client the way `DialogWidget` creates a `ServerProvider` today.
- Model device state explicitly (effect, color, brightness, online/offline) instead of assuming whatever the app last sent.

### Local discovery (mDNS)

- The firmware advertises `_http._tcp` with a TXT record that identifies it (device type, firmware version, LED count).
- The app browses with a plugin that uses the platform's own service discovery (Android NSD, Apple Bonjour), such as `nsd`. On iOS, raw multicast sockets need a special entitlement from Apple; Bonjour browsing doesn't.
- iOS needs `NSLocalNetworkUsageDescription` and `NSBonjourServices` in `ios/Runner/Info.plist`. Neither is there today.
- Keep manual IP entry as a fallback. Some routers and guest networks block multicast.
- Replace the single `ipAddress` preference with a list of devices.

### Live state and controls

- Keep a WebSocket open to each device, render the state the device reports, and reconnect with backoff.
- Add the controls the new effect engine makes possible: brightness (v1 hard-codes `setBrightness(255)`) and effect speed.

### Platforms

Android and iOS first. A web build needs the firmware to send CORS headers. Desktop is optional and depends on mDNS plugin support for each platform.

## Phase 2: Firmware

### Build and hardware abstraction

- PlatformIO with the Arduino framework, one codebase, two environments. Keep the platform differences behind small wrappers: `ESP8266WiFi`/`WiFi`, `ESP8266mDNS`/`ESPmDNS`, `ESP8266HTTPUpdateServer`/`HTTPUpdateServer`.
- LED driver: Adafruit NeoPixel works on both, but on ESP8266 it bit-bangs the signal with interrupts off. That's fine for 50 LEDs and competes with Wi-Fi as strips get longer. Evaluate NeoPixelBus (DMA or UART on ESP8266, RMT on ESP32) or FastLED. NeoPixelBus's ESP8266 DMA method only works on GPIO3 (RX) and the UART method on GPIO2 (D4), so the data pin would move off D6.
- Make data pin, LED count, color order, and device name runtime settings stored in LittleFS, instead of `#define`s and swapped `strip.Color(...)` arguments.

### Non-blocking effect engine

Replace `while (true)` plus `delay()` with effects that draw at most one frame per call:

```cpp
struct Effect {
  virtual void begin(const Params& params) = 0;
  // Draw the next frame if it's due; otherwise return immediately.
  virtual void tick(uint32_t nowMs) = 0;
};

void loop() {
  network.handle();       // HTTP, WebSocket, MQTT, OTA
  engine.tick(millis());  // never blocks
}
```

- All commands (effect, color, brightness, speed) go through one path and apply on the next frame. Effects are identified by an enum, not string comparisons on every frame.
- Port all nine v1 states and fix the issues listed above along the way.
- Persist the last state to flash and restore it on boot.

### Transport

- An async web server that runs on both cores (for example ESPAsyncWebServer), so request handling never waits on an effect.
- HTTP JSON API: `GET /api/info`, `GET /api/state`, `POST /api/state`, `GET /api/effects`.
- WebSocket at `/ws`, using the same JSON as `/api/state`. The device pushes its state to every client on each change.
- Keep `POST /luces?state=...` as a compatibility shim until the v2 app ships, so the v1 app keeps working.
- MQTT, optional and off by default: `<prefix>/<device-id>/state` and `<prefix>/<device-id>/set`, with availability through a last-will message. It targets a broker on the LAN, such as Mosquitto or the Home Assistant add-on.
- Basic access control. v1 accepts any request from the LAN. Add an optional API token for HTTP and WebSocket, and a password for OTA.

### Provisioning and OTA

- No credentials in source. On first boot, or when Wi-Fi fails, start an access point with a captive configuration page (for example WiFiManager), or support Improv Wi-Fi over serial. Use DHCP by default now that mDNS handles discovery; a static IP stays optional.
- OTA: ArduinoOTA for development (PlatformIO's `espota` upload), plus a firmware upload page for normal use. On a 4 MB NodeMCU with the common `4MB (FS:2MB OTA:~1019KB)` layout, the firmware image has to stay under about 1 MB, so watch the binary size as MQTT and the web UI are added.
- ESP32: use a partition table with two OTA slots, and consider marking a new image valid only after it reconnects to Wi-Fi so a bad update can roll back.

## Phase 3: Home automation (local)

### Architecture

```
Flutter app ──────── HTTP / WebSocket ──┐
                                        │
Home Assistant ──── MQTT (LAN broker) ──┼──► adapters ──► command bus ──► effect engine ──► LED driver
                                        │       ▲                               │
Matter controller ── Matter (ESP32) ────┘       └──────── state events ◄────────┘
```

- Each transport is an adapter. It turns its input into the same `Command` and subscribes to the same state events. The effect engine knows nothing about networking.
- Adapters are compile-time options (for example `-D WITH_MQTT`, `-D WITH_MATTER`), so the ESP8266 build only includes what fits.

### Home Assistant

- MQTT discovery: publish a retained config to `homeassistant/light/<device-id>/config` using the JSON schema, with the `rgb` color mode, brightness, and an `effect_list` generated from the firmware's effect table. Home Assistant then shows the strip as a normal light with an effect selector, with no custom integration.
- Use the last-will message for availability, so Home Assistant marks the device unavailable when it drops off the network.

### Matter

- ESP32 only. The ESP8266 doesn't have the memory or SDK support for Matter. Matter over Wi-Fi on an ESP32-C3 or ESP32-S3 is the likely target.
- Expose an Extended Color Light endpoint: on/off, level, and color. Matter has no notion of custom effects, so effects stay in the app and MQTT; Matter controllers see a plain color light.
- Build on esp-matter (ESP-IDF) or the Matter library in recent Arduino-ESP32 3.x releases. Development uses test vendor and product IDs and test attestation certificates. Controllers will flag the device as uncertified, which is acceptable for a personal project.
- Commissioning: print the QR code and manual pairing code to serial and show them on the device's web page.

## Milestones

Firmware comes before the app, because discovery and live state in the app depend on the new protocol.

| Milestone | Done when |
| --- | --- |
| M0 Groundwork | The firmware is a PlatformIO project, builds for ESP8266 and ESP32 in CI, and the protocol is documented. |
| M1 Firmware core | Non-blocking engine with all nine v1 states; HTTP JSON API and WebSocket; the `/luces` shim works with the v1 app; state survives a reboot. |
| M2 App v2 | Current Flutter, clean `flutter analyze`, mDNS discovery, a device list, and live state over WebSocket; tests run in CI. |
| M3 Provisioning and OTA | No credentials in source; captive portal or Improv setup; OTA from PlatformIO and from a web page. |
| M4 Home Assistant | The device shows up through MQTT discovery with its effects, and availability works. |
| M5 Matter | An ESP32 build can be commissioned by at least one controller (for example Home Assistant's Matter integration), and on/off, level, and color work alongside MQTT and the app. |

## Open questions

- **Custom firmware or not.** ESPHome and WLED already cover much of Phases 2 and 3: WS281x effects, Home Assistant integration, OTA, Wi-Fi provisioning. Alternatives to writing the firmware from scratch are porting the effects to ESPHome custom light effects, or having the app speak WLED's JSON API. Decide this before M1, because it changes what the app talks to.
- Which ESP32 variant to standardize on.
- One repository for app and firmware, or two.
- How long to keep the `/luces` compatibility shim.
