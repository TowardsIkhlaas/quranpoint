#include <GfxRenderer.h>
#include <HalPowerManager.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "CrossPointSettings.h"
#include "MushafData.h"
#include "ReaderUtils.h"
#include "XtcReaderActivity.h"
#include "components/MushafIcons.h"
#include "components/UITheme.h"
#include "fontIds.h"

using namespace mushaficons;

namespace {
using Button = MappedInputManager::Button;

enum Option : uint8_t {
  OptTranslation,
  OptMemorize,
  OptGoTo,
  OptTag,
  OptSaved,
  OptLayout,
  OptMarker,
  OPTION_ROWS
};
constexpr int WORD_MENU_TAGS = 3;
constexpr int WORD_MENU_ROWS = WORD_MENU_TAGS + 5;
constexpr int TAG_ROWS = 5;
constexpr int GROUP_HEAD_ROWS = 1;
constexpr int GROUP_ROWS = GROUP_HEAD_ROWS + TAG_ROWS + MushafMarks::LIST_COUNT;
constexpr int GOTO_ROWS = 4;
constexpr int REVIEW_MENU_ROWS = 3;
constexpr int LAST_PAGE = MushafState::PAGES;
constexpr uint8_t VIEW_PORTRAIT = 0;
constexpr uint8_t VIEW_LANDSCAPE = 1;
constexpr uint8_t VIEW_WORDS = 3;
constexpr int ROW_HEIGHT = 38;
constexpr int TITLE_HEIGHT = 40;
constexpr int FLOATING_STRIP_HEIGHT = 64;
constexpr uint8_t GROUP_TAGS[TAG_ROWS] = {MushafMarks::Bookmark, MushafMarks::Mistake, MushafMarks::Unsure,
                                            MushafMarks::Review, MushafMarks::Favourite};

void drawTagIcon(const GfxRenderer& renderer, const uint8_t tag, const int cx, const int cy, const int r,
                 const bool ink) {
  switch (tag) {
    case MushafMarks::Mistake:
      renderer.drawLine(cx - r + 1, cy - r + 1, cx + r - 1, cy + r - 1, 3, ink);
      renderer.drawLine(cx - r + 1, cy + r - 1, cx + r - 1, cy - r + 1, 3, ink);
      break;
    case MushafMarks::Unsure: {
      const int w = renderer.getTextWidth(UI_10_FONT_ID, "?", EpdFontFamily::BOLD);
      renderer.drawText(UI_10_FONT_ID, cx - w / 2, cy - renderer.getLineHeight(UI_10_FONT_ID) / 2, "?", ink,
                        EpdFontFamily::BOLD);
      break;
    }
    case MushafMarks::Review:
      renderer.fillRoundedRect(cx - r, cy - r, 2 * r + 1, 2 * r + 1, r, ink ? Color::Black : Color::White);
      renderer.fillRoundedRect(cx - r + 3, cy - r + 3, 2 * r - 5, 2 * r - 5, r - 3, ink ? Color::White : Color::Black);
      break;
    case MushafMarks::Favourite: {
      static constexpr int8_t sx[10] = {0, 26, 100, 42, 62, 0, -62, -42, -100, -26};
      static constexpr int8_t sy[10] = {-100, -30, -30, 16, 90, 46, 90, 16, -30, -30};
      int xs[10];
      int ys[10];
      for (int i = 0; i < 10; i++) {
        xs[i] = cx + sx[i] * (r + 1) / 100;
        ys[i] = cy + sy[i] * (r + 1) / 100;
      }
      renderer.fillPolygon(xs, ys, 10, ink);
      break;
    }
    case MushafMarks::Bookmark: {
      const int w = r * 2 / 3 + 1;
      const int xs[5] = {cx - w, cx + w, cx + w, cx, cx - w};
      const int ys[5] = {cy - r, cy - r, cy + r, cy + r / 3, cy + r};
      renderer.fillPolygon(xs, ys, 5, ink);
      break;
    }
    default:
      break;
  }
}

bool landscapeSetting() {
  return SETTINGS.orientation == CrossPointSettings::LANDSCAPE_CW ||
         SETTINGS.orientation == CrossPointSettings::LANDSCAPE_CCW;
}

void drawDot(const GfxRenderer& renderer, const int cx, const int cy, const bool filled) {
  renderer.fillRoundedRect(cx - 4, cy - 4, 9, 9, 4, Color::Black);
  if (!filled) renderer.fillRoundedRect(cx - 2, cy - 2, 5, 5, 2, Color::White);
}

}  // namespace

bool XtcReaderActivity::leftHand() const { return SETTINGS.orientation == CrossPointSettings::LANDSCAPE_CW; }

bool XtcReaderActivity::popupMode() const {
  return uiMode == UiMode::Options || uiMode == UiMode::WordMenu || uiMode == UiMode::GoTo ||
         uiMode == UiMode::Markers || uiMode == UiMode::Lists ||
         uiMode == UiMode::ReviewMenu || uiMode == UiMode::PageEntry || uiMode == UiMode::ExitAsk;
}

bool XtcReaderActivity::fullListMode() const {
  return uiMode == UiMode::Groups || uiMode == UiMode::Items || uiMode == UiMode::Surahs || uiMode == UiMode::Parts;
}

void XtcReaderActivity::syncView() {
  if (!currentView().gloss() || !landscapeSetting()) {
    switchView(landscapeSetting() ? VIEW_LANDSCAPE : VIEW_PORTRAIT);
  }
}

void XtcReaderActivity::applyLayout() {
  if (!landscapeSetting()) {
    switchView(VIEW_PORTRAIT);
  } else if (!currentView().gloss()) {
    switchView(VIEW_LANDSCAPE);
  }
  syncedOrientation = SETTINGS.orientation;
}

uint8_t XtcReaderActivity::groupOfRow(const int row) const {
  if (row < GROUP_HEAD_ROWS) return MushafMarks::None;
  if (row < GROUP_HEAD_ROWS + TAG_ROWS) return GROUP_TAGS[row - GROUP_HEAD_ROWS];
  int seen = GROUP_HEAD_ROWS + TAG_ROWS;
  for (uint8_t list = 0; list < MushafMarks::LIST_COUNT; list++) {
    const auto group = static_cast<uint8_t>(MushafMarks::LIST_GROUP + list);
    if (marks.countFor(group) == 0) continue;
    if (seen == row) return group;
    seen++;
  }
  return MushafMarks::None;
}

int XtcReaderActivity::markerAt(const int index) const {
  int seen = 0;
  for (int i = 0; i < MushafState::MARKERS; i++) {
    if (state.markers[i].page == 0) continue;
    if (seen == index) return i;
    seen++;
  }
  return -1;
}

void XtcReaderActivity::backToOptions(const int option) {
  uiMode = UiMode::Options;
  listSelected = option;
  listTop = 0;
}

void XtcReaderActivity::pushUiEvent(const UiEvent event) {
  const uint8_t head = eventHead.load(std::memory_order_relaxed);
  if (static_cast<uint8_t>(head - eventTail.load(std::memory_order_acquire)) >= EVENT_SLOTS) return;
  events[head % EVENT_SLOTS] = event;
  eventHead.store(static_cast<uint8_t>(head + 1), std::memory_order_release);
}

bool XtcReaderActivity::handleUiInput() {
  const bool active = uiActive.load(std::memory_order_acquire);
  if (exitNow.load(std::memory_order_acquire)) {
    onGoHome();
    return true;
  }
  if (!active) savedFromHome = false;
  if (!active && SETTINGS.askMarkerOnExit && !SETTINGS.backShortToFileBrowser && currentPage != openedPage &&
      mappedInput.wasReleased(Button::Back) && mappedInput.getHeldTime() < ReaderUtils::GO_BACK_OR_HOME_MS) {
    uiActive.store(true, std::memory_order_release);
    pushUiEvent(EvExit);
    requestUpdate();
    return true;
  }
  if (!active && handleBackNavigation()) return true;
  if (savedFromHome && uiMode == UiMode::Groups && mappedInput.wasReleased(Button::Back) &&
      eventTail.load(std::memory_order_acquire) == eventHead.load(std::memory_order_acquire)) {
    onGoHome();
    return true;
  }

  UiEvent event = EvBack;
  bool pushed = true;
  if (active && mappedInput.wasReleased(Button::Back)) {
    event = EvBack;
  } else if (mappedInput.wasReleased(Button::Confirm)) {
    event = EvOk;
    uiActive.store(true, std::memory_order_release);
  } else if (mappedInput.wasPressed(Button::Left)) {
    event = EvLeft;
  } else if (mappedInput.wasPressed(Button::Right)) {
    event = EvRight;
  } else if (mappedInput.wasPressed(Button::PageBack)) {
    event = EvSideLeft;
  } else if (mappedInput.wasPressed(Button::PageForward)) {
    event = EvSideRight;
  } else {
    pushed = false;
  }
  if (pushed) {
    pushUiEvent(event);
    requestUpdate();
  }
  return true;
}

