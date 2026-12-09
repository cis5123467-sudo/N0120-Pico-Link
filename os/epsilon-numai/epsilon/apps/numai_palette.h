#pragma once

#include <escher/theme/color_picker.h>

#include <array>

namespace NumaiPalette {

using Component = Escher::ThemeComponent;

#if PLATFORM_DEVICE
extern "C" char _external_apps_RAM_end;
extern "C" char _external_apps_RAM_start;
#endif

// Share the palette in the app's unused heap before its startup allocation.
inline void Prepare() {
#if PLATFORM_DEVICE
  uintptr_t end = reinterpret_cast<uintptr_t>(&_external_apps_RAM_end);
  uintptr_t start = reinterpret_cast<uintptr_t>(&_external_apps_RAM_start);
  if (end != 0x24037000u || start > end - 64) return;
  auto* launch = reinterpret_cast<volatile uint16_t*>(end - 64);
  constexpr Component colors[] = {
      Component::DefaultBackground, Component::TextDefault,
      Component::TextGrayDark, Component::WallScreen,
      Component::BorderGrayMiddle, Component::TitleBar,
      Component::SurfaceSelect, Component::ExpressionRequiredPlaceholder,
      Component::CellOdd, Component::InactiveTabSelected,
      Component::BackgroundBoxTitle, Component::Curve,
      Component::TextWhite, Component::TextWhite};
  launch[0] = 0;
  for (size_t i = 0; i < std::size(colors); i++) {
    launch[3+i] = Escher::ColorPicker::Resolve(colors[i]);
  }
  launch[2] = 2 * std::size(colors);
  launch[1] = 0x4932;
  launch[0] = 0x4e41;
#endif
}

}  // namespace NumaiPalette
