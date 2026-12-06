#include "light.h"

#include <Ticker.h>
#include <math.h>

#include "config.h"
#include "log.h"
#include "storage.h"

namespace {

const uint32_t LIGHT_MAGIC = 0x4C4E4C31;  // "LNL1"
const char *const LIGHT_PATH = "/light.bin";

const char *const EFFECT_NAMES[Light::EFFECT_COUNT] = {"None", "Pulse", "Fast Pulse"};
const uint32_t PULSE_PERIOD_MS[Light::EFFECT_COUNT] = {0, 2000, 600};
const float PULSE_MIN = 0.1f;  // pulses dip to this fraction of the brightness
const float GAMMA = 2.2f;      // like Tasmota's LedTable ON

struct __attribute__((packed)) StoredLight {
  uint32_t magic;
  uint8_t on, brightness, effect;
  uint8_t reserved[5];
  uint32_t checksum;
};

// Shared between loop() and the timer callback, which only runs while loop() yields.
Light::State g_state = {false, 255, Light::EFFECT_NONE};
volatile uint32_t g_changes = 0;
uint32_t g_handledChanges = 0;
uint32_t g_changedAt = 0;
bool g_savePending = false;

// Linear level 0..1 (before gamma): fading from g_from to g_to.
float g_from = 0, g_to = 0, g_now = 0;
uint32_t g_fadeStart = 0, g_fadeMs = 0;
uint16_t g_duty = 0xFFFF;

Ticker g_tick;

float target() { return g_state.on ? g_state.brightness / 255.0f : 0.0f; }

void retarget(uint32_t ms) {
  g_from = g_now;
  g_to = target();
  g_fadeStart = millis();
  g_fadeMs = ms;
}

uint16_t dutyFor(float level) {
  if (level <= 0.0f) return 0;
  uint16_t d = (uint16_t)lroundf(powf(level, GAMMA) * LIGHT_PWM_RANGE);
  return d ? d : 1;  // the faintest setting still glows
}

void tick() {
  uint32_t elapsed = millis() - g_fadeStart;
  float t = g_fadeMs == 0 || elapsed >= g_fadeMs ? 1.0f : (float)elapsed / g_fadeMs;
  float k = 1.0f;
  uint32_t period = g_state.effect < Light::EFFECT_COUNT ? PULSE_PERIOD_MS[g_state.effect] : 0;
  if (g_state.on && period) {
    // Triangle wave from full brightness down to PULSE_MIN and back.
    float phase = (float)(millis() % period) / period;
    k = 1.0f - (1.0f - PULSE_MIN) * (1.0f - fabsf(2.0f * phase - 1.0f));
  }
  g_now = g_from + (g_to - g_from) * t;
  uint16_t d = dutyFor(g_now * k);
  if (d != g_duty) {
    g_duty = d;
    analogWrite(PIN_LIGHT, d);
  }
}

void sanitize(Light::State &s) {
  if (!s.brightness) s.brightness = 1;
  if (s.effect >= Light::EFFECT_COUNT) s.effect = Light::EFFECT_NONE;
}

}  // namespace

namespace Light {

void begin() {
  StoredLight s;
  if (Storage::load(LIGHT_PATH, s, LIGHT_MAGIC)) g_state = {s.on != 0, s.brightness, s.effect};
  sanitize(g_state);
  analogWriteRange(LIGHT_PWM_RANGE);
  analogWriteFreq(LIGHT_PWM_FREQ);
  digitalWrite(PIN_LIGHT, LOW);
  pinMode(PIN_LIGHT, OUTPUT);
  retarget(LIGHT_DEFAULT_TRANSITION_MS);  // fade up from dark after power-up
  logf("[light] restored %s, brightness %u", g_state.on ? "on" : "off", g_state.brightness);
  g_tick.attach_ms(LIGHT_TICK_MS, tick);
}

void loop() {
  uint32_t changes = g_changes;
  if (changes != g_handledChanges) {
    g_handledChanges = changes;
    g_changedAt = millis();
    g_savePending = true;
  }
  if (!g_savePending || (uint32_t)(millis() - g_changedAt) < LIGHT_SAVE_DELAY_MS) return;
  g_savePending = false;
  StoredLight s = {};
  s.on = g_state.on;
  s.brightness = g_state.brightness;
  s.effect = g_state.effect;
  if (!Storage::save(LIGHT_PATH, s, LIGHT_MAGIC)) logf("[light] failed to save state");
}

State get() { return g_state; }

void set(const State &state, int32_t transitionMs) {
  State s = state;
  sanitize(s);
  if (s.on == g_state.on && s.brightness == g_state.brightness && s.effect == g_state.effect) return;
  g_state = s;
  g_changes = g_changes + 1;
  retarget(transitionMs < 0 ? LIGHT_DEFAULT_TRANSITION_MS : (uint32_t)transitionMs);
}

void toggle() {
  State s = g_state;
  s.on = !s.on;
  set(s);
}

uint32_t changeCount() { return g_changes; }

uint16_t duty() { return g_duty == 0xFFFF ? 0 : g_duty; }

const char *effectName(uint8_t effect) { return effect < EFFECT_COUNT ? EFFECT_NAMES[effect] : EFFECT_NAMES[0]; }

int effectIndex(const String &name) {
  String n = name;
  n.trim();
  n.toLowerCase();
  n.replace("_", " ");
  if (n == "off") return EFFECT_NONE;
  for (int i = 0; i < EFFECT_COUNT; i++) {
    String e = EFFECT_NAMES[i];
    e.toLowerCase();
    if (n == e) return i;
  }
  return -1;
}

}  // namespace Light
