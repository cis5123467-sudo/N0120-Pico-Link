#include <eadk.h>
#include <string.h>
#include "pico_link.h"
#include "pico_header.h"
#include "action_keys.h"

#ifndef PICO_LINK_LAUNCHER_TEST
const char eadk_app_name[] __attribute__((section(".rodata.eadk_app_name"))) = "Pico Link";
const uint32_t eadk_api_level __attribute__((section(".rodata.eadk_api_level"))) = 2;
#endif

int calcgpt_main(void);
int manage_wifi_main(void);
int pico_diagnostics_main(void);
int pico_log_main(void);

typedef uint32_t (*Bridge)(uint32_t, uint32_t);

#ifdef PICO_LINK_LAUNCHER_TEST
extern Bridge launcher_bridge(void);
#else
extern const uint32_t _userland_trampoline_address[];
static Bridge launcher_bridge(void) {
    const volatile uint32_t *table = _userland_trampoline_address;
    uint32_t address = table[3];
    if (table[1] != PICO_LINK_MAGIC || table[2] != ~PICO_LINK_MAGIC ||
        !(address & 1) || address < 0x90420000 || address >= 0x907f0000)
        return NULL;
    return (Bridge)(uintptr_t)address;
}
#endif

typedef struct {
    const char *label;
    const char *detail;
    int (*open)(void);
} Tool;

/* Read the same queued transitions as Epsilon's event dispatcher. Raw scans
 * can report a key that never made it into the event queue. */
static const eadk_keyboard_state_t menu_key_mask=ACTION_MASK |
    (UINT64_C(1)<<eadk_key_home) | (UINT64_C(1)<<eadk_key_up) |
    (UINT64_C(1)<<eadk_key_down);

#ifdef PICO_LINK_LAUNCHER_TEST
extern eadk_keyboard_state_t launcher_pop_keys(void);
#else
static eadk_keyboard_state_t launcher_pop_keys(void) {
    // Epsilon 26.4's keyboard queue syscall is outside the pinned nwlink ABI.
    register uint32_t low __asm__("r0");
    register uint32_t high __asm__("r1");
    __asm__ volatile("svc 33" : "=r"(low), "=r"(high) :: "r2", "r3", "r12", "memory", "cc");
    return ((uint64_t)high<<32)|low;
}
#endif

static void arm_menu_keys(Bridge bridge) {
    // Drain launch and tool-exit transitions before reading a new menu action.
    for (unsigned sample=0;sample<20;sample++) {
        if (bridge) bridge(PicoLinkPoll,0);
        while (launcher_pop_keys()!=UINT64_MAX) {}
        eadk_timing_msleep(8);
    }
}

static eadk_keyboard_state_t menu_key_event(eadk_keyboard_state_t *previous) {
    eadk_keyboard_state_t state;
    while ((state=launcher_pop_keys())!=UINT64_MAX) {
        state &= menu_key_mask;
        eadk_keyboard_state_t released=*previous & ~state;
        *previous=state;
        if (released) return released;
    }
    return 0;
}

static int diagnostics_menu(void);

static const Tool tools[] = {
    {"CalcGPT", "Chats and maths tools", calcgpt_main},
    {"Manage Wi-Fi", "Networks and ping", manage_wifi_main},
    {"Diagnostics", "Connection checks and log", diagnostics_menu},
};
enum { ToolCount = sizeof(tools) / sizeof(*tools) };
static const eadk_color_t charcoal = 0x10a3;
static const eadk_color_t gold = 0xfda6;
static const eadk_color_t muted = 0xb5b8;

static void fill(int x, int y, int width, int height, eadk_color_t color) {
    eadk_display_push_rect_uniform((eadk_rect_t){x,y,width,height},color);
}

static void label(const char *text,int x,int y,eadk_color_t ink,eadk_color_t paper) {
    eadk_display_draw_string(text,(eadk_point_t){x,y},false,ink,paper);
}

