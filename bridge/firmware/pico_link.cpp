#include "pico_link.h"
#include "pico_mailbox.h"

#include <ion/exam_mode.h>
#include <ion/timing.h>
#include <ion/usb.h>

#include <new>

#include "shared/usb/stack/device.h"
#include "shared/usb/stack/descriptor/configuration_descriptor.h"
#include "shared/usb/stack/descriptor/device_descriptor.h"
#include "shared/usb/stack/descriptor/language_id_string_descriptor.h"
#include "shared/usb/stack/descriptor/string_descriptor.h"

namespace Ion::Device::USB {
namespace {

class PicoInterface final : public Interface {
 public:
  explicit PicoInterface(Endpoint0* endpoint) : Interface(endpoint) {}

 protected:
  void setActiveInterfaceAlternative(uint8_t) override {}
  uint8_t getActiveInterfaceAlternative() override { return 0; }
};

// A separate, control-only USB device while the app is open. No DFU handlers
// or flash operations are installed in this mode.
class PicoDevice final : public Device {
 public:
  PicoDevice() : Device(&m_interface), m_interface(&m_ep0) {}
  void leave(uint32_t) override {}

  void service(unsigned duration = 2) {
    const auto deadline = Ion::Timing::millis() + duration;
    do { poll(); } while (Ion::Timing::millis() < deadline);
  }

  PicoMailbox mailbox;
  uint8_t request[248]{};
  uint8_t response[4096]{};
  unsigned requestLength = 0, responseLength = 0;
  uint16_t generation = 0;
  uint8_t action = 0;
  bool chatRead = false;
  bool wifi = false, done = false;
  uint32_t indicator = PicoWifiUnavailable;
  uint64_t lastStatus = 0;
  bool receivedStatus = false;

  void clearWifi() {
    for (auto &byte : request) *static_cast<volatile uint8_t*>(&byte) = 0;
    requestLength = responseLength = 0;
    action = 0;
    chatRead = false;
    done = false;
  }

 protected:
  Descriptor* descriptor(uint8_t type, uint8_t index) override {
    if (type == 1 && index == 0) {
      return &m_device;
    }
    if (type == 2 && index == 0) {
      return &m_configuration;
    }
    if (type == 3) {
      if (index == 0) return &m_language;
      if (index == 1) return &m_name;
    }
    return nullptr;
  }

  void setActiveConfiguration(uint8_t index) override { m_config = index == 1 ? 1 : 0; }
  uint8_t getActiveConfiguration() override { return m_config; }

