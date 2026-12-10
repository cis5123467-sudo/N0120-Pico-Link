#pragma once

#include <stdint.h>

#define PICO_LINK_MAGIC UINT32_C(0x314c4350)

enum PicoLinkOperation {
  PicoLinkOpen,
  PicoLinkPoll,
  PicoLinkPing,
  PicoLinkClose,
  PicoWifiReset, PicoWifiAppend, PicoWifiSubmit, PicoWifiLength, PicoWifiRead,
  PicoLinkSharedHeader, PicoLinkDrawHeader, PicoLinkReadWifiIndicator,
  PicoLinkRecoverUnreadChat,
  PicoLinkLogCount, PicoLinkLogEntry,
  PicoLinkClipboardReset, PicoLinkClipboardAppend, PicoLinkClipboardCommit,
  PicoLinkReconnectStart, PicoLinkReconnectPoll,
  PicoLinkSelectTool, PicoLinkTakeTool,
};

enum PicoReconnectStatus {
  PicoReconnectUnavailable = 0x100,
  PicoReconnectPending,
  PicoReconnectDone,
  PicoReconnectTimedOut,
};

enum PicoWifiIndicator {
  PicoWifiUnavailable,
  PicoWifiDisconnected,
  PicoWifiConnected,
};

enum PicoLinkState {
  PicoLinkClosed,
  PicoLinkWaitingMac,
  PicoLinkReady,
  PicoLinkQueued,
  PicoLinkWaitingPico,
  PicoLinkReply,
};

enum PicoLogEvent { PicoLogConnect=1, PicoLogDisconnect, PicoLogRecovery };

#ifdef __cplusplus
const char* picoLinkTakeClipboard();
uint32_t picoLinkStartBackground();
uint32_t picoLinkUpdateBackground();
bool picoLinkBackgroundActive();
bool picoLinkBackgroundConfirmed();
uint32_t picoLinkIndicator();
void picoLinkCloseForeground();
void picoLinkDrawSharedHeader();
extern "C" uint32_t picoLinkCall(uint32_t operation, uint32_t nonce);
#endif
