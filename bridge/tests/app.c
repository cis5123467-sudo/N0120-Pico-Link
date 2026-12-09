#include <assert.h>
#include <eadk.h>
#include <stdio.h>
#include <string.h>

#include "pico_link.h"

extern int pico_link_app_main(void);

typedef uint32_t (*LinkCall)(uint32_t, uint32_t);
static unsigned frame, observed, pings, polled, closed;
static bool compatible = true;
static bool firmware_has_header;
static bool log_test;
static unsigned shared_header_draws;
static uint32_t state;

static uint32_t link(uint32_t operation, uint32_t nonce) {
    if (log_test && operation == PicoLinkLogCount) return 0x80000001u;
    if (log_test && operation == PicoLinkLogEntry) return (62u << 3) | PicoLogRecovery;
    if (operation == PicoLinkSharedHeader && firmware_has_header)
        return PICO_LINK_MAGIC;
    if (operation == PicoLinkDrawHeader) shared_header_draws++;
    if (operation == PicoLinkOpen) state = PicoLinkWaitingMac;
    if (operation == PicoLinkPoll && polled++ == 0) state = PicoLinkReady;
    if (operation == PicoLinkPing) {
        assert(nonce == 0x1234ABCD);
        pings++;
        state = PicoLinkQueued;
    }
    if (operation == PicoLinkPoll && state == PicoLinkQueued) state = PicoLinkWaitingPico;
    else if (operation == PicoLinkPoll && state == PicoLinkWaitingPico) state = PicoLinkReply;
    if (operation == PicoLinkClose) closed++;
    return state;
}

LinkCall link_call(void) { return compatible ? link : NULL; }
uint32_t eadk_random(void) { return 0x1234ABCD; }

eadk_keyboard_state_t eadk_keyboard_scan(void) {
    unsigned step = frame++;
    if(log_test) {
        if(step==2) return 1ULL << eadk_key_var;
        if(step==4 || step==5 || step==8) return 1ULL << eadk_key_back;
        assert(step<12);
        return 0;
    }
    if (step > 7) return 1ULL << eadk_key_back;
    if (step == 2 || step == 3) return 1ULL << eadk_key_ok;
    return 0;
}

uint64_t eadk_timing_millis(void) { return (frame + 1) * 100; }

void eadk_timing_usleep(uint32_t us) { assert(us == 250 || (log_test && us == 1000)); }
void eadk_display_push_rect_uniform(eadk_rect_t rect, eadk_color_t color) {
    if (firmware_has_header) assert(rect.y >= 18);
    (void)color;
}
void eadk_display_draw_string(const char *text, eadk_point_t point, bool large,
                              eadk_color_t foreground, eadk_color_t background) {
    (void)point;
    (void)large;
    (void)foreground;
    (void)background;
    if (!strcmp(text,"0:01:02  USB recovery")) observed |= 64;
    if (log_test && !strcmp(text,"OK Ping   VAR Log   Back Close") && frame>=5) observed |= 128;
    if (!strcmp(text, "Waiting for Mac")) observed |= 1;
    if (!strcmp(text, "Mac connected")) observed |= 2;
    if (!strcmp(text, "Waiting for Pico")) observed |= 4;
    if (!strcmp(text, "Reply from Pico")) observed |= 8;
    if (!strcmp(text, "PONG 1234ABCD")) observed |= 16;
    if (!strcmp(text, "Bridge firmware required")) observed |= 32;
}

int main(void) {
    assert(pico_link_app_main() == 0);
    assert(observed == 31 && pings == 1 && closed == 1);
    frame = observed = 0;
    compatible = false;
    assert(pico_link_app_main() == 0);
    assert(observed == 32 && pings == 1 && closed == 1);
    frame = observed = polled = 0;
    compatible = firmware_has_header = true;
    assert(pico_link_app_main() == 0);
    assert(observed == 31 && pings == 2 && closed == 2 && shared_header_draws > 0);
    frame=observed=0;
    log_test=true;
    assert(pico_link_app_main() == 0);
    assert((observed & 192)==192 && frame>=9);
    puts("PASS app text, held-key handling, close and stock-firmware fallback");
}
