#include "XtcReaderActivity.h"

#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Memory.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "ProgressFile.h"
#include "ReaderActivity.h"
#include "ReaderUtils.h"
#include "XtcProgress.h"
#include "XtcReaderChapterSelectionActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/MushafSet.h"

bool XtcReaderActivity::loadBook() {
  auto loadedXtc = makeUniqueNoThrow<Xtc>(bookPath, "/.crosspoint");
  if (!loadedXtc) {
    LOG_ERR("XTR", "Failed to allocate XTC object");
    return false;
  }
  if (!loadedXtc->load()) {
    LOG_ERR("XTR", "Failed to load XTC");
    return false;
  }
  xtc = std::move(loadedXtc);
  applyPageOrientation();
  xtc->setupCacheDir();
  edition = mushafset::editionOf(bookPath.c_str());
  if (mushafset::fitsScreen(bookPath.c_str()) && mushafset::matches(bookPath, ".wbw") && words.open(bookPath)) {
    marks.load();
    if (mushafset::matches(bookPath, ".trn")) translation.open(bookPath);
    if (mushafset::matches(bookPath, ".vrs")) verses.open(bookPath);
    state.load();
    const uint16_t day = state.khatmahDay;
    state.rollDay();
    if (day != state.khatmahDay) state.save();
  }
  loadProgress();
  openAdhkar();
  if (openSavedNext && words.available()) {
    uiMode = UiMode::Groups;
    savedFromHome = true;
    uiActive.store(true, std::memory_order_release);
  }
  openSavedNext = false;
  if (openMarkerNext >= 0 && openMarkerNext < MushafState::MARKERS && words.available()) {
    const auto& marker = state.markers[openMarkerNext];
    uint32_t page = 0;
    if (marker.page != 0 && words.findPage(words.viewOf(currentPage), marker.chapter, marker.verse, 1, page)) {
      currentPage = page;
      if (verseView) setVerse(marker.chapter, marker.verse);
    }
    openedMarker = openMarkerNext;
  }
  openMarkerNext = -1;
  openedPage = currentPage;
  return true;
}

void XtcReaderActivity::openChapterSelection() {
  if (xtc && xtc->hasChapters() && !xtc->getChapters().empty()) {
    startActivityForResult(std::make_unique<XtcReaderChapterSelectionActivity>(renderer, mappedInput, xtc, currentPage),
                           [this](const ActivityResult& result) {
                             if (!result.isCancelled) {
                               currentPage = std::get<PageResult>(result.data).page;
                               lowerHalf = false;
                               requestUpdate();
                             }
                           });
  }
}

bool XtcReaderActivity::handleFormatInput() {
  if (!xtc) {
    return false;
  }

  if (words.available() && xtc->getBitDepth() == 1) {
    return handleUiInput();
  }

  // Enter chapter selection activity on Confirm release or touch menu gesture
  const bool touchMenu = ReaderUtils::isTouchMenuGesture(renderer, mappedInput);
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) || touchMenu) {
    if (touchMenu && xtc->hasChapters() && !xtc->getChapters().empty()) haptic_feedback::touchAction();
    openChapterSelection();
    return true;
  }
  return false;
}

void XtcReaderActivity::applyInitialOrientation() { renderer.setOrientation(GfxRenderer::Orientation::Portrait); }

bool XtcReaderActivity::landscapePages() const {
  return xtc && xtc->hasLandscapePages() &&
         (SETTINGS.orientation == CrossPointSettings::LANDSCAPE_CW ||
          SETTINGS.orientation == CrossPointSettings::LANDSCAPE_CCW);
}

bool XtcReaderActivity::landscapeHalves() const { return landscapePages() && xtc->landscapeParts() == 2; }

bool XtcReaderActivity::rightToLeft() const { return xtc && ReaderUtils::isRtlBookLanguage(xtc->getLanguage()); }

void XtcReaderActivity::applyPageOrientation() {
  if (landscapePages()) {
    ReaderUtils::applyOrientation(renderer, SETTINGS.orientation);
  } else {
    renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  }
}

void XtcReaderActivity::renderBook() {
  if (!xtc) {
    return;
  }

  applyPageOrientation();
  processUiEvents();
  renderPage();
  if (savedPage != currentPage || savedLowerHalf != lowerHalf || savedVerse != verseKey()) saveProgress();
  updateState();
  noteAdhkarPage();
}

