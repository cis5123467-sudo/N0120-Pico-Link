#include "title_bar_view.h"

#include <escher/theme/color_picker.h>
#include <escher/theme/salty_palette.h>
#include <ion/events.h>
#include <omg/unreachable.h>
#include <poincare/print.h>

#include <array>

#include "exam_mode_manager.h"
#include "global_preferences.h"

extern "C" {
#include <assert.h>
}

using namespace Poincare;
using namespace Escher;

TitleBarView::TitleBarView()
    : View(),
      m_titleView(I18n::Message::Default, k_glyphsFormat),
      m_preferenceView(k_glyphsFormat),
      m_examModeTextView(I18n::Message::Default, k_glyphsFormat) {
  m_preferenceView.setAlignment(KDGlyph::k_alignRight, KDGlyph::k_alignCenter);
}

static constexpr uint8_t k_examMask[ExamIconView::k_height][ExamIconView::k_width] = {
  {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x17,0x71,0xCD,0xCE,0x71,0x17,0x00,0x00,0x00,0x00,0x00},
  {0x00,0x00,0x00,0x00,0x05,0x4F,0xB0,0xFA,0xFF,0xFF,0xFF,0xFF,0xFA,0xB0,0x4F,0x05,0x00,0x00},
  {0x00,0x00,0x2D,0x8E,0xE8,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xE8,0x8E,0x2D},
  {0x00,0x08,0x36,0x8E,0xE8,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xE8,0x8E,0x32},
  {0x00,0x6D,0xDB,0x49,0x05,0x4F,0xB0,0xFA,0xFF,0xFF,0xFF,0xFF,0xFA,0xB0,0x50,0x05,0x00,0x00},
  {0x03,0xDB,0xFF,0xB4,0x00,0xBC,0x39,0x17,0x71,0xD2,0xD2,0x71,0x17,0x04,0x7F,0x00,0x00,0x00},
  {0x4F,0xF6,0xF7,0x24,0x00,0x94,0xFF,0xC4,0x61,0x1F,0x03,0x24,0x74,0xD8,0x95,0x00,0x00,0x00},
  {0x1C,0x1A,0x86,0x00,0x00,0x01,0x8F,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x94,0x01,0x00,0x00,0x00},
  {0x00,0x00,0x06,0x00,0x00,0x00,0x00,0x40,0xB6,0xF0,0xF1,0xBA,0x48,0x00,0x00,0x00,0x00,0x00},
};

void ExamIconView::drawRect(KDContext* ctx, KDRect rect) const {
  ctx->fillRect(bounds(), ColorPicker::Resolve(ThemeComponent::TextWhite));
  KDColor buffer[k_width * k_height];
  ctx->blendRectWithMask(bounds(),
                         ColorPicker::Resolve(ThemeComponent::TitleBar),
                         &k_examMask[0][0], buffer);
}

void TitleBarView::drawRect(KDContext* ctx, KDRect rect) const {
  /* The kernel draws its spinner over this bar while a computation runs.
   * Redrawing the bar is what happens on boot, on a Salty theme change and on
   * a light/dark switch, so this keeps the spinner in the colors of the active
   * theme. Cheap: nothing is sent unless the colors changed, and it does
   * nothing on the official kernel. */
  Ion::Events::setSpinnerColors(
      ColorPicker::Resolve(k_backgroundColor),
      ColorPicker::Resolve(ThemeComponent::TextWhite));
  /* As we cheated to layout the title view, we have to fill a very thin
   * rectangle at the top with the background color. */
  ctx->fillRect(KDRect(0, 0, bounds().width(), k_verticalShift),
                ColorPicker::Resolve(k_backgroundColor));
}

void TitleBarView::setTitle(I18n::Message title) {
  m_titleView.setMessage(title);
}

bool TitleBarView::setChargeState(Ion::Battery::Charge chargeState) {
  return m_batteryView.setChargeState(chargeState);
}

bool TitleBarView::setIsCharging(bool isCharging) {
  return m_batteryView.setIsCharging(isCharging);
}

bool TitleBarView::setIsPlugged(bool isPlugged) {
  return m_batteryView.setIsPlugged(isPlugged);
}

