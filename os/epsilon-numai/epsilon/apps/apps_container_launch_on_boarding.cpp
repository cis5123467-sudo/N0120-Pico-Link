#include "apps_container.h"
#include "on_boarding/numai_first_launch.h"

#ifdef PLATFORM_DEVICE
namespace OnBoarding {
alignas(4) const uint32_t numaiOnboardingMarker
    __attribute__((section(".rodata.numai_onboarding"))) = UINT32_MAX;
}
#endif

Escher::App::Snapshot* AppsContainer::initialAppSnapshot() {
#if EPSILON_GETOPT
  if (m_initialAppSnapshot != nullptr) {
    return m_initialAppSnapshot;
  }
#endif
  return OnBoarding::firstLaunch() ? onBoardingAppSnapshot() : homeAppSnapshot();
}
