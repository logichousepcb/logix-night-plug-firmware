#include "settings.h"

#include <ESP8266WiFi.h>

#include <memory>

#include "config.h"
#include "log.h"
#include "storage.h"

namespace {

const uint32_t SETTINGS_MAGIC = 0x4C4E5031;  // "LNP1"
const char *const SETTINGS_PATH = "/settings.bin";

Settings::Data g_s = {};

template <size_t N>
void setField(char (&field)[N], const String &value) {
  memset(field, 0, N);
  strncpy(field, value.c_str(), N - 1);
}

template <size_t N>
void terminate(char (&field)[N]) {
  field[N - 1] = '\0';
}

// Same rules for the device name and the outlet names.
String checkName(const String &n) {
  if (n.isEmpty() || n.length() > 32) return "Name must be 1-32 characters.";
  for (size_t i = 0; i < n.length(); i++) {
    if ((uint8_t)n[i] < 0x20 || n[i] == '"' || n[i] == '\\') return "Name can't contain quotes, backslashes or control characters.";
  }
  if (Settings::hostnameFor(n).isEmpty()) return "Name needs at least one letter or digit.";
  return "";
}

// ---- Tasmota import ----
// Tasmota on a 1 MB ESP8266 keeps its Settings struct in one of the sectors 0xF4-0xFB and
// rotates through all eight (unless SetOption12 is on); the copy with the highest save_flag is
// current. Those sectors overlap our LittleFS, so they are read into RAM before it is mounted
// (and formatted on the first boot).
//
// Two layouts are known:
// - 6.x / 7.x: fixed char arrays. Offsets confirmed on the AWP04L's 7.2.0 config dump.
// - 8.x - 14.x: a NUL-separated text pool. Offsets confirmed on the 8.1.0.2 and 10.0.0 dumps of
//   two of these plugs (DEVICE.md §9) and on 11.1.0 and 12.0.2 dumps of the other Logix devices.
// The numeric fields used here (save_flag, version, power) sit at the same offsets in both.
// (Extended from the Logix Motion Switch firmware with the second friendly name.)
const uint32_t TASMOTA_FIRST_SECTOR = 0xF4, TASMOTA_LAST_SECTOR = 0xFB;
const uint32_t FS_FIRST_SECTOR = 0xEB, FS_END_SECTOR = 0xFB;  // eagle.flash.1m64.ld
const size_t TASMOTA_SIZE = 4096;
const size_t T_SAVE_FLAG = 0x004, T_VERSION = 0x008;
const size_t T_POWER = 0x2E8;  // uint32, saved relay states, bit 0 = POWER1, bit 1 = POWER2
// 6.x / 7.x fixed layout
const size_t T7_OTA_URL = 0x017;                          // char[101]
const size_t T7_SSID1 = 0x0A1, T7_PWD1 = 0x0E3;           // char[33], char[65]
const size_t T7_MQTT_HOST = 0x1E9, T7_MQTT_PORT = 0x20A;  // char[33], uint16
const size_t T7_MQTT_USER = 0x22D, T7_MQTT_PWD = 0x24E;   // char[33] each
const size_t T7_FRIENDLY_NAME1 = 0x3AC;                   // char[4][33]
// 8.x - 14.x text pool
const size_t T_TEXT_POOL = 0x017, T_TEXT_POOL_LEN = 699;
const size_t T_MQTT_PORT = 0xEFC;  // uint16
// Text pool order (SettingsTextIndex)
enum { T_SSID1 = 4, T_PWD1 = 6, T_MQTT_HOST = 12, T_MQTT_USER = 14, T_MQTT_PWD = 15, T_TEXTS = 16 };
const int T_FRIENDLY_NAME1 = 44;  // SET_FRIENDLYNAME1; SET_FRIENDLYNAME2 follows

struct TasmotaImport {
  uint32_t saveFlag;  // 0 = nothing found
  uint32_t sector;
  uint32_t version;
  char ssid[33], pass[65], mqttHost[65], mqttUser[65], mqttPass[65];
  char friendly[Outlets::COUNT][33];  // "" = Tasmota's default, not worth keeping
  uint16_t mqttPort;
  uint8_t power;
};
TasmotaImport g_tasmota = {};

uint32_t u32(const uint8_t *b, size_t off) { uint32_t v; memcpy(&v, b + off, 4); return v; }
uint16_t u16(const uint8_t *b, size_t off) { uint16_t v; memcpy(&v, b + off, 2); return v; }

template <size_t N>
void copyText(char (&field)[N], const char *value) {
  memset(field, 0, N);
  strncpy(field, value, N - 1);
}

// A fixed char[len] field; nullptr unless it is NUL-terminated inside its length.
const char *fixedText(const uint8_t *b, size_t off, size_t len) {
  const char *p = reinterpret_cast<const char *>(b + off);
  return memchr(p, '\0', len) ? p : nullptr;
}

bool parseFixed(const uint8_t *b, TasmotaImport &out) {
  const char *url = fixedText(b, T7_OTA_URL, 101), *ssid = fixedText(b, T7_SSID1, 33);
  const char *pwd = fixedText(b, T7_PWD1, 65), *host = fixedText(b, T7_MQTT_HOST, 33);
  const char *user = fixedText(b, T7_MQTT_USER, 33), *mpwd = fixedText(b, T7_MQTT_PWD, 33);
  if (!url || !ssid || !pwd || !host || !user || !mpwd) return false;
  if (strncmp(url, "http", 4) != 0 || !ssid[0]) return false;  // OTA URL: sanity check of the layout
  copyText(out.ssid, ssid);
  copyText(out.pass, pwd);
  copyText(out.mqttHost, host);
  copyText(out.mqttUser, user);
  copyText(out.mqttPass, mpwd);
  for (uint8_t i = 0; i < Outlets::COUNT; i++) {
    const char *friendly = fixedText(b, T7_FRIENDLY_NAME1 + 33 * i, 33);
    if (friendly) copyText(out.friendly[i], friendly);
  }
  out.mqttPort = u16(b, T7_MQTT_PORT);
  return true;
}

bool parsePool(const uint8_t *b, TasmotaImport &out) {
  const char *texts[T_TEXTS];
  const char *p = reinterpret_cast<const char *>(b + T_TEXT_POOL);
  const char *end = p + T_TEXT_POOL_LEN;
  for (int i = 0; i < T_TEXTS; i++) {
    const char *nul = static_cast<const char *>(memchr(p, '\0', end - p));
    if (!nul) return false;
    texts[i] = p;
    p = nul + 1;
  }
  if (strncmp(texts[0], "http", 4) != 0) return false;  // OTA URL: sanity check of the layout
  for (int i = T_TEXTS; i < T_FRIENDLY_NAME1 + Outlets::COUNT; i++) {
    const char *nul = static_cast<const char *>(memchr(p, '\0', end - p));
    if (!nul) break;  // older layout: no names
    if (i >= T_FRIENDLY_NAME1) copyText(out.friendly[i - T_FRIENDLY_NAME1], p);
    p = nul + 1;
  }
  size_t ssidLen = strlen(texts[T_SSID1]);
  if (ssidLen == 0 || ssidLen > 32 || strlen(texts[T_PWD1]) > 64) return false;
  copyText(out.ssid, texts[T_SSID1]);
  copyText(out.pass, texts[T_PWD1]);
  copyText(out.mqttHost, texts[T_MQTT_HOST]);
  copyText(out.mqttUser, texts[T_MQTT_USER]);
  copyText(out.mqttPass, texts[T_MQTT_PWD]);
  out.mqttPort = u16(b, T_MQTT_PORT);
  return true;
}

// Fills `out` from one sector; false if it isn't a usable Tasmota settings copy.
bool parseTasmota(const uint8_t *b, TasmotaImport &out) {
  uint32_t version = u32(b, T_VERSION);
  uint8_t major = version >> 24;
  bool fixed = major == 6 || major == 7;
  if (u16(b, 2) != TASMOTA_SIZE || !(fixed || (major >= 8 && major <= 14))) return false;

  out = {};
  out.version = version;
  if (!(fixed ? parseFixed(b, out) : parsePool(b, out))) return false;
  out.saveFlag = u32(b, T_SAVE_FLAG) | 1;
  if (!out.mqttPort) out.mqttPort = 1883;
  // Tasmota's default names ("Tasmota", "Tasmota2") say nothing about the plug: keep ours.
  for (auto &f : out.friendly) {
    if (!strncasecmp(f, "Tasmota", 7) || !strncasecmp(f, "Sonoff", 6) || checkName(f).length()) f[0] = '\0';
  }
  out.power = u32(b, T_POWER) & 0x03;
  return true;
}

// The device name from Tasmota's two outlet names: what they have in common ("Tree_Plug_1" and
// "Tree_Plug_2" give "Tree_Plug"), or the first one if that is nothing.
String deviceNameFrom(const char *a, const char *b) {
  if (!a[0]) return b;
  if (!b[0]) return a;
  size_t n = 0;
  while (a[n] && a[n] == b[n]) n++;
  String common = String(a).substring(0, n);
  while (common.length() && !isalnum((uint8_t)common[common.length() - 1])) common.remove(common.length() - 1);
  return Settings::hostnameFor(common).isEmpty() ? String(a) : common;
}

void applyTasmota() {
  const TasmotaImport &t = g_tasmota;
  setField(g_s.ssid, t.ssid);
  setField(g_s.pass, t.pass);
  setField(g_s.mqttHost, t.mqttHost);
  setField(g_s.mqttUser, t.mqttUser);
  setField(g_s.mqttPass, t.mqttPass);
  g_s.mqttPort = t.mqttPort;
  logf("[tasmota] imported %u.%u.%u settings from 0x%05lX: WiFi \"%s\", MQTT %s:%u", t.version >> 24,
       (t.version >> 16) & 0xFF, (t.version >> 8) & 0xFF, (unsigned long)t.sector * SPI_FLASH_SEC_SIZE, g_s.ssid,
       g_s.mqttHost[0] ? g_s.mqttHost : "(off)", g_s.mqttPort);
  String device = deviceNameFrom(t.friendly[0], t.friendly[1]);
  if (device.length() && Settings::setName(device).isEmpty()) logf("[tasmota] imported name \"%s\"", g_s.name);
  for (uint8_t i = 0; i < Outlets::COUNT; i++) {
    if (t.friendly[i][0] && Settings::setOutletName(i, t.friendly[i]).isEmpty())
      logf("[tasmota] imported outlet %u name \"%s\"", i + 1, g_s.outletNames[i]);
  }
  logf("[tasmota] imported outlets 1 %s, 2 %s", t.power & 1 ? "on" : "off", t.power & 2 ? "on" : "off");
}

}  // namespace