static void draw(unsigned selected, bool compatible, bool shared_header) {
    int top=shared_header?18:0;
    fill(0,top,320,240-top,charcoal);
    if (!shared_header) {
        fill(0,0,320,23,gold);
        label("N0120 PICO LINK",12,4,charcoal,gold);
    }
    if (!compatible) {
        label("Pico Link firmware required",12,42,eadk_color_white,charcoal);
        label("Back  Exit",12,220,muted,charcoal);
        return;
    }
    for (unsigned i=0;i<ToolCount;i++) {
        int y=39+(int)i*45;
        bool active=i==selected;
        eadk_color_t paper=active?gold:charcoal;
        eadk_color_t ink=active?charcoal:eadk_color_white;
        fill(8,y,304,41,paper);
        label(tools[i].label,17,y+3,ink,paper);
        label(tools[i].detail,17,y+21,active?charcoal:muted,paper);
    }
    fill(8,208,304,1,muted);
    label("Up/Down  OK/EXE Open  Back Exit",12,218,muted,charcoal);
}

static void connection_health(Bridge bridge) {
    const char *const labels[]={"Mac relay", "Pico", "Wi-Fi", "Gateway"};
    const char *const statuses[]={"Skipped", "Passed", "Failed"};
    bool shared=bridge(PicoLinkSharedHeader,0)==PICO_LINK_MAGIC;
    uint64_t next_header=0;
    unsigned results[4]={0};
    bool running=false;
    uint64_t deadline=0;
    if (bridge(PicoLinkOpen,0)==PicoLinkClosed) return;
    init_action_keys();
    for (;;) {
        fill(0,18,320,222,charcoal);
        label("Connection Health",12,30,gold,charcoal);
        for (unsigned i=0;i<4;i++) {
            label(labels[i],12,61+i*30,eadk_color_white,charcoal);
            label(running?"Checking...":statuses[results[i]],174,61+i*30,muted,charcoal);
        }
        label("OK Run checks   Back Close",12,218,muted,charcoal);
        for (;;) {
            if (shared) refresh_pico_header(bridge,&next_header);
            eadk_keyboard_state_t keys=sample_actions(eadk_keyboard_scan());
            if (eadk_keyboard_key_down(keys,eadk_key_back) ||
                eadk_keyboard_key_down(keys,eadk_key_home)) {
                bridge(PicoLinkClose,shared?1:0);
                return;
            }
            if (!running && (eadk_keyboard_key_down(keys,eadk_key_ok) ||
                             eadk_keyboard_key_down(keys,eadk_key_exe))) {
                running=bridge(PicoWifiReset,0) && bridge(PicoWifiAppend,'D') &&
                        bridge(PicoWifiSubmit,3);
                deadline=eadk_timing_millis()+55000;
                results[0]=2;
                for (unsigned i=1;i<4;i++) results[i]=0;
                break;
            }
            if (running) {
                unsigned length=bridge(PicoWifiLength,0);
                if (length || eadk_timing_millis()>=deadline) {
                    if (length==5 && bridge(PicoWifiRead,0)=='+') {
                        for (unsigned i=0;i<4;i++) {
                            unsigned status=bridge(PicoWifiRead,i+1);
                            results[i]=status>='0' && status<='2'?status-'0':0;
                        }
                    }
                    bridge(PicoWifiReset,0);
                    running=false;
                    break;
                }
            } else {
                bridge(PicoLinkPoll,0);
            }
            eadk_timing_msleep(8);
        }
    }
}

static void reconnect_bridge(Bridge bridge) {
    fill(32,83,256,74,gold);
    label("Reconnecting bridge...",79,103,charcoal,gold);
    unsigned status=bridge(PicoLinkReconnectStart,0);
    while (status==PicoReconnectPending) {
        eadk_timing_msleep(10);
        status=bridge(PicoLinkReconnectPoll,0);
    }
    fill(32,83,256,74,gold);
    const char *message=status==PicoReconnectDone?"Bridge reconnected":
        status==PicoReconnectTimedOut?"Mac relay did not respond":
        status==PicoReconnectUnavailable?"Connect USB to the Mac":
                                         "Firmware update required";
    label(message,(320-7*(int)strlen(message))/2,100,charcoal,gold);
    label("OK / EXE / Back",108,128,charcoal,gold);
    init_action_keys();
    for (;;) {
        eadk_keyboard_state_t keys=sample_actions(eadk_keyboard_scan());
        if (eadk_keyboard_key_down(keys,eadk_key_ok) ||
            eadk_keyboard_key_down(keys,eadk_key_exe) ||
            eadk_keyboard_key_down(keys,eadk_key_back)) return;
        bridge(PicoLinkPoll,0);
        eadk_timing_msleep(8);
    }
}

