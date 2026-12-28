#pragma once

#include <Xtc.h>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "MushafMarks.h"
#include "ReaderActivity.h"
#include "XtcWordLayer.h"
#include "util/AdhkarTimes.h"

class XtcReaderActivity final : public ReaderActivity {
  std::shared_ptr<Xtc> xtc;
  uint32_t currentPage = 0;
  uint32_t savedPage = UINT32_MAX;
  bool lowerHalf = false;
  bool savedLowerHalf = false;
  adhkar::Session adhkarSession;
  std::atomic<bool> adhkarFinished{false};

  enum class UiMode : uint8_t {
    Reading,
    Options,
    Select,
    WordMenu,
    Groups,
    Items,
    Surahs,
    GoTo,
    Parts,
    PageEntry,
    Markers,
    Lists,
    Review,
    ReviewMenu,
    ExitAsk
  };
  enum UiEvent : uint8_t { EvBack, EvOk, EvLeft, EvRight, EvSideLeft, EvSideRight, EvExit, EvMarker };
  static constexpr uint8_t EVENT_SLOTS = 16;

  XtcWordLayer words;
  MushafMarks marks;
  MushafTranslation translation;
  MushafVerses verses;
  MushafState state;
  bool hideMode = false;
  bool verseView = false;
  bool versePeek = false;
  bool verseReturn = false;
  uint32_t savedVerse = 0;
  uint32_t edition = 0;
  uint32_t shownVerse = 0;
  uint8_t syncedOrientation = UINT8_MAX;
  uint16_t revealCount = 0;
  uint32_t revealPage = UINT32_MAX;
  uint16_t entryValue = 1;
  uint8_t entryDigit = 0;
  uint8_t verseChapter = 0;
  uint16_t verseVerse = 0;
  uint8_t versePart = 0;
  uint8_t verseParts = 1;
  std::vector<uint32_t> reviewKeys;
  uint16_t reviewIndex = 0;
  bool reviewShown = false;
  bool cleanNext = false;
  uint32_t shownPage = UINT32_MAX;
  uint16_t statePage = 0;
  uint8_t stateChapter = 0;
  std::atomic<bool> uiActive{false};
  std::atomic<bool> exitNow{false};
  uint32_t openedPage = UINT32_MAX;
  int8_t openedMarker = -1;
  bool markersFromHold = false;
  std::atomic<uint8_t> eventHead{0};
  std::atomic<uint8_t> eventTail{0};
  uint8_t events[EVENT_SLOTS] = {};
  UiMode uiMode = UiMode::Reading;
  uint16_t wordIndex = 0;
  uint32_t wordPage = UINT32_MAX;
  int listSelected = 0;
  int listTop = 0;
  int listVisible = 8;
  uint8_t listGroup = 0;

  enum class StatusBarOverlayPosition { Bottom, Top };
  struct StatusBarInfo {
    int currentPage;
    int pageCount;
    std::string title;
  };

  bool landscapePages() const;
  bool landscapeHalves() const;
  bool rightToLeft() const override;
  void applyPageOrientation();
  void renderPage();
  bool handleUiInput();
  void pushUiEvent(UiEvent event);
  void processUiEvents();
  void handleUiEvent(UiEvent event);
  bool leftHand() const;
  bool popupMode() const;
  bool fullListMode() const;
  void syncView();
  void backToOptions(int option);
  uint32_t verseKey() const;
  void setVerse(uint8_t chapter, uint16_t verse);
  uint16_t verseCount(uint8_t chapter) const;
  bool stepVerse(int step);
  void leaveVerse();
  void resumeVerse();
  void selectVerseWord();
  void present(bool turned, bool pageStart);
  void renderVerse();
  void drawPageEntry(int left, int right, int bottom);
  void hideWords(int originX, uint16_t from, int only);
  void stepReveal(int step, bool wholeVerse);
  void startReview();
  bool showReviewItem();
  void screenMarkers(bool& sajdah, int& rub) const;
  size_t markerText(char* text, size_t size, bool withJuz) const;
  void applyLayout();
  int markerAt(int index) const;
  uint8_t groupOfRow(int row) const;
  void fillPlace(MushafState::Place& place) const;
  void updateState();
  void jumpToVerse(uint8_t chapter, uint16_t verse);
  const XtcWordLayer::View& currentView() const { return words.view(words.viewOf(currentPage)); }
  bool turnScreen(int step);
  void switchView(uint8_t flags);
  void stepWord(int step);
  void stepLine(int step);
  void stepList(int step, int count);
  int listCount() const;
  void activateListRow();
  bool selectedWord(XtcWordLayer::Word& word) const;
  bool screenBookmarked() const;
  void renderMushafPage();
  void drawMushafUi();
  void drawSpine(int left, int right, int bottom);
  void invertTagged(int originX);
  void hintIcons(uint8_t icons[4]) const;
  void drawHints(int x, int width);
  void drawFooter(const XtcWordLayer::Word* word, int left, int right);
  void drawPortraitBar(const XtcWordLayer::Word* word);
  void drawSelection(const XtcWordLayer::Word& word, int screenWidth, int bottom);
  void drawPopup(const XtcWordLayer::Word* anchor, int left, int right, int bottom);
  void drawList(int left, int right, int bottom);
  void listRow(int index, char* label, size_t labelSize, char* detail, size_t detailSize, uint8_t& icon) const;
  const char* listTitle() const;
  const char* chapterName(uint8_t chapter) const;
  void openChapterSelection();
  void renderStatusBarOverlay(GfxRenderer& renderer, StatusBarOverlayPosition position) const;
  StatusBarInfo getStatusBarInfo() const;
  void openAdhkar();
  void noteAdhkarPage();
  bool onAdhkarEnd() const;
  void finishAdhkar();
  void saveProgress();
  void loadProgress();
  void restorePlace(const struct XtcProgress& progress);

  bool loadBook() override;
  std::string getBookTitle() const override { return xtc ? xtc->getTitle() : ""; }
  std::string getBookAuthor() const override { return xtc ? xtc->getAuthor() : ""; }
  std::string getBookThumbBmpPath() const override { return xtc ? xtc->getThumbBmpPath() : ""; }
  bool handleFormatInput() override;
  void renderBook() override;
  void applyInitialOrientation() override;

 public:
  static inline bool openSavedNext = false;
  static inline bool openAdhkarNext = false;
  bool savedFromHome = false;
  static inline int8_t openMarkerNext = -1;

  explicit XtcReaderActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string bookPath,
                             bool allowFastInitialRefresh)
      : ReaderActivity("XtcReader", renderer, mappedInput, std::move(bookPath), allowFastInitialRefresh) {}
  ~XtcReaderActivity() override = default;

  bool pageTurn(bool isForward) override;
  bool allowIdleNap() override { return words.available(); }
  bool skipPages(int amount) override;
  bool isAtEndOfBook() const override;
  void onReturnFromEndOfBook() override;

  ScreenshotInfo getScreenshotInfo() const override;
};