void XtcReaderActivity::processUiEvents() {
  if (!words.available()) return;
  if (syncedOrientation == UINT8_MAX) {
    syncedOrientation = SETTINGS.orientation;
    syncView();
  } else if (syncedOrientation != SETTINGS.orientation) {
    if (verseView) closeVerse();
    applyLayout();
    cleanNext = true;
  }
  const bool wasFull = fullListMode() || verseView;
  uint8_t tail = eventTail.load(std::memory_order_relaxed);
  while (tail != eventHead.load(std::memory_order_acquire)) {
    const auto event = static_cast<UiEvent>(events[tail % EVENT_SLOTS]);
    tail++;
    eventTail.store(tail, std::memory_order_release);
    handleUiEvent(event);
  }
  const bool needsWord = uiMode == UiMode::Select || uiMode == UiMode::Review || uiMode == UiMode::ReviewMenu;
  if (needsWord && (!words.loadPage(currentPage) || words.wordCount() == 0)) {
    uiMode = UiMode::Reading;
  }
  if (wasFull && !fullListMode() && !verseView) cleanNext = true;
  uiActive.store(uiMode != UiMode::Reading || tail != eventHead.load(std::memory_order_acquire),
                 std::memory_order_release);
}

bool XtcReaderActivity::selectedWord(XtcWordLayer::Word& word) const {
  return words.loadedPage() == currentPage && words.getWord(wordIndex, word);
}

bool XtcReaderActivity::screenBookmarked() const {
  if (marks.empty()) return false;
  XtcWordLayer::Word word;
  uint16_t lastVerse = 0;
  uint8_t lastChapter = 0;
  for (uint16_t i = 0; i < words.wordCount(); i++) {
    if (!words.getWord(i, word)) break;
    if (word.chapter == lastChapter && word.verse == lastVerse) continue;
    lastChapter = word.chapter;
    lastVerse = word.verse;
    if (marks.bookmarked(word.chapter, word.verse)) return true;
  }
  return false;
}

bool XtcReaderActivity::turnScreen(const int step) {
  const auto& view = currentView();
  const int64_t target = static_cast<int64_t>(currentPage) + step;
  if (target < view.first || target >= static_cast<int64_t>(view.first) + view.count) return false;
  currentPage = static_cast<uint32_t>(target);
  return true;
}

void XtcReaderActivity::switchView(const uint8_t flags) {
  uint8_t target = UINT8_MAX;
  for (uint8_t i = 0; i < words.getViewCount(); i++) {
    if (words.view(i).flags == flags) target = i;
  }
  if (target == UINT8_MAX || target == words.viewOf(currentPage) || !words.loadPage(currentPage)) return;
  uint32_t page = 0;
  if (words.findScreen(target, words.pageInfo().mushafPage, words.firstWordKey(), page)) currentPage = page;
}

void XtcReaderActivity::stepWord(const int step) {
  if (!words.loadPage(currentPage)) return;
  int target = static_cast<int>(wordIndex) + step;
  if (target >= static_cast<int>(words.wordCount())) {
    if (turnScreen(1) && words.loadPage(currentPage) && words.wordCount() > 0) {
      target = 0;
    } else {
      target = static_cast<int>(wordIndex);
    }
  } else if (target < 0) {
    if (turnScreen(-1) && words.loadPage(currentPage) && words.wordCount() > 0) {
      target = static_cast<int>(words.wordCount()) - 1;
    } else {
      target = 0;
    }
  }
  wordIndex = static_cast<uint16_t>(std::max(target, 0));
  wordPage = currentPage;
}

void XtcReaderActivity::stepLine(const int step) {
  XtcWordLayer::Word current;
  if (!words.loadPage(currentPage) || !words.getWord(wordIndex, current)) return;
  const int centerX = current.x + current.width / 2;
  const int centerY = current.y + current.height / 2;

  const auto pick = [&](const bool sameScreen) {
    int best = -1;
    int bestRow = 0;
    int bestDistance = 0;
    XtcWordLayer::Word word;
    for (uint16_t i = 0; i < words.wordCount(); i++) {
      if (!words.getWord(i, word)) break;
      const int row = word.y + word.height / 2;
      if (sameScreen && (step > 0 ? row <= centerY + 4 : row >= centerY - 4)) continue;
      const int distance = std::abs(word.x + word.width / 2 - centerX);
      const bool closerRow = step > 0 ? row < bestRow - 4 : row > bestRow + 4;
      const bool sameRow = std::abs(row - bestRow) <= 4;
      if (best < 0 || closerRow || (sameRow && distance < bestDistance)) {
        best = i;
        bestRow = row;
        bestDistance = distance;
      }
    }
    return best;
  };

  int target = pick(true);
  if (target < 0) {
    if (!turnScreen(step > 0 ? 1 : -1)) return;
    if (!words.loadPage(currentPage) || words.wordCount() == 0) return;
    target = pick(false);
  }
  if (target < 0) return;
  wordIndex = static_cast<uint16_t>(target);
  wordPage = currentPage;
}

int XtcReaderActivity::listCount() const {
  switch (uiMode) {
    case UiMode::Options:
      return OPTION_ROWS;
    case UiMode::WordMenu:
      return WORD_MENU_ROWS;
    case UiMode::Groups: {
      int count = GROUP_HEAD_ROWS + TAG_ROWS;
      while (groupOfRow(count) != MushafMarks::None) count++;
      return count;
    }
    case UiMode::Items:
      return marks.countFor(listGroup);
    case UiMode::Surahs:
      return static_cast<int>(xtc->getChapters().size());
    case UiMode::GoTo: {
      int count = GOTO_ROWS;
      while (markerAt(count - GOTO_ROWS) >= 0) count++;
      return count;
    }
    case UiMode::Parts:
      return listGroup == 0 ? 30 : 60;
    case UiMode::Markers:
      return MushafState::MARKERS;
    case UiMode::ExitAsk:
      return MushafState::MARKERS + 2;
    case UiMode::Lists:
      return MushafMarks::LIST_COUNT;
    case UiMode::ReviewMenu:
      return REVIEW_MENU_ROWS;
    default:
      return 0;
  }
}

void XtcReaderActivity::stepList(const int step, const int count) {
  if (count <= 0) return;
  int target = listSelected + step;
  if (step == 1 && target >= count) target = 0;
  if (step == -1 && target < 0) target = count - 1;
  listSelected = std::clamp(target, 0, count - 1);
}

void XtcReaderActivity::jumpToVerse(const uint8_t chapter, const uint16_t verse) {
  uint32_t page = 0;
  if (!words.findPage(words.viewOf(currentPage), chapter, verse, 1, page)) return;
  currentPage = page;
  uiMode = UiMode::Reading;
}

void XtcReaderActivity::updateState() {
  if (!words.available() || verseView || words.loadedPage() != currentPage) return;
  const auto& info = words.pageInfo();
  if (info.mushafPage == 0) return;
  if (statePage == info.mushafPage && stateChapter == info.chapter) return;
  statePage = info.mushafPage;
  stateChapter = info.chapter;
  state.lastScreen = currentPage;
  fillPlace(state.last);
  state.rollDay();
  state.save();
}

void XtcReaderActivity::fillPlace(MushafState::Place& place) const {
  const auto& info = words.pageInfo();
  XtcWordLayer::Word word;
  place.page = info.mushafPage;
  place.juz = info.juz;
  place.chapter = info.chapter;
  place.verse = 1;
  if (words.getWord(0, word)) {
    place.chapter = word.chapter;
    place.verse = word.verse;
  }
  const char* name = chapterName(place.chapter);
  const char* dot = strstr(name, ". ");
  snprintf(place.surah, sizeof(place.surah), "%s", dot ? dot + 2 : name);
}

void XtcReaderActivity::openVerse(const uint8_t chapter, const uint16_t verse) {
  verseChapter = chapter;
  verseVerse = verse;
  versePart = 0;
  verseParts = 1;
  verseView = true;
}

void XtcReaderActivity::stepVerse(const int step) {
  if (!translation.available()) return;
  int chapter = verseChapter;
  int verse = static_cast<int>(verseVerse) + step;
  if (verse < 1) {
    if (chapter <= 1) return;
    chapter--;
    verse = translation.verseCount(static_cast<uint8_t>(chapter));
  } else if (verse > translation.verseCount(static_cast<uint8_t>(chapter))) {
    if (chapter >= MushafTranslation::CHAPTERS) return;
    chapter++;
    verse = 1;
  }
  verseChapter = static_cast<uint8_t>(chapter);
  verseVerse = static_cast<uint16_t>(verse);
  versePart = 0;
}

void XtcReaderActivity::closeVerse() {
  uint32_t page = 0;
  if (words.findPage(words.viewOf(currentPage), verseChapter, verseVerse, 1, page)) currentPage = page;
  verseView = false;
}