static int diagnostics_menu(void) {
    Bridge bridge=launcher_bridge();
    const char *const options[]={"Connection Health","Ping Pico","Connection Log","Reconnect Bridge"};
    unsigned selected=0;
    uint64_t next_header=0;
    bool shared=bridge(PicoLinkSharedHeader,0)==PICO_LINK_MAGIC;
    eadk_keyboard_state_t menu_keys=0;
    bool entering=true;
    for (;;) {
        fill(0,18,320,222,charcoal);
        label("Diagnostics",12,30,gold,charcoal);
        for (unsigned i=0;i<sizeof(options)/sizeof(*options);i++) {
            eadk_color_t paper=i==selected?gold:charcoal;
            fill(8,56+i*33,304,30,paper);
            label(options[i],16,63+i*33,i==selected?charcoal:eadk_color_white,paper);
        }
        label("OK Open   Back Close",12,218,muted,charcoal);
        if (entering) {
            arm_menu_keys(bridge);
            menu_keys=0;
            entering=false;
        }
        for (;;) {
            bridge(PicoLinkPoll,0);
            if (shared) refresh_pico_header(bridge,&next_header);
            eadk_keyboard_state_t keys=menu_key_event(&menu_keys);
            if (eadk_keyboard_key_down(keys,eadk_key_back) ||
                eadk_keyboard_key_down(keys,eadk_key_home)) return 0;
            if (eadk_keyboard_key_down(keys,eadk_key_up) && selected) {
                selected--;
                break;
            }
            if (eadk_keyboard_key_down(keys,eadk_key_down) && selected+1<sizeof(options)/sizeof(*options)) {
                selected++;
                break;
            }
            if (eadk_keyboard_key_down(keys,eadk_key_ok) ||
                eadk_keyboard_key_down(keys,eadk_key_exe)) {
                if (selected==0) connection_health(bridge);
                else if (selected==1) pico_diagnostics_main();
                else if (selected==2) pico_log_main();
                else reconnect_bridge(bridge);
                entering=true;
                next_header=0;
                break;
            }
            eadk_timing_msleep(8);
        }
    }
}

int main(void) {
    Bridge bridge=launcher_bridge();
    unsigned selection=bridge?bridge(PicoLinkTakeTool,0):0;
    if (selection>0x100 && selection<=0x100+ToolCount)
        return tools[selection-0x101].open();
    bool shared_header=bridge && bridge(PicoLinkSharedHeader,0)==PICO_LINK_MAGIC;
    uint64_t next_header=0;
    unsigned selected=0;
    draw(selected,bridge!=NULL,shared_header);
    if (shared_header) refresh_pico_header(bridge,&next_header);
    eadk_keyboard_state_t menu_keys=0;
    arm_menu_keys(bridge);
    for (;;) {
        if (bridge) bridge(PicoLinkPoll,0);
        if (shared_header) refresh_pico_header(bridge,&next_header);
        eadk_keyboard_state_t keys=menu_key_event(&menu_keys);
        if (eadk_keyboard_key_down(keys,eadk_key_home) ||
            eadk_keyboard_key_down(keys,eadk_key_back)) {
            return 0;
        }
        if (bridge) {
            unsigned old=selected;
            if (eadk_keyboard_key_down(keys,eadk_key_up) && selected) selected--;
            if (eadk_keyboard_key_down(keys,eadk_key_down) && selected+1<ToolCount) selected++;
            if (eadk_keyboard_key_down(keys,eadk_key_ok) ||
                eadk_keyboard_key_down(keys,eadk_key_exe)) {
                tools[selected].open();
                next_header=0;
                draw(selected,true,shared_header);
                if (shared_header) refresh_pico_header(bridge,&next_header);
                arm_menu_keys(bridge);
                menu_keys=0;
            } else if (selected!=old) {
                draw(selected,true,shared_header);
            }
        }
        eadk_timing_msleep(8);
    }
}
