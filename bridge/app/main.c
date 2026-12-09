#include <eadk.h>
#include "pico_link.h"
#include "action_keys.h"

typedef uint32_t (*LinkCall)(uint32_t operation, uint32_t nonce);

#ifdef PICO_LINK_HOST_TEST
extern LinkCall link_call(void);
#else
const char eadk_app_name[] __attribute__((section(".rodata.eadk_app_name"))) = "Pico Link";
const uint32_t eadk_api_level __attribute__((section(".rodata.eadk_api_level"))) = 2;
extern const uint32_t _userland_trampoline_address[];

static LinkCall link_call(void) {
    const volatile uint32_t *table = _userland_trampoline_address;
    if (table[1] != PICO_LINK_MAGIC || table[2] != ~PICO_LINK_MAGIC) {
        return 0;
    }
    uint32_t address = table[3];
    if (!(address & 1) || address < 0x90410000 || address >= 0x907f0000) {
        return 0;
    }
    return (LinkCall)(uintptr_t)address;
}
#endif

static void text(const char *value, uint16_t x, uint16_t y, bool large,
                 eadk_color_t foreground, eadk_color_t background) {
    eadk_display_draw_string(value, (eadk_point_t){x, y}, large, foreground, background);
}

static void draw(uint32_t state, uint32_t nonce, bool shared_header) {
    const eadk_color_t blue = 0x1254;
    const eadk_color_t paper = 0xffdf;
    uint16_t top = shared_header ? 18 : 0;
    eadk_display_push_rect_uniform((eadk_rect_t){0, top, 320, 240-top}, paper);
    if (!shared_header) {
        eadk_display_push_rect_uniform((eadk_rect_t){0, 0, 320, 29}, blue);
        text("Pico Link", 13, 5, true, eadk_color_white, blue);
    }
    const char *status = "Waiting for Mac";
    switch (state) {
        case PicoLinkClosed: status = "Bridge firmware required"; break;
        case PicoLinkReady: status = "Mac connected"; break;
        case PicoLinkQueued:
        case PicoLinkWaitingPico: status = "Waiting for Pico"; break;
        case PicoLinkReply: status = "Reply from Pico"; break;
    }
    text(status, 15, 57, true, eadk_color_black, paper);
    if (state == PicoLinkReply) {
        char line[] = "PONG 00000000";
        for (unsigned i = 0; i < 8; i++) {
            line[5+i] = "0123456789ABCDEF"[(nonce >> (28-4*i)) & 15];
        }
        text(line, 15, 91, true, blue, paper);
    }
    text(state == PicoLinkClosed ? "Back  Close" : "OK  Ping      Back  Close",
         15, 216, false, eadk_color_black, paper);
}

int main(void) {
    init_action_keys();
    LinkCall call = link_call();
    uint32_t state = call ? call(PicoLinkOpen, 0) : PicoLinkClosed;
    bool owns_link = state != PicoLinkClosed;
    uint32_t nonce = 0;
    bool shared_header = owns_link && call(PicoLinkSharedHeader, 0) == PICO_LINK_MAGIC;
    uint64_t last_header = 0;
    draw(state, nonce, shared_header);
    while (true) {
        uint64_t now = eadk_timing_millis();
        if (shared_header && (last_header == 0 || now - last_header >= 500)) {
            call(PicoLinkDrawHeader, 0);
            last_header = now;
        }
        eadk_keyboard_state_t keys = sample_actions(eadk_keyboard_scan());
        if (eadk_keyboard_key_down(keys, eadk_key_back) ||
            eadk_keyboard_key_down(keys, eadk_key_home)) {
            break;
        }
        bool ok = eadk_keyboard_key_down(keys, eadk_key_ok);
        if (owns_link) {
            uint32_t next;
            if (ok && state != PicoLinkWaitingPico && state != PicoLinkQueued) {
                nonce = eadk_random();
                if (!nonce) nonce = 1;
                next = call(PicoLinkPing, nonce);
            } else {
                next = call(PicoLinkPoll, 0);
            }
            if (next != state) {
                state = next;
                draw(state, nonce, shared_header);
            }
        }
        eadk_timing_usleep(250);
    }
    if (owns_link) call(PicoLinkClose, shared_header ? 1 : 0);
    return 0;
}
