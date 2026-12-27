#include "CityPickerActivity.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <cstring>

#include "ClockSyncActivity.h"
#include "MappedInputManager.h"
#include "activities/setup/SetupActivity.h"
#include "components/UITheme.h"
#include "util/SalahCities.h"
#include "util/SalahTimes.h"

namespace fui = freeink::ui;

CityPickerActivity::CityPickerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("CityPicker", renderer, mappedInput) {}

void CityPickerActivity::onEnter() {
  UiListActivity::onEnter();
  show(Countries, 0);
}

void CityPickerActivity::show(const Level next, const int selected) {
  RenderLock lock(*this);
  level = next;
  rowItems_.clear();
  if (level == Countries) {
    const size_t count = salah::countryCount();
    rowItems_.resize(count);
    for (size_t i = 0; i < count; i++) rowItems_[i].label = salah::countries()[i].name;
  } else if (level == Regions) {
    const salah::Country& entry = salah::countries()[country];
    rowItems_.resize(entry.regionCount);
    for (size_t i = 0; i < entry.regionCount; i++) rowItems_[i].label = salah::regions()[entry.firstRegion + i].name;
  } else {
    const salah::Region& entry = salah::regions()[region];
    rowItems_.resize(entry.count);
    const char* name = salah::placeNames() + entry.names;
    for (size_t i = 0; i < entry.count; i++) {
      rowItems_[i].label = name;
      name += strlen(name) + 1;
    }
  }
  for (size_t i = 0; i < rowItems_.size(); i++) rowItems_[i].actionValue = static_cast<int16_t>(i);
  nav.reset(selected);
  requestUpdate();
}

int CityPickerActivity::listCount() const { return static_cast<int>(rowItems_.size()); }

const char* CityPickerActivity::headerTitle() const {
  if (level == Countries) return tr(STR_COUNTRY);
  if (level == Regions) return salah::countries()[country].name;
  const char* name = salah::regions()[region].name;
  return name[0] != '\0' ? name : salah::countries()[country].name;
}

void CityPickerActivity::onBackButton() {
  if (level == Places && salah::countries()[country].regionCount > 1) {
    show(Regions, region - salah::countries()[country].firstRegion);
  } else if (level != Countries) {
    show(Countries, country);
  } else {
    finish();
  }
}

void CityPickerActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  if (level == Countries) {
    country = static_cast<uint16_t>(index);
    const salah::Country& entry = salah::countries()[country];
    if (entry.regionCount > 1) {
      show(Regions, 0);
    } else {
      region = entry.firstRegion;
      show(Places, 0);
    }
    return;
  }
  if (level == Regions) {
    region = static_cast<uint16_t>(salah::countries()[country].firstRegion + index);
    show(Places, 0);
    return;
  }
  salah::Store store;
  store.load();
  salah::selectPlace(store, country, salah::regions()[region].firstPlace + index, rowItems_[index].label);
  SetupActivity::cityChosen();
  app.clearTapFlash();
  if (!halClock.isAvailable()) {
    finish();
    return;
  }
  auto sync = makeUniqueNoThrow<ClockSyncActivity>(renderer, mappedInput);
  if (!sync) {
    LOG_ERR("CITY", "OOM: ClockSyncActivity");
    finish();
    return;
  }
  {
    RenderLock lock(*this);
    std::vector<fui::ListItem>().swap(rowItems_);
  }
  startActivityForResult(std::move(sync), [this](const ActivityResult&) { finish(); });
}

void CityPickerActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.items = rowItems_.data();
  props.count = static_cast<uint16_t>(rowItems_.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 1;
  syncListViewport(screen, props);
  screen.list(props);
}