void XtcReaderActivity::stepReveal(const int step, const bool wholeVerse) {
  if (!words.loadPage(currentPage)) return;
  if (revealPage != currentPage) {
    revealPage = currentPage;
    revealCount = 0;
  }
  const uint16_t count = words.wordCount();
  XtcWordLayer::Word word;
  if (step > 0) {
    if (revealCount >= count) {
      if (turnScreen(1)) {
        revealPage = currentPage;
        revealCount = 0;
      }
      return;
    }
    if (!wholeVerse || !words.getWord(revealCount, word)) {
      revealCount++;
      return;
    }
    const uint8_t chapter = word.chapter;
    const uint16_t verse = word.verse;
    while (revealCount < count && words.getWord(revealCount, word) && word.chapter == chapter && word.verse == verse) {
      revealCount++;
    }
    return;
  }
  if (revealCount == 0) {
    if (turnScreen(-1)) {
      revealPage = currentPage;
      revealCount = 0;
    }
    return;
  }
  if (!wholeVerse || !words.getWord(static_cast<uint16_t>(revealCount - 1), word)) {
    revealCount--;
    return;
  }
  const uint8_t chapter = word.chapter;
  const uint16_t verse = word.verse;
  while (revealCount > 0 && words.getWord(static_cast<uint16_t>(revealCount - 1), word) && word.chapter == chapter &&
         word.verse == verse) {
    revealCount--;
  }
}

bool XtcReaderActivity::showReviewItem() {
  if (reviewIndex >= reviewKeys.size()) return false;
  const uint32_t key = reviewKeys[reviewIndex];
  const auto chapter = static_cast<uint8_t>(key >> 24);
  const auto verse = static_cast<uint16_t>((key >> 8) & 0xFFFF);
  const auto position = static_cast<uint8_t>(key & 0xFF);
  uint32_t page = 0;
  if (!words.findPage(words.viewOf(currentPage), chapter, verse, position, page)) return false;
  currentPage = page;
  if (!words.loadPage(currentPage)) return false;
  const int index = words.findWord(chapter, verse, position);
  if (index < 0) return false;
  wordIndex = static_cast<uint16_t>(index);
  wordPage = currentPage;
  reviewShown = false;
  return true;
}

void XtcReaderActivity::startReview() {
  marks.dueKeys(reviewKeys);
  for (reviewIndex = 0; reviewIndex < reviewKeys.size(); reviewIndex++) {
    if (showReviewItem()) {
      uiMode = UiMode::Review;
      return;
    }
  }
}

void XtcReaderActivity::activateListRow() {
  XtcWordLayer::Word word;
  if (uiMode == UiMode::Options && verseView && listSelected != OptTranslation) closeVerse();
  const bool loaded = words.loadPage(currentPage);
  const auto view = currentView();
  const auto info = words.pageInfo();
  switch (uiMode) {
    case UiMode::Options: {
      switch (listSelected) {
        case OptTranslation:
          if (verseView) {
            closeVerse();
            switchView(landscapeSetting() ? VIEW_LANDSCAPE : VIEW_PORTRAIT);
          } else if (view.gloss()) {
            if (loaded && words.getWord(0, word)) openVerse(word.chapter, word.verse);
          } else {
            if (!landscapeSetting()) {
              SETTINGS.orientation = SETTINGS.lastLandscape == CrossPointSettings::LANDSCAPE_CW
                                         ? CrossPointSettings::LANDSCAPE_CW
                                         : CrossPointSettings::LANDSCAPE_CCW;
              SETTINGS.saveToFile();
              syncedOrientation = SETTINGS.orientation;
            }
            switchView(VIEW_WORDS);
          }
          break;
        case OptMemorize:
          hideMode = !hideMode;
          revealCount = 0;
          revealPage = currentPage;
          uiMode = UiMode::Reading;
          break;
        case OptGoTo:
          uiMode = UiMode::GoTo;
          listSelected = 0;
          break;
        case OptTag:
          if (loaded && words.wordCount() > 0) {
            if (hideMode && revealPage == currentPage) {
              wordIndex = revealCount > 0 ? static_cast<uint16_t>(revealCount - 1) : 0;
            } else if (wordPage != currentPage || wordIndex >= words.wordCount()) {
              wordIndex = 0;
            }
            wordPage = currentPage;
            uiMode = UiMode::Select;
          }
          break;
        case OptSaved:
          uiMode = UiMode::Groups;
          listSelected = 0;
          listTop = 0;
          break;
        case OptLayout:
          if (!landscapeSetting()) {
            SETTINGS.orientation = CrossPointSettings::LANDSCAPE_CCW;
          } else if (leftHand()) {
            SETTINGS.orientation = CrossPointSettings::PORTRAIT;
          } else {
            SETTINGS.orientation = CrossPointSettings::LANDSCAPE_CW;
          }
          SETTINGS.saveToFile();
          applyLayout();
          break;
        default:
          uiMode = UiMode::Markers;
          listSelected = 0;
          break;
      }
      break;
    }
    case UiMode::GoTo:
      if (listSelected >= GOTO_ROWS) {
        const int marker = markerAt(listSelected - GOTO_ROWS);
        if (marker >= 0) jumpToVerse(state.markers[marker].chapter, state.markers[marker].verse);
      } else if (listSelected == 0) {
        uiMode = UiMode::Surahs;
        listSelected = loaded && info.chapter > 0 ? info.chapter - 1 : 0;
      } else if (listSelected == 3) {
        uiMode = UiMode::PageEntry;
        entryValue = loaded && info.mushafPage > 0 ? info.mushafPage : 1;
        entryDigit = 0;
      } else {
        listGroup = static_cast<uint8_t>(listSelected - 1);
        uiMode = UiMode::Parts;
        listSelected = loaded && info.juz > 0 ? (info.juz - 1) * (listGroup == 0 ? 1 : 2) : 0;
      }
      listTop = 0;
      break;
    case UiMode::Parts: {
      const auto& ref = mushafdata::RUB_STARTS[listSelected * (listGroup == 0 ? 8 : 4)];
      jumpToVerse(ref.chapter, ref.verse);
      break;
    }
    case UiMode::Markers: {
      auto& marker = state.markers[listSelected];
      MushafState::Place here;
      fillPlace(here);
      if (marker.page == here.page && marker.chapter == here.chapter && marker.verse == here.verse) {
        marker = MushafState::Place{};
      } else {
        marker = here;
      }
      state.save();
      break;
    }
    case UiMode::ExitAsk:
      if (listSelected >= 1 && listSelected <= MushafState::MARKERS) {
        fillPlace(state.markers[listSelected - 1]);
        state.save();
      } else if (listSelected > MushafState::MARKERS) {
        SETTINGS.askMarkerOnExit = 0;
        SETTINGS.saveToFile();
      }
      exitNow.store(true, std::memory_order_release);
      break;
    case UiMode::WordMenu:
      if (!loaded || !selectedWord(word)) {
        uiMode = UiMode::Select;
      } else if (listSelected == 0) {
        openVerse(word.chapter, word.verse);
        uiMode = UiMode::Reading;
      } else if (listSelected == 1) {
        marks.toggleBookmark(word.chapter, word.verse);
        uiMode = UiMode::Select;
      } else if (listSelected == 2) {
        uiMode = UiMode::Lists;
        listSelected = 0;
      } else {
        marks.setTag(word.chapter, word.verse, word.position, static_cast<uint8_t>(listSelected - WORD_MENU_TAGS),
                     word.reading, word.readingLength);
        uiMode = UiMode::Select;
      }
      break;
    case UiMode::Lists:
      if (loaded && selectedWord(word)) {
        marks.toggleList(word.chapter, word.verse, static_cast<uint8_t>(listSelected));
      }
      break;
    case UiMode::ReviewMenu: {
      if (reviewIndex < reviewKeys.size()) {
        const uint32_t key = reviewKeys[reviewIndex];
        if (listSelected == 2) {
          marks.setTag(static_cast<uint8_t>(key >> 24), static_cast<uint16_t>((key >> 8) & 0xFFFF),
                       static_cast<uint8_t>(key & 0xFF), MushafMarks::None, nullptr, 0);
        } else {
          marks.grade(key, listSelected == 0);
        }
      }
      uiMode = UiMode::Groups;
      for (reviewIndex++; reviewIndex < reviewKeys.size(); reviewIndex++) {
        if (showReviewItem()) {
          uiMode = UiMode::Review;
          break;
        }
      }
      listSelected = 0;
      listTop = 0;
      break;
    }
    case UiMode::Groups:
      if (listSelected == 0) {
        startReview();
      } else if (marks.countFor(groupOfRow(listSelected)) > 0) {
        listGroup = groupOfRow(listSelected);
        uiMode = UiMode::Items;
        listSelected = 0;
        listTop = 0;
      }
      break;
    case UiMode::Items: {
      const MushafMarks::Entry* entry = marks.entryFor(listGroup, static_cast<uint16_t>(listSelected));
      if (!entry) break;
      const uint8_t position = entry->position >= MushafMarks::LIST_POSITION ? 0 : entry->position;
      const uint8_t chapter = entry->chapter;
      const uint16_t verse = entry->verse;
      uint32_t page = 0;
      if (!words.findPage(words.viewOf(currentPage), chapter, verse, position, page)) break;
      currentPage = page;
      uiMode = UiMode::Reading;
      if (words.loadPage(currentPage) && words.wordCount() > 0) {
        const int index = words.findWord(chapter, verse, position);
        wordIndex = static_cast<uint16_t>(std::max(index, 0));
        wordPage = currentPage;
        uiMode = UiMode::Select;
      }
      break;
    }
    case UiMode::Surahs: {
      const auto& chapters = xtc->getChapters();
      if (listSelected < 0 || listSelected >= static_cast<int>(chapters.size())) break;
      const uint32_t portraitPage = chapters[listSelected].startPage;
      uint32_t page = portraitPage;
      const uint32_t key = (static_cast<uint32_t>(listSelected + 1) << 24) | (1u << 8) | 1u;
      if (words.findScreen(words.viewOf(currentPage), static_cast<uint16_t>(portraitPage + 1), key, page)) {
        currentPage = page;
        uiMode = UiMode::Reading;
      }
      break;
    }
    default:
      break;
  }
}

