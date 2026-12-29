#include "SetupActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "activities/reader/MushafMarks.h"
#include "activities/settings/CityPickerActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/MushafSet.h"
#include "util/SalahTimes.h"

namespace fui = freeink::ui;

namespace {
constexpr uint8_t LAYOUTS[] = {CrossPointSettings::PORTRAIT, CrossPointSettings::LANDSCAPE_CCW,
                               CrossPointSettings::LANDSCAPE_CW};
constexpr int HINT_LINES = 2;

void saveStep(const uint8_t step) {
  SETTINGS.setupStep = step;
  SETTINGS.saveToFile();
}
}  // namespace

SetupActivity::SetupActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("Setup", renderer, mappedInput) {}

void SetupActivity::begin() {
  if (SETTINGS.setupStep != CrossPointSettings::SETUP_UNKNOWN) return;
  const bool used = MushafState::saved() || salah::Store::saved();
  SETTINGS.setupStep = used ? CrossPointSettings::SETUP_DONE : CrossPointSettings::SETUP_LANGUAGE;
}

void SetupActivity::restart() { saveStep(CrossPointSettings::SETUP_LANGUAGE); }

bool SetupActivity::pending() {
  if (SETTINGS.setupStep == CrossPointSettings::SETUP_MUSHAF && mushafset::check() == mushafset::Status::Ready) {
    saveStep(CrossPointSettings::SETUP_DONE);
  }
  return SETTINGS.setupStep < CrossPointSettings::SETUP_STEPS;
}

void SetupActivity::cityChosen() {
  if (SETTINGS.setupStep == CrossPointSettings::SETUP_CITY) saveStep(CrossPointSettings::SETUP_MUSHAF);
}

void SetupActivity::onEnter() {
  UiListActivity::onEnter();
  show();
}

void SetupActivity::goTo(const uint8_t next) {
  app.clearTapFlash();
  {
    RenderLock lock(*this);
    saveStep(next);
    if (pending()) {
      showStep();
      return;
    }
  }
  finish();
}

void SetupActivity::show() {
  RenderLock lock(*this);
  showStep();
}

void SetupActivity::showStep() {
  int selected = 0;
  for (auto& item : rowItems) item = {};
  hintText = nullptr;
  switch (SETTINGS.setupStep) {
    case CrossPointSettings::SETUP_LANGUAGE:
      rows = LANGUAGES;
      for (int i = 0; i < rows; i++) {
        rowItems[i].label = I18N.getLanguageName(static_cast<Language>(SORTED_LANGUAGE_INDICES[i]));
        if (SORTED_LANGUAGE_INDICES[i] == static_cast<uint8_t>(I18N.getLanguage())) selected = i;
      }
      break;
    case CrossPointSettings::SETUP_LAYOUT:
      rows = 3;
      rowItems[0].label = tr(STR_PORTRAIT);
      rowItems[1].label = tr(STR_LANDSCAPE);
      rowItems[2].label = tr(STR_LANDSCAPE_INVERTED);
      for (int i = 0; i < rows; i++) {
        if (LAYOUTS[i] == SETTINGS.orientation) selected = i;
      }
      break;
    case CrossPointSettings::SETUP_CITY: {
      salah::Store store;
      store.load();
      cityName = store.cityName;
      rows = 2;
      rowItems[0].label = tr(STR_CHOOSE_CITY);
      if (store.hasCity()) rowItems[0].value = cityName.c_str();
      rowItems[1].label = store.hasCity() ? tr(STR_CONTINUE) : tr(STR_SKIP);
      selected = store.hasCity() ? 1 : 0;
      hintText = tr(STR_SETUP_CITY_HINT);
      break;
    }
    default: {
      const auto status = mushafset::check();
      rows = 3;
      rowItems[0].label = tr(STR_GET_MUSHAF);
      rowItems[1].label = tr(STR_FILE_TRANSFER);
      rowItems[2].label = tr(STR_SKIP);
      hintText = status == mushafset::Status::Incomplete    ? tr(STR_SETUP_MUSHAF_INCOMPLETE)
                 : status == mushafset::Status::Mixed       ? tr(STR_SETUP_MUSHAF_MIXED)
                 : status == mushafset::Status::OtherScreen ? tr(STR_MUSHAF_OTHER_SCREEN)
                                                            : tr(STR_SETUP_MUSHAF_HINT);
      break;
    }
  }
  for (int i = 0; i < rows; i++) rowItems[i].actionValue = static_cast<int16_t>(i);
  nav.reset(selected);
  requestUpdate();
}

