#pragma once

#include <eadk.h>
#include "pico_link.h"

enum { PicoHeaderRefreshMs = 5000 };

static inline void refresh_pico_header(uint32_t (*call)(uint32_t, uint32_t),
                                       uint64_t *next_refresh) {
  uint64_t now = eadk_timing_millis();
  if (now >= *next_refresh) {
    call(PicoLinkDrawHeader, 0);
    *next_refresh = now + PicoHeaderRefreshMs;
  }
}
