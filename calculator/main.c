#include <eadk.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico_link.h"
#include "pico_header.h"
#include "action_keys.h"
#include "prompts.h"
#include "math_view.h"
#ifdef PICO_LINK_UNIFIED
#include "scriptstore.h"
#endif

#ifndef PICO_LINK_UNIFIED
const char eadk_app_name[] __attribute__((section(".rodata.eadk_app_name"))) = "CalcGPT";
const uint32_t eadk_api_level __attribute__((section(".rodata.eadk_api_level"))) = 2;
#endif
extern const uint32_t _userland_trampoline_address[];

typedef uint32_t (*Link)(uint32_t, uint32_t);
static Link link, bridge;
static uint64_t next_header;
static bool embedded_session;
static char reply[4097], transcript[4097], request[249];
static char chat[33], draft[183], message_id[17], new_chat_id[17];
static char temporary_chat[17];
static unsigned long before;
static unsigned scroll;
static char model[43];
enum { ChatRows=8 };

static void text(const char *s, int x, int y) {
    eadk_display_draw_string(s,(eadk_point_t){x,y},false,eadk_color_black,eadk_color_white);
}

static void clear(void) {
    eadk_display_push_rect_uniform((eadk_rect_t){0,18,320,222},eadk_color_white);
}

static bool pressed(eadk_keyboard_state_t state,eadk_key_t key) {
    return eadk_keyboard_key_down(state,key);
}

static bool usb_is_plugged(void) {
    // Epsilon 26.4's USB plug status syscall is outside the pinned nwlink ABI.
    register unsigned status __asm__("r0");
    __asm__ volatile("svc 52" : "=r"(status) :: "r1", "r2", "r3", "memory", "cc");
    return (status & 255)!=0;
}

static unsigned modifiers(void) {
    register unsigned status __asm__("r0");
    __asm__ volatile("svc 28" : "=r"(status) :: "r1", "r2", "r3", "memory", "cc");
    return status & 255;
}

static void refresh_modifiers(void) {
    static unsigned previous = 256;
    unsigned status=modifiers();
    if (status != previous) {
        previous = status;
        next_header=0;
    }
}

enum { Placeholder=31, OpenMaths=255, MenuEventBase=256 };
static size_t cursor;
static bool editor_active;
static int menu=-1;
static unsigned selected_tool;
enum { WorkedSteps = 1 };
static unsigned answer_length=WorkedSteps, pending_answer_length=WorkedSteps;

#ifdef PICO_LINK_UNIFIED
static const char draft_record[]="calcgpt_draft.py";
static const char draft_owner[]="# CalcGPT draft v1 ";
enum { DraftRecordSize = sizeof(draft_owner) + 32 + 4 + 2*(sizeof(draft)-1) };

static unsigned from_hex(char ch) {
    if (ch>='0' && ch<='9') return ch-'0';
    if (ch>='a' && ch<='f') return ch-'a'+10;
    return 256;
}

static void restore_draft(void) {
    ScriptStore store=calculator_script_store();
    ScriptRecord record;
    size_t position=0;
    while (script_record_next(store,&position,&record)) {
        if (strcmp(record.name,draft_record)) continue;
        if (record.size!=DraftRecordSize ||
            strncmp(record.source,draft_owner,sizeof(draft_owner)-1)) return;
        const char *data=record.source+sizeof(draft_owner)-1;
        for (unsigned i=0;i<32;i++) if (from_hex(data[i])>15) return;
        unsigned position_in_draft=0;
        for (unsigned i=32;i<36;i++) {
            unsigned digit=from_hex(data[i]);
            if (digit>15) return;
            position_in_draft=16*position_in_draft+digit;
        }
        char restored[sizeof(draft)]={0};
        for (unsigned i=0;i<sizeof(draft)-1;i++) {
            unsigned high=from_hex(data[36+2*i]), low=from_hex(data[37+2*i]);
            if (high>15 || low>15) return;
            restored[i]=(char)((high<<4)|low);
        }
        if (position_in_draft>strlen(restored)) return;
        memcpy(chat,data,32);
        chat[32]=0;
        memcpy(draft,restored,sizeof(draft));
        cursor=position_in_draft;
        return;
    }
}