void SetupActivity::chooseCity() {
  auto picker = makeUniqueNoThrow<CityPickerActivity>(renderer, mappedInput);
  if (!picker) {
    LOG_ERR("SETUP", "OOM: CityPickerActivity");
    return;
  }
  startActivityForResult(std::move(picker), [this](const ActivityResult&) {
    if (pending()) {
      show();
    } else {
      finish();
    }
  });
}

void SetupActivity::activateIndex(const int index) {
  if (index < 0 || index >= rows) return;
  switch (SETTINGS.setupStep) {
    case CrossPointSettings::SETUP_LANGUAGE: {
      {
        RenderLock lock(*this);
        I18N.setLanguage(static_cast<Language>(SORTED_LANGUAGE_INDICES[index]));
        SETTINGS.language = SORTED_LANGUAGE_INDICES[index];
      }
      goTo(CrossPointSettings::SETUP_LAYOUT);
      return;
    }
    case CrossPointSettings::SETUP_LAYOUT: {
      {
        RenderLock lock(*this);
        SETTINGS.orientation = LAYOUTS[index];
      }
      goTo(CrossPointSettings::SETUP_CITY);
      return;
    }
    case CrossPointSettings::SETUP_CITY:
      if (index == 0) {
        app.clearTapFlash();
        chooseCity();
      } else {
        goTo(CrossPointSettings::SETUP_MUSHAF);
      }
      return;
    default:
      app.clearTapFlash();
      if (index == 0) {
        activityManager.goToGetBooks();
      } else if (index == 1) {
        activityManager.goToFileTransfer();
      } else {
        goTo(CrossPointSettings::SETUP_DONE);
      }
      return;
  }
}

void SetupActivity::onBackButton() {
  if (SETTINGS.setupStep > CrossPointSettings::SETUP_LANGUAGE) goTo(SETTINGS.setupStep - 1);
}

const char* SetupActivity::headerTitle() const {
  switch (SETTINGS.setupStep) {
    case CrossPointSettings::SETUP_LANGUAGE:
      return tr(STR_LANGUAGE);
    case CrossPointSettings::SETUP_LAYOUT:
      return tr(STR_SCREEN_LAYOUT);
    case CrossPointSettings::SETUP_CITY:
      return tr(STR_CITY);
    default:
      return tr(STR_MUSHAF);
  }
}

void SetupActivity::drawChrome() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  char step[8];
  snprintf(step, sizeof(step), "%u/%u", static_cast<unsigned>(SETTINGS.setupStep + 1),
           static_cast<unsigned>(CrossPointSettings::SETUP_STEPS));
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight}, headerTitle(),
                 step, SETTINGS.setupStep > CrossPointSettings::SETUP_LANGUAGE);
  if (!hintText) return;
  int y = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
  const int width = renderer.getScreenWidth() - metrics.contentSidePadding * 2;
  for (const auto& line : renderer.wrappedText(UI_10_FONT_ID, hintText, width, HINT_LINES)) {
    renderer.drawText(UI_10_FONT_ID, metrics.contentSidePadding, y, line.c_str());
    y += renderer.getLineHeight(UI_10_FONT_ID);
  }
}

void SetupActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  const int hintHeight = hintText ? HINT_LINES * renderer.getLineHeight(UI_10_FONT_ID) + metrics.verticalSpacing : 0;
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing + hintHeight));

  fui::ListProps props;
  props.items = rowItems;
  props.count = static_cast<uint16_t>(rows);
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  props.valueInset = 8;
  syncListViewport(screen, props);
  screen.list(props);
}

void SetupActivity::drawFooter() {
  const bool first = SETTINGS.setupStep == CrossPointSettings::SETUP_LANGUAGE;
  const auto labels =
      mappedInput.mapLabels(first ? "" : tr(STR_BACK), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}
