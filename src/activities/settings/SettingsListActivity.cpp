#include "SettingsListActivity.h"

#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <utility>

#include "CrossPointState.h"
#include "MappedInputManager.h"
#include "OtaUpdateActivity.h"
#include "SettingsActivity.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "network/UpdateNotice.h"

namespace fui = freeink::ui;

namespace {
constexpr int16_t ICON_SIZE = 32;
// Row icons, indexed by SettingsSection.
constexpr const freeink::Icon* SECTION_ICONS[SETTINGS_SECTION_COUNT] = {
    &icon_book_open_32, &icon_settings_32, &icon_smartphone_32, &icon_library_32, &icon_pointer_32, &icon_wifi_32,
};
}  // namespace

SettingsListActivity::SettingsListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                           const SettingsSection openSection)
    : UiListActivity("SettingsList", renderer, mappedInput), pendingSection(openSection) {}

void SettingsListActivity::onEnter() {
  UiListActivity::onEnter();
  rebuildRows();
  if (pendingSection != SettingsSection::End || !updatenotice::shouldAsk()) return;
  updatenotice::markAsked();
  const std::string title = std::string("QuranPoint ") + APP_STATE.updateVersion;
  const char* const options[] = {tr(STR_NOT_NOW), tr(STR_UPDATE)};
  updatePopup.showMessage(title.c_str(), tr(STR_NEW_UPDATE), options, 2, 0, [this](const int index) {
    if (index == 1) openUpdate();
  });
  redrawPopupBackground = true;
}

void SettingsListActivity::onExit() {
  UiListActivity::onExit();
  UITheme::getInstance().reload();  // Re-apply theme in case it was changed
}

void SettingsListActivity::loop() {
  if (pendingSection != SettingsSection::End) {
    const SettingsSection section = pendingSection;
    pendingSection = SettingsSection::End;
    openSection(section);
    return;
  }
  UiListActivity::loop();
}

// Rebuilds row labels; call when entering and after a section returns (the
// UI language may have changed).
void SettingsListActivity::rebuildRows() {
  for (size_t i = 0; i < SETTINGS_SECTION_COUNT; ++i) {
    auto& item = rowItems_[i];
    item.label = I18N.get(SETTINGS_SECTION_TITLES[i]);
    item.icon = fui::bitmapFromIcon(*SECTION_ICONS[i]);
    item.actionValue = static_cast<int16_t>(i);
  }
  auto& transfer = rowItems_[SETTINGS_SECTION_COUNT];
  transfer.label = tr(STR_FILE_TRANSFER);
  transfer.icon = fui::bitmapFromIcon(icon_upload_32);
  transfer.actionValue = static_cast<int16_t>(SETTINGS_SECTION_COUNT);
  rowCount_ = static_cast<int>(SETTINGS_SECTION_COUNT) + 1;
  if (!updatenotice::available()) return;
  auto& update = rowItems_[rowCount_];
  update.label = tr(STR_UPDATE);
  update.value = APP_STATE.updateVersion.c_str();
  update.icon = fui::bitmapFromIcon(icon_download_32);
  update.actionValue = static_cast<int16_t>(rowCount_);
  rowCount_++;
}

void SettingsListActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  // Content below the GUI.drawHeader band, above the button hints.
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.items = rowItems_.data();
  props.count = static_cast<uint16_t>(rowCount_);
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  // Rows are as tall as a label plus a small second line, giving the icons air.
  const auto& theme = screen.theme();
  const int16_t textHeight = static_cast<int16_t>(screen.target().lineHeight(theme.bodyText.font) +
                                                  screen.target().lineHeight(theme.smallText.font));
  const int16_t paddingY = mappedInput.hasTouch() ? theme.listTouchRowPaddingY : theme.listRowPaddingY;
  props.rowHeight = static_cast<int16_t>(std::max<int16_t>(textHeight, ICON_SIZE) + 2 * paddingY);
  syncListViewport(screen, props);
  screen.list(props);
}

void SettingsListActivity::activateIndex(const int index) {
  // The section screen replaces this one; a lingering flash would gray an
  // unrelated element on return.
  app.clearTapFlash();
  if (index == static_cast<int>(SETTINGS_SECTION_COUNT)) {
    activityManager.goToFileTransfer();
    return;
  }
  if (index > static_cast<int>(SETTINGS_SECTION_COUNT)) {
    openUpdate();
    return;
  }
  openSection(static_cast<SettingsSection>(index));
}

void SettingsListActivity::openUpdate() {
  auto activity = makeUniqueNoThrow<OtaUpdateActivity>(renderer, mappedInput);
  if (!activity) {
    LOG_ERR("SETTINGS", "OOM: OtaUpdateActivity");
    return;
  }
  startActivityForResult(std::move(activity), [this](const ActivityResult&) { requestUpdate(); });
}

bool SettingsListActivity::handleCustomInput() {
  return updatePopup.handleInput(mappedInput, [this] { requestUpdate(); });
}

void SettingsListActivity::render(RenderLock&& lock) {
  if (std::exchange(redrawPopupBackground, false) && updatePopup.isActive()) {
    renderer.clearScreen();
    drawChrome();
    renderUi();
  }
  if (updatePopup.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}

void SettingsListActivity::openSection(const SettingsSection section) {
  nav.selected = static_cast<int>(section);
  auto activity = makeUniqueNoThrow<SettingsActivity>(renderer, mappedInput, section);
  if (!activity) {
    LOG_ERR("SETTINGS", "OOM: SettingsActivity");
    return;
  }
  startActivityForResult(std::move(activity), [this](const ActivityResult&) {
    rebuildRows();
    // A theme change inside the section must restyle this screen too.
    resetUi();
    requestUpdate();
  });
}

void SettingsListActivity::onBackButton() { onGoHome(); }

void SettingsListActivity::drawChrome() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  // Version rides in the header's trailing label slot: the footer position
  // conflicts with button hints on non-touch devices.
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 tr(STR_SETTINGS_TITLE), CROSSPOINT_VERSION);
}
