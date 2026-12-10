#include <eadk.h>
#include <string.h>
#include "pico_link.h"
#include "pico_header.h"
#include "action_keys.h"

#ifndef PICO_LINK_UNIFIED
const char eadk_app_name[] __attribute__((section(".rodata.eadk_app_name"))) = "Manage Wi-Fi";
const uint32_t eadk_api_level __attribute__((section(".rodata.eadk_api_level"))) = 2;
#endif
extern const uint32_t _userland_trampoline_address[];

typedef uint32_t (*Link)(uint32_t, uint32_t);
static bool use_shared_header;
static uint64_t next_header;

static void update_shared_header(Link call) {
  if (use_shared_header) refresh_pico_header(call,&next_header);
}
static void line(const char *text, unsigned y) {
  eadk_display_draw_string(text,(eadk_point_t){10,y},false,eadk_color_black,eadk_color_white);
}

static unsigned wait_reply(Link call, unsigned seconds) {
  uint64_t start = eadk_timing_millis();
  while (eadk_timing_millis()-start < seconds*1000u) {
    if (eadk_keyboard_key_down(sample_actions(eadk_keyboard_scan()),eadk_key_back)) return 0;
    unsigned n=call(PicoWifiLength,0);
    update_shared_header(call);
    if(n) return n;
    eadk_timing_usleep(250);
  }
  return 0;
}

enum { HeaderHeight=18, SmallGlyphWidth=7, EpsilonModifierStatusSvc=28 };
static const eadk_color_t header_gold=0xfda6; // Epsilon YellowDark (#FFB734).

static unsigned modifier_status(void) {
  // Epsilon 26.4's Ion::Events::shiftAlphaStatus returns one packed byte.
  register unsigned status __asm__("r0");
  __asm__ volatile("svc %[service]" : "=r"(status)
      : [service] "I"(EpsilonModifierStatusSvc) : "r1", "r2", "r3", "memory", "cc");
  return status & 0xff;
}

static void header(unsigned status) {
  const char title[]="MANAGE WI-FI";
  const char *alpha[]={"", "alpha", "ALPHA"};
  unsigned alpha_mode=status>>1;
  eadk_display_push_rect_uniform((eadk_rect_t){0,0,320,HeaderHeight},header_gold);
  eadk_display_draw_string(title,
      (eadk_point_t){(320-(sizeof(title)-1)*SmallGlyphWidth)/2,2},false,
      eadk_color_white,header_gold);
  if(status&1)
    eadk_display_draw_string("shift",(eadk_point_t){7,2},false,eadk_color_white,header_gold);
  if(alpha_mode==1 || alpha_mode==2)
    eadk_display_draw_string(alpha[alpha_mode],(eadk_point_t){46,2},false,
        eadk_color_white,header_gold);
}

static eadk_event_t poll_key(Link call) {
  call(PicoLinkPoll,0);
  int32_t timeout=320;
  eadk_event_t event=filter_action_event(eadk_event_get(&timeout));
  unsigned status=modifier_status();
  if (use_shared_header) {
    static unsigned previous_status=256;
    if (status!=previous_status) next_header=0;
    previous_status=status;
    update_shared_header(call);
  } else {
    header(status);
  }
  return event;
}

static eadk_event_t key(Link call) {
  for(;;) {
    eadk_event_t event=poll_key(call);
    if(event<4*54) return event;
  }
}

static char password_character(eadk_event_t event) {
  // The letter rows have holes where the keypad has no key.
  if(event>=eadk_event_lower_a && event<=eadk_event_lower_q)
    return 'a'+(event-eadk_event_lower_a);
  if(event>=eadk_event_lower_r && event<=eadk_event_lower_v)
    return 'r'+(event-eadk_event_lower_r);
  if(event>=eadk_event_lower_w && event<=eadk_event_lower_z)
    return 'w'+(event-eadk_event_lower_w);
  if(event>=eadk_event_upper_a && event<=eadk_event_upper_q)
    return 'A'+(event-eadk_event_upper_a);
  if(event>=eadk_event_upper_r && event<=eadk_event_upper_v)
    return 'R'+(event-eadk_event_upper_r);
  if(event>=eadk_event_upper_w && event<=eadk_event_upper_z)
    return 'W'+(event-eadk_event_upper_w);
  if(event>=eadk_event_one && event<=eadk_event_three)
    return '1'+(event-eadk_event_one);
  if(event>=eadk_event_four && event<=eadk_event_six)
    return '4'+(event-eadk_event_four);
  if(event>=eadk_event_seven && event<=eadk_event_nine)
    return '7'+(event-eadk_event_seven);
  switch(event) {
    case eadk_event_zero: return '0';
    case eadk_event_dot: return '.';
    case eadk_event_comma: return ',';
    case eadk_event_left_bracket: return '[';
    case eadk_event_right_bracket: return ']';
    case eadk_event_left_brace: return '{';
    case eadk_event_right_brace: return '}';
    case eadk_event_underscore: return '_';
    case eadk_event_equal: return '=';
    case eadk_event_lower: return '<';
    case eadk_event_greater: return '>';
    case eadk_event_colon: return ':';
    case eadk_event_semicolon: return ';';
    case eadk_event_double_quotes: return '"';
    case eadk_event_percent: return '%';
    case eadk_event_space: return ' ';
    case eadk_event_question: return '?';
    case eadk_event_exclamation: return '!';
    default: return 0;
  }
}

