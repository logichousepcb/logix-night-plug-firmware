#pragma once

// The plug's night light: one white LED channel on PWM, independent of the outlets.
//
// Like the button, the light is driven from a timer, so fades and effects run smoothly while
// the network code is busy. Its state (on/off, brightness, effect) survives power cuts; it is
// saved a moment after the last change, so dragging a slider doesn't wear the flash.
//
// The API matches the Logix RGB Plug's light without the color: brightness 0-255, effects
// "None", "Pulse" and "Fast Pulse", optional transition time.

#include <Arduino.h>

namespace Light {

enum Effect : uint8_t { EFFECT_NONE, EFFECT_PULSE, EFFECT_FAST_PULSE, EFFECT_COUNT };

struct State {
  bool on;
  uint8_t brightness;  // 1-255
  uint8_t effect;      // Effect
};

// Restores the saved state (off at full brightness if nothing is saved yet) and starts the PWM
// timer. Call in setup() right after Outlets::begin().
void begin();
void loop();  // saves state changes to flash

State get();
// transitionMs < 0: the default fade.
void set(const State &state, int32_t transitionMs = -1);
void toggle();
// Bumped on every change; compare to detect changes.
uint32_t changeCount();
// The PWM duty cycle last written, 0-LIGHT_PWM_RANGE (diagnostics).
uint16_t duty();

const char *effectName(uint8_t effect);
// "None", "Pulse", "Fast Pulse" (any case, also "none"/"off", "pulse", "fast_pulse"); -1 if not valid.
int effectIndex(const String &name);

}  // namespace Light