XtcReaderActivity::StatusBarInfo XtcReaderActivity::getStatusBarInfo() const {
  const auto sb = SETTINGS.statusBarSpec();
  const int bookPageCount = static_cast<int>(xtc->getPageCount());
  const int bookPage = static_cast<int>(currentPage) + 1;
  std::string title = sb.titleMode == CrossPointSettings::STATUS_BAR_TITLE::BOOK_TITLE ? xtc->getTitle() : "";

  if (!xtc->hasChapters()) {
    return StatusBarInfo{bookPage, bookPageCount, std::move(title)};
  }

  const auto& chapters = xtc->getChapters();
  const auto chapterIt = std::find_if(chapters.begin(), chapters.end(), [this](const xtc::ChapterInfo& chapter) {
    return currentPage >= chapter.startPage && currentPage <= chapter.endPage;
  });

  if (chapterIt == chapters.end() || chapterIt->endPage < chapterIt->startPage) {
    return StatusBarInfo{bookPage, bookPageCount, std::move(title)};
  }

  if (sb.titleMode == CrossPointSettings::STATUS_BAR_TITLE::CHAPTER_TITLE) {
    title = chapterIt->name.empty() ? tr(STR_UNNAMED) : chapterIt->name;
  }

  if (xtc->landscapeParts() == 2) return StatusBarInfo{bookPage, bookPageCount, std::move(title)};

  return StatusBarInfo{static_cast<int>(currentPage - chapterIt->startPage) + 1,
                       static_cast<int>(chapterIt->endPage - chapterIt->startPage) + 1, std::move(title)};
}

void XtcReaderActivity::renderStatusBarOverlay(GfxRenderer& renderer, const StatusBarOverlayPosition position) const {
  const bool ownFooter = xtc->hasLandscapePages();
  const uint8_t mode = ownFooter ? static_cast<uint8_t>(CrossPointSettings::XTC_STATUS_BAR_MODE::XTC_STATUS_BAR_BOTTOM)
                                 : SETTINGS.statusBarSpec().xtcMode;
  const bool drawBottom = mode == CrossPointSettings::XTC_STATUS_BAR_MODE::XTC_STATUS_BAR_BOTTOM &&
                          position == StatusBarOverlayPosition::Bottom;
  const bool drawTop =
      mode == CrossPointSettings::XTC_STATUS_BAR_MODE::XTC_STATUS_BAR_TOP && position == StatusBarOverlayPosition::Top;
  if (!drawBottom && !drawTop) {
    return;
  }

  const int statusBarHeight = UITheme::getInstance().getStatusBarHeight();
  if (statusBarHeight <= 0) {
    return;
  }

  int orientedMarginTop, orientedMarginRight, orientedMarginBottom, orientedMarginLeft;
  renderer.getOrientedViewableTRBL(&orientedMarginTop, &orientedMarginRight, &orientedMarginBottom,
                                   &orientedMarginLeft);

  int clearY;
  int paddingBottom = 0;
  if (position == StatusBarOverlayPosition::Bottom) {
    clearY = renderer.getScreenHeight() - orientedMarginBottom - statusBarHeight - 4;
    if (clearY < 0) {
      clearY = 0;
    }
  } else {
    clearY = orientedMarginTop;
    paddingBottom = renderer.getScreenHeight() - statusBarHeight - orientedMarginBottom - orientedMarginTop - 4;
  }
  const int clearHeight = position == StatusBarOverlayPosition::Bottom
                              ? renderer.getScreenHeight() - orientedMarginBottom - clearY
                              : statusBarHeight + 4;
  if (clearHeight > 0) {
    renderer.fillRect(0, clearY, renderer.getScreenWidth(), clearHeight, false);
  }

  const auto pageInfo = getStatusBarInfo();
  const int pageCount = ownFooter ? pageInfo.pageCount : static_cast<int>(xtc->getPageCount());
  const int displayPage = ownFooter ? pageInfo.currentPage : static_cast<int>(currentPage) + 1;
  const float progress = pageCount > 0 ? (static_cast<float>(displayPage) * 100.0f) / pageCount : 0.0f;
  GUI.drawStatusBar(renderer, progress, pageInfo.currentPage, pageInfo.pageCount, pageInfo.title, paddingBottom);
}