static void save_draft(void) {
    if (!chat[0]) return;
    static const char hex[]="0123456789abcdef";
    char record[DraftRecordSize];
    memcpy(record,draft_owner,sizeof(draft_owner)-1);
    char *data=record+sizeof(draft_owner)-1;
    memcpy(data,chat,32);
    for (unsigned i=0;i<4;i++) data[32+i]=hex[(cursor>>(12-4*i))&15];
    size_t length=strlen(draft);
    for (unsigned i=0;i<sizeof(draft)-1;i++) {
        unsigned ch=i<length?(unsigned char)draft[i]:0;
        data[36+2*i]=hex[ch>>4];
        data[37+2*i]=hex[ch&15];
    }
    record[sizeof(record)-1]=0;
    script_record_save(calculator_script_store(),draft_record,draft_owner,record,sizeof(record));
}
#endif

static bool continuation(char ch) {
    return ((unsigned char)ch & 0xc0)==0x80;
}

static void move_cursor(int direction) {
    if (direction<0 && cursor) {
        do { cursor--; } while (cursor && continuation(draft[cursor]));
    } else if (direction>0 && draft[cursor]) {
        do { cursor++; } while (continuation(draft[cursor]));
    }
}

static bool insert_text(const char *value, bool template) {
    size_t n=strlen(value), length=strlen(draft);
    if (!n) return false;
    size_t replaced=!template && draft[cursor]==Placeholder;
    if (length+n-replaced>=sizeof(draft)) return false;
    memmove(draft+cursor+n,draft+cursor+replaced,length-cursor+1-replaced);
    for (size_t i=0;i<n;i++)
        draft[cursor+i]=template && value[i]=='_' ? Placeholder : value[i];
    cursor+=n;
    return true;
}

static void next_blank(void) {
    const char *blank=strchr(draft+cursor+(draft[cursor]!=0),Placeholder);
    if (!blank) blank=strchr(draft,Placeholder);
    if (blank) cursor=blank-draft;
}

static void insert_key(eadk_event_t event) {
    static char clipboard[sizeof(draft)];
    if (event==eadk_event_copy || event==eadk_event_cut) {
        strcpy(clipboard,draft);
        if (event==eadk_event_cut) { draft[0]=0; cursor=0; }
        return;
    }
    if (event==eadk_event_backspace) {
        size_t end=cursor;
        move_cursor(-1);
        memmove(draft+cursor,draft+end,strlen(draft+end)+1);
        return;
    }
    char native[32]={0};
    const char *value=native;
    if (event==eadk_event_paste) value=clipboard;
    else if (event==eadk_event_ans) value="Ans";
    else if (event==eadk_event_xnt) value="x";
    else if (event==eadk_event_sto) value="→";
    else {
        // Epsilon 26.4 copyText supplies the active keyboard layout.
        register unsigned r0 __asm__("r0")=event;
        register char *r1 __asm__("r1")=native;
        register unsigned r2 __asm__("r2")=sizeof(native);
        __asm__ volatile("svc 22" : "+r"(r0), "+r"(r1), "+r"(r2) :: "r3","memory","cc");
        if (!r0 || r0>=sizeof(native)) return;
        char *out=native;
        for (const char *in=native;*in;in++)
            if ((unsigned char)*in>=32) *out++=*in;
        *out=0;
    }
    insert_text(value,false);
}

static void draw(const char *notice);
static void draw_composer(void);
static unsigned rows_in_transcript(void);

static void update_header(void) {
    if (link && !embedded_session) refresh_pico_header(link,&next_header);
}

static bool open_bridge(void) {
    if (link) return true;
    if (!usb_is_plugged() || !bridge || !bridge(PicoLinkOpen,0)) return false;
    link=bridge;
    next_header=0;
    update_header();
    return true;
}