static void clear(void) {
  eadk_display_push_rect_uniform(
      (eadk_rect_t){0,HeaderHeight,320,240-HeaderHeight},eadk_color_white);
}

enum { WifiDetails=4, WifiDisconnect=2, WifiPing=3, WifiSavedList=5, WifiSave=6,
       WifiSavedConnect=7, WifiForget=8, WifiUnavailable=252 };

static bool submit_control(Link call, unsigned command) {
  return call(PicoWifiReset,0) && call(PicoWifiAppend,0) &&
      call(PicoWifiAppend,command) && call(PicoWifiSubmit,2);
}

static unsigned wifi_control(Link call, unsigned command) {
  if(!submit_control(call,command))
    return WifiUnavailable;
  unsigned result=wait_reply(call,9)==1?call(PicoWifiRead,0):WifiUnavailable;
  call(PicoWifiReset,0);
  return result;
}

#ifdef PICO_LINK_UNIFIED
static bool saved_request(Link call, unsigned command, const char *ssid) {
  if (!call(PicoWifiReset,0) || !call(PicoWifiAppend,0) ||
      !call(PicoWifiAppend,command)) return false;
  for (;*ssid;ssid++) {
    if (!call(PicoWifiAppend,(unsigned char)*ssid)) return false;
  }
  return call(PicoWifiSubmit,2)!=0;
}

static void saved_networks(Link call) {
  unsigned selected=0;
  for (;;) {
    clear();
    line("Loading saved networks...",35);
    unsigned length=saved_request(call,WifiSavedList,"")?wait_reply(call,10):0;
    char names[8][33];
    bool connected[8];
    unsigned count=0;
    bool loaded=length && call(PicoWifiRead,0)==1;
    if (loaded) {
      unsigned index=1;
      while (index<length && count<8) {
        connected[count]=call(PicoWifiRead,index++)==1;
        unsigned size=0;
        for (; index<length; index++) {
          unsigned byte=call(PicoWifiRead,index);
          if (!byte) break;
          if (size<32) names[count][size++]=(char)byte;
        }
        if (index>=length || !size) break;
        names[count++][size]=0;
        index++;
      }
    }
    call(PicoWifiReset,0);
    if (!count) {
      clear();
      line(loaded?"No saved networks":"Saved networks unavailable",35);
      line("Back  Return",214);
      while (key(call)!=eadk_event_back) {}
      return;
    }
    if (selected>=count) selected=count-1;
    eadk_event_t event;
    for (;;) {
      clear();
      line("Saved Networks",29);
      for (unsigned i=0;i<count;i++) {
        char row[38];
        row[0]=i==selected?'>':' ';
        row[1]=connected[i]?'*':' ';
        row[2]=' ';
        strcpy(row+3,names[i]);
        line(row,50+18*i);
      }
      line("OK Connect   Left Forget   Back",214);
      event=key(call);
      if (event==eadk_event_back) return;
      if (event==eadk_event_up && selected) selected--;
      if (event==eadk_event_down && selected+1<count) selected++;
      if (event==eadk_event_ok || event==eadk_event_exe || event==eadk_event_left) break;
    }
    if (event==eadk_event_left) {
      clear();
      line("Forget saved network?",35);
      line(names[selected],60);
      line("OK Forget   Back Cancel",214);
      do {event=key(call);} while(event!=eadk_event_ok && event!=eadk_event_back);
      if (event==eadk_event_back) continue;
      event=eadk_event_left;
    } else if (connected[selected]) {
      continue;
    }
    bool forget=event==eadk_event_left;
    clear();
    line(forget?"Forgetting network...":"Connecting to saved network...",35);
    unsigned reply_length=saved_request(call,forget?WifiForget:WifiSavedConnect,names[selected])
        ?wait_reply(call,forget?10:24):0;
    bool success=reply_length==1 && call(PicoWifiRead,0)==1;
    call(PicoWifiReset,0);
    line(success?(forget?"Network forgotten":"Wi-Fi connected"):
         (forget?"Could not forget network":"Could not connect"),64);
    line("Press a key to return",214);
    key(call);
  }
}

