// Firmware settings template.
//
// Copy this file to config.h in the same folder and fill in your values:
//
//   cp ProyectoLuces/config.example.h ProyectoLuces/config.h
//
// config.h is listed in .gitignore, so your Wi-Fi credentials stay out of git.
// Keep this template free of real credentials.

#pragma once

// ---------------------------------------------------------------------------
// Wi-Fi
// ---------------------------------------------------------------------------
#define WIFI_SSID     "YOUR_WIFI_SSID"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"

// ---------------------------------------------------------------------------
// Network (static IP)
// ---------------------------------------------------------------------------
// The board always uses this fixed address. Pick a free address outside your
// router's DHCP range. The Flutter app defaults to 192.168.1.200, so if you
// change STATIC_IP, enter the new address in the app under Settings > Change IP.
#define STATIC_IP   IPAddress(192, 168, 1, 200)
#define GATEWAY_IP  IPAddress(192, 168, 1, 1)
#define SUBNET_MASK IPAddress(255, 255, 255, 0)

// ---------------------------------------------------------------------------
// LED strip
// ---------------------------------------------------------------------------
// Data pin as a GPIO number. 12 is the pin labeled D6 on a NodeMCU; the
// ESP8266 core also accepts the board labels directly (for example D6).
#define LED_PIN 12

// Number of LEDs (pixels) on the strip.
#define LED_COUNT 50

// Adafruit NeoPixel color order + signal speed. If red and green come out
// swapped, try NEO_RGB instead of NEO_GRB.
#define LED_TYPE (NEO_GRB + NEO_KHZ800)

// Global brightness, 0-255. Lower it if your power supply can't handle the
// whole strip at full white.
#define LED_BRIGHTNESS 255