static int exchange(void) {
    reply[0]=0;
    if (!open_bridge()) {
        strcpy(reply,"!Mac bridge unavailable.");
        return 0;
    }
    if (!link(PicoWifiReset,0)) return 0;
    for (const unsigned char *p=(const unsigned char *)request;*p;p++) {
        if (!link(PicoWifiAppend,*p)) return 0;
    }
    if (!link(PicoWifiSubmit,3)) return 0;
    bool sending=request[0]=='S' || request[0]=='T';
    bool closing=request[0]=='X';
    const char *status;
    switch (request[0]) {
        case 'P': status="Checking Pico..."; break;
        case 'W': status="Checking Wi-Fi..."; break;
        case 'G': status="Checking gateway..."; break;
        case 'B': status="Opening CalcGPT..."; break;
        case 'O': status="Opening chat..."; break;
        case 'L': status="Loading saved chats..."; break;
        case 'H': status="Loading conversation..."; break;
        case 'N': status="Creating chat..."; break;
        case 'A': status="Opening chat..."; break;
        default: status="Waiting for reply..."; break;
    }
    if (sending) {
        unsigned rows=rows_in_transcript();
        scroll=rows>ChatRows?rows-ChatRows:0;
    }
    if (!closing) draw(status);
    const uint64_t timeout=closing?1800:sending?45000:12000;
    uint64_t start=eadk_timing_millis(), last=0;
    bool recovery_checked=false;
    while (eadk_timing_millis()-start<timeout) {
        update_header();
        uint64_t elapsed=eadk_timing_millis()-start;
        unsigned n=link(PicoWifiLength,0);
        if (n && n<sizeof(reply)) {
            for (unsigned i=0;i<n;i++) reply[i]=(char)link(PicoWifiRead,i);
            reply[n]=0;
            link(PicoWifiReset,0);
            return reply[0]=='+';
        }
        eadk_keyboard_state_t keys=sample_actions(eadk_keyboard_scan());
        if ((!closing && (pressed(keys,eadk_key_back) || pressed(keys,eadk_key_home))) ||
            !usb_is_plugged()) break;
        if (sending && elapsed>=700 && !recovery_checked) {
            recovery_checked=true;
            if (link(PicoLinkRecoverUnreadChat,0)==1)
                draw("Reconnecting to Mac...");
        }
        if (!closing && elapsed>=last) {
            last=elapsed+120;
            eadk_display_push_rect_uniform((eadk_rect_t){275,169,39,18},eadk_color_white);
            for (int i=0;i<3;i++) {
                int y=((elapsed/120+i)%4==0)?173:179;
                eadk_display_push_rect_uniform((eadk_rect_t){277+i*11,y,4,4},eadk_color_black);
            }
        }
        eadk_timing_msleep(3);
    }
    link(PicoWifiReset,0);
    strcpy(reply,sending?"!No reply. Press EXE to retry.":
           "!Could not load chats. Press VAR.");
    return 0;
}

static eadk_event_t key(void) {
    for (;;) {
        if (link) link(PicoLinkPoll,0);
        int32_t timeout=320;
        unsigned mode=modifiers();
        eadk_event_t event=filter_action_event(eadk_event_get(&timeout));
        if (link) {
            refresh_modifiers();
            update_header();
        }
        if (pressed(eadk_keyboard_scan(),eadk_key_home)) return eadk_event_back;
        if (editor_active) {
            if (mode==1 && event==eadk_event_ok) return OpenMaths;
            draw_composer();
            const eadk_event_t digits[]={eadk_event_one,eadk_event_two,eadk_event_three,
                eadk_event_four,eadk_event_five,eadk_event_six,eadk_event_seven,
                eadk_event_eight,eadk_event_nine};
            if (mode==1) {
                for (unsigned i=0;i<sizeof(prompt_menus)/sizeof(*prompt_menus);i++)
                    if (event==digits[i]) return MenuEventBase+i;
            }
        }
        if (event<216) return event;

    }
}

static void id(char *out) {
    snprintf(out,17,"%08lx%08lx",(unsigned long)eadk_random(),(unsigned long)eadk_random());
}

static bool show_transcript(const char *page, unsigned long cursor) {
    const char *body=strchr(page,'\n');
    if (!body) return false;
    if (cursor && !body[1]) return true;
    before=strtoul(page,NULL,10);
    strcpy(transcript,body+1);
    unsigned rows=rows_in_transcript();
    scroll=rows>ChatRows ? rows-ChatRows : 0;
    return true;
}

static void load(unsigned long cursor) {
    snprintf(request,sizeof(request),"H\n%s\n%lu",chat,cursor);
    if (exchange()) show_transcript(reply+1,cursor);
}

static bool open_transcript(void) {
    const char *model_end=strchr(reply+1,'\n');
    if (!model_end || model_end-(reply+1)>=(int)sizeof(model)) return false;
    const char *id_start=model_end+1;
    const char *id_end=strchr(id_start,'\n');
    if (!id_end || (id_end-id_start!=32 && !(id_end-id_start==1 && *id_start=='-')))
        return false;
    if (!show_transcript(id_end+1,0)) return false;
    size_t model_length=model_end-(reply+1);
    memcpy(model,reply+1,model_length);
    model[model_length]=0;
    if (id_end-id_start==32) {
        memcpy(chat,id_start,32);
        chat[32]=0;
    } else chat[0]=0;
    return true;
}

