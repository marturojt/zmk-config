// SPDX-License-Identifier: MIT
#pragma once
#include <stdbool.h>
#include <stdint.h>

struct clear_guard {
    bool armed;
    uint8_t profile;
    uint32_t start_ms;
};

// Zero is hidden, positive is remaining seconds, -1 authorizes exactly one
// clear. Only a new Tab press on ADJ may arm the guard.
static inline int guard_step(struct clear_guard *g, uint32_t now, uint8_t profile,
                             bool adj, bool tab) {
    if (!g->armed || !adj || !tab || g->profile != profile) {
        g->armed = false;
        return 0;
    }
    uint32_t elapsed = now - g->start_ms;
    if (elapsed >= 5000) {
        g->armed = false;
        return -1;
    }
    return elapsed < 1000 ? 0 : 5 - (int)(elapsed / 1000);
}
