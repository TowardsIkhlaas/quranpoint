#pragma once

#include <GfxRenderer.h>

#include "activities/UiListActivity.h"
#include "activities/reader/MushafMarks.h"

class MappedInputManager;

class VerseListsActivity final : public UiListActivity {
 public:
  explicit VerseListsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : UiListActivity("VerseLists", renderer, mappedInput) {}

 private:
  int listCount() const override { return MushafMarks::LIST_COUNT; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override;

  freeink::ui::ListItem rowItems[MushafMarks::LIST_COUNT]{};
};