static bool bootstrap(void) {
    strcpy(request,"B");
    return exchange() && open_transcript();
}

static bool choose_chat(void) {
    unsigned offset=0, selected=0;
    for (;;) {
        snprintf(request,sizeof(request),"L\n%u",offset);
        if (!exchange()) return false;
        char *list=strchr(reply+1,'\n');
        if (!list) list=reply+strlen(reply);
        else *list++=0;
        char *rows[12];
        unsigned count=0;
        while (*list && count<12) {
            rows[count++]=list;
            char *next=strchr(list,'\n');
            if (!next) break;
            *next=0;
            list=next+1;
        }
        for (;;) {
            clear();
            text(selected==0?"> New chat":"  New chat",10,24);
            unsigned top=selected>7?selected-7:0;
            for (unsigned i=top;i<count && i<top+7;i++) {
                char row[43];
                snprintf(row,sizeof(row),"%s %.39s",i+1==selected?">":" ",rows[i]+33);
                text(row,10,47+(i-top)*20);
            }
            text("OK Select   Left/Right Pages   Back",10,215);
            eadk_event_t e=key();
            if(e==eadk_event_back) return false;
            if(e==eadk_event_up && selected) selected--;
            if(e==eadk_event_down && selected<count) selected++;
            if(e==eadk_event_left && offset>=12) {offset-=12; selected=0; break;}
            if(e==eadk_event_right && count==12) {offset+=12; selected=0; break;}
            if(e==eadk_event_ok || e==eadk_event_exe) {
                if (selected) {
                    snprintf(request,sizeof(request),"O\n%.32s",rows[selected-1]);
                    return exchange() && open_transcript();
                }
                if (!new_chat_id[0]) id(new_chat_id);
                snprintf(request,sizeof(request),"N\n%s",new_chat_id);
                if (!exchange() || strlen(reply+1)!=32) return false;
                new_chat_id[0]=0;
                memcpy(chat,reply+1,33);
                transcript[0]=0;
                before=scroll=0;
                return true;
            }
        }
    }
}

static size_t transcript_line(const char *p) {
    size_t n=0, space=0;
    unsigned columns=0;
    while (p[n] && p[n]!='\n' && columns<39) {
        if (p[n]==' ') space=n;
        do { n++; } while (continuation(p[n]));
        if (p[n-1]!=29 && p[n-1]!=30) columns++;
    }
    return columns==39 && p[n] && p[n]!='\n' && space ? space : n;
}

static const char *next_line(const char *p, size_t n) {
    p+=n;
    if (*p==' ' || *p=='\n') p++;
    return p;
}

static unsigned rows_in_transcript(void) {
    unsigned rows=0;
    for (const char *p=transcript;*p;rows++) p=next_line(p,transcript_line(p));
    return rows;
}

static void draw_maths_line(const char *line, int y) {
    static const uint16_t digits[]={0x7b6f,0x2492,0x73e7,0x73cf,0x5bc9,
                                    0x79cf,0x79ef,0x7249,0x7bef,0x7bcf};
    int x=12;
    while (*line) {
        if (*line=='^' && line[1]>='0' && line[1]<='9') {
            line++;
            do {
                uint16_t glyph=digits[*line++-'0'];
                for (int row=0;row<5;row++)
                    for(int column=0;column<3;column++)
                        if(glyph & (1u<<(14-row*3-column)))
                            eadk_display_push_rect_uniform(
                                (eadk_rect_t){x+column,y+row,1,1},eadk_color_black);
                x+=5;
            } while (*line>='0' && *line<='9');
        } else {
            char glyph[5];
            size_t n=0;
            do { glyph[n++]=*line++; } while (continuation(*line));
            glyph[n]=0;
            text(glyph,x,y);
            x+=7;
        }
    }
}

