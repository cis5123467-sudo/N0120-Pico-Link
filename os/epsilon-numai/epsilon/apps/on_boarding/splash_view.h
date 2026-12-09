#pragma once

#include <escher/view.h>

namespace OnBoarding {

class SplashView : public Escher::View {
 public:
  void drawRect(KDContext* ctx, KDRect rect) const override;
};

}  // namespace OnBoarding
