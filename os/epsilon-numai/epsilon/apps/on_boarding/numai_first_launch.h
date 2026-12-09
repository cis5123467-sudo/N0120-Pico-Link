#pragma once

#include <stdint.h>

#ifdef PLATFORM_DEVICE
#include "../../../shared/ion/src/device/shared/drivers/flash_write_with_interruptions.h"
#endif

namespace OnBoarding {

#ifdef PLATFORM_DEVICE
// Reserve a word in this userland image. Completing onboarding only clears
// bits in that word. Installing a new image resets it without touching settings.
extern const uint32_t numaiOnboardingMarker;

inline bool firstLaunch() {
  return *static_cast<const volatile uint32_t*>(&numaiOnboardingMarker) != 0;
}
inline void finishFirstLaunch() {
  uint32_t completed = 0;
  Ion::Device::Flash::WriteMemoryWithInterruptions(
      reinterpret_cast<uint8_t*>(const_cast<uint32_t*>(&numaiOnboardingMarker)),
      reinterpret_cast<const uint8_t*>(&completed), sizeof(completed), true);
}
#else
inline bool firstLaunch() { return true; }
inline void finishFirstLaunch() {}
#endif

}  // namespace OnBoarding
