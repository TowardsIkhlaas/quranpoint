#include "GetBooksActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <WiFi.h>

#include <algorithm>
#include <cstdio>

#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "network/UpdateNotice.h"

namespace fui = freeink::ui;

namespace {
constexpr unsigned long REPAINT_MS = 5000;
constexpr unsigned long POLL_MS = 25;

std::string megabytes(const uint32_t bytes) {
  char text[24];
  snprintf(text, sizeof(text), "%u MB", static_cast<unsigned>(std::max<uint32_t>(1, (bytes + 500000) / 1000000)));
  return text;
}
}  // namespace

GetBooksActivity::GetBooksActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("GetBooks", renderer, mappedInput) {}

const char* GetBooksActivity::headerTitle() const { return tr(STR_GET_BOOKS); }

void GetBooksActivity::onEnter() {
  UiListActivity::onEnter();
  WiFi.mode(WIFI_STA);
  auto wifi = makeUniqueNoThrow<WifiSelectionActivity>(renderer, mappedInput);
  if (!wifi) {
    LOG_ERR("LIBR", "OOM: Wi-Fi selection");
    finish();
    return;
  }
  startActivityForResult(std::move(wifi), [this](const ActivityResult& selection) {
    if (selection.isCancelled) {
      finish();
    } else {
      loadList();
    }
  });
}

void GetBooksActivity::onExit() {
  Activity::onExit();
  if (WiFi.getMode() != WIFI_MODE_NULL) {
    updatenotice::checkBeforeDisconnect(renderer);
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
}

void GetBooksActivity::setState(const State next) {
  RenderLock lock(*this);
  state = next;
  shownPercent = -1;
}

void GetBooksActivity::loadList() {
  current = -1;
  setState(State::Loading);
  requestUpdateAndWait();
  result = library.fetchList([this] { return keepGoing(); });
  if (result == BookLibrary::Result::Cancelled) {
    finish();
    return;
  }
  if (result == BookLibrary::Result::Ok) nav.reset();
  setState(result == BookLibrary::Result::Ok ? State::List : State::Failed);
  requestUpdate();
}

bool GetBooksActivity::onProgress(const BookLibrary::Phase next, const uint32_t done, const uint32_t total) {
  const bool changed = next != phase;
  phase = next;
  doneBytes = done;
  totalBytes = total;
  if (changed) shownPercent = -1;
  if (changed || millis() - lastRepaint >= REPAINT_MS) {
    lastRepaint = millis();
    requestUpdate(true);
  }
  return keepGoing();
}

bool GetBooksActivity::keepGoing() {
  if (millis() - lastPoll < POLL_MS) return true;
  lastPoll = millis();
  mappedInput.update(true);
  return !mappedInput.isPressed(MappedInputManager::Button::Back) &&
         !mappedInput.wasPressed(MappedInputManager::Button::Back);
}

const char* GetBooksActivity::titleOf(const BookLibrary::Book& book) const {
  return I18N.getLanguage() == Language::AR ? book.titleArabic.c_str() : book.title.c_str();
}

void GetBooksActivity::download(const int index) {
  current = index;
  const BookLibrary::Book& book = library.getBooks()[index];
  phase = BookLibrary::Phase::Download;
  doneBytes = 0;
  totalBytes = book.size();
  setState(State::Working);
  requestUpdateAndWait();
  lastRepaint = millis();
  result = library.download(book, [this](const BookLibrary::Phase next, const uint32_t done, const uint32_t total) {
    return onProgress(next, done, total);
  });
  skipBackRelease = mappedInput.isPressed(MappedInputManager::Button::Back);
  setState(result == BookLibrary::Result::Ok          ? State::Done
           : result == BookLibrary::Result::Cancelled ? State::List
                                                      : State::Failed);
  requestUpdate();
}

void GetBooksActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  nav.selected = index;
  app.clearTapFlash();
  const BookLibrary::Book& book = library.getBooks()[index];
  const char* action = book.current() ? tr(STR_DOWNLOAD_AGAIN) : book.present ? tr(STR_UPDATE) : tr(STR_DOWNLOAD);
  const char* options[] = {tr(STR_CANCEL), action};
  confirmPopup.show(titleOf(book), options, 2, book.current() ? 0 : 1, [this, index](const int choice) {
    if (choice == 1) download(index);
  });
  requestUpdate();
}

bool GetBooksActivity::handleCustomInput() {
  if (skipBackRelease && mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    skipBackRelease = false;
    return true;
  }
  if (state == State::List) return confirmPopup.handleInput(mappedInput, [this] { requestUpdate(); });
  if (state != State::Done && state != State::Failed) return true;

  int x = 0;
  int y = 0;
  const bool back = mappedInput.wasReleased(MappedInputManager::Button::Back);
  const bool confirm =
      mappedInput.wasReleased(MappedInputManager::Button::Confirm) || mappedInput.wasScreenTapped(x, y);
  if (state == State::Done && (back || confirm)) {
    setState(State::List);
    requestUpdate();
  } else if (state == State::Failed && back) {
    if (current < 0) {
      finish();
      return true;
    }
    setState(State::List);
    requestUpdate();
  } else if (state == State::Failed && confirm) {
    if (current < 0) {
      loadList();
    } else {
      download(current);
    }
  }
  return true;
}