void XtcReaderActivity::handleUiEvent(const UiEvent event) {
  const bool landscape = currentView().landscape();
  const bool popup = popupMode();
  const bool listMode = popup || fullListMode();
  const bool leftForward = landscape ? !leftHand() : !listMode;
  const bool sideLeftForward = landscape ? !leftHand() : !listMode;
  int front = 0;
  int side = 0;
  if (event == EvLeft) front = leftForward ? 1 : -1;
  if (event == EvRight) front = leftForward ? -1 : 1;
  if (event == EvSideLeft) side = sideLeftForward ? 1 : -1;
  if (event == EvSideRight) side = sideLeftForward ? -1 : 1;

  if (event == EvExit) {
    uiMode = UiMode::ExitAsk;
    listSelected = openedMarker >= 0 ? openedMarker + 1 : 0;
    listTop = 0;
    return;
  }

  if (uiMode == UiMode::Reading && verseView) {
    if (event == EvBack) {
      closeVerse();
    } else if (event == EvOk) {
      uiMode = UiMode::Options;
      listSelected = 0;
      listTop = 0;
    } else if (front > 0) {
      if (versePart + 1 < verseParts) {
        versePart++;
      } else {
        stepVerse(1);
      }
    } else if (front < 0) {
      if (versePart > 0) {
        versePart--;
      } else {
        stepVerse(-1);
      }
    } else if (side != 0) {
      stepVerse(side);
    }
    return;
  }

  if (uiMode == UiMode::Reading) {
    if (event == EvOk) {
      uiMode = UiMode::Options;
      listSelected = 0;
      listTop = 0;
    } else if (hideMode && front + side != 0) {
      stepReveal(front != 0 ? front : side, side != 0);
    } else if (front + side != 0) {
      turnScreen(front + side);
    }
    return;
  }

  if (uiMode == UiMode::Select) {
    if (event == EvBack) {
      uiMode = UiMode::Reading;
    } else if (event == EvOk) {
      uiMode = UiMode::WordMenu;
      listSelected = 0;
      listTop = 0;
    } else if (front != 0) {
      stepWord(front);
    } else if (side != 0) {
      stepLine(side);
    }
    return;
  }

  if (uiMode == UiMode::Review) {
    if (event == EvBack) {
      uiMode = UiMode::Groups;
      listSelected = 0;
      listTop = 0;
    } else if (event == EvOk) {
      reviewShown = true;
      uiMode = UiMode::ReviewMenu;
      listSelected = 0;
    } else if (front + side != 0) {
      const int target = static_cast<int>(reviewIndex) + (front + side > 0 ? 1 : -1);
      if (target >= 0 && target < static_cast<int>(reviewKeys.size())) {
        const uint16_t previous = reviewIndex;
        reviewIndex = static_cast<uint16_t>(target);
        if (!showReviewItem()) {
          reviewIndex = previous;
          showReviewItem();
        }
      }
    }
    return;
  }

  if (uiMode == UiMode::PageEntry) {
    const int place = entryDigit == 0 ? 100 : (entryDigit == 1 ? 10 : 1);
    if (event == EvBack) {
      uiMode = UiMode::GoTo;
      listSelected = 3;
    } else if (event == EvOk) {
      if (entryDigit < 2) {
        entryDigit++;
      } else {
        uint32_t page = 0;
        const int target = std::clamp(static_cast<int>(entryValue), 1, LAST_PAGE);
        if (words.findScreen(words.viewOf(currentPage), static_cast<uint16_t>(target), 0, page)) {
          currentPage = page;
          uiMode = UiMode::Reading;
        }
      }
    } else if (front != 0) {
      const int span = entryDigit == 0 ? 7 : 10;
      const int digit = (entryValue / place) % 10;
      const int next = (digit + span - front) % span;
      entryValue = static_cast<uint16_t>(entryValue + (next - digit) * place);
    } else if (side != 0) {
      entryDigit = static_cast<uint8_t>(std::clamp(static_cast<int>(entryDigit) + side, 0, 2));
    }
    return;
  }

  const int count = listCount();
  if (event == EvBack) {
    switch (uiMode) {
      case UiMode::Options:
        uiMode = UiMode::Reading;
        break;
      case UiMode::WordMenu:
        uiMode = UiMode::Select;
        break;
      case UiMode::Lists:
        uiMode = UiMode::WordMenu;
        listSelected = 2;
        break;
      case UiMode::ReviewMenu:
        uiMode = UiMode::Review;
        break;
      case UiMode::Items:
        uiMode = UiMode::Groups;
        listSelected = 0;
        for (int i = GROUP_HEAD_ROWS; i < GROUP_ROWS; i++) {
          if (groupOfRow(i) == listGroup) listSelected = i;
        }
        listTop = 0;
        break;
      case UiMode::Surahs:
        uiMode = UiMode::GoTo;
        listSelected = 0;
        break;
      case UiMode::Parts:
        uiMode = UiMode::GoTo;
        listSelected = 1 + listGroup;
        break;
      case UiMode::GoTo:
        backToOptions(OptGoTo);
        break;
      case UiMode::Markers:
        backToOptions(OptMarker);
        break;
      case UiMode::ExitAsk:
        exitNow.store(true, std::memory_order_release);
        break;
      default:
        backToOptions(OptSaved);
        break;
    }
  } else if (event == EvOk) {
    activateListRow();
  } else if (front != 0) {
    stepList(front, count);
  } else if (side != 0) {
    stepList(side * (popup ? count : listVisible), count);
  }
}

const char* XtcReaderActivity::chapterName(const uint8_t chapter) const {
  const auto& chapters = xtc->getChapters();
  if (chapter == 0 || chapter > chapters.size()) return "";
  return chapters[chapter - 1].name.c_str();
}

const char* XtcReaderActivity::listTitle() const {
  switch (uiMode) {
    case UiMode::Groups:
      return "Tags and bookmarks";
    case UiMode::Items:
      return MushafMarks::groupName(listGroup);
    case UiMode::Surahs:
      return "Go to surah";
    case UiMode::Parts:
      return listGroup == 0 ? "Go to juz" : "Go to hizb";
    default:
      return "";
  }
}