static void draw(const char *notice) {
    clear();
    if (model[0])
        eadk_display_draw_string(model,(eadk_point_t){310-7*strlen(model),21},
                                 false,0x632c,eadk_color_white);
    const eadk_color_t user_background=0xe73c;
    unsigned row=0, visible=0;
    bool user_message=false;
    for (const char *p=transcript; *p && visible<ChatRows; row++) {
        size_t n=transcript_line(p);
        char line[157];
        size_t bytes=0;
        for(size_t i=0;i<n && bytes+1<sizeof(line);i++)
            if(p[i]!=29 && p[i]!=30) line[bytes++]=p[i];
        line[bytes]=0;
        p=next_line(p,n);
        n=bytes;
        bool user_label=strcmp(line,"You")==0;
        bool assistant_label=strcmp(line,"Assistant")==0;
        if (user_label || assistant_label) user_message=user_label;
        if (row<scroll) continue;
        int y=38+visible++*16;
        if (user_label) {
            eadk_display_push_rect_uniform((eadk_rect_t){267,y,43,15},user_background);
            eadk_display_draw_string(line,(eadk_point_t){277,y},false,0x2945,user_background);
        } else if (assistant_label) {
            eadk_display_draw_string("CalcGPT",(eadk_point_t){12,y},false,0x03ed,eadk_color_white);
        } else if (user_message && n) {
            int x=302-(int)n*7;
            eadk_display_push_rect_uniform((eadk_rect_t){x-6,y,(int)n*7+12,15},user_background);
            eadk_display_draw_string(line,(eadk_point_t){x,y},false,0x2945,user_background);
        } else {
            draw_maths_line(line,y);
        }
    }
    if (!transcript[0]) text("Start with a question.",10,46);
    text(notice,10,171);
    if(menu>=0) {
        eadk_display_push_rect_uniform((eadk_rect_t){8,37,304,148},0xf79e);
        eadk_display_draw_string(prompt_menus[menu].label,(eadk_point_t){14,39},false,0x03ed,0xf79e);
        for(unsigned i=0; i<9 && prompt_menus[menu].tools[i].label; i++) {
            char row[40];
            snprintf(row,sizeof(row),"%u  %s",i+1,prompt_menus[menu].tools[i].label);
            int y=54+i*14;
            eadk_color_t bg=i==selected_tool?0xe73c:0xf79e;
            eadk_display_push_rect_uniform((eadk_rect_t){10,y,300,14},bg);
            eadk_display_draw_string(row,(eadk_point_t){14,y},false,eadk_color_black,bg);
        }
    }
    draw_composer();
    char footer[45];
    snprintf(footer,sizeof(footer),embedded_session?"EXE Send  Temp chat  S9 %s":"EXE Send  VAR Chats  S9 %s",
             prompt_menus[AnswerLengthMenu].tools[answer_length].label);
    text(footer,10,219);
}

static void draw_composer(void) {
    char input[121];
    size_t start=cursor;
    unsigned columns=0;
    while(start && columns<32) {
        do { start--; } while(start && continuation(draft[start]));
        columns++;
    }
    size_t end=start;
    for(unsigned i=0; draft[end] && i<40; i++) {
        do { end++; } while(continuation(draft[end]));
    }
    if(end-start>=sizeof(input)) {
        end=start+sizeof(input)-1;
        while(continuation(draft[end])) end--;
    }
    for(size_t i=start;i<end;i++) input[i-start]=draft[i]==Placeholder?'_':draft[i]=='\n'?' ':draft[i];
    input[end-start]=0;
    eadk_display_push_rect_uniform((eadk_rect_t){8,188,304,25},0xf79e);
    eadk_display_draw_string(draft[0]?input:"Message CalcGPT",
        (eadk_point_t){14,193},false,draft[0]?eadk_color_black:0x632c,0xf79e);
    if (editor_active && !message_id[0] && (eadk_timing_millis()/500)%2==0)
        eadk_display_push_rect_uniform((eadk_rect_t){14+7*columns,192,1,16},eadk_color_black);
}

static char keyboard(void) {
    static const char *const layouts[]={
        "qwertyuiopasdfghjkl-zxcvbnm_@.1234567890",
        "QWERTYUIOPASDFGHJKL-ZXCVBNM_@.1234567890",
        " !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~"
    };
    unsigned layout=0,cursor=0;
    for (;;) {
        clear();
        const char *keys=layouts[layout];
        unsigned n=strlen(keys);
        for (unsigned i=0;i<n;i++) {
            char cell[4]={' ',keys[i],' ',0};
            if(i==cursor) {cell[0]='[';cell[2]=']';}
            text(cell,10+(i%10)*30,49+(i/10)*26);
        }
        text("Shift Layout   OK Insert   Back Close",10,214);
        switch(key()) {
            case eadk_event_left: cursor=(cursor+n-1)%n; break;
            case eadk_event_right: cursor=(cursor+1)%n; break;
            case eadk_event_up: if(cursor>=10) cursor-=10; break;
            case eadk_event_down: if(cursor+10<n) cursor+=10; break;
            case eadk_event_shift: layout=(layout+1)%3; cursor=0; break;
            case eadk_event_ok: case eadk_event_exe: return keys[cursor];
            case eadk_event_back: case eadk_event_toolbox: return 0;
        }
    }
}

