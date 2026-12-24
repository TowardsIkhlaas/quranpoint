#include "VerseListsActivity.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

const char* VerseListsActivity::headerTitle() const { return tr(STR_VERSE_LISTS); }

void VerseListsActivity::activateIndex(const int index) {
  nav.selected = index;
  app.clearTapFlash();
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(
      renderer, mappedInput, tr(STR_RENAME), MushafMarks::listName(static_cast<uint8_t>(index)),
      CrossPointSettings::VERSE_LIST_NAME_BYTES - 1, InputType::Text);
  if (!keyboard) {
    LOG_ERR("SET", "OOM: verse list keyboard");
    return;
  }
  startActivityForResult(std::move(keyboard), [this, index](const ActivityResult& result) {
    if (!result.isCancelled) {
      const std::string& text = std::get<KeyboardResult>(result.data).text;
      const size_t first = text.find_first_not_of(' ');
      const std::string name =
          first == std::string::npos ? "" : text.substr(first, text.find_last_not_of(' ') - first + 1);
      const bool standard = name == MushafMarks::defaultListName(static_cast<uint8_t>(index));
      snprintf(SETTINGS.verseListNames[index], CrossPointSettings::VERSE_LIST_NAME_BYTES, "%s",
               standard ? "" : name.c_str());
      SETTINGS.saveToFile();
    }
    requestUpdate();
  });
}

void VerseListsActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  for (uint8_t i = 0; i < MushafMarks::LIST_COUNT; i++) {
    rowItems[i].label = MushafMarks::listName(i);
    rowItems[i].actionValue = i;
  }
  fui::ListProps props;
  props.items = rowItems;
  props.count = MushafMarks::LIST_COUNT;
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  syncListViewport(screen, props);
  screen.list(props);
}