void XtcReaderActivity::renderPage() {
  const ReaderUtils::ReaderRefreshScope readerRefresh;
  if (xtc->getBitDepth() == 1 && words.available()) {
    renderMushafPage();
    return;
  }
  if (bookPath == MushafState::BOOK_PATH) {
    renderer.clearScreen();
    const Rect area{40, renderer.getScreenHeight() / 2 - 60, renderer.getScreenWidth() - 80, 120};
    const auto status = mushafset::check();
    UITheme::drawCenteredWrappedText(renderer, area, UI_12_FONT_ID,
                                     status == mushafset::Status::Incomplete    ? tr(STR_MUSHAF_INCOMPLETE)
                                     : status == mushafset::Status::OtherScreen ? tr(STR_MUSHAF_OTHER_SCREEN)
                                                                                : tr(STR_MUSHAF_MIXED),
                                     4, true, EpdFontFamily::BOLD);
    renderer.displayBuffer();
    return;
  }
  const bool landscape = landscapePages();
  const uint16_t pageWidth = landscape ? xtc->getPageHeight() : xtc->getPageWidth();
  const uint16_t pageHeight = landscape ? xtc->getPageWidth() : xtc->getPageHeight();
  uint32_t storedPage = currentPage;
  if (landscape) {
    storedPage = xtc->getPageCount() + currentPage * xtc->landscapeParts() + (landscapeHalves() && lowerHalf ? 1 : 0);
  }
  const uint8_t bitDepth = xtc->getBitDepth();

  size_t pageBufferSize;
  if (bitDepth == 2) {
    pageBufferSize = static_cast<size_t>(pageWidth) * ((static_cast<size_t>(pageHeight) + 7) / 8) * 2;
  } else {
    pageBufferSize = ((pageWidth + 7) / 8) * pageHeight;
  }

  uint8_t* pageBuffer = static_cast<uint8_t*>(malloc(pageBufferSize));
  if (!pageBuffer) {
    LOG_ERR("XTR", "Failed to allocate page buffer (%lu bytes)", pageBufferSize);
    renderer.clearScreen();
    renderer.drawCenteredText(UI_12_FONT_ID, 300, tr(STR_MEMORY_ERROR), true, EpdFontFamily::BOLD);
    renderer.displayBuffer();
    return;
  }

  size_t bytesRead = xtc->loadPage(storedPage, pageBuffer, pageBufferSize);
  if (bytesRead == 0) {
    LOG_ERR("XTR", "Failed to load page %lu: bufferSize=%lu bitDepth=%u error=%s", currentPage, pageBufferSize,
            bitDepth, xtc::errorToString(xtc->getLastError()));
    free(pageBuffer);
    renderer.clearScreen();
    renderer.drawCenteredText(UI_12_FONT_ID, 300, tr(STR_PAGE_LOAD_ERROR), true, EpdFontFamily::BOLD);
    renderer.displayBuffer();
    return;
  }

  renderer.clearScreen();

  const uint16_t maxSrcY = pageHeight;
  if (bitDepth == 2) {
    const size_t planeSize = static_cast<size_t>(pageWidth) * ((static_cast<size_t>(pageHeight) + 7) / 8);
    const uint8_t* plane1 = pageBuffer;
    const uint8_t* plane2 = pageBuffer + planeSize;
    const size_t colBytes = (pageHeight + 7) / 8;

    auto getPixelValue = [&](uint16_t x, uint16_t y) -> uint8_t {
      const size_t colIndex = pageWidth - 1 - x;
      const size_t byteInCol = y / 8;
      const size_t bitInByte = 7 - (y % 8);
      const size_t byteOffset = colIndex * colBytes + byteInCol;
      const uint8_t bit1 = (plane1[byteOffset] >> bitInByte) & 1;
      const uint8_t bit2 = (plane2[byteOffset] >> bitInByte) & 1;
      return (bit1 << 1) | bit2;
    };

    for (uint16_t y = 0; y < pageHeight; y++) {
      for (uint16_t x = 0; x < pageWidth; x++) {
        if (getPixelValue(x, y) >= 1) {
          renderer.drawPixel(x, y, true);
        }
      }
    }

    if (pagesUntilFullRefresh <= 1) {
      // Periodic ghost cleanup: scrub via the normal path, then run the
      // settle flavor of the grayscale base pass (DTM planes are equal after
      // the display sync, so only the gentle reinforcement cells fire).
      // Combined-base panels (Paper Mono) instead defer the base so the gray
      // planes below join it in one waveform.
      if (renderer.grayscaleCapabilities().base == HalDisplay::GrayscaleBase::Combined) {
        renderer.displayGrayscaleBase(HalDisplay::HALF_REFRESH);
      } else {
        renderer.displayBuffer(HalDisplay::HALF_REFRESH);
        renderer.preconditionGrayscale();
      }
      pagesUntilFullRefresh = SETTINGS.getRefreshFrequency();
    } else {
      renderer.displayGrayscaleBase(HalDisplay::FAST_REFRESH);
      pagesUntilFullRefresh--;
    }

    renderer.clearScreen(0x00);
    for (uint16_t y = 0; y < pageHeight; y++) {
      for (uint16_t x = 0; x < pageWidth; x++) {
        if (getPixelValue(x, y) == 1) {
          renderer.drawPixel(x, y, false);
        }
      }
    }
    renderer.copyGrayscaleLsbBuffers();

    renderer.clearScreen(0x00);
    for (uint16_t y = 0; y < pageHeight; y++) {
      for (uint16_t x = 0; x < pageWidth; x++) {
        const uint8_t pv = getPixelValue(x, y);
        if (pv == 1 || pv == 2) {
          renderer.drawPixel(x, y, false);
        }
      }
    }
    renderer.copyGrayscaleMsbBuffers();

    renderer.displayGrayBuffer();

    renderer.clearScreen();
    for (uint16_t y = 0; y < pageHeight; y++) {
      for (uint16_t x = 0; x < pageWidth; x++) {
        if (getPixelValue(x, y) >= 1) {
          renderer.drawPixel(x, y, true);
        }
      }
    }

    renderer.cleanupGrayscaleWithFrameBuffer();

    free(pageBuffer);

    LOG_DBG("XTR", "Rendered page %lu/%lu (2-bit grayscale)", currentPage + 1, xtc->getPageCount());
    markPageRendered();
    return;
  } else {
    const size_t srcRowBytes = (pageWidth + 7) / 8;
    for (uint16_t srcY = 0; srcY < maxSrcY; srcY++) {
      const size_t srcRowStart = srcY * srcRowBytes;

      for (uint16_t srcX = 0; srcX < pageWidth; srcX++) {
        const size_t srcByte = srcRowStart + srcX / 8;
        const size_t srcBit = 7 - (srcX % 8);
        const bool isBlack = !((pageBuffer[srcByte] >> srcBit) & 1);

        if (isBlack) {
          renderer.drawPixel(srcX, srcY, true);
        }
      }
    }
  }

  free(pageBuffer);

  const bool top = !xtc->hasLandscapePages() &&
                   SETTINGS.statusBarSpec().xtcMode == CrossPointSettings::XTC_STATUS_BAR_MODE::XTC_STATUS_BAR_TOP;
  renderStatusBarOverlay(renderer, top ? StatusBarOverlayPosition::Top : StatusBarOverlayPosition::Bottom);
  ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh);

  LOG_DBG("XTR", "Rendered page %lu/%lu (%u-bit)", currentPage + 1, xtc->getPageCount(), bitDepth);
  markPageRendered();
}

