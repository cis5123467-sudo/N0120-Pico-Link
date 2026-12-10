#include <eadk.h>
#include <stdio.h>
#include "pico_link.h"
#include "pico_header.h"
#include "action_keys.h"

typedef uint32_t (*LinkCall)(uint32_t operation, uint32_t nonce);

#ifdef PICO_LINK_HOST_TEST
extern LinkCall link_call(void);
#else
#ifndef PICO_LINK_UNIFIED
const char eadk_app_name[] __attribute__((section(".rodata.eadk_app_name"))) = "Pico Link";
const uint32_t eadk_api_level __attribute__((section(".rodata.eadk_api_level"))) = 2;
#endif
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

static void draw(uint32_t state, uint32_t nonce, bool shared_header, bool log_available) {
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
    text(state == PicoLinkClosed ? "Back  Close" : log_available ? "OK Ping   VAR Log   Back Close" : "OK Ping   Back Close",
         15, 216, false, eadk_color_black, paper);
}

static void draw_log(LinkCall call, unsigned offset) {
    eadk_display_push_rect_uniform((eadk_rect_t){0,29,320,211},eadk_color_white);
    text("Connection log (since boot)",10,33,false,eadk_color_black,eadk_color_white);
    unsigned count=call(PicoLinkLogCount,0)&255;
    if(!count) text("No events yet",10,65,false,eadk_color_black,eadk_color_white);
    for(unsigned i=offset;i<count && i<offset+8;i++) {
        uint32_t entry=call(PicoLinkLogEntry,i);
        unsigned seconds=entry>>3;
        unsigned event=entry&7;
        const char *label=event==PicoLogConnect?"USB started":
            event==PicoLogDisconnect?"USB disconnected":"USB recovery";
        char line[44];
        snprintf(line,sizeof(line),"%lu:%02u:%02u  %s",
                 (unsigned long)(seconds/3600),seconds/60%60,seconds%60,label);
        text(line,10,55+(i-offset)*19,false,eadk_color_black,eadk_color_white);
    }
    text("Up/Down Scroll    Back Close",10,216,false,eadk_color_black,eadk_color_white);
}

static int run_diagnostics(bool start_log) {
    init_action_keys();
    LinkCall call = link_call();
    uint32_t state = call ? call(PicoLinkOpen, 0) : PicoLinkClosed;
    bool owns_link = state != PicoLinkClosed;
    uint32_t nonce = 0;
    bool shared_header = owns_link && call(PicoLinkSharedHeader, 0) == PICO_LINK_MAGIC;
    bool log_available=owns_link && (call(PicoLinkLogCount,0)&0x80000000u);
    bool log_open=log_available && start_log;
    unsigned log_offset=0;
    uint32_t last_revision=0;
    eadk_keyboard_state_t previous=0;
    uint64_t next_header = 0;
    if (log_open) draw_log(call,0);
    else draw(state, nonce, shared_header, log_available);
    while (true) {
        if (shared_header) refresh_pico_header(call,&next_header);
        eadk_keyboard_state_t keys = sample_actions(eadk_keyboard_scan());
        eadk_keyboard_state_t edges=keys & ~previous;
        previous=keys;
        if(log_available && (eadk_keyboard_key_down(edges,eadk_key_var) ||
           (log_open && eadk_keyboard_key_down(keys,eadk_key_back)))) {
            if (start_log && log_open) break;
            log_open=!log_open;
            log_offset=0;
            if(log_open) draw_log(call,0);
            else draw(state,nonce,shared_header,log_available);
            continue;
        }
        if(log_open && !eadk_keyboard_key_down(keys,eadk_key_home)) {
            call(PicoLinkPoll,0);
            uint32_t revision=call(PicoLinkLogCount,0);
            unsigned count=revision&255;
            unsigned old=log_offset;
            if(eadk_keyboard_key_down(edges,eadk_key_up) && log_offset) log_offset--;
            if(eadk_keyboard_key_down(edges,eadk_key_down) && log_offset+8<count) log_offset++;
            if(old!=log_offset || last_revision!=revision) draw_log(call,log_offset);
            last_revision=revision;
            eadk_timing_usleep(1000);
            continue;
        }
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
                draw(state, nonce, shared_header, log_available);
            }
        }
        eadk_timing_usleep(250);
    }
    if (owns_link) call(PicoLinkClose, shared_header ? 1 : 0);
    return 0;
}

int main(void) {
    return run_diagnostics(false);
}

#ifdef PICO_LINK_UNIFIED
int pico_log_main(void) {
    return run_diagnostics(true);
}
#endif
