#include <assert.h>
#include <string.h>
#include <config/board.h>
#include <ion/external_apps.h>
#include <ion/reset.h>
#include <shared/drivers/flash_write_with_interruptions.h>

#include "board.h"

#ifndef EXTERNAL_APPS_API_LEVEL
#error This file expects EXTERNAL_APPS_API_LEVEL to be defined
#endif

extern "C" {
extern uint8_t _external_apps_flash_start;
extern uint8_t _external_apps_flash_end;
}

namespace Ion {
namespace ExternalApps {

constexpr static uint32_t k_magic = 0xDEC0BEBA;

// NumAI OS reserves the last ten sectors for its bundled app on N0120 Slot B.
static uint8_t* bundledNumaiAddress() {
  if (reinterpret_cast<uintptr_t>(&_external_apps_flash_start) != 0x90590000u ||
      reinterpret_cast<uintptr_t>(&_external_apps_flash_end) != 0x907f0000u) {
    return nullptr;
  }
  auto* address = reinterpret_cast<uint8_t*>(0x90750000u);
  if (*reinterpret_cast<const uint32_t*>(address) != k_magic) {
    return nullptr;
  }
  App app(address);
  const char* name = app.name();
  return name && strcmp(name, "NumAI") == 0 && app.entryPoint() ? address
                                                               : nullptr;
}

bool appAtAddress(uint8_t* address) {
  return *reinterpret_cast<uint32_t*>(address) == k_magic;
}

App::App(uint8_t* a) : m_startAddress(a) {
  assert(appAtAddress(m_startAddress));
}

bool addressWithinExternalAppsSection(const uint8_t* address) {
  return address >= &_external_apps_flash_start &&
         address < &_external_apps_flash_end;
}

uint32_t App::appInfo(AppInfo info) const {
  return reinterpret_cast<uint32_t*>(
      m_startAddress)[static_cast<uint8_t>(info)];
}

uint8_t* App::appInfoToAddress(AppInfo info) const {
  assert(info == AppInfo::NameAddress || info == AppInfo::IconAddress ||
         info == AppInfo::EntryPointAddress);
  uint8_t* address = m_startAddress + appInfo(info);
  // Check that address is in authorized memory
  return addressWithinExternalAppsSection(address) ? address : nullptr;
}

const uint32_t App::APILevel() const { return appInfo(AppInfo::APILevel); }

const char* App::name() const {
  const char* n =
      reinterpret_cast<const char*>(appInfoToAddress(AppInfo::NameAddress));
  if (n == nullptr) {
    return nullptr;
  }
  // Check that all name is within authorized memory
  const char* c = n;
  while (*c != 0) {
    if (!addressWithinExternalAppsSection(
            reinterpret_cast<const uint8_t*>(c++))) {
      return nullptr;
    }
  }
  return n;
}

uint32_t App::iconSize() const {
  uint32_t size = appInfo(AppInfo::IconSize);
  const uint8_t* data = iconData();
  if (data == nullptr || !addressWithinExternalAppsSection(data + size - 1)) {
    return 0;
  }
  return size;
}

const uint8_t* App::iconData() const {
  // TODO: Add check on decompression?
  return reinterpret_cast<const uint8_t*>(
      appInfoToAddress(AppInfo::IconAddress));
}

void* App::entryPoint() const {
  if (APILevel() != EXTERNAL_APPS_API_LEVEL) {
    return nullptr;
  }
  /* As stated in ARM Cortex guide generic user guide: Bit[0] of any address
   * you write to the PC with a BX, BLX, LDM, LDR, or POP instruction must be
   * 1 for correct execution, because this bit indicates the required
   * instruction set, and the Cortex-M7 processor only supports Thumb
   * instructions.
   */
  uint8_t* address = appInfoToAddress(AppInfo::EntryPointAddress);
  return address ? reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(address) | 1)
                 : nullptr;
}

static const char* validatedNumaiVersion(const char* text, const char* end) {
  if (text >= end || *text < '0' || *text > '9') {
    return nullptr;
  }
  for (int i = 0; i < 32 && text + i < end; i++) {
    char c = text[i];
    if (c == 0) {
      return i >= 5 ? text : nullptr;
    }
    if (!((c >= '0' && c <= '9') || c == '.' || c == '-' || (c >= 'a' && c <= 'z'))) {
      return nullptr;
    }
  }
  return nullptr;
}

const char* App::numaiVersion() const {
  uint32_t size = appInfo(AppInfo::AppSize);
  if (size < k_minAppSize || size > static_cast<uint32_t>(&_external_apps_flash_end - m_startAddress)) {
    return nullptr;
  }
  const char* start = reinterpret_cast<const char*>(m_startAddress);
  const char* end = start + size;
  const char* label = name();
  constexpr char metadata[] = "NumAI\0NAIVER1:";
  if (label && label >= start && label < end &&
      end - label >= sizeof(metadata) &&
      memcmp(label, metadata, sizeof(metadata) - 1) == 0) {
    return validatedNumaiVersion(label + sizeof(metadata) - 1, end);
  }
  // Older releases embed the version in their About text.
  constexpr char legacy[] = "NumAI ";
  for (const char* p = start; end - p >= sizeof(legacy); p++) {
    if (*p == 'N' && memcmp(p, legacy, sizeof(legacy) - 1) == 0) {
      if (const char* version = validatedNumaiVersion(p + sizeof(legacy) - 1, end)) {
        return version;
      }
    }
  }
  return nullptr;
}

void App::eraseMagicCode() {
  assert(appAtAddress(m_startAddress));
  uint8_t value = 0x00;
  Ion::Device::Flash::WriteMemoryWithInterruptions(
      m_startAddress, reinterpret_cast<uint8_t*>(&value), sizeof(value), true);
}

uint8_t* nextSectorAlignedAddress(uint8_t* address) {
  // Trick to return address if it was already aligned
  address -= 1;
  // Find previous aligned address
  address = reinterpret_cast<uint8_t*>(
      reinterpret_cast<uint32_t>(address) &
      ~(Ion::Device::Board::Config::ExternalAppsSectorUnit - 1));
  address += Ion::Device::Board::Config::ExternalAppsSectorUnit;
  return address;
}

AppIterator& AppIterator::operator++() {
  uint8_t* bundled = bundledNumaiAddress();
  if (m_currentAddress == bundled) {
    m_currentAddress = nullptr;
    return *this;
  }
  uint32_t sizeOfCurrentApp =
      *reinterpret_cast<uint32_t*>(m_currentAddress + 6 * sizeof(uint32_t));
  m_currentAddress += sizeOfCurrentApp;
  // Find the next address aligned on external apps sector size
  m_currentAddress = nextSectorAlignedAddress(m_currentAddress);
  if (m_currentAddress < &_external_apps_flash_start ||
      m_currentAddress + App::k_minAppSize > &_external_apps_flash_end ||
      !appAtAddress(m_currentAddress)) {
    m_currentAddress = bundled;
  }
  return *this;
}

bool hideExternalApps(bool isExamModeActive) { return isExamModeActive; }

AppIterator Apps::begin() const {
  uint8_t* storageStart = &_external_apps_flash_start;
  assert(nextSectorAlignedAddress(storageStart) == storageStart);
  if (m_isExamModeActive) {
    return end();
  }
  return AppIterator(appAtAddress(storageStart) ? storageStart
                                                : bundledNumaiAddress());
}

int numberOfApps(bool isExamModeActive) {
  int counter = 0;
  for (App a : Apps(isExamModeActive)) {
    assert(!hideExternalApps(isExamModeActive));
    (void)a;
    counter++;
  }
  return counter;
}

void deleteApps(bool isExamModeActive, bool keepAfterCrash) {
  if (keepAfterCrash &&
      Ion::Reset::lastResetType() == Ion::Reset::ResetType::Software) {
    /* Keep external apps after a software crash.
     * A voluntary software reset (from the settings menu) calls with
     * keepAfterCrash = false. */
    return;
  }
  for (App a : Apps(isExamModeActive)) {
    assert(!hideExternalApps(isExamModeActive));
    // The installer places NumAI first. Preserve its tile at startup only.
    const char* name = keepAfterCrash ? a.name() : nullptr;
    if (name && strcmp(name, "NumAI") == 0 && a.entryPoint()) {
      continue;
    }
    a.eraseMagicCode();
  }
}

bool allowThirdParty() { return true; }

void updateClearanceLevel(bool isExamModeActive) {
  if (numberOfApps(isExamModeActive) > 0) {
    Device::Board::updateClearanceLevelForExternalApps();  // Display pop-up
  }
}

}  // namespace ExternalApps
}  // namespace Ion