static bool equation_line(MathSpan line) {
    if (!line.size) return false;
    for (size_t i=0;i<line.size;i++) {
        char c=line.text[i];
        if (c=='=' || c=='^' || c=='_' || c=='/' ||
            (line.size-i>=3 && !memcmp(line.text+i,"√",3))) return true;
    }
    return false;
}

static unsigned scan_equations(unsigned target, MathSpan *expression) {
    unsigned count=0;
    bool assistant=false, marked=false;
    for (const char *p=transcript;*p;) {
        const char *end=strchr(p,'\n');
        size_t n=end?(size_t)(end-p):strlen(p);
        if (!marked && n==3 && !memcmp(p,"You",3)) assistant=false;
        else if (!marked && n==9 && !memcmp(p,"Assistant",9)) assistant=true;
        if (assistant && *p==29) {
            const char *finish=strchr(p+1,30);
            if(!finish) break;
            if(finish>p+1 && count++==target) {
                *expression=(MathSpan){p+1,finish-p-1};
                return count;
            }
            p=finish+1;
            marked=true;
            continue;
        }
        if (assistant && !marked && !memchr(p,29,n) &&
            equation_line((MathSpan){p,n}) && count++==target) {
            *expression=(MathSpan){p,n};
            return count;
        }
        const char *start=assistant?memchr(p,29,n):NULL;
        if(start) {p=start;continue;}
        marked=false;
        p+=n+(end!=NULL);
    }
    return count;
}

static void formula_glyph(const char *value,int x,int baseline,bool large) {
    int y=baseline-(large?18:12);
    if(x<8 || x+(large?10:7)>312 || y<46 || y+(large?22:16)>209) return;
    eadk_display_draw_string(value,(eadk_point_t){x,y},large,eadk_color_black,eadk_color_white);
}

static void formula_rule(int x,int y,int width) {
    if(y<46 || y>=209 || x>=312 || x+width<=8) return;
    int end=x+width>312?312:x+width;
    if(x<8) x=8;
    eadk_display_push_rect_uniform((eadk_rect_t){x,y,end-x,1},eadk_color_black);
}

static bool editable_formula(MathSpan expression,char *out,size_t capacity,bool native) {
    size_t n=0;
    for(size_t i=0;i<expression.size;i++) {
        char value[]={expression.text[i]=='\n'?' ':expression.text[i],0};
        const char *part=value;
        if(value[0]=='[') part="(";
        if(value[0]==']') part=")";
        if(expression.size-i>=3 && !memcmp(expression.text+i,"√",3)) {
            part=native?"√":"sqrt";
            i+=2;
        }
        size_t count=strlen(part);
        if(n+count>=capacity) return false;
        memcpy(out+n,part,count);
        n+=count;
    }
    out[n]=0;
    return n!=0;
}

static const char *browse_maths(void) {
    unsigned selected=0;
    MathSpan expression;
    unsigned count=scan_equations((unsigned)-1,NULL);
    if(!count) return "No maths found on this page.";
    bool opened=false;
    int horizontal=0, vertical=0;
    for(;;) {
        clear();
        if(opened) {
            text("Equation",10,24);
            MathBox bounds=math_layout(expression,0,0,true,NULL,NULL,0);
            int x=bounds.width<304?(320-bounds.width)/2:8;
            math_layout(expression,x-horizontal,48+bounds.above-vertical,true,
                        formula_glyph,formula_rule,0);
            text("OK Insert   Shift+VAR Copy   Back",10,217);
            eadk_event_t event=key();
            if(event==eadk_event_back) { opened=false; continue; }
            if(event==eadk_event_left && horizontal>0) horizontal-=35;
            if(event==eadk_event_right && horizontal+304<bounds.width) horizontal+=35;
            if(event==eadk_event_up && vertical>0) vertical-=24;
            if(event==eadk_event_down && vertical+157<bounds.above+bounds.below) vertical+=24;
            if(event==eadk_event_ok || event==eadk_event_copy) {
                char value[sizeof(draft)];
                if(!editable_formula(expression,value,sizeof(value),event==eadk_event_copy))
                    return "Expression is too long to copy.";
                if(event==eadk_event_ok)
                    return insert_text(value,false)?"Expression inserted.":"Draft is full.";
                if(!link || !link(PicoLinkClipboardReset,0)) return "Clipboard unavailable.";
                for(const unsigned char *p=(const unsigned char *)value;*p;p++)
                    if(!link(PicoLinkClipboardAppend,*p)) return "Clipboard unavailable.";
                return link(PicoLinkClipboardCommit,0)
                    ?"Copied. Paste after leaving CalcGPT.":"Clipboard unavailable.";
            }
        } else {
            text("Select maths from this page",10,24);
            unsigned top=selected>6?selected-6:0;
            MathSpan item;
            for(unsigned i=top;i<top+7 && i<count;i++) {
                scan_equations(count-1-i,&item);
                size_t n=transcript_line(item.text);
                if(n>item.size) n=item.size;
                if(n>156) n=156;
                char row[157];
                memcpy(row,item.text,n);
                row[n]=0;
                text(i==selected?">":" ",8,49+(i-top)*21);
                text(row,21,49+(i-top)*21);
            }
            text("Up/Down Select   OK Open   Back",10,217);
            eadk_event_t event=key();
            if(event==eadk_event_back) return "";
            if(event==eadk_event_up && selected) selected--;
            if(event==eadk_event_down && selected+1<count) selected++;
            if(event==eadk_event_ok) {
                scan_equations(count-1-selected,&expression);
                opened=true; horizontal=vertical=0;
            }
        }
    }
}

