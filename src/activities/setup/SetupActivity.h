#pragma once

#include <I18n.h>

#include <string>

#include "activities/UiListActivity.h"

class SetupActivity final : public UiListActivity {
 public:
  explicit SetupActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  static void begin();
  static void restart();
  static bool pending();
  static void cityChosen();

  void onEnter() override;

 private:
  static constexpr int LANGUAGES = sizeof(SORTED_LANGUAGE_INDICES) / sizeof(SORTED_LANGUAGE_INDICES[0]);
  static constexpr int MAX_ROWS = LANGUAGES > 3 ? LANGUAGES : 3;

  int listCount() const override { return rows; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override;
  const char* headerTitle() const override;
  void drawChrome() override;
  void drawFooter() override;

  void show();
  void showStep();
  void goTo(uint8_t next);
  void chooseCity();

  freeink::ui::ListItem rowItems[MAX_ROWS]{};
  std::string cityName;
  const char* hintText = nullptr;
  int rows = 0;
};