void XtcReaderActivity::listRow(const int index, char* label, const size_t labelSize, char* detail,
                                const size_t detailSize, uint8_t& icon) const {
  label[0] = '\0';
  detail[0] = '\0';
  icon = MushafMarks::None;
  XtcWordLayer::Word word;
  const bool hasWord = selectedWord(word);
  const auto view = currentView();
  switch (uiMode) {
    case UiMode::Options:
      switch (index) {
        case OptTranslation:
          snprintf(label, labelSize, "Translation");
          snprintf(detail, detailSize, "%s", verseView ? "Verse" : (view.gloss() ? "Word" : "Off"));
          break;
        case OptMemorize:
          snprintf(label, labelSize, "Memorization mode");
          snprintf(detail, detailSize, "%s", hideMode ? "On" : "Off");
          break;
        case OptGoTo:
          snprintf(label, labelSize, "Go to...");
          break;
        case OptTag:
          snprintf(label, labelSize, "Tag or bookmark...");
          break;
        case OptSaved:
          snprintf(label, labelSize, "Tags and bookmarks");
          break;
        case OptLayout:
          snprintf(label, labelSize, "Layout");
          snprintf(detail, detailSize, "%s",
                   !view.landscape() ? "Portrait" : (leftHand() ? "Landscape inverted" : "Landscape"));
          break;
        default:
          snprintf(label, labelSize, "Place marker...");
          break;
      }
      break;
    case UiMode::GoTo: {
      static const char* const names[GOTO_ROWS] = {"Surah", "Juz", "Hizb", "Page"};
      if (index < GOTO_ROWS) {
        snprintf(label, labelSize, "%s", names[index]);
        break;
      }
      const int marker = markerAt(index - GOTO_ROWS);
      if (marker < 0) break;
      snprintf(label, labelSize, "%s marker", MushafState::markerName(static_cast<uint8_t>(marker)));
      snprintf(detail, detailSize, "Pg %u", static_cast<unsigned>(state.markers[marker].page));
      break;
    }
    case UiMode::Parts: {
      const auto& ref = mushafdata::RUB_STARTS[index * (listGroup == 0 ? 8 : 4)];
      snprintf(label, labelSize, "%s %d", listGroup == 0 ? "Juz" : "Hizb", index + 1);
      snprintf(detail, detailSize, "%s, verse %u", chapterName(ref.chapter), static_cast<unsigned>(ref.verse));
      break;
    }
    case UiMode::Markers:
      snprintf(label, labelSize, "%s", MushafState::markerName(static_cast<uint8_t>(index)));
      if (state.markers[index].page) {
        snprintf(detail, detailSize, "Pg %u", static_cast<unsigned>(state.markers[index].page));
      }
      break;
    case UiMode::ExitAsk:
      if (index == 0) {
        snprintf(label, labelSize, "Not now");
      } else if (index > MushafState::MARKERS) {
        snprintf(label, labelSize, "Don't ask again");
      } else {
        snprintf(label, labelSize, "%s", MushafState::markerName(static_cast<uint8_t>(index - 1)));
        if (state.markers[index - 1].page) {
          snprintf(detail, detailSize, "Pg %u", static_cast<unsigned>(state.markers[index - 1].page));
        }
      }
      break;
    case UiMode::Lists:
      snprintf(label, labelSize, "%s", MushafMarks::listName(static_cast<uint8_t>(index)));
      if (hasWord && marks.inList(word.chapter, word.verse, static_cast<uint8_t>(index))) {
        snprintf(detail, detailSize, "On");
      }
      break;
    case UiMode::ReviewMenu: {
      static const char* const names[REVIEW_MENU_ROWS] = {"Knew it", "Missed it", "Remove tag"};
      snprintf(label, labelSize, "%s", names[index]);
      break;
    }
    case UiMode::WordMenu:
      if (index == 0) {
        snprintf(label, labelSize, "Verse and translation");
      } else if (index == 1) {
        const bool on = hasWord && marks.bookmarked(word.chapter, word.verse);
        snprintf(label, labelSize, "%s %u:%u", on ? "Remove bookmark" : "Bookmark verse",
                 hasWord ? static_cast<unsigned>(word.chapter) : 0u, hasWord ? static_cast<unsigned>(word.verse) : 0u);
        icon = MushafMarks::Bookmark;
      } else if (index == 2) {
        snprintf(label, labelSize, "Add verse to list...");
      } else {
        const uint8_t tag = static_cast<uint8_t>(index - WORD_MENU_TAGS);
        snprintf(label, labelSize, "%s", MushafMarks::tagName(tag));
        icon = tag;
        if (hasWord && tag != MushafMarks::None && marks.tagOf(word.chapter, word.verse, word.position) == tag) {
          snprintf(detail, detailSize, "On");
        }
      }
      break;
    case UiMode::Groups:
      if (index == 0) {
        snprintf(label, labelSize, "Review mistakes");
        snprintf(detail, detailSize, "%u due", static_cast<unsigned>(marks.dueCount()));
      } else {
        const uint8_t group = groupOfRow(index);
        snprintf(label, labelSize, "%s", MushafMarks::groupName(group));
        snprintf(detail, detailSize, "%u", static_cast<unsigned>(marks.countFor(group)));
        icon = group < MushafMarks::LIST_GROUP ? group : static_cast<uint8_t>(MushafMarks::None);
      }
      break;
    case UiMode::Items: {
      const MushafMarks::Entry* entry = marks.entryFor(listGroup, static_cast<uint16_t>(index));
      if (!entry) break;
      snprintf(label, labelSize, "%u:%u   %s", static_cast<unsigned>(entry->chapter),
               static_cast<unsigned>(entry->verse), entry->text);
      snprintf(detail, detailSize, "%s", chapterName(entry->chapter));
      icon = entry->tag < MushafMarks::List ? entry->tag : static_cast<uint8_t>(MushafMarks::None);
      break;
    }
    case UiMode::Surahs:
      snprintf(label, labelSize, "%s", chapterName(static_cast<uint8_t>(index + 1)));
      break;
    default:
      break;
  }
}

void XtcReaderActivity::screenMarkers(bool& sajdah, int& rub) const {
  sajdah = false;
  rub = -1;
  XtcWordLayer::Word word;
  uint8_t lastChapter = 0;
  uint16_t lastVerse = 0;
  for (uint16_t i = 0; i < words.wordCount(); i++) {
    if (!words.getWord(i, word)) break;
    if (word.chapter == lastChapter && word.verse == lastVerse) continue;
    lastChapter = word.chapter;
    lastVerse = word.verse;
    for (const auto& ref : mushafdata::SAJDAH_VERSES) {
      if (ref.chapter == word.chapter && ref.verse == word.verse) sajdah = true;
    }
    if (word.position != 1) continue;
    for (int r = 0; r < 240; r++) {
      const auto& ref = mushafdata::RUB_STARTS[r];
      if (ref.chapter == word.chapter && ref.verse == word.verse) rub = r;
    }
  }
}

size_t XtcReaderActivity::markerText(char* text, const size_t size, const bool withJuz) const {
  static const char* const quarters[4] = {"", " 1/4", " 1/2", " 3/4"};
  bool sajdah = false;
  int rub = -1;
  screenMarkers(sajdah, rub);
  text[0] = '\0';
  size_t n = 0;
  if (sajdah) n += snprintf(text + n, size - n, "Sajdah");
  if (rub >= 0 && n < size) {
    n += snprintf(text + n, size - n, "%sHizb %d%s", n ? "   " : "", rub / 4 + 1, quarters[rub % 4]);
  }
  const uint8_t juz = words.pageInfo().juz;
  if (withJuz && juz != 0 && n < size) {
    n += snprintf(text + n, size - n, "%sJuz %u", n ? "   " : "", static_cast<unsigned>(juz));
  }
  return n;
}

void XtcReaderActivity::hideWords(const int originX, const uint16_t from, const int only) {
  XtcWordLayer::Word word;
  for (uint16_t i = from; i < words.wordCount(); i++) {
    if (only >= 0 && i != only) continue;
    if (!words.getWord(i, word)) break;
    const int x = word.x + originX;
    renderer.fillRect(x - 1, word.y, word.width + 2, word.height, false);
    if (word.width > 14) renderer.drawLine(x + 5, word.y + word.height - 6, x + word.width - 5, word.y + word.height - 6);
  }
}

void XtcReaderActivity::invertTagged(const int originX) {
  if (marks.empty()) return;
  uint8_t* frame = renderer.getFrameBuffer();
  const int panelWidth = xtc->getPageHeight();
  const int panelHeight = xtc->getPageWidth();
  const int rowBytes = panelWidth / 8;
  const auto orientation = renderer.getOrientation();
  XtcWordLayer::Word word;
  for (uint16_t i = 0; i < words.wordCount(); i++) {
    if (!words.getWord(i, word)) break;
    if (marks.tagOf(word.chapter, word.verse, word.position) == MushafMarks::None) continue;
    for (int y = word.y; y < word.y + word.height; y++) {
      for (int x = word.x - 1 + originX; x <= word.x + word.width + originX; x++) {
        int panelX = x;
        int panelY = y;
        if (orientation == GfxRenderer::Orientation::Portrait) {
          panelX = y;
          panelY = panelHeight - 1 - x;
        } else if (orientation == GfxRenderer::Orientation::LandscapeClockwise) {
          panelX = panelWidth - 1 - x;
          panelY = panelHeight - 1 - y;
        }
        if (panelX < 0 || panelY < 0 || panelX >= panelWidth || panelY >= panelHeight) continue;
        frame[panelY * rowBytes + panelX / 8] ^= static_cast<uint8_t>(0x80u >> (panelX & 7));
      }
    }
  }
}

void XtcReaderActivity::hintIcons(uint8_t icons[4]) const {
  const bool landscape = currentView().landscape();
  const bool listMode = popupMode() || fullListMode();
  const bool leftForward = landscape ? !leftHand() : !listMode;
  const auto& info = words.pageInfo();
  uint8_t forward = IconDown;
  uint8_t backward = IconUp;
  icons[0] = IconBack;
  icons[1] = IconCheck;
  if (uiMode == UiMode::Reading && !verseView) {
    icons[0] = IconHome;
    icons[1] = IconMenu;
    if (hideMode) {
      forward = IconLeft;
      backward = IconRight;
    } else {
      if (info.part + 1 >= info.parts) forward = IconLeft;
      if (info.part == 0) backward = IconRight;
    }
  } else if (uiMode == UiMode::ExitAsk) {
    icons[0] = IconHome;
  } else if (uiMode == UiMode::Select) {
    icons[1] = IconMenu;
    forward = IconLeft;
    backward = IconRight;
  } else if (uiMode == UiMode::Review) {
    forward = IconLeft;
    backward = IconRight;
  } else if (verseView) {
    icons[1] = IconMenu;
    if (versePart + 1 >= verseParts) forward = IconLeft;
    if (versePart == 0) backward = IconRight;
  }
  icons[2] = leftForward ? forward : backward;
  icons[3] = leftForward ? backward : forward;
}

