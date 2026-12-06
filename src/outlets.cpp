#include "outlets.h"

#include <Ticker.h>

#include "config.h"
#include "light.h"
#include "log.h"
#include "storage.h"

namespace {

const char *const KEYS[Outlets::COUNT] = {"outlet1", "outlet2"};
const uint8_t PINS[Outlets::COUNT] = {PIN_RELAY1, PIN_RELAY2};
const uint8_t ALL_MASK = (1 << Outlets::COUNT) - 1;

const uint32_t STATE_MAGIC = 0x4C4E5053;  // "LNPS"
const char *const STATE_PATH = "/state.bin";

struct __attribute__((packed)) StoredState {
  uint32_t magic;
  uint8_t mask;  // bit 0 = outlet 1, bit 1 = outlet 2
  uint8_t reserved[3];
  uint32_t checksum;
};

// Timer callbacks only run while loop() yields, so these never change mid-update; volatile
// because they are shared between the two contexts.
volatile uint8_t g_mask = 0;
volatile uint32_t g_changes = 0;
uint32_t g_handledChanges = 0;
uint8_t g_savedMask = 0;

// Actions waiting for MQTT; a few are kept in case several land between two loop() runs.
constexpr uint8_t EVENT_QUEUE = 4;

struct Button {
  volatile bool pressed;
  volatile uint32_t pressCount;
  volatile uint32_t actionCount;
  volatile uint32_t lastActionAt;
  volatile Outlets::Action lastAction;
  volatile uint32_t eventsTaken;
  volatile Outlets::Action events[EVENT_QUEUE];  // events[n % EVENT_QUEUE] = action number n
};
Button g_button = {};

Ticker g_scan;
bool g_candidate = false;  // pressed?
uint8_t g_stable = 0;
uint8_t g_presses = 0;     // presses in the current multi-press
uint32_t g_pressedAt = 0;  // last press
uint32_t g_releasedAt = 0; // last release
bool g_holdDone = false;   // this press already made an action; ignore it until released

void apply(uint8_t mask) {
  mask &= ALL_MASK;
  for (uint8_t i = 0; i < Outlets::COUNT; i++) digitalWrite(PINS[i], (mask >> i) & 1 ? HIGH : LOW);
  if (mask != g_mask) {
    g_mask = mask;
    g_changes = g_changes + 1;
  }
}

void act(Outlets::Action action) {
  g_button.events[g_button.actionCount % EVENT_QUEUE] = action;
  g_button.actionCount = g_button.actionCount + 1;
  g_button.lastActionAt = millis();
  g_button.lastAction = action;
  switch (action) {
    case Outlets::Action::Single: apply(g_mask ^ 0x01); break;
    case Outlets::Action::Double: apply(g_mask ^ 0x02); break;
    case Outlets::Action::Triple: Light::toggle(); break;
    default: break;  // hold: only reported
  }
}

// Every BUTTON_SCAN_MS. The input must hold the same level for BUTTON_STABLE_SAMPLES scans
// before it counts. A multi-press ends BUTTON_MULTI_MS after the last release (1 press = single,
// 2 = double), or right away at the third press (triple). Holding the button BUTTON_HOLD_MS is a
// hold, which drops any presses before it.
void scanTick() {
  uint32_t now = millis();
  bool down = digitalRead(PIN_BUTTON) == LOW;
  if (down == g_candidate) {
    if (g_stable < 255) g_stable++;
  } else {
    g_candidate = down;
    g_stable = 1;
  }
  if (g_stable == BUTTON_STABLE_SAMPLES) {
    g_button.pressed = down;
    if (down) {
      g_button.pressCount = g_button.pressCount + 1;
      g_pressedAt = now;
      g_holdDone = false;
      if (++g_presses >= 3) {
        act(Outlets::Action::Triple);
        g_presses = 0;
        g_holdDone = true;
      }
    } else {
      g_releasedAt = now;
    }
  }
  if (g_button.pressed) {
    if (!g_holdDone && (uint32_t)(now - g_pressedAt) >= BUTTON_HOLD_MS) {
      act(Outlets::Action::Hold);
      g_presses = 0;
      g_holdDone = true;
    }
  } else if (g_presses && (uint32_t)(now - g_releasedAt) >= BUTTON_MULTI_MS) {
    act(g_presses == 1 ? Outlets::Action::Single : Outlets::Action::Double);
    g_presses = 0;
  }
}

}  // namespace

