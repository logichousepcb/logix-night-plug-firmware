#pragma once

// Saved settings (LittleFS) and device identity. On the very first boot after Tasmota the
// WiFi and MQTT settings, the names and the relay states are imported from Tasmota's settings
// sector, so the plug comes back on the same network, under the same names, without visiting
// the setup AP.

#include <Arduino.h>

#include "outlets.h"

namespace Settings {

struct __attribute__((packed)) Data {
  uint32_t magic;
  char name[33];  // friendly device name
  char outletNames[Outlets::COUNT][33];  // "" = "<name> 1", "<name> 2"
  char ssid[33];
  char pass[65];
  char admin[65];  // web/API admin password, "" = none
  char mqttHost[65];  // "" = MQTT off
  uint16_t mqttPort;
  char mqttUser[65];
  char mqttPass[65];
  char mqttTopic[65];  // "" = default <model>/<id>
  uint8_t tasmotaImported;
  uint8_t reserved[7];
  uint32_t checksum;
};

// Call first in setup(), before Storage::begin(): finds Tasmota's settings (if this is the first
// boot after Tasmota) while they are still intact.
void readTasmota();
// Relay states saved by Tasmota (bit 0 = POWER1, bit 1 = POWER2), or -1 if there was no Tasmota.
int tasmotaOutlets();
void begin();
Data &get();
bool save();

// Lowercase MAC without separators, e.g. "840d8e4b2d12"; the stable unique id.
String deviceId();
// Friendly name, e.g. "Logix Night Plug 2D12" (default) or "Tree Plug".
String name();
// The outlet's own name, or "<name> 1" / "<name> 2".
String outletName(uint8_t index);
// Hostname derived from the name, e.g. "tree-plug": DHCP, mDNS, MQTT client id.
String hostname();
String hostnameFor(const String &name);
// Validate and save a new name. Returns an error message, or "" on success.
String setName(const String &name);
// Validate and save an outlet name ("" = back to the default). Error message, or "" on success.
String setOutletName(uint8_t index, const String &name);
String defaultName();

}  // namespace Settings