  bool processSetupInRequest(SetupPacket* request, uint8_t* buffer,
                             uint16_t* length, uint16_t maximum) override {
    if (request->requestType() == SetupPacket::RequestType::Standard) {
      // Keep the standard request implementation away from truncated or
      // invalid fields before passing it to the stock endpoint handler.
      if ((request->bRequest() == 5 && request->wValue() >= 128) ||
          (request->bRequest() == 8 && maximum < 1) ||
          (request->bRequest() == 9 && request->wValue() > 1)) {
        return false;
      }
      return Device::processSetupInRequest(request, buffer, length, maximum);
    }
    // Read one bounded payload slice. Each read fits in a single endpoint packet.
    if (request->bmRequestType() == 0xc0 && request->bRequest() == 0x68) {
      unsigned offset = request->wValue();
      if (!wifi || !action) {
        buffer[0] = 'I';
        *length = 1;
        return true;
      }
      if (offset > requestLength || (offset && request->wIndex() != generation))
        return false;
      unsigned header = offset == 0 ? 5 : 0;
      if (maximum < header) return false;
      if (header) {
        buffer[0] = action == 3 ? 'C' : 'W';
        buffer[1] = action;
        buffer[2] = generation;
        buffer[3] = generation >> 8;
        buffer[4] = requestLength;
      }
      unsigned count = requestLength - offset;
      if (count > maximum - header) count = maximum - header;
      for (unsigned i = 0; i < count; i++) buffer[header+i] = this->request[offset+i];
      if (action == 3 && offset + count == requestLength) chatRead = true;
      *length = header + count;
      return true;
    }
    if (wifi && request->bmRequestType() == 0xc0 &&
        request->bRequest() == 0x62 && request->wIndex() == 0 &&
        request->wValue() == 0 && maximum >= 5 + requestLength) {
      buffer[0] = action == 3 ? 'C' : 'W';
      buffer[1] = action;
      buffer[2] = generation;
      buffer[3] = generation >> 8;
      buffer[4] = requestLength;
      for (unsigned i = 0; i < requestLength; i++) buffer[5+i] = this->request[i];
      *length = 5 + requestLength;
      return true;
    }
    if (request->bmRequestType() == 0x40 && request->bRequest() == 0x65 &&
        request->wLength() == 0 && request->wIndex() == 0 &&
        request->wValue() <= PicoWifiConnected) {
      indicator = request->wValue();
      lastStatus = Ion::Timing::millis();
      receivedStatus = true;
      *length = 0;
      return true;
    }
    if (wifi && action && request->bmRequestType() == 0x40 &&
        request->wLength() == 0 && request->wIndex() == generation) {
      unsigned value = request->wValue();
      if (request->bRequest() == 0x63 && responseLength < sizeof(response) && value <= 255) {
        response[responseLength++] = value;
        *length = 0;
        return true;
      }
      if (action == 3 && request->bRequest() == 0x66 &&
          responseLength + 2 <= sizeof(response)) {
        response[responseLength++] = value & 255;
        response[responseLength++] = value >> 8;
        *length = 0;
        return true;
      }
      if (request->bRequest() == 0x64 && value == responseLength) {
        for (auto &byte : this->request) *static_cast<volatile uint8_t*>(&byte) = 0;
        requestLength = 0;
        action = 0;
        done = true;
        *length = 0;
        return true;
      }
    }
    if (request->bmRequestType() == 0x40 && request->bRequest() == 0x61 &&
        request->wLength() == 0) {
      const uint32_t nonce = uint32_t(request->wValue()) |
                             (uint32_t(request->wIndex()) << 16);
      mailbox.reply(nonce, Ion::Timing::millis());
      *length = 0;
      return true;
    }
    if (request->bmRequestType() != 0xc0 || request->bRequest() != 0x60 ||
        request->wValue() != 0 || request->wIndex() != 0 || maximum < 9) {
      return false;
    }
    const auto now = Ion::Timing::millis();
    mailbox.observe(now);
    const auto state = mailbox.state(now);
    const auto nonce = mailbox.nonce();
    buffer[0] = 'P';
    buffer[1] = 'C';
    buffer[2] = 'L';
    buffer[3] = '1';
    buffer[4] = state;
    for (int i = 0; i < 4; i++) {
      buffer[5 + i] = nonce >> (8 * i);
    }
    mailbox.deliver();
    *length = 9;
    return true;
  }

  void wholeDataSentCallback(SetupPacket* request, uint8_t*, uint16_t* length) override {
    if (request->bmRequestType() == 0xc0 && request->bRequest() == 0x60 && *length == 9) {
      mailbox.deliver();
    }
  }

  void wholeDataReceivedCallback(SetupPacket* request, uint8_t* bytes, uint16_t* length) override {
    if (wifi && action == 3 && request->bmRequestType() == 0x40 &&
        request->bRequest() == 0x67 && request->wIndex() == generation &&
        *length == request->wLength() && *length <= 56) {
      unsigned offset = request->wValue();
      if (offset <= responseLength && offset + *length <= sizeof(response)) {
        for (unsigned i = 0; i < *length; i++) response[offset+i] = bytes[i];
        if (offset + *length > responseLength) responseLength = offset + *length;
      }
      return;
    }
    if (request->bmRequestType() != 0x40 || request->bRequest() != 0x61 ||
        request->wValue() || request->wIndex() || *length != 4) {
      return;
    }
    uint32_t nonce = 0;
    for (int i = 0; i < 4; i++) {
      nonce |= uint32_t(bytes[i]) << (8 * i);
    }
    mailbox.reply(nonce, Ion::Timing::millis());
  }

