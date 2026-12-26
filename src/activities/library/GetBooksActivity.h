#pragma once

#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"
#include "network/BookLibrary.h"

class GetBooksActivity final : public UiListActivity {
 public:
  explicit GetBooksActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return state == State::Loading || state == State::Working; }

 private:
  enum class State : uint8_t { Wifi, Loading, List, Working, Done, Failed };

  int listCount() const override { return static_cast<int>(library.getBooks().size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override;
  void drawFooter() override;
  bool handleCustomInput() override;

  void setState(State next);
  void loadList();
  bool keepGoing();
  const char* titleOf(const BookLibrary::Book& book) const;
  void download(int index);
  bool onProgress(BookLibrary::Phase next, uint32_t done, uint32_t total);
  const char* problem() const;

  BookLibrary library;
  State state = State::Wifi;
  BookLibrary::Result result = BookLibrary::Result::Ok;
  BookLibrary::Phase phase = BookLibrary::Phase::Download;
  OptionPopup confirmPopup;
  std::vector<freeink::ui::ListItem> rowItems;
  std::vector<std::string> rowValues;
  int current = -1;
  uint32_t doneBytes = 0;
  uint32_t totalBytes = 0;
  int shownPercent = -1;
  bool skipBackRelease = false;
  unsigned long lastRepaint = 0;
  unsigned long lastPoll = 0;
};