void XtcReaderActivity::drawHints(const int x, const int width) {
  uint8_t icons[4];
  hintIcons(icons);
  const int screenHeight = renderer.getScreenHeight();
  renderer.fillRect(x, 0, width, screenHeight, false);
  for (int i = 0; i < 4; i++) {
    const int center = leftHand() ? BUTTON_CENTERS[i] : screenHeight - BUTTON_CENTERS[i];
    drawIcon(renderer, icons[i], x + width / 2, center);
  }
}

void XtcReaderActivity::drawFooter(const XtcWordLayer::Word* word, const int left, const int right) {
  const auto view = currentView();
  const int top = view.stripY;
  const int height = view.stripHeight;
  const auto& info = words.pageInfo();
  if (height == 0) return;

  const int font = UI_10_FONT_ID;
  const int textY = top + 1 + (height - renderer.getLineHeight(font)) / 2;
  const int centerY = top + 1 + height / 2;
  const int padding = 10;
  renderer.fillRect(left, top, right - left, height, false);
  if (fullListMode()) return;
  renderer.drawLine(left, top, right - 1, top, true);

  char text[300];
  if (uiMode == UiMode::Review && !word) {
    snprintf(text, sizeof(text), "Review %u / %u", static_cast<unsigned>(reviewIndex + 1),
             static_cast<unsigned>(reviewKeys.size()));
  } else if (word) {
    snprintf(text, sizeof(text), "%.*s   %.*s   %u:%u", static_cast<int>(word->readingLength), word->reading,
             static_cast<int>(word->meaningLength), word->meaning, static_cast<unsigned>(word->chapter),
             static_cast<unsigned>(word->verse));
  } else {
    snprintf(text, sizeof(text), "%s", chapterName(info.chapter));
  }
  const auto style = word ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  const std::string fitted = renderer.truncatedText(font, text, (right - left) / 2 - (word ? 50 : 80), style);
  renderer.drawText(font, left + padding, textY, fitted.c_str(), true, style);

  snprintf(text, sizeof(text), "%u", static_cast<unsigned>(info.mushafPage));
  const int labelWidth = renderer.getTextWidth(font, text, EpdFontFamily::BOLD);
  const int dots = info.parts > 1 ? info.parts : 0;
  const int total = labelWidth + (dots ? 6 + dots * 14 : 0);
  const int x = left + (right - left - total) / 2;
  renderer.drawText(font, x, textY, text, true, EpdFontFamily::BOLD);
  for (int i = 0; i < dots; i++) drawDot(renderer, x + labelWidth + 13 + i * 14, centerY, i == info.part);

  int rightX = right - padding;
  drawBattery(renderer, rightX, centerY, powerManager.getBatteryPercentage());
  rightX -= 32;
  const uint8_t tag = word ? marks.tagOf(word->chapter, word->verse, word->position) : MushafMarks::None;
  const bool bookmarked = word ? marks.bookmarked(word->chapter, word->verse) : screenBookmarked();
  if (bookmarked) {
    drawTagIcon(renderer, MushafMarks::Bookmark, rightX - 6, centerY, 7, true);
    rightX -= 22;
  }
  if (tag != MushafMarks::None) {
    const char* name = MushafMarks::tagName(tag);
    const int nameWidth = renderer.getTextWidth(font, name);
    renderer.drawText(font, rightX - nameWidth, textY, name);
    drawTagIcon(renderer, tag, rightX - nameWidth - 14, centerY, 6, true);
  } else if (markerText(text, sizeof(text), true) > 0) {
    renderer.drawText(font, rightX - renderer.getTextWidth(font, text), textY, text);
  }
}

void XtcReaderActivity::drawPortraitBar(const XtcWordLayer::Word* word) {
  const auto view = currentView();
  const int top = view.stripY;
  const int height = view.stripHeight;
  if (height == 0) return;
  const int screenWidth = renderer.getScreenWidth();
  const auto& info = words.pageInfo();
  const int centerY = top + height / 2;
  renderer.fillRect(0, top, screenWidth, height, false);

  uint8_t icons[4];
  hintIcons(icons);
  for (int i = 0; i < 4; i++) drawIcon(renderer, icons[i], BUTTON_CENTERS[i], centerY);
  if (fullListMode()) return;

  char text[24];
  snprintf(text, sizeof(text), "%u", static_cast<unsigned>(info.mushafPage));
  const int textY = top + (height - renderer.getLineHeight(UI_10_FONT_ID)) / 2;
  renderer.drawText(UI_10_FONT_ID, (screenWidth - renderer.getTextWidth(UI_10_FONT_ID, text, EpdFontFamily::BOLD)) / 2,
                    textY, text, true, EpdFontFamily::BOLD);
  char marker[48];
  if (uiMode == UiMode::Review && !word) {
    snprintf(marker, sizeof(marker), "%u / %u", static_cast<unsigned>(reviewIndex + 1),
             static_cast<unsigned>(reviewKeys.size()));
  } else if (markerText(marker, sizeof(marker), false) == 0) {
    markerText(marker, sizeof(marker), true);
  }
  const std::string fitted = renderer.truncatedText(SMALL_FONT_ID, marker, 84);
  renderer.drawText(SMALL_FONT_ID, 8, top + (height - renderer.getLineHeight(SMALL_FONT_ID)) / 2, fitted.c_str());

  drawBattery(renderer, screenWidth - 6, centerY, powerManager.getBatteryPercentage());
  int rightX = screenWidth - 42;
  const uint8_t tag = word ? marks.tagOf(word->chapter, word->verse, word->position) : MushafMarks::None;
  const bool bookmarked = word ? marks.bookmarked(word->chapter, word->verse) : screenBookmarked();
  if (bookmarked) {
    drawTagIcon(renderer, MushafMarks::Bookmark, rightX, centerY, 7, true);
    rightX -= 22;
  }
  if (tag != MushafMarks::None) drawTagIcon(renderer, tag, rightX, centerY, 6, true);
}

void XtcReaderActivity::drawSelection(const XtcWordLayer::Word& word, const int screenWidth, const int bottom) {
  renderer.drawRect(word.x - 2, word.y, word.width + 4, word.height, 3, true);
  if (currentView().landscape()) return;

  constexpr int padding = 16;
  const int stripY = (word.y + word.height / 2 > bottom / 2) ? 0 : bottom - FLOATING_STRIP_HEIGHT;
  renderer.fillRect(0, stripY, screenWidth, FLOATING_STRIP_HEIGHT, false);
  renderer.drawLine(0, stripY, screenWidth - 1, stripY, 2, true);
  renderer.drawLine(0, stripY + FLOATING_STRIP_HEIGHT - 1, screenWidth - 1, stripY + FLOATING_STRIP_HEIGHT - 1, 2,
                    true);

  char detail[300];
  snprintf(detail, sizeof(detail), "%.*s   %u:%u", static_cast<int>(word.readingLength), word.reading,
           static_cast<unsigned>(word.chapter), static_cast<unsigned>(word.verse));
  char meaning[256];
  snprintf(meaning, sizeof(meaning), "%.*s", static_cast<int>(word.meaningLength), word.meaning);

  const int textY = stripY + (FLOATING_STRIP_HEIGHT - renderer.getLineHeight(NOTOSANS_14_FONT_ID)) / 2;
  const int detailWidth = renderer.getTextWidth(NOTOSANS_14_FONT_ID, detail);
  renderer.drawText(NOTOSANS_14_FONT_ID, screenWidth - padding - detailWidth, textY, detail);
  const int meaningWidth = screenWidth - padding * 3 - detailWidth;
  const std::string fitted = renderer.truncatedText(NOTOSANS_14_FONT_ID, meaning, meaningWidth, EpdFontFamily::BOLD);
  renderer.drawText(NOTOSANS_14_FONT_ID, padding, textY, fitted.c_str(), true, EpdFontFamily::BOLD);
}