bool XtcReaderActivity::pageTurn(bool isForward) {
  if (!xtc) return false;
  if (isForward) {
    if (onAdhkarEnd()) finishAdhkar();
    if (landscapeHalves() && !lowerHalf && currentPage < xtc->getPageCount()) {
      lowerHalf = true;
      return true;
    }
    if (currentPage < xtc->getPageCount()) {
      lowerHalf = false;
      currentPage++;
      return true;
    }
  } else {
    if (landscapeHalves() && lowerHalf) {
      lowerHalf = false;
      return true;
    }
    if (currentPage > 0) {
      lowerHalf = landscapeHalves();
      currentPage--;
      return true;
    }
  }
  return false;
}

bool XtcReaderActivity::skipPages(int amount) {
  if (!xtc) return false;
  int newPage = static_cast<int>(currentPage) + amount;
  if (newPage < 0) newPage = 0;
  if (newPage > static_cast<int>(xtc->getPageCount())) newPage = static_cast<int>(xtc->getPageCount());
  if (newPage != static_cast<int>(currentPage)) {
    currentPage = static_cast<uint32_t>(newPage);
    lowerHalf = false;
    return true;
  }
  return false;
}

bool XtcReaderActivity::isAtEndOfBook() const { return xtc && currentPage >= xtc->getPageCount(); }

void XtcReaderActivity::onReturnFromEndOfBook() {
  if (xtc && xtc->getPageCount() > 0) {
    currentPage = xtc->getPageCount() - 1;
    lowerHalf = landscapeHalves();
  } else {
    currentPage = 0;
  }
}

void XtcReaderActivity::openAdhkar() {
  const bool fromHome = openAdhkarNext;
  openAdhkarNext = false;
  if (bookPath != adhkar::BOOK_PATH) return;
  adhkarSession.load();
  if (adhkarSession.part == adhkar::PartNone) return;
  const auto& chapters = xtc->getChapters();
  if (static_cast<size_t>(adhkarSession.part) >= chapters.size()) {
    adhkarSession.part = adhkar::PartNone;
    return;
  }
  const auto& chapter = chapters[adhkarSession.part];
  const bool outside = currentPage < chapter.startPage || currentPage > chapter.endPage;
  if (!adhkarSession.started || (fromHome && outside)) currentPage = chapter.startPage;
  if (!adhkarSession.started) {
    adhkarSession.started = true;
    adhkarSession.save();
  }
}