static void offer_save_network(Link call, const char *name) {
  line("Save this network on the Pico?",94);
  line(name,116);
  line("OK Save   Back Skip",214);
  for (;;) {
    eadk_event_t event=key(call);
    if (event==eadk_event_back) return;
    if (event==eadk_event_ok || event==eadk_event_exe) break;
  }
  clear();
  line(wifi_control(call,WifiSave)==1?"Network saved":"Could not save network",65);
  line("Press a key to return",214);
  key(call);
}
#endif

enum { WifiChecking=253, StatusIntervalMs=5000, StatusTimeoutMs=4500 };

typedef struct {
  char network[33], ip[16], duration[24];
} WifiDetailsView;

static bool read_details(Link call, unsigned length, WifiDetailsView *details) {
  char raw[80];
  if(length<2 || length>sizeof(raw)) return false;
  for(unsigned i=1;i<length;i++) raw[i-1]=call(PicoWifiRead,i);
  raw[length-1]=0;
  char *ip=strchr(raw,'\n');
  if(!ip) return false;
  *ip++=0;
  char *duration=strchr(ip,'\n');
  if(!duration) return false;
  *duration++=0;
  if(strlen(raw)>=sizeof(details->network) || strlen(ip)>=sizeof(details->ip) ||
      strlen(duration)>=sizeof(details->duration)) return false;
  strcpy(details->network,raw);
  strcpy(details->ip,ip);
  strcpy(details->duration,duration);
  return true;
}

static void draw_wifi_home(unsigned status, const WifiDetailsView *details) {
  clear();
  line(status==1?"Wi-Fi connected":status==0?"Wi-Fi disconnected":
      status==WifiChecking?"Checking Pico Wi-Fi...":"Pico status unavailable",40);
  if(status!=1) line("OK  Scan networks",73);
  line("Right  Refresh status",184);
  if(status==1) {
    line(details->network[0]?details->network:"Network details unavailable",64);
    line("IP",85);
    eadk_display_draw_string(details->ip,(eadk_point_t){90,85},false,eadk_color_black,eadk_color_white);
    line("Connected",106);
    eadk_display_draw_string(details->duration,(eadk_point_t){90,106},false,eadk_color_black,eadk_color_white);
    line("EXE  Ping 1.1.1.1",138);
    line("Left  Disconnect Wi-Fi",161);
  }
#ifdef PICO_LINK_UNIFIED
  line("VAR  Saved Networks   Back  Exit",214);
#else
  line("Back  Exit",214);
#endif
}

static eadk_event_t wifi_home_key(Link call, unsigned *status, bool shared_status) {
  uint64_t next_check=0;
  uint64_t reply_deadline=0;
  bool pending=false;
  eadk_keyboard_state_t previous=eadk_keyboard_scan();
  WifiDetailsView details={0};
  *status=WifiChecking;
  draw_wifi_home(*status,&details);
  for(;;) {
    uint64_t now=eadk_timing_millis();
    unsigned updated=*status;
    bool redraw=false;
    if(pending) {
      unsigned length=call(PicoWifiLength,0);
      if(length || now>=reply_deadline) {
        unsigned result=length?call(PicoWifiRead,0):WifiUnavailable;
        if(result==1 && read_details(call,length,&details)) redraw=true;
        if(result<=1) updated=result;
        else if(!shared_status) updated=WifiUnavailable;
        if(result==0) memset(&details,0,sizeof(details));
        call(PicoWifiReset,0);
        pending=false;
      }
    }
    if(!pending && now>=next_check) {
      next_check=now+StatusIntervalMs;
      reply_deadline=now+StatusTimeoutMs;
      if(shared_status) {
        unsigned indicator=call(PicoLinkReadWifiIndicator,0)&0xff;
        updated=indicator==PicoWifiConnected?1:
            indicator==PicoWifiDisconnected?0:WifiUnavailable;
      }
      pending=submit_control(call,WifiDetails);
      if(!pending && !shared_status) updated=WifiUnavailable;
    }
    if(redraw || updated!=*status) {
      *status=updated;
      draw_wifi_home(*status,&details);
    }
    call(PicoLinkPoll,0);
    update_shared_header(call);
    eadk_keyboard_state_t keys=sample_actions(eadk_keyboard_scan());
    eadk_keyboard_state_t pressed=(keys & ACTION_MASK) | (keys & ~previous);
    previous=keys;
    eadk_event_t event=4*54;
    if(eadk_keyboard_key_down(pressed,eadk_key_back)) event=eadk_event_back;
#ifdef PICO_LINK_UNIFIED
    else if(eadk_keyboard_key_down(pressed,eadk_key_var)) event=eadk_event_var;
#endif
    else if(eadk_keyboard_key_down(pressed,eadk_key_right)) event=eadk_event_right;
    else if(eadk_keyboard_key_down(pressed,eadk_key_left)) event=eadk_event_left;
    else if(eadk_keyboard_key_down(pressed,eadk_key_ok)) event=eadk_event_ok;
    else if(eadk_keyboard_key_down(pressed,eadk_key_exe)) event=eadk_event_exe;
    eadk_timing_usleep(250);
    if(event==eadk_event_right) {
      if(pending) call(PicoWifiReset,0);
      pending=false;
      next_check=0;
    } else if(event==eadk_event_back || event==eadk_event_var || (*status!=1 && event==eadk_event_ok) ||
        (*status==1 && (event==eadk_event_left || event==eadk_event_exe))) {
      if(pending) call(PicoWifiReset,0);
      return event;
    }
  }
}

