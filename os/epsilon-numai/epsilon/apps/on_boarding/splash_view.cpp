#include "splash_view.h"

#include <kandinsky/context.h>

namespace OnBoarding {

void SplashView::drawRect(KDContext* ctx, KDRect rect) const {
  ctx->fillRect(bounds(), KDWhite);
  constexpr char title[] = "N0120 Pico Link";
  constexpr auto font = KDFont::Size::Large;
  KDSize size = KDFont::Font(font)->stringSize(title);
  KDCoordinate left = (bounds().width() - size.width()) / 2;
  KDCoordinate top = (bounds().height() - size.height()) / 2;
  ctx->drawString(title, KDPoint(left, top),
                  {.glyphColor = KDBlack, .backgroundColor = KDWhite, .font = font});
  ctx->fillRect(KDRect(left, top + size.height() + 6, size.width(), 3),
                KDColor::RGB24(0xFFB42A));
}

}  // namespace OnBoarding