void XtcReaderActivity::drawPopup(const XtcWordLayer::Word* anchor, const int left, const int right,
                                  const int bottom) {
  const int count = listCount();
  const int width = std::min(340, right - left - 24);
  const int titleHeight = uiMode == UiMode::ExitAsk ? ROW_HEIGHT : 0;
  const int height = count * ROW_HEIGHT + 8 + titleHeight;
  int x = left + (right - left - width) / 2;
  if (anchor) {
    const bool wordOnRight = anchor->x + anchor->width / 2 > (left + right) / 2;
    x = wordOnRight ? anchor->x - 12 - width : anchor->x + anchor->width + 12;
    x = std::clamp(x, left + 8, right - 8 - width);
  }
  const int y = std::max((bottom - height) / 2, 4);

  renderer.fillRect(x - 4, y - 4, width + 8, height + 8, false);
  renderer.drawRect(x, y, width, height, 2, true);
  const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
  if (titleHeight) {
    renderer.drawText(UI_12_FONT_ID, x + 16, y + 4 + (ROW_HEIGHT - lineHeight) / 2, "Move a marker here?", true,
                      EpdFontFamily::BOLD);
    renderer.drawLine(x, y + titleHeight + 1, x + width - 1, y + titleHeight + 1, true);
  }
  char label[96];
  char detail[48];
  for (int i = 0; i < count; i++) {
    uint8_t icon;
    listRow(i, label, sizeof(label), detail, sizeof(detail), icon);
    const int rowY = y + 4 + titleHeight + i * ROW_HEIGHT;
    const bool selected = i == listSelected;
    if (selected) renderer.fillRect(x + 4, rowY, width - 8, ROW_HEIGHT, true);
    int textX = x + 16;
    if (uiMode == UiMode::WordMenu) {
      drawTagIcon(renderer, icon, textX + 8, rowY + ROW_HEIGHT / 2, 8, !selected);
      textX += 30;
    }
    renderer.drawText(UI_12_FONT_ID, textX, rowY + (ROW_HEIGHT - lineHeight) / 2, label, !selected,
                      selected ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
    if (detail[0]) {
      const int detailWidth = renderer.getTextWidth(UI_10_FONT_ID, detail);
      renderer.drawText(UI_10_FONT_ID, x + width - 16 - detailWidth,
                        rowY + (ROW_HEIGHT - renderer.getLineHeight(UI_10_FONT_ID)) / 2, detail, !selected);
    }
  }
}

void XtcReaderActivity::drawList(const int left, const int right, const int bottom) {
  const int count = listCount();
  renderer.fillRect(left, 0, right - left, bottom, false);
  const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
  renderer.drawText(UI_12_FONT_ID, left + 16, (TITLE_HEIGHT - lineHeight) / 2, listTitle(), true, EpdFontFamily::BOLD);
  renderer.drawLine(left, TITLE_HEIGHT, right - 1, TITLE_HEIGHT, 2, true);

  listVisible = std::max((bottom - TITLE_HEIGHT - 6) / ROW_HEIGHT, 1);
  if (listSelected < listTop) listTop = listSelected;
  if (listSelected >= listTop + listVisible) listTop = listSelected - listVisible + 1;
  listTop = std::clamp(listTop, 0, std::max(count - listVisible, 0));

  char label[96];
  char detail[48];
  if (count > 0) {
    snprintf(detail, sizeof(detail), "%d / %d", listSelected + 1, count);
    renderer.drawText(UI_10_FONT_ID, right - 16 - renderer.getTextWidth(UI_10_FONT_ID, detail),
                      (TITLE_HEIGHT - renderer.getLineHeight(UI_10_FONT_ID)) / 2, detail);
  } else {
    renderer.drawText(UI_12_FONT_ID, left + 16, TITLE_HEIGHT + 16, "Nothing saved yet");
  }
  for (int i = listTop; i < count && i < listTop + listVisible; i++) {
    uint8_t icon;
    listRow(i, label, sizeof(label), detail, sizeof(detail), icon);
    const int rowY = TITLE_HEIGHT + 4 + (i - listTop) * ROW_HEIGHT;
    const bool selected = i == listSelected;
    if (selected) renderer.fillRect(left + 6, rowY, right - left - 12, ROW_HEIGHT, true);
    int textX = left + 18;
    if (icon != MushafMarks::None) {
      drawTagIcon(renderer, icon, textX + 8, rowY + ROW_HEIGHT / 2, 8, !selected);
      textX += 30;
    }
    int detailWidth = 0;
    if (detail[0]) {
      detailWidth = renderer.getTextWidth(UI_10_FONT_ID, detail);
      renderer.drawText(UI_10_FONT_ID, right - 18 - detailWidth,
                        rowY + (ROW_HEIGHT - renderer.getLineHeight(UI_10_FONT_ID)) / 2, detail, !selected);
    }
    const auto style = selected ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const std::string fitted = renderer.truncatedText(UI_12_FONT_ID, label, right - 30 - detailWidth - textX, style);
    renderer.drawText(UI_12_FONT_ID, textX, rowY + (ROW_HEIGHT - lineHeight) / 2, fitted.c_str(), !selected, style);
  }
}

void XtcReaderActivity::drawPageEntry(const int left, const int right, const int bottom) {
  constexpr int width = 250;
  constexpr int height = 132;
  constexpr int cell = 54;
  const int x = left + (right - left - width) / 2;
  const int y = std::max((bottom - height) / 2, 4);
  renderer.fillRect(x - 4, y - 4, width + 8, height + 8, false);
  renderer.drawRect(x, y, width, height, 2, true);
  const char* title = "Go to page";
  renderer.drawText(UI_10_FONT_ID, x + (width - renderer.getTextWidth(UI_10_FONT_ID, title)) / 2, y + 10, title);
  const int font = NOTOSANS_18_FONT_ID;
  const int lineHeight = renderer.getLineHeight(font);
  const int cellsX = x + (width - 3 * cell - 16) / 2;
  const int cellY = y + 44;
  for (int i = 0; i < 3; i++) {
    const int place = i == 0 ? 100 : (i == 1 ? 10 : 1);
    char digit[2] = {static_cast<char>('0' + (entryValue / place) % 10), '\0'};
    const int cellX = cellsX + i * (cell + 8);
    const bool selected = i == entryDigit;
    if (selected) {
      renderer.fillRect(cellX, cellY, cell, 64, true);
    } else {
      renderer.drawRect(cellX, cellY, cell, 64, 1, true);
    }
    renderer.drawText(font, cellX + (cell - renderer.getTextWidth(font, digit, EpdFontFamily::BOLD)) / 2,
                      cellY + (64 - lineHeight) / 2, digit, !selected, EpdFontFamily::BOLD);
  }
}

void XtcReaderActivity::drawMushafUi() {
  const auto view = currentView();
  const bool landscape = view.landscape();
  if (landscape) {
    renderer.setOrientation(leftHand() ? GfxRenderer::Orientation::LandscapeClockwise
                                       : GfxRenderer::Orientation::LandscapeCounterClockwise);
  }
  const int screenWidth = renderer.getScreenWidth();
  const int hintWidth = view.hintWidth;
  const int left = landscape && leftHand() ? hintWidth : 0;
  const int right = left + screenWidth - hintWidth;
  const int bottom = view.stripHeight > 0 ? view.stripY : renderer.getScreenHeight();
  const bool wordMode = uiMode == UiMode::Select || uiMode == UiMode::WordMenu || uiMode == UiMode::Lists;
  const bool review = uiMode == UiMode::Review || uiMode == UiMode::ReviewMenu;

  XtcWordLayer::Word word;
  const bool hasWord = (wordMode || review) && selectedWord(word);
  XtcWordLayer::Word placed = word;
  if (hasWord) placed.x = static_cast<uint16_t>(word.x + left);
  const bool showWord = hasWord && (wordMode || reviewShown);

  if (fullListMode()) {
    drawList(left, right, bottom);
  } else {
    invertTagged(left);
    if (hideMode && !review) {
      if (revealPage != currentPage) {
        revealPage = currentPage;
        revealCount = 0;
      }
      if (wordMode && hasWord && wordIndex >= revealCount) revealCount = static_cast<uint16_t>(wordIndex + 1);
      hideWords(left, revealCount, -1);
    }
    if (review && hasWord) {
      if (!reviewShown) hideWords(left, 0, wordIndex);
      renderer.drawRect(placed.x - 2, placed.y, placed.width + 4, placed.height, 3, true);
    }
    if (hasWord && wordMode) drawSelection(placed, screenWidth, bottom);
    if (uiMode == UiMode::PageEntry) {
      drawPageEntry(left, right, bottom);
    } else if (popupMode()) {
      drawPopup(hasWord && uiMode != UiMode::Options ? &placed : nullptr, left, right, bottom);
    }
  }
  if (landscape) {
    drawFooter(showWord ? &word : nullptr, left, right);
    drawHints(leftHand() ? 0 : right, hintWidth);
  } else {
    drawPortraitBar(showWord ? &word : nullptr);
  }
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
}

void XtcReaderActivity::renderVerse() {
  const auto view = currentView();
  const bool landscape = view.landscape();

  std::string text;
  if (!translation.read(verseChapter, verseVerse, text)) text = "Add Mushaf.trn to the card to see translations";

  uint16_t advances[255];
  uint8_t glyphs = 0;
  HalFile file;
  if (!verses.begin(file, verseChapter, verseVerse, advances, glyphs)) {
    text.insert(0, "(Add Mushaf.vrs to the card to see the verse.) ");
  }

  renderer.clearScreen();
  if (landscape) {
    renderer.setOrientation(leftHand() ? GfxRenderer::Orientation::LandscapeClockwise
                                       : GfxRenderer::Orientation::LandscapeCounterClockwise);
  }
  const int screenWidth = renderer.getScreenWidth();
  const int hintWidth = view.hintWidth;
  const int left = landscape && leftHand() ? hintWidth : 0;
  const int right = left + screenWidth - hintWidth;
  const int bottom = view.stripHeight > 0 ? view.stripY : renderer.getScreenHeight();
  const int font = NOTOSANS_14_FONT_ID;
  const int lineHeight = renderer.getLineHeight(font);
  constexpr int padding = 14;
  constexpr int topMargin = 6;
  constexpr int ruleGap = 16;
  const auto lines = renderer.wrappedText(font, text.c_str(), right - left - 2 * padding, 120);
  const int lineCount = static_cast<int>(lines.size());

  const int rowHeight = verses.lineHeight();
  const int penStart = (right - padding) * 8;
  const int penLimit = (left + padding) * 8;
  int arabicRows = glyphs > 0 ? 1 : 0;
  for (int i = 0, pen = penStart; i < glyphs; i++) {
    if (pen - advances[i] < penLimit && pen != penStart) {
      arabicRows++;
      pen = penStart;
    }
    pen -= advances[i];
  }

  const int items = arabicRows + lineCount;
  int partFirst = 0;
  int partLast = 0;
  const auto paginate = [&] {
    int parts = 0;
    int item = 0;
    do {
      const int first = item;
      int y = topMargin;
      while (item < items) {
        const int extra = item == arabicRows && item > first ? ruleGap : 0;
        const int height = item < arabicRows ? rowHeight : lineHeight;
        if (item > first && y + extra + height > bottom - 2) break;
        y += extra + height;
        item++;
      }
      if (parts == versePart) {
        partFirst = first;
        partLast = item;
      }
      parts++;
    } while (item < items && parts < 250);
    return parts;
  };
  verseParts = static_cast<uint8_t>(paginate());
  if (versePart >= verseParts) {
    versePart = static_cast<uint8_t>(verseParts - 1);
    paginate();
  }

  const int rowsEnd = std::min(partLast, arabicRows);
  int row = 0;
  int pen = penStart;
  for (int i = 0; i < glyphs && row < rowsEnd; i++) {
    if (pen - advances[i] < penLimit && pen != penStart) {
      row++;
      pen = penStart;
    }
    pen -= advances[i];
    MushafVerses::Glyph glyph;
    if (row >= rowsEnd || !MushafVerses::glyph(file, glyph)) break;
    if (row < partFirst) {
      if (!file.seekCur(glyph.bytes)) break;
      continue;
    }
    const int originX = (pen + 4) / 8 + glyph.left;
    const int originY = topMargin + (row - partFirst) * rowHeight + glyph.top;
    uint8_t chunk[128];
    int remaining = glyph.bytes;
    int x = 0;
    int y = 0;
    bool black = false;
    while (remaining > 0) {
      const int got = file.read(chunk, std::min<int>(remaining, sizeof(chunk)));
      if (got <= 0) break;
      remaining -= got;
      for (int k = 0; k < got; k++) {
        for (int run = chunk[k]; run > 0; run--) {
          if (black && originY + y >= 0 && originY + y < bottom) renderer.drawPixel(originX + x, originY + y, true);
          if (++x == glyph.width) {
            x = 0;
            y++;
          }
        }
        if (chunk[k] != 255) black = !black;
      }
    }
    if (remaining > 0) break;
  }
  file.close();

  const int shownRows = std::max(rowsEnd - partFirst, 0);
  const int firstLine = std::max(partFirst, arabicRows) - arabicRows;
  const int shownLines = partLast - arabicRows - firstLine;
  const int textTop = topMargin + shownRows * rowHeight + (shownRows > 0 ? ruleGap : 0);
  if (shownRows > 0 && shownLines > 0) {
    renderer.drawLine(left + padding, textTop - ruleGap / 2, right - padding - 1, textTop - ruleGap / 2, true);
  }
  for (int i = 0; i < shownLines; i++) {
    renderer.drawText(font, left + padding, textTop + i * lineHeight, lines[firstLine + i].c_str());
  }

  char ref[24];
  snprintf(ref, sizeof(ref), "%u:%u", static_cast<unsigned>(verseChapter), static_cast<unsigned>(verseVerse));
  const int top = view.stripY;
  const int height = view.stripHeight;
  const int centerY = top + height / 2;
  const int refWidth = renderer.getTextWidth(UI_10_FONT_ID, ref, EpdFontFamily::BOLD);
  const int textY = top + 1 + (height - renderer.getLineHeight(UI_10_FONT_ID)) / 2;
  const int dots = verseParts > 1 ? std::min<int>(verseParts, 10) : 0;
  const bool bookmarked = marks.bookmarked(verseChapter, verseVerse);
  if (landscape && height > 0) {
    renderer.drawLine(left, top, right - 1, top, true);
    const std::string name = renderer.truncatedText(UI_10_FONT_ID, chapterName(verseChapter), (right - left) / 2 - 90);
    renderer.drawText(UI_10_FONT_ID, left + 10, textY, name.c_str());
    const int total = refWidth + (dots ? 6 + dots * 14 : 0);
    const int x = left + (right - left - total) / 2;
    renderer.drawText(UI_10_FONT_ID, x, textY, ref, true, EpdFontFamily::BOLD);
    for (int i = 0; i < dots; i++) drawDot(renderer, x + refWidth + 13 + i * 14, centerY + 1, i == versePart);
    drawBattery(renderer, right - 10, centerY + 1, powerManager.getBatteryPercentage());
    if (bookmarked) drawTagIcon(renderer, MushafMarks::Bookmark, right - 48, centerY + 1, 7, true);
    if (popupMode()) drawPopup(nullptr, left, right, bottom);
    drawHints(leftHand() ? 0 : right, hintWidth);
  } else if (height > 0) {
    if (popupMode()) drawPopup(nullptr, left, right, bottom);
    uint8_t icons[4];
    hintIcons(icons);
    for (int i = 0; i < 4; i++) drawIcon(renderer, icons[i], BUTTON_CENTERS[i], centerY);
    renderer.drawText(UI_10_FONT_ID, (screenWidth - refWidth) / 2, textY - 1, ref, true, EpdFontFamily::BOLD);
    if (verseParts > 1) {
      char part[16];
      snprintf(part, sizeof(part), "%u / %u", static_cast<unsigned>(versePart + 1), static_cast<unsigned>(verseParts));
      renderer.drawText(SMALL_FONT_ID, 8, top + (height - renderer.getLineHeight(SMALL_FONT_ID)) / 2, part);
    }
    drawBattery(renderer, screenWidth - 6, centerY, powerManager.getBatteryPercentage());
    if (bookmarked) drawTagIcon(renderer, MushafMarks::Bookmark, screenWidth - 42, centerY, 7, true);
  }
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  markPageRendered();
}

void XtcReaderActivity::renderMushafPage() {
  if (verseView) {
    renderVerse();
    return;
  }
  uint8_t* frame = renderer.getFrameBuffer();
  const size_t rowBytes = xtc->getPageHeight() / 8;
  const size_t rows = xtc->getPageWidth();
  const size_t frameSize = rowBytes * rows;
  if (!frame || renderer.getBufferSize() != frameSize || xtc->loadPage(currentPage, frame, frameSize) == 0) {
    LOG_ERR("XTR", "Failed to load page %lu", currentPage);
    renderer.clearScreen();
    renderer.drawCenteredText(UI_12_FONT_ID, 300, tr(STR_PAGE_LOAD_ERROR), true, EpdFontFamily::BOLD);
    renderer.displayBuffer();
    return;
  }

  bool pageStart = true;
  if (words.loadPage(currentPage)) {
    const auto& view = currentView();
    pageStart = words.pageInfo().part == 0;
    if (view.landscape() && leftHand()) {
      const auto reversed = [](uint8_t value) -> uint8_t {
        value = static_cast<uint8_t>((value >> 4) | (value << 4));
        value = static_cast<uint8_t>(((value & 0xCC) >> 2) | ((value & 0x33) << 2));
        return static_cast<uint8_t>(((value & 0xAA) >> 1) | ((value & 0x55) << 1));
      };
      for (size_t i = 0; i < frameSize / 2; i++) {
        const uint8_t tail = reversed(frame[frameSize - 1 - i]);
        frame[frameSize - 1 - i] = reversed(frame[i]);
        frame[i] = tail;
      }
      const size_t shift = view.hintWidth / 8;
      for (size_t row = 0; shift > 0 && row < rows; row++) {
        uint8_t* line = frame + row * rowBytes;
        memmove(line, line + shift, rowBytes - shift);
        memset(line + rowBytes - shift, 0xFF, shift);
      }
    }
    drawMushafUi();
  }

  const bool turned = shownPage != currentPage;
  shownPage = currentPage;
  const bool reading = uiMode == UiMode::Reading;
  if (cleanNext || (reading && turned && pageStart && pagesUntilFullRefresh <= 1)) {
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    pagesUntilFullRefresh = SETTINGS.getRefreshFrequency();
    cleanNext = false;
  } else {
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    if (reading && turned && pagesUntilFullRefresh > 1) pagesUntilFullRefresh--;
  }
  markPageRendered();
}
