#pragma once
#include <Arduino.h>

#define FW_VERSION "1.0.0"
// Logix device contract (LogixDIY Home Assistant integration)
#define LOGIX_MANUFACTURER "Logix"
#define LOGIX_MODEL "logixnightplug"
#define LOGIX_MODEL_NAME "Logix Night Plug"
#define LOGIX_AP_PREFIX "Logix-Night-Plug-"
#define LOGIX_API_VERSION 1

// ---- SWN04-US pin map (hard-coded, probed on the device, see DEVICE.md §3) ----
constexpr uint8_t PIN_RELAY1 = 12;  // outlet 1 relay, active high (Tasmota POWER1)
constexpr uint8_t PIN_RELAY2 = 14;  // outlet 2 relay, active high (Tasmota POWER2)
constexpr uint8_t PIN_BUTTON = 13;  // push button, active low (external pull-up; internal one on too)
constexpr uint8_t PIN_LIGHT = 5;    // night light, PWM, active high (pulled low on the board)

// ---- Button ----
constexpr uint32_t BUTTON_SCAN_MS = 25;
constexpr uint8_t BUTTON_STABLE_SAMPLES = 3;  // 75 ms debounce
// Presses less than this apart belong to one multi-press. Single press = outlet 1, double =
// outlet 2, triple = night light, like Tasmota with three power devices on one button.
constexpr uint32_t BUTTON_MULTI_MS = 400;
// Held this long: a "hold" action. It is only reported; it switches nothing.
constexpr uint32_t BUTTON_HOLD_MS = 1000;

// ---- Light ----
constexpr uint32_t LIGHT_PWM_FREQ = 1000;  // Hz
constexpr uint16_t LIGHT_PWM_RANGE = 1023;
constexpr uint32_t LIGHT_TICK_MS = 20;
constexpr uint32_t LIGHT_DEFAULT_TRANSITION_MS = 500;
constexpr uint32_t LIGHT_SAVE_DELAY_MS = 2000;  // a slider sends many changes; save once it settles

// ---- Time: US Eastern (EST/EDT) ----
#define TZ_POSIX "EST5EDT,M3.2.0,M11.1.0"
#define NTP_SERVER1 "pool.ntp.org"
#define NTP_SERVER2 "time.nist.gov"

// ---- Network ----
constexpr uint32_t WIFI_AP_FALLBACK_MS = 60000;   // no WiFi this long: bring up the setup AP
constexpr uint32_t WIFI_AP_RETRY_MS = 60000;      // while in AP mode, retry the saved network
constexpr uint32_t WIFI_AP_ATTEMPT_MS = 20000;    // ... for this long each time
constexpr uint32_t MQTT_RETRY_MS = 10000;