namespace Outlets {

const char *actionName(Action action) {
  switch (action) {
    case Action::Single: return "single";
    case Action::Double: return "double";
    case Action::Triple: return "triple";
    case Action::Hold: return "hold";
    default: return "none";
  }
}

Action parseAction(const String &value) {
  String v = value;
  v.trim();
  v.toLowerCase();
  if (v.isEmpty() || v == "single" || v == "1") return Action::Single;
  if (v == "double" || v == "2") return Action::Double;
  if (v == "triple" || v == "3") return Action::Triple;
  if (v == "hold") return Action::Hold;
  return Action::None;
}

void begin(int initialMask) {
  StoredState s;
  bool stored = Storage::load(STATE_PATH, s, STATE_MAGIC);
  uint8_t mask = (stored ? s.mask : initialMask > 0 ? initialMask : 0) & ALL_MASK;
  // Level first, then output, so a relay never glitches on.
  for (uint8_t i = 0; i < COUNT; i++) {
    digitalWrite(PINS[i], (mask >> i) & 1 ? HIGH : LOW);
    pinMode(PINS[i], OUTPUT);
  }
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  g_mask = mask;
  g_savedMask = stored ? mask : 0;
  g_handledChanges = g_changes;
  if (!stored && mask) g_changes = g_changes + 1;  // loop() saves the inherited state
  logf("[outlets] restored 1 %s, 2 %s", mask & 1 ? "on" : "off", mask & 2 ? "on" : "off");
  g_scan.attach_ms(BUTTON_SCAN_MS, scanTick);
}

void loop() {
  uint32_t changes = g_changes;
  if (changes == g_handledChanges) return;
  g_handledChanges = changes;
  uint8_t mask = g_mask;
  logf("[outlets] 1 %s, 2 %s", mask & 1 ? "on" : "off", mask & 2 ? "on" : "off");
  if (mask == g_savedMask) return;
  StoredState s = {};
  s.mask = mask;
  if (Storage::save(STATE_PATH, s, STATE_MAGIC)) {
    g_savedMask = mask;
  } else {
    logf("[outlets] failed to save state");
  }
}

bool isOn(uint8_t index) { return index < COUNT && ((g_mask >> index) & 1); }
bool anyOn() { return g_mask != 0; }

void set(uint8_t index, bool on) {
  if (index < COUNT) apply(on ? g_mask | (1 << index) : g_mask & ~(1 << index));
}

void toggle(uint8_t index) {
  if (index < COUNT) apply(g_mask ^ (1 << index));
}

uint32_t changeCount() { return g_changes; }

const char *key(uint8_t index) { return index < COUNT ? KEYS[index] : "all"; }

int parse(const String &value) {
  String v = value;
  v.trim();
  v.toLowerCase();
  if (v.isEmpty()) return 0;
  if (v == "all" || v == "0") return COUNT;
  for (uint8_t i = 0; i < COUNT; i++) {
    if (v == KEYS[i] || v == String(i + 1)) return i;
  }
  return -1;
}

bool buttonPressed(uint8_t index) { return index < BUTTONS && g_button.pressed; }
uint32_t buttonPressCount(uint8_t index) { return index < BUTTONS ? g_button.pressCount : 0; }
uint32_t buttonActionCount(uint8_t index) { return index < BUTTONS ? g_button.actionCount : 0; }
Action buttonLastAction(uint8_t index) { return index < BUTTONS ? g_button.lastAction : Action::None; }

int32_t buttonLastActionMsAgo(uint8_t index) {
  if (index >= BUTTONS || g_button.actionCount == 0) return -1;
  return (int32_t)(millis() - g_button.lastActionAt);
}

void pressButton(uint8_t index, Action action) {
  if (index < BUTTONS && action != Action::None) act(action);
}

Action takeButtonEvent(uint8_t index) {
  if (index >= BUTTONS) return Action::None;
  // Too far behind: skip to the oldest action still in the queue.
  if (g_button.actionCount - g_button.eventsTaken > EVENT_QUEUE) g_button.eventsTaken = g_button.actionCount - EVENT_QUEUE;
  if (g_button.eventsTaken == g_button.actionCount) return Action::None;
  Action a = g_button.events[g_button.eventsTaken % EVENT_QUEUE];
  g_button.eventsTaken = g_button.eventsTaken + 1;
  return a;
}

}  // namespace Outlets