int main(void) {
    init_action_keys();
  header(0);
  clear();
  const volatile uint32_t *t=_userland_trampoline_address;
  if(t[1]!=PICO_LINK_MAGIC || t[2]!=~PICO_LINK_MAGIC || !(t[3]&1) ||
      t[3]<0x90420000 || t[3]>=0x907f0000) {
    line("Pico Link firmware required",40);
    while(!eadk_keyboard_key_down(sample_actions(eadk_keyboard_scan()),eadk_key_back)) eadk_timing_msleep(20);
    return 0;
  }
  Link call=(Link)(uintptr_t)t[3];
  if(!call(PicoLinkOpen,0)) return 0;
  bool shared_status=call(PicoLinkSharedHeader,0)==PICO_LINK_MAGIC &&
      call(PicoLinkReadWifiIndicator,0)>0xff;
#ifdef PICO_LINK_UNIFIED
  use_shared_header=shared_status;
#endif
  next_header=0;
  update_shared_header(call);
  char names[12][33];
  char password[65];
  for(;;) {
    unsigned status;
    eadk_event_t k=wifi_home_key(call,&status,shared_status);
    bool connected=status==1;
    if(k==eadk_event_back) break;
#ifdef PICO_LINK_UNIFIED
    if(k==eadk_event_var) {saved_networks(call);continue;}
#endif
    if(connected && k==eadk_event_left) {
      clear(); line("Disconnecting Pico...",40);
      unsigned response=wifi_control(call,WifiDisconnect);
      line(response==1?"Wi-Fi disconnected":"Could not disconnect Pico",68);
      line("Press a key to return",214);
      key(call);
      continue;
    }
    if(connected && k==eadk_event_exe) {
      clear(); line("Pinging 1.1.1.1 from Pico...",40);
      unsigned response=wifi_control(call,WifiPing);
      if(response<250) {
        char reply[]="Reply from 1.1.1.1: ~0000 ms";
        unsigned ms=response*10;
        for(int i=24;i>=21;i--) {
          reply[i]='0'+ms%10;
          ms/=10;
        }
        line(reply,68);
      } else {
        line(response==250?"No echo reply (timed out)":
            response==251?"Pico Wi-Fi is disconnected":"Ping result unavailable",68);
      }
      line("Press a key to return",214);
      key(call);
      continue;
    }
    if(k!=eadk_event_ok) continue;
    clear(); line("Scanning through Pico...",40);
    if(!call(PicoWifiReset,0) || !call(PicoWifiSubmit,1)) {
      line("Wi-Fi firmware required",65); key(call); break;
    }
    unsigned length=wait_reply(call,25), count=0, size=0;
    for(unsigned i=0;i<length && count<12;i++) {
      char ch=call(PicoWifiRead,i);
      if(!ch) { if(size){names[count++][size]=0;size=0;} }
      else if(size<32) names[count][size++]=ch;
    }
    if(!count) { line("No networks or scan timed out",65); key(call); continue; }
    unsigned selected=0;
    while(1) {
      clear();
      unsigned top=selected>6?selected-6:0;
      for(unsigned i=top;i<count && i<top+7;i++){
        char row[36]={i==selected?'>':' ',' '};
        for(unsigned j=0;j<33;j++){row[j+2]=names[i][j];if(!row[j+2])break;}
        line(row,32+(i-top)*24);
      }
      line("Up/Down  Select     OK  Continue",214);
      k=key(call);
      if(k==eadk_event_back || k==eadk_event_ok) break;
      if(k==eadk_event_up && selected) selected--;
      if(k==eadk_event_down && selected+1<count) selected++;
    }
    if(k==eadk_event_back) continue;
    static const char *const layouts[] = {
      "qwertyuiop" "asdfghjkl-" "zxcvbnm_@." "1234567890",
      "QWERTYUIOP" "ASDFGHJKL-" "ZXCVBNM_@." "1234567890",
      " !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~",
    };
    static const char *const labels[] = {"abc", "ABC", "Symbols"};
    unsigned length_password=0, cursor=0, layout=0;
    bool keyboard=false;
    eadk_event_t event;
    for(;;) {
      clear(); line(names[selected],32);
      char password_row[43]="Password: ";
      unsigned first_row=length_password<32?length_password:32;
      memcpy(password_row+10,password,first_row);
      password_row[10+first_row]=0;
      line(password_row,50);
      if(length_password>first_row) {
        unsigned second_row=length_password-first_row;
        memcpy(password_row+10,password+first_row,second_row);
        memset(password_row,' ',10);
        password_row[10+second_row]=0;
        line(password_row,64);
      }
      for(unsigned i=0;i<sizeof(password_row);i++)
        ((volatile char*)password_row)[i]=0;
      const char *keys=layouts[layout];
      unsigned count=strlen(keys);
      if(keyboard) {
        line(labels[layout],76);
        for(unsigned i=0;i<count;i++) {
          eadk_point_t pos={10+(i%10)*30,96+(i/10)*24};
          char glyph[]={keys[i]==' '?'_':keys[i],0};
          if(i==cursor)
            eadk_display_push_rect_uniform((eadk_rect_t){pos.x,pos.y,25,20},eadk_color_black);
          pos.x+=8;
          eadk_display_draw_string(glyph,pos,false,
              i==cursor?eadk_color_white:eadk_color_black,
              i==cursor?eadk_color_black:eadk_color_white);
        }
        line(layout==2 && cursor==0?"Space   OK / EXE  Add":"Arrows  Move   OK / EXE  Add",194);
        line("Shift  Layout   Toolbox / Back  Close",214);
      } else {
        line("Alpha: letters  Shift+Alpha: caps",86);
        line("Shift: symbols   Toolbox: keyboard",106);
        line("EXE  Join   Back  Cancel",194);
        line("Backspace  Delete",214);
      }
      event=key(call);
      char ch=password_character(event);
      if(event==eadk_event_toolbox || (keyboard && event==eadk_event_back)) {
        keyboard=!keyboard;
        continue;
      }
      if(event==eadk_event_back || (!keyboard && event==eadk_event_exe)) break;
      if(keyboard) {
        if(event==eadk_event_shift) {
          layout=(layout+1)%3;
          cursor=0;
          continue;
        }
        if(event==eadk_event_left) cursor=(cursor+count-1)%count;
        if(event==eadk_event_right) cursor=(cursor+1)%count;
        if(event==eadk_event_up && cursor>=10) cursor-=10;
        if(event==eadk_event_down && cursor+10<count) cursor+=10;
        if(event==eadk_event_ok || event==eadk_event_exe) ch=keys[cursor];
      }
      if(ch && length_password<64) password[length_password++]=ch;
      if(event==eadk_event_backspace && length_password)
        password[--length_password]=0;
      if(event==eadk_event_clear)
        while(length_password) password[--length_password]=0;
    }
    if(event==eadk_event_exe){
      clear(); line("Connecting through Pico...",40);
      call(PicoWifiReset,0);
      for(const char *s=names[selected];*s;s++)call(PicoWifiAppend,(unsigned char)*s);
      call(PicoWifiAppend,0);
      for(unsigned i=0;i<length_password;i++)call(PicoWifiAppend,(unsigned char)password[i]);
      call(PicoWifiSubmit,2);
      for(unsigned i=0;i<sizeof(password);i++) ((volatile char*)password)[i]=0;
      length=wait_reply(call,30);
      bool joined=length && call(PicoWifiRead,0)==1;
      line(joined?"Pico connected":"Connection failed or timed out",68);
#ifdef PICO_LINK_UNIFIED
      if (joined) offer_save_network(call,names[selected]);
      else key(call);
#else
      key(call);
#endif
    }
    for(unsigned i=0;i<sizeof(password);i++) ((volatile char*)password)[i]=0;
    call(PicoWifiReset,0);
  }
  call(PicoLinkClose,shared_status?1:0);
  return 0;
}