 private:
  uint8_t m_config = 0;
  PicoInterface m_interface;
  InterfaceDescriptor m_iface{0, 0, 0, 0xff, 0, 0, 0, nullptr};
  ConfigurationDescriptor m_configuration{
      ConfigurationDescriptor::BLength() + InterfaceDescriptor::BLength(),
      1, 1, 0, 0xc0, 0x32, &m_iface};
  DeviceDescriptor m_device{0x0200, 0, 0, 0, 64, 0x0483, 0xa292, 0x0100, 0, 1, 0, 1};
  LanguageIDStringDescriptor m_language{};
  StringDescriptor m_name{"NumWorks Pico Link"};
};

alignas(PicoDevice) static unsigned char s_storage[sizeof(PicoDevice)];
static PicoDevice* s_device = nullptr;
static bool s_usbActive = false;
static bool s_background = false;

constexpr unsigned kLogCapacity = 24;
static uint32_t s_log[kLogCapacity];
static unsigned s_logNext, s_logCount, s_logRevision;
static bool s_recovering;
static uint64_t s_reconnectDeadline;
static char s_clipboard[183];
static unsigned s_clipboardLength;
static bool s_clipboardReady;
static unsigned s_selectedTool;

void record(PicoLogEvent event) {
  s_log[s_logNext] = (uint32_t(Ion::Timing::millis() / 1000) << 3) | event;
  ++s_logRevision;
  s_logNext = (s_logNext + 1) % kLogCapacity;
  if (s_logCount < kLogCapacity) ++s_logCount;
}

void close(bool reenable = true) {
  if (!s_device) return;
  if (s_usbActive) {
    record(PicoLogDisconnect);
    Ion::USB::disable();
  }
  s_device->clearWifi();
  s_device->~PicoDevice();
  s_device = nullptr;
  s_usbActive = false;
  s_recovering = false;
  s_background = false;
  s_reconnectDeadline = 0;
  if (reenable && Ion::USB::isPlugged()) {
    Ion::Timing::msleep(25);
    Ion::USB::enable();
  }
}

}  // namespace
}  // namespace Ion::Device::USB

const char* picoLinkTakeClipboard() {
  using namespace Ion::Device::USB;
  if (!s_clipboardReady) return nullptr;
  s_clipboardReady = false;
  return s_clipboard;
}

uint32_t picoLinkStartBackground() {
  using namespace Ion::Device::USB;
  if (s_device || !Ion::USB::isPlugged() || Ion::ExamMode::get().isActive())
    return 0;
  // Use the same USB reset and FIFO setup as the working foreground app.
  if (picoLinkCall(PicoLinkOpen, 0) == PicoLinkClosed) return 0;
  s_background = true;
  return 1;
}

uint32_t picoLinkIndicator() {
  using namespace Ion::Device::USB;
  if (!s_device || !s_usbActive || !Ion::USB::isPlugged() ||
      !s_device->receivedStatus || Ion::ExamMode::get().isActive() ||
      Ion::Timing::millis() - s_device->lastStatus > 11500)
    return PicoWifiUnavailable;
  return s_device->indicator;
}

bool picoLinkBackgroundActive() {
  return Ion::Device::USB::s_background;
}

bool picoLinkBackgroundConfirmed() {
  using namespace Ion::Device::USB;
  return s_background && s_device->receivedStatus;
}

uint32_t picoLinkUpdateBackground() {
  using namespace Ion::Device::USB;
  if (s_background) {
    if (!Ion::USB::isPlugged() || Ion::ExamMode::get().isActive()) {
      close(false);
    } else {
      // Give enumeration a continuous polling window before returning to the UI.
      s_device->service(s_device->receivedStatus ? 3 : 45);
    }
  }
  return picoLinkIndicator();
}

void picoLinkCloseForeground() {
  using namespace Ion::Device::USB;
  if (!s_background) close();
}

