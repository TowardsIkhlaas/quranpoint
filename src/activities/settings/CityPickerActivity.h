#pragma once
#include <vector>

#include "activities/UiListActivity.h"

class CityPickerActivity final : public UiListActivity {
 public:
  explicit CityPickerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, bool fromHome = false);

  void onEnter() override;

 private:
  enum Level : uint8_t { Countries, Regions, Places };

  int listCount() const override;
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override;
  const char* headerTitle() const override;
  void show(Level next, int selected);

  std::vector<freeink::ui::ListItem> rowItems_;
  Level level = Countries;
  uint16_t country = 0;
  uint16_t region = 0;
  bool fromHome;
};