void XtcReaderActivity::noteAdhkarPage() {
  if (onAdhkarEnd()) finishAdhkar();
}

bool XtcReaderActivity::onAdhkarEnd() const {
  return adhkarSession.part != adhkar::PartNone && !adhkarSession.done &&
         currentPage == xtc->getChapters()[adhkarSession.part].endPage;
}

void XtcReaderActivity::finishAdhkar() {
  if (adhkarFinished.exchange(true)) return;
  adhkarSession.done = true;
  adhkarSession.save();
}

void XtcReaderActivity::saveProgress() {
  if (!xtc || (bookPath == MushafState::BOOK_PATH && !words.available())) return;
  savedPage = currentPage;
  savedLowerHalf = lowerHalf;
  savedVerse = verseKey();
  XtcProgress progress;
  progress.page = currentPage;
  progress.lowerHalf = lowerHalf;
  progress.verseView = savedVerse;
  progress.edition = edition;
  if (words.available()) {
    progress.view = words.viewOf(currentPage);
    if (words.loadedPage() == currentPage) progress.firstWord = words.firstWordKey();
  }
  uint8_t data[XtcProgress::BYTES];
  progress.encode(data);
  if (!ProgressFile::writeAtomic(xtc->getCachePath(), data, sizeof(data))) {
    LOG_ERR("XTC", "Failed to save progress: page %lu", currentPage);
  }
}

void XtcReaderActivity::loadProgress() {
  if (!xtc) return;
  HalFile f;
  if (Storage.openFileForRead("XTC", xtc->getCachePath() + "/progress.bin", f)) {
    XtcProgress progress;
    if (progress.read(f)) {
      currentPage = progress.page;
      lowerHalf = progress.lowerHalf;
      if (currentPage >= xtc->getPageCount() && xtc->getPageCount() > 0) {
        currentPage = xtc->getPageCount() - 1;
      }
      if (progress.edition != edition && words.available()) restorePlace(progress);
      const auto chapter = static_cast<uint8_t>(progress.verseView >> 16);
      const auto verse = static_cast<uint16_t>(progress.verseView);
      if (words.available() && verse > 0 && verse <= verseCount(chapter)) {
        verseChapter = chapter;
        verseVerse = verse;
        verseView = true;
      }
      LOG_DBG("XTC", "Loaded progress: page %lu/%lu", currentPage + 1, xtc->getPageCount());
      return;
    }
  }
  if (words.available() && state.last.page != 0) {
    uint32_t page = 0;
    if (words.findPage(0, state.last.chapter, state.last.verse, 1, page)) currentPage = page;
  }
}

void XtcReaderActivity::restorePlace(const XtcProgress& progress) {
  uint32_t page = 0;
  if (progress.firstWord != 0) {
    if (words.findPage(progress.view, progress.firstWord >> 24, static_cast<uint16_t>(progress.firstWord >> 8),
                       static_cast<uint8_t>(progress.firstWord), page)) {
      currentPage = page;
    }
    return;
  }
  if (state.last.page == 0) return;
  if (words.loadPage(currentPage) && words.pageInfo().mushafPage == state.last.page) return;
  if (words.findPage(words.viewOf(currentPage), state.last.chapter, state.last.verse, 1, page)) currentPage = page;
}

ScreenshotInfo XtcReaderActivity::getScreenshotInfo() const {
  ScreenshotInfo info;
  info.readerType = ScreenshotInfo::ReaderType::Xtc;
  if (xtc) {
    const std::string t = xtc->getTitle();
    snprintf(info.title, sizeof(info.title), "%s", t.c_str());
    const uint32_t pageCount = xtc->getPageCount();
    info.totalPages = pageCount;
    uint32_t clampedPage = (pageCount > 0 && currentPage >= pageCount) ? pageCount - 1 : currentPage;
    info.progressPercent = pageCount > 0 ? xtc->calculateProgress(clampedPage) : 0;
    // XTC progress already counts the visible page as read.
    info.endProgressPercent = info.progressPercent;
    info.currentPage = static_cast<int>(clampedPage) + 1;
  } else {
    info.currentPage = currentPage + 1;
  }
  return info;
}