bool TitleBarView::setShiftAlphaLockStatus(
    Ion::Events::ShiftAlphaStatus status) {
  return m_shiftAlphaLockView.setStatus(status);
}

void TitleBarView::updateBatteryAnimation() {
  m_batteryView.updateBatteryAnimation();
}

void WifiIconView::setStatus(unsigned status) {
  if (status != m_status) {
    m_status = status;
    markWholeFrameAsDirty();
  }
}

void WifiIconView::drawRect(KDContext* ctx, KDRect rect) const {
  ctx->fillRect(rect, ColorPicker::Resolve(ThemeComponent::TitleBar));
  constexpr const char* pixels[Height] = {
      "....######....", "..##......##..", ".#..........#.",
      ".....####.....", "...##....##...", "......##......",
      ".....#..#.....", "..............", "......##......",
      "......##......"};
  constexpr const char* usb[Height] = {
      "..........##..", ".........#.#..", "......#####...",
      "....##...#....", "....#...##....", ".....###......",
      "...##.#.......", "..#..#........", ".#............",
      ".............."};
  auto ink = m_status == 0 ? KDColor::RGB24(0xffde9b)
                           : ColorPicker::Resolve(ThemeComponent::TextWhite);
  for (int y = 0; y < Height; y++) {
    for (int x = 0; x < Width; x++) {
      const char* row = m_status == UsbUnplugged ? usb[y] : pixels[y];
      const bool slash = m_status == 1 ? x == y + 2
                         : m_status == UsbUnplugged && x == y + 2;
      if (row[x] == '#' || slash) {
        ctx->fillRect(KDRect(x, y, 1, 1), ink);
      }
    }
  }
}

int TitleBarView::numberOfSubviews() const { return 8; }

View* TitleBarView::subviewAtIndex(int index) {
  View* views[] = {&m_titleView,          &m_preferenceView,
                   &m_examModeIconView,   &m_examModeTextView,
                   &m_shiftAlphaLockView, &m_batteryView,
                   &m_separatorView,     &m_wifiIconView};
  assert(0 <= index && index < static_cast<int>(std::size(views)));
  return views[index];
}