const char* GetBooksActivity::problem() const {
  switch (result) {
    case BookLibrary::Result::Offline:
      return tr(STR_LIBRARY_OFFLINE);
    case BookLibrary::Result::Untrusted:
      return tr(STR_LIBRARY_UNTRUSTED);
    case BookLibrary::Result::TooNew:
      return tr(STR_LIBRARY_TOO_NEW);
    case BookLibrary::Result::LowMemory:
      return tr(STR_MEMORY_ERROR);
    case BookLibrary::Result::CardError:
      return tr(STR_LIBRARY_CARD_ERROR);
    default:
      return tr(STR_LIBRARY_UNAVAILABLE);
  }
}

void GetBooksActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  const auto& books = library.getBooks();
  if (books.empty()) {
    screen.centeredText(tr(STR_LIBRARY_NONE), screen.theme().bodyText);
    return;
  }
  rowItems.assign(books.size(), {});
  rowValues.resize(books.size());
  for (size_t i = 0; i < books.size(); i++) {
    const auto& book = books[i];
    rowValues[i] = book.current() ? tr(STR_INSTALLED) : book.present ? tr(STR_UPDATE) : megabytes(book.size());
    rowItems[i].label = titleOf(book);
    rowItems[i].value = rowValues[i].c_str();
    rowItems[i].actionValue = static_cast<int16_t>(i);
  }
  fui::ListProps props;
  props.items = rowItems.data();
  props.count = static_cast<uint16_t>(rowItems.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  props.valueInset = 8;
  syncListViewport(screen, props);
  screen.list(props);
}

void GetBooksActivity::drawFooter() {
  const bool any = listCount() > 0;
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), any ? tr(STR_SELECT) : "", any ? tr(STR_DIR_UP) : "",
                                            any ? tr(STR_DIR_DOWN) : "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void GetBooksActivity::render(RenderLock&& lock) {
  if (state == State::List) {
    if (confirmPopup.processRender(renderer, mappedInput)) return;
    UiListActivity::render(std::move(lock));
    return;
  }

  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int middle = (renderer.getScreenHeight() - lineHeight) / 2;
  const int barY = middle + metrics.verticalSpacing;
  const int barHeight = metrics.progressBarHeight + BaseTheme::PROGRESS_LABEL_GAP + lineHeight;
  const int percent = totalBytes > 0 ? static_cast<int>(static_cast<uint64_t>(doneBytes) * 100 / totalBytes) : 0;
  const bool barOnly = state == State::Working && shownPercent >= 0;
  if (barOnly) {
    if (percent == shownPercent) return;
    renderer.fillRect(0, barY, pageWidth, barHeight, false);
  } else {
    renderer.clearScreen();
    drawChrome();
  }

  const char* back = tr(STR_BACK);
  const char* confirm = "";
  if (state == State::Loading) {
    renderer.drawCenteredText(UI_10_FONT_ID, middle, tr(STR_LOADING_POPUP));
    back = tr(STR_CANCEL);
  } else if (state == State::Working) {
    if (!barOnly) {
      const auto& book = library.getBooks()[current];
      renderer.drawCenteredText(UI_10_FONT_ID, middle - 2 * lineHeight, titleOf(book), true, EpdFontFamily::BOLD);
      renderer.drawCenteredText(UI_10_FONT_ID, middle - lineHeight,
                                phase == BookLibrary::Phase::Check ? tr(STR_LIBRARY_CHECKING) : tr(STR_DOWNLOADING));
    }
    GUI.drawProgressBar(
        renderer,
        Rect{metrics.contentSidePadding, barY, pageWidth - metrics.contentSidePadding * 2, metrics.progressBarHeight},
        percent, 100);
    shownPercent = percent;
    if (barOnly) {
      renderer.displayWindow(0, barY, pageWidth, barHeight);
      return;
    }
    back = tr(STR_CANCEL);
  } else if (state == State::Done) {
    renderer.drawCenteredText(UI_10_FONT_ID, middle, tr(STR_LIBRARY_DONE), true, EpdFontFamily::BOLD);
  } else if (state == State::Failed) {
    const Rect area{metrics.contentSidePadding, middle, pageWidth - metrics.contentSidePadding * 2, 4 * lineHeight};
    UITheme::drawCenteredWrappedText(renderer, area, UI_10_FONT_ID, problem(), 4, true, EpdFontFamily::REGULAR,
                                     UITheme::TextVerticalAlignment::TOP);
    confirm = tr(STR_RETRY);
  }
  const auto labels = mappedInput.mapLabels(back, confirm, "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