extern "C" uint32_t picoLinkCall(uint32_t operation, uint32_t nonce) {
  using namespace Ion::Device::USB;
  if (operation == PicoLinkSelectTool || operation == PicoLinkTakeTool) {
    if (Ion::ExamMode::get().isActive()) return 0;
    if (operation == PicoLinkSelectTool) {
      s_selectedTool = nonce <= 3 ? nonce : 0;
      return 1;
    }
    unsigned selected = s_selectedTool;
    s_selectedTool = 0;
    return selected ? 0x100u + selected : 0;
  }
  if (operation == PicoLinkReconnectStart || operation == PicoLinkReconnectPoll) {
    if (!Ion::USB::isPlugged() || Ion::ExamMode::get().isActive()) {
      s_reconnectDeadline = 0;
      return PicoReconnectUnavailable;
    }
    if (operation == PicoLinkReconnectStart) {
      if (!s_device && !picoLinkStartBackground())
        return PicoReconnectUnavailable;
      record(PicoLogRecovery);
      s_device->receivedStatus = false;
      Ion::USB::disable();
      s_usbActive = false;
      s_recovering = true;
      s_reconnectDeadline = Ion::Timing::millis() + 10000;
    }
    if (!s_reconnectDeadline || !s_device) return PicoReconnectUnavailable;
    picoLinkCall(PicoLinkPoll, 0);
    if (s_device && s_device->receivedStatus) return PicoReconnectDone;
    return Ion::Timing::millis() < s_reconnectDeadline
               ? PicoReconnectPending : PicoReconnectTimedOut;
  }
  if (operation == PicoLinkClose && s_device && s_usbActive &&
      Ion::USB::isPlugged() && !Ion::ExamMode::get().isActive() && nonce == 1) {
    s_device->clearWifi();
    s_device->wifi = false;
    s_device->mailbox = PicoMailbox();
    s_background = true;
    return PicoLinkClosed;
  }
  if (operation == PicoLinkClose || Ion::ExamMode::get().isActive()) {
    close();
    return PicoLinkClosed;
  }
  if (operation == PicoLinkLogCount) return 0x80000000u | ((s_logRevision & 0x7fffff) << 8) | s_logCount;
  if (operation == PicoLinkLogEntry)
    return nonce < s_logCount
        ? s_log[(s_logNext + kLogCapacity - 1 - nonce) % kLogCapacity] : 0;
  if (operation == PicoLinkClipboardReset) {
    s_clipboardLength = 0;
    s_clipboardReady = false;
    return 1;
  }
  if (operation == PicoLinkClipboardAppend) {
    if (nonce < 32 || nonce > 255 || s_clipboardLength >= sizeof(s_clipboard)-1) return 0;
    s_clipboard[s_clipboardLength++] = char(nonce);
    return 1;
  }
  if (operation == PicoLinkClipboardCommit) {
    s_clipboard[s_clipboardLength] = 0;
    s_clipboardReady = s_clipboardLength != 0;
    return s_clipboardReady;
  }
  if (operation == PicoLinkReadWifiIndicator) return 0x100 | picoLinkIndicator();
  if (operation == PicoLinkSharedHeader) return PICO_LINK_MAGIC;
  if (operation == PicoLinkDrawHeader) {
    picoLinkDrawSharedHeader();
    return 1;
  }
  if (operation == PicoLinkOpen) {
    if (s_background) {
      // Keep the enumerated USB device. Only the owner and foreground state change.
      s_background = false;
      s_device->wifi = false;
      s_device->clearWifi();
      s_device->mailbox = PicoMailbox();
      return PicoLinkReady;
    }
    if (s_device) return PicoLinkClosed;
    s_device = new (s_storage) PicoDevice();
  }
  if (!s_device) return PicoLinkClosed;

  const bool plugged = Ion::USB::isPlugged();
  if (plugged && !s_usbActive) {
    Ion::USB::disable();
    Ion::Timing::msleep(300);
    s_device->flushFIFOs();
    Ion::USB::clearEnumerationInterrupt();
    Ion::USB::enable();
    s_usbActive = true;
    if (!s_recovering) record(PicoLogConnect);
    s_recovering = false;
  } else if (!plugged && (s_usbActive || s_recovering)) {
    record(PicoLogDisconnect);
    s_recovering = false;
    Ion::USB::disable();
    s_device->mailbox = PicoMailbox();
    s_device->clearWifi();
    s_device->receivedStatus = false;
    s_usbActive = false;
  }
  if (s_usbActive) s_device->service();

  auto now = Ion::Timing::millis();
  if (operation == PicoLinkRecoverUnreadChat) {
    if (!s_usbActive || s_background || s_device->action != 3 ||
        s_device->chatRead) return 0;
    record(PicoLogRecovery);
    s_recovering = true;
    // Reuse the normal USB startup sequence on the next poll. Keep the
    // mailbox and generation so the relay can fetch the original request.
    Ion::USB::disable();
    s_usbActive = false;
    return 1;
  }
  if (operation == PicoWifiReset) {
    s_device->wifi = true;
    s_device->clearWifi();
    ++s_device->generation;
    return 1;
  }
  if (s_device->wifi) {
    if (operation == PicoWifiAppend && !s_device->action &&
        s_device->requestLength < sizeof(s_device->request) && nonce <= 255) {
      s_device->request[s_device->requestLength++] = nonce;
      return 1;
    }
    if (operation == PicoWifiSubmit && !s_device->action && (nonce == 1 || nonce == 2 || nonce == 3)) {
      s_device->action = nonce;
      return 1;
    }
    if (operation == PicoWifiLength) return s_device->done ? s_device->responseLength : 0;
    if (operation == PicoWifiRead && s_device->done && nonce < s_device->responseLength) {
      return s_device->response[nonce];
    }
    return 0;
  }
  if (operation == PicoLinkPing) s_device->mailbox.ping(nonce, now);
  return s_device->mailbox.state(now);
}