void TitleBarView::layoutSubviews(bool force) {
  setChildFrame(&m_titleView,
                KDRect(0, k_verticalShift, bounds().width(),
                       bounds().height() - k_verticalShift),
                force);
  setChildFrame(&m_preferenceView,
                KDRect(Metric::TitleBarExternHorizontalMargin, 0,
                       m_preferenceView.minimalSizeForOptimalDisplay().width(),
                       bounds().height()),
                force);
  KDSize batterySize = m_batteryView.minimalSizeForOptimalDisplay();
  setChildFrame(
      &m_batteryView,
      KDRect(bounds().width() - batterySize.width() -
                 Metric::TitleBarExternHorizontalMargin,
             (bounds().height() - batterySize.height()) / 2, batterySize),
      force);
  if (ExamModeManager::ExamMode().isActive()) {
    setChildFrame(
        &m_examModeIconView,
        KDRect(k_examIconMargin, (bounds().height() - ExamIconView::k_height) / 2,
               ExamIconView::k_width, ExamIconView::k_height),
        force);
    if (ExamModeManager::ExamMode().ruleset() != ExamMode::Ruleset::Standard) { // TODO: fix examModeTextView overlap preferenceText with non standard exam mode
      setChildFrame(&m_examModeTextView,
                    KDRect(k_examIconMargin - k_examTextWidth, k_verticalShift,
                          k_examTextWidth, bounds().height() - k_verticalShift),
                    force);
    }
    I18n::Message examModeMessage;
    switch (ExamModeManager::ExamMode().ruleset()) {
      case ExamMode::Ruleset::English:
        examModeMessage = I18n::Message::ExamModeTitleBarUK;
        break;
      case ExamMode::Ruleset::Dutch:
        examModeMessage = I18n::Message::ExamModeTitleBarNL;
        break;
      case ExamMode::Ruleset::Portuguese:
        examModeMessage = I18n::Message::ExamModeTitleBarPT;
        break;
      case ExamMode::Ruleset::IBTest:
        examModeMessage = I18n::Message::ExamModeTitleBarIB;
        break;
      case ExamMode::Ruleset::STAAR:
        examModeMessage = I18n::Message::ExamModeTitleBarSTAAR;
        break;
      case ExamMode::Ruleset::Pennsylvania:
        examModeMessage = I18n::Message::ExamModeTitleBarPennsylvania;
        break;
      case ExamMode::Ruleset::SouthCarolina:
        examModeMessage = I18n::Message::ExamModeTitleBarSouthCarolina;
        break;
      case ExamMode::Ruleset::NorthCarolina:
        examModeMessage = I18n::Message::ExamModeTitleBarNorthCarolina;
        break;
      case ExamMode::Ruleset::SAT:
        examModeMessage = I18n::Message::ExamModeTitleBarSAT;
        break;
      default:
        examModeMessage = I18n::Message::Default;
    }
    m_examModeTextView.setMessage(examModeMessage);
  } else {
    setChildFrame(&m_examModeIconView, KDRectZero, force);
    m_examModeTextView.setMessage(I18n::Message::Default);
  }
  const bool showWifi = !ExamModeManager::ExamMode().isActive() &&
                        (m_wifiIconView.usbUnplugged() ||
                         GlobalPreferences::SharedGlobalPreferences()->showWifiStatus());
  const KDCoordinate wifiMargin = showWifi ? WifiIconView::Width + 4 : 0;
  setChildFrame(&m_wifiIconView,
                showWifi ? KDRect(bounds().width() - batterySize.width() -
                                      Metric::TitleBarExternHorizontalMargin - wifiMargin,
                                  (bounds().height() - WifiIconView::Height) / 2,
                                  WifiIconView::Width, WifiIconView::Height)
                         : KDRectZero,
                force);
  KDSize shiftAlphaLockSize =
      m_shiftAlphaLockView.minimalSizeForOptimalDisplay();
  setChildFrame(&m_shiftAlphaLockView,
                KDRect(bounds().width() - batterySize.width() -
                           Metric::TitleBarExternHorizontalMargin -
                           k_alphaRightMargin - wifiMargin - shiftAlphaLockSize.width(),
                       (bounds().height() - shiftAlphaLockSize.height()) / 2,
                       shiftAlphaLockSize),
                force);
  setChildFrame(&m_separatorView,
                KDRect(0, bounds().height() - Metric::CellSeparatorThickness,
                       bounds().width(), Metric::CellSeparatorThickness),
                force);
}

void TitleBarView::refreshPreferences() {
  char buffer[k_preferenceTextSize];
  // Display Sci/ or Eng/ if the print float mode is not decimal
  const Preferences::PrintFloatMode printFloatMode =
      SharedGlobalPrefs().displayMode();
  I18n::Message floatModeMessage =
      printFloatMode == Preferences::PrintFloatMode::Decimal
          ? I18n::Message::Default
          : (printFloatMode == Preferences::PrintFloatMode::Scientific
                 ? I18n::Message::Sci
                 : I18n::Message::Eng);
  // Display the angle unit
  const AngleUnit angleUnit = SharedGlobalPrefs().angleUnit();
  I18n::Message angleMessage;
  switch (angleUnit) {
    case AngleUnit::Degree:
      angleMessage = I18n::Message::Deg;
      break;
    case AngleUnit::None:
      OMG_UNREACHABLE;
      [[fallthrough]];
    case AngleUnit::Radian:
      angleMessage = I18n::Message::Rad;
      break;
    case AngleUnit::Gradian:
      angleMessage = I18n::Message::Gon;
      break;
  }
  Poincare::Print::CustomPrintf(buffer, k_preferenceTextSize, "%s%s",
                                I18n::translate(floatModeMessage),
                                I18n::translate(angleMessage));
  m_preferenceView.setText(buffer);
  // Layout the exam mode icon if needed
  layoutSubviews();
}

void TitleBarView::reload() {
  refreshPreferences();
  markWholeFrameAsDirty();
}