static int run_calcgpt(const char *prefill) {
    init_action_keys();
    if (!prefill && !usb_is_plugged()) return 0;
    const volatile uint32_t *t=_userland_trampoline_address;
    if (t[1]!=PICO_LINK_MAGIC || t[2]!=~PICO_LINK_MAGIC || !(t[3]&1) ||
        t[3]<0x90420000 || t[3]>=0x907f0000) return -1;
    bridge=(Link)(uintptr_t)t[3];
    link=NULL;
    embedded_session=prefill!=NULL;
    if (!prefill && !open_bridge()) return -1;
#ifdef PICO_LINK_UNIFIED
    if (!embedded_session) restore_draft();
#endif
    char previous_chat[sizeof(chat)];
    memcpy(previous_chat,chat,sizeof(chat));
    menu=-1;
    bool online=!prefill && usb_is_plugged() && bootstrap();
    bool selected=online && (chat[0] || choose_chat());
    if (selected) {
        if (strcmp(previous_chat,chat)!=0) {
            draft[0]=message_id[0]=new_chat_id[0]=0;
            cursor=0;
        }
    }
    if (prefill) {
        temporary_chat[0]=0;
        answer_length=WorkedSteps;
        size_t length=strlen(prefill);
        if (length>=sizeof(draft)) {
            length=sizeof(draft)-1;
            while (length && continuation(prefill[length])) length--;
        }
        memcpy(draft,prefill,length);
        draft[length]=0;
        cursor=0;
        message_id[0]=transcript[0]=model[0]=reply[0]=0;
        scroll=before=0;
        eadk_display_push_rect_uniform((eadk_rect_t){0,0,320,18},0xfda6);
        eadk_display_draw_string("CALCGPT",(eadk_point_t){135,2},false,
                                 eadk_color_white,0xfda6);
    }
    const char *notice=selected?"":!usb_is_plugged()?"Mac disconnected":
        prefill?"Review prompt. EXE sends.":reply[0]=='!'?reply+1:"VAR opens chats";
    for (;;) {
        editor_active=true;
        draw(notice);
        eadk_event_t e=key();
        editor_active=false;
        if (pressed(eadk_keyboard_scan(),eadk_key_home)) break;
        if (e>=MenuEventBase && !message_id[0]) {
            menu=e-MenuEventBase;
            selected_tool=menu==AnswerLengthMenu?answer_length:0;
            continue;
        }
        if (menu>=0) {
            const Prompt *tools=prompt_menus[menu].tools;
            unsigned count=0;
            while(count<9 && tools[count].label) count++;
            const eadk_event_t numbers[]={eadk_event_one,eadk_event_two,eadk_event_three,
                eadk_event_four,eadk_event_five,eadk_event_six,eadk_event_seven,
                eadk_event_eight,eadk_event_nine};
            unsigned pick=count;
            for(unsigned i=0;i<count;i++) if(e==numbers[i]) pick=i;
            if(e==eadk_event_back) menu=-1;
            if(e==eadk_event_up && selected_tool) selected_tool--;
            if(e==eadk_event_down && selected_tool+1<count) selected_tool++;
            if(e==eadk_event_ok || e==eadk_event_exe) pick=selected_tool;
            if(pick<count) {
                size_t start=cursor;
                if(menu==AnswerLengthMenu) answer_length=pick;
                else if(insert_text(tools[pick].prompt,true)) {
                    cursor=start;
                    next_blank();
                    notice="";
                } else notice="Draft is too long for this template.";
                menu=-1;
            }
            continue;
        }
        if (e==eadk_event_back) break;
        if (e==eadk_event_var) {
            if (embedded_session) {notice="Temporary chat. Back returns to NumAI.";continue;}
            if (message_id[0]) {notice="Retry or clear the pending draft first";continue;}
            char old_chat[sizeof(chat)];
            memcpy(old_chat,chat,sizeof(chat));
            if (choose_chat()) {
                online=true;
                if (strcmp(old_chat,chat)!=0) {draft[0]=0;cursor=0;}
                notice="";
            }
            else notice=reply[0]=='!'?reply+1:"";
        } else if (e==eadk_event_left && !message_id[0]) {
            move_cursor(-1);
        } else if (e==eadk_event_right && !message_id[0]) {
            move_cursor(1);
        } else if ((e==eadk_event_ok || e==OpenMaths) && !message_id[0]) {
            if (e!=OpenMaths && strchr(draft,Placeholder)) next_blank();
            else notice=browse_maths();
        } else if (e==eadk_event_up) {
            if(scroll) scroll--;
            else if(before>1 && chat[0] && !message_id[0]) load(before);
        } else if (e==eadk_event_down && scroll+ChatRows<rows_in_transcript()) {
            scroll++;
        } else if (e==eadk_event_exe && draft[0]) {
            if (!usb_is_plugged()) {notice="Mac disconnected. Reconnect to send.";continue;}
            if (!embedded_session && (!online || !chat[0])) {
                if (!online) online=bootstrap();
                if (!online || (!chat[0] && !choose_chat())) {
                    notice=reply[0]=='!'?reply+1:"Choose a chat with VAR.";
                    continue;
                }
            }
            if (strchr(draft,Placeholder)) {
                next_blank();
                notice="Fill in the blanks before sending.";
                continue;
            }
            if (!message_id[0]) {
                id(message_id);
                pending_answer_length=answer_length;
            }
            if (embedded_session && !temporary_chat[0]) id(temporary_chat);
            snprintf(request,sizeof(request),"%c%u\n%s\n%s\n%s",
                     embedded_session?'T':'S',pending_answer_length,
                     embedded_session?temporary_chat:chat,message_id,draft);
            bool answered=exchange();
            if (answered || reply[0]=='?') answer_length=WorkedSteps;
            if(answered) {
                size_t length=strlen(transcript);
                if (length+strlen(draft)+strlen(reply)+24>=sizeof(transcript)) {
                    transcript[0]=0;
                    length=0;
                }
                snprintf(transcript+length,sizeof(transcript)-length,
                         "%sYou\n%s\n\nAssistant\n%.3400s",
                         length?"\n\n":"",draft,reply+1);
                draft[0]=message_id[0]=0; cursor=0;
                unsigned rows=rows_in_transcript();
                scroll=rows>ChatRows?rows-ChatRows:0;
                notice="";
            } else notice=reply[0]?reply+1:"Gateway unavailable. Retry with EXE.";
        } else if(e==eadk_event_clear) {
            draft[0]=message_id[0]=0; cursor=0;
            notice="";
        } else if (!message_id[0]) {
            if (e==eadk_event_toolbox) {
                char ch=keyboard();
                char value[]={ch,0};
                insert_text(value,false);
            } else {
                insert_key(e);
            }
        }
    }
    if (embedded_session) {
        if (temporary_chat[0] && link && usb_is_plugged()) {
            snprintf(request,sizeof(request),"X\n%s",temporary_chat);
            exchange();
        }
        memset(temporary_chat,0,sizeof(temporary_chat));
        memset(draft,0,sizeof(draft));
        memset(transcript,0,sizeof(transcript));
        memset(reply,0,sizeof(reply));
        memset(request,0,sizeof(request));
        message_id[0]=0;
        cursor=0;
    }
#ifdef PICO_LINK_UNIFIED
    else save_draft();
#endif
    if (link) link(PicoLinkClose,1);
    link=NULL;
    return 0;
}

#ifdef PICO_LINK_EMBEDDED
bool calcgpt_open_prompt(const char *prompt) {
    return run_calcgpt(prompt)>=0;
}
#else
int main(void) {
    return run_calcgpt(NULL);
}
#endif
