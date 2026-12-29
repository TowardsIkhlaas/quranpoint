#include "BootActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include "activities/reader/ReaderUtils.h"
#include "components/HomeArt.h"
#include "components/MushafIcons.h"
#include "fontIds.h"

void BootActivity::onEnter() {
  Activity::onEnter();
  ReaderUtils::applyOrientation(renderer, SETTINGS.orientation);

  const auto pageHeight = renderer.getScreenHeight();

  renderer.clearScreen();
  const homeart::Rect field = homeart::cover(renderer);
  const int cx = field.x + field.w / 2;
  const int cy = field.y + field.h / 2;
  homeart::medallion(renderer, cx, cy);
  mushaficons::drawRihl(renderer, cx, cy - 26);
  renderer.drawCenteredText(UI_10_FONT_ID, cy + 44, tr(STR_CROSSPOINT), true, EpdFontFamily::BOLD);
  renderer.drawCenteredText(SMALL_FONT_ID, cy + 69, tr(STR_BOOTING));
  if (pageHeight - 21 >= field.y + field.h + homeart::BAND_SIZE) {
    renderer.drawCenteredText(SMALL_FONT_ID, pageHeight - 21, CROSSPOINT_VERSION);
  }
  renderer.displayBuffer();
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
}
