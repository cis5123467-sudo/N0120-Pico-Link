#pragma once

#include <eadk.h>

#define ACTION_MASK ((UINT64_C(1)<<eadk_key_ok) | (UINT64_C(1)<<eadk_key_exe) | (UINT64_C(1)<<eadk_key_back))

/* Share the accepted press across raw scans and Epsilon event queues. */
static eadk_keyboard_state_t held_actions;
static uint64_t last_action;

static void init_action_keys(void) {
  held_actions = eadk_keyboard_scan() & ACTION_MASK;
  last_action = eadk_timing_millis();
}

static bool accept_action(eadk_keyboard_state_t bit) {
  uint64_t now = eadk_timing_millis();
  if (held_actions & bit) return false;
  held_actions |= bit;
  if (now - last_action < 100) return false;
  last_action = now;
  return true;
}

static eadk_keyboard_state_t sample_actions(eadk_keyboard_state_t raw) {
  held_actions &= raw;
  eadk_keyboard_state_t actions = raw & ACTION_MASK;
  for (eadk_keyboard_state_t bits = actions; bits; bits &= bits - 1) {
    eadk_keyboard_state_t bit = bits & -bits;
    if (!accept_action(bit)) raw &= ~bit;
  }
  return raw;
}

static inline eadk_event_t filter_action_event(eadk_event_t event) {
  eadk_keyboard_state_t raw = eadk_keyboard_scan();
  held_actions &= raw;
  unsigned key;
  switch (event) {
    case eadk_event_ok: key = eadk_key_ok; break;
    case eadk_event_exe: key = eadk_key_exe; break;
    case eadk_event_back: key = eadk_key_back; break;
    default: return event;
  }
  eadk_keyboard_state_t bit = UINT64_C(1) << key;
  return (raw & bit) && accept_action(bit) ? event : 216;
}