namespace Settings {

void begin() {
  bool loaded = Storage::load(SETTINGS_PATH, g_s, SETTINGS_MAGIC);
  if (!loaded) {
    g_s = {};
    g_s.mqttPort = 1883;
  }
  terminate(g_s.name);
  for (auto &n : g_s.outletNames) terminate(n);
  terminate(g_s.ssid);
  terminate(g_s.pass);
  terminate(g_s.admin);
  terminate(g_s.mqttHost);
  terminate(g_s.mqttUser);
  terminate(g_s.mqttPass);
  terminate(g_s.mqttTopic);
  if (!g_s.name[0] || hostnameFor(g_s.name).isEmpty()) setField(g_s.name, defaultName());

  if (!g_s.tasmotaImported) {
    if (g_tasmota.saveFlag) applyTasmota();
    g_s.tasmotaImported = 1;
    // Tasmota's last copy outside LittleFS holds the WiFi and MQTT passwords; don't leave it.
    if (save() && g_tasmota.saveFlag && !ESP.flashEraseSector(TASMOTA_LAST_SECTOR))
      logf("[tasmota] could not erase the old settings sector");
  } else if (!loaded) {
    save();
  }
}

void readTasmota() {
  std::unique_ptr<uint32_t[]> buf(new (std::nothrow) uint32_t[TASMOTA_SIZE / 4]);
  if (!buf) return;
  const uint8_t *b = reinterpret_cast<const uint8_t *>(buf.get());
  TasmotaImport candidate;
  bool inFs[TASMOTA_LAST_SECTOR + 1] = {};
  for (uint32_t sector = TASMOTA_FIRST_SECTOR; sector <= TASMOTA_LAST_SECTOR; sector++) {
    if (!ESP.flashRead(sector * SPI_FLASH_SEC_SIZE, buf.get(), TASMOTA_SIZE)) continue;
    if (!parseTasmota(b, candidate)) continue;
    candidate.sector = sector;
    inFs[sector] = sector >= FS_FIRST_SECTOR && sector < FS_END_SECTOR;
    if (candidate.saveFlag > g_tasmota.saveFlag) g_tasmota = candidate;
  }
  // Copies inside the LittleFS area must go before it is mounted: erasing them later would
  // erase blocks the file system may be using. They are in RAM now.
  for (uint32_t sector = TASMOTA_FIRST_SECTOR; sector < FS_END_SECTOR; sector++) {
    if (inFs[sector]) ESP.flashEraseSector(sector);
  }
}

int tasmotaOutlets() { return g_tasmota.saveFlag ? g_tasmota.power : -1; }

Data &get() { return g_s; }

bool save() {
  if (Storage::save(SETTINGS_PATH, g_s, SETTINGS_MAGIC)) return true;
  logf("[settings] failed to save");
  return false;
}

String deviceId() {
  String id = WiFi.macAddress();
  id.replace(":", "");
  id.toLowerCase();
  return id;
}

String defaultName() {
  String suffix = deviceId().substring(8);
  suffix.toUpperCase();
  return String(LOGIX_MODEL_NAME " ") + suffix;
}

String name() { return g_s.name; }

String outletName(uint8_t index) {
  if (index >= Outlets::COUNT) return name();
  if (g_s.outletNames[index][0]) return g_s.outletNames[index];
  return name() + " " + (index + 1);
}

String hostnameFor(const String &n) {
  String h;
  bool dash = false;
  for (size_t i = 0; i < n.length() && h.length() < 32; i++) {
    char c = tolower(n[i]);
    if (isalnum(c)) {
      if (dash && h.length()) {
        if (h.length() >= 31) break;
        h += '-';
      }
      h += c;
      dash = false;
    } else {
      dash = true;
    }
  }
  return h;
}

String hostname() { return hostnameFor(g_s.name); }

String setName(const String &value) {
  String n = value;
  n.trim();
  String err = checkName(n);
  if (err.length()) return err;
  setField(g_s.name, n);
  return save() ? "" : "Failed to save the name to flash.";
}

String setOutletName(uint8_t index, const String &value) {
  if (index >= Outlets::COUNT) return "No such outlet.";
  String n = value;
  n.trim();
  if (n.length()) {
    String err = checkName(n);
    if (err.length()) return err;
  }
  setField(g_s.outletNames[index], n);
  return save() ? "" : "Failed to save the name to flash.";
}

}  // namespace Settings
