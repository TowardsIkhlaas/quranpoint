#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <I18n.h>
#include <esp_attr.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "CrossPointSettings.h"
#include "HomeActivity.h"
#include "activities/ActivityManager.h"
#include "activities/reader/MushafMarks.h"
#include "activities/reader/XtcReaderActivity.h"
#include "components/HomeArt.h"
#include "components/MushafIcons.h"
#include "components/UITheme.h"
#include "components/icons/library.h"
#include "components/icons/settings2.h"
#include "fontIds.h"
#include "util/SalahTimes.h"

using namespace mushaficons;

namespace {
using Button = MappedInputManager::Button;
constexpr int8_t BOOK_ROW = 4;
constexpr int8_t SALAH_ROW = 5;
constexpr int8_t ADHKAR_ROW = 6;
constexpr uint32_t CURSOR_MAGIC = 0x51484300;
RTC_NOINIT_ATTR uint32_t homeCursor;

void drawQuranIcon(const GfxRenderer& renderer, const int cx, const int cy) {
  renderer.drawLine(cx, cy - 9, cx, cy + 11, 2, true);
  for (int side = -1; side <= 1; side += 2) {
    renderer.drawLine(cx, cy - 9, cx + side * 14, cy - 13, 2, true);
    renderer.drawLine(cx + side * 14, cy - 13, cx + side * 14, cy + 7, 2, true);
    renderer.drawLine(cx + side * 14, cy + 7, cx, cy + 11, 2, true);
    renderer.drawLine(cx + side * 4, cy - 5, cx + side * 10, cy - 7, true);
    renderer.drawLine(cx + side * 4, cy, cx + side * 10, cy - 2, true);
    renderer.drawLine(cx + side * 4, cy + 5, cx + side * 10, cy + 3, true);
  }
}
void drawSavedIcon(const GfxRenderer& renderer, const int cx, const int cy) {
  const int xs[6] = {cx - 9, cx + 9, cx + 9, cx, cx - 9, cx - 9};
  const int ys[6] = {cy - 13, cy - 13, cy + 13, cy + 5, cy + 13, cy - 13};
  for (int i = 0; i < 5; i++) renderer.drawLine(xs[i], ys[i], xs[i + 1], ys[i + 1], 2, true);
}

bool landscapeSetting() {
  return SETTINGS.orientation == CrossPointSettings::LANDSCAPE_CW ||
         SETTINGS.orientation == CrossPointSettings::LANDSCAPE_CCW;
}
bool leftHandSetting() { return SETTINGS.orientation == CrossPointSettings::LANDSCAPE_CW; }
}  // namespace

const RecentBook* HomeActivity::homeBook() const {
  for (const RecentBook& book : recentBooks) {
    if (book.path == MUSHAF_PATH) continue;
    if (book.path == adhkar::BOOK_PATH && adhkarPart != adhkar::PartNone) continue;
    return &book;
  }
  return nullptr;
}

int HomeActivity::homeRows(int8_t kinds[HOME_ROWS]) const {
  MushafState state;
  state.load();
  int count = 0;
  kinds[count++] = 0;
  for (int8_t i = 0; mushafReadable && i < MushafState::MARKERS; i++) {
    if (state.markers[i].page != 0) kinds[count++] = static_cast<int8_t>(i + 1);
  }
  if (homeBook()) kinds[count++] = BOOK_ROW;
  if (adhkarPart != adhkar::PartNone) kinds[count++] = ADHKAR_ROW;
  salah::Store store;
  store.load();
  if (store.enabled) kinds[count++] = SALAH_ROW;
  return count;
}

namespace {
int restoredRow(const int8_t* kinds, const int count) {
  if ((homeCursor & 0xFFFFFF00u) != CURSOR_MAGIC) return 0;
  const int8_t kind = static_cast<int8_t>(homeCursor & 0xFF);
  for (int i = 0; i < count; i++) {
    if (kinds[i] == kind) return i;
  }
  return 0;
}
void rememberRow(const int8_t kind) { homeCursor = CURSOR_MAGIC | static_cast<uint8_t>(kind); }
}  // namespace

void HomeActivity::loopMushafHome() {
  const int leftStep = (gpio.hasEdgeSideButtons() && landscapeSetting() && !leftHandSetting()) ? 1 : -1;
  const bool sideBack = mappedInput.wasReleased(Button::PageBack);
  const bool sideForward = mappedInput.wasReleased(Button::PageForward);
  if (homeRow < 0) {
    int8_t kinds[HOME_ROWS];
    homeRow = restoredRow(kinds, homeRows(kinds));
  }
  if (mappedInput.wasReleased(Button::Back)) {
    int8_t kinds[HOME_ROWS];
    const int count = homeRows(kinds);
    const int8_t kind = kinds[std::clamp(homeRow, 0, count - 1)];
    if (kind == SALAH_ROW) {
      salah::Store store;
      store.load();
      if (store.hasCity()) {
        activityManager.goToClockSync();
      } else {
        activityManager.goToCityPicker();
      }
      return;
    }
    if (kind == BOOK_ROW) {
      if (const RecentBook* book = homeBook()) {
        onRecentBookSelected(book->path);
        return;
      }
    }
    if (kind == ADHKAR_ROW) {
      XtcReaderActivity::openAdhkarNext = true;
      onRecentBookSelected(adhkar::BOOK_PATH);
      return;
    }
    if (!mushafReadable) {
      activityManager.goToGetBooks();
      return;
    }
    XtcReaderActivity::openMarkerNext = static_cast<int8_t>(kind - 1);
    onRecentBookSelected(MUSHAF_PATH);
  } else if (mappedInput.wasReleased(Button::Confirm)) {
    onLibraryOpen();
  } else if (mappedInput.wasReleased(Button::Left)) {
    if (!mushafReadable) {
      activityManager.goToGetBooks();
      return;
    }
    XtcReaderActivity::openSavedNext = true;
    onRecentBookSelected(MUSHAF_PATH);
  } else if (mappedInput.wasReleased(Button::Right)) {
    onSettingsOpen();
  } else if (sideBack || sideForward) {
    int8_t kinds[HOME_ROWS];
    const int count = homeRows(kinds);
    const int step = (sideBack ? -1 : 1) * leftStep * -1;
    homeRow = (std::clamp(homeRow, 0, count - 1) + count + step) % count;
    rememberRow(kinds[homeRow]);
    if (count > 1) requestUpdate();
  }
}

void HomeActivity::renderMushafHome() {
  const bool landscape = landscapeSetting();
  const bool leftHand = leftHandSetting();
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  if (landscape) {
    renderer.setOrientation(leftHand ? GfxRenderer::Orientation::LandscapeClockwise
                                     : GfxRenderer::Orientation::LandscapeCounterClockwise);
  }
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  renderer.clearScreen();

  constexpr int strip = 96;
  const int barTop = height - 92;
  const int left = landscape && leftHand ? strip : 0;
  const int right = landscape ? left + width - strip : width;
  const int bottom = landscape ? height - 8 : barTop - 12;

  const RecentBook* lastBook = homeBook();
  MushafState state;
  state.load();
  salah::Store prayers;
  prayers.load();
  int8_t kinds[HOME_ROWS];
  const int rowCount = homeRows(kinds);
  if (homeRow < 0) homeRow = restoredRow(kinds, rowCount);
  homeRow = std::clamp(homeRow, 0, rowCount - 1);
  const bool salahRow = kinds[rowCount - 1] == SALAH_ROW;
  const bool adhkarRow = adhkarPart != adhkar::PartNone;
  const int quranRows = rowCount - (lastBook ? 1 : 0) - (adhkarRow ? 1 : 0) - (salahRow ? 1 : 0);
  const bool missing = !mushafReadable;
  const bool khatmah = !missing && state.khatmahDaily != 0 && state.last.page != 0;
  const int8_t activeKind = kinds[homeRow];

  if (rowCount > 1) {
    if (!gpio.hasEdgeSideButtons()) {
      constexpr int upY = 384;
      constexpr int downY = 467;
      if (landscape) {
        drawIcon(renderer, IconUp, leftHand ? width - upY : upY, leftHand ? height - 14 : 14);
        drawIcon(renderer, IconDown, leftHand ? width - downY : downY, leftHand ? height - 14 : 14);
      } else {
        drawIcon(renderer, IconUp, width - 14, upY);
        drawIcon(renderer, IconDown, width - 14, downY);
      }
    } else if (landscape) {
      const int sideX = leftHand ? width - 194 : 194;
      drawIcon(renderer, IconUp, sideX, 14);
      drawIcon(renderer, IconDown, sideX, height - 14);
    } else {
      drawIcon(renderer, IconUp, 14, 194);
      drawIcon(renderer, IconDown, width - 14, 194);
    }
  }

  char line[64];
  const int smallHeight = renderer.getLineHeight(SMALL_FONT_ID);
  const int percent = powerManager.getBatteryPercentage();
  snprintf(line, sizeof(line), "%d%%", percent);
  drawBattery(renderer, right - 14, 18, percent);
  renderer.drawText(SMALL_FONT_ID, right - 44 - renderer.getTextWidth(SMALL_FONT_ID, line), 18 - smallHeight / 2, line);

  const bool use12Hour = SETTINGS.clockFormat == 1;
  time_t now = 0;
  struct tm local{};
  const bool clockSet = SETTINGS.clockHasBeenSynced && halClock.utcNow(now) && halClock.localTime(local);
  if (clockSet) {
    static const char* const days[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char* const months[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                           "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    char clock[12];
    halClock.formatTime(clock, sizeof(clock), use12Hour);
    if (landscape && !leftHand) {
      snprintf(line, sizeof(line), "%d %s   %s", local.tm_mday, months[local.tm_mon % 12], clock);
    } else {
      snprintf(line, sizeof(line), "%s %d %s   %s", days[local.tm_wday % 7], local.tm_mday, months[local.tm_mon % 12],
               clock);
    }
    renderer.drawText(SMALL_FONT_ID, left + (landscape ? 30 : 34), 18 - smallHeight / 2, line, true,
                      EpdFontFamily::BOLD);
  }

  int16_t times[salah::TIMES];
  int nowMinutes = 0;
  const bool timesReady = salahRow && clockSet && salah::compute(prayers, now, times, &nowMinutes);
  int nextTime = 0;
  if (timesReady) {
    for (int i = salah::TIMES - 1; i >= 0; i--) {
      if (times[i] > nowMinutes) nextTime = i;
    }
  }
  char synced[32];
  if (prayers.lastSync == 0 || !clockSet) {
    snprintf(synced, sizeof(synced), "Not synced");
  } else {
    const long days = (static_cast<long>(now) - static_cast<long>(prayers.lastSync)) / 86400L;
    if (days <= 0) {
      snprintf(synced, sizeof(synced), "Synced today");
    } else if (days == 1) {
      snprintf(synced, sizeof(synced), "Synced yesterday");
    } else {
      snprintf(synced, sizeof(synced), "Synced %ld days ago", days);
    }
  }
  const char* salahHint = !prayers.hasCity() ? "Choose your city" : "Sync to set the clock";

  const int areaLeft = left + (landscape ? 24 : 0);
  const int areaRight = right - (landscape ? 24 : 0);
  const int middle = (areaLeft + areaRight) / 2;

  const homeart::Image& cartouche = homeart::image(homeart::CARTOUCHE);
  const int frameW = (landscape ? width - 192 : width - 80) / 20 * 20;
  const int frameH = (landscape ? height - 60 : height - 172) / 20 * 20;
  const int frameX = middle - frameW / 2;
  constexpr int frameY = 36;
  constexpr int edge = homeart::BAND_SIZE;
  const int innerX = frameX + edge;
  const int innerW = frameW - 2 * edge;
  const int innerY = frameY + edge;
  const int innerH = frameH - 2 * edge;
  homeart::border(renderer, frameX, frameY, frameW, frameH);

  const int8_t shownKind = activeKind >= 0 && activeKind <= MushafState::MARKERS ? activeKind : 0;
  const auto& shown = shownKind == 0 ? state.last : state.markers[shownKind - 1];
  const bool started = !missing && shown.page != 0;
  const homeart::Image& nameArt =
      homeart::image(started && shown.chapter >= 1 && shown.chapter <= 114 ? shown.chapter : 1);

  constexpr int panelH = 92;
  const int bandH = innerH < 400 ? 64 : 80;
  const int heroHeight = smallHeight + 4;
  const int khatmahHeight = khatmah ? 40 : 0;
  const int salahHeight = salahRow ? panelH : 0;
  const int fixedHeight = bandH + 8 + heroHeight + khatmahHeight + salahHeight + 4;
  const int textRows = quranRows + (lastBook ? 1 : 0) + (adhkarRow ? 1 : 0);
  const int rowHeight = std::min(30, (innerH - fixedHeight) / textRows);
  const int listHeight = quranRows * rowHeight;
  const int bookHeight = lastBook ? rowHeight : 0;
  const int sections = 2 + (khatmah ? 1 : 0) + (lastBook ? 1 : 0) + (adhkarRow ? 1 : 0) + (salahRow ? 1 : 0);
  const int used = fixedHeight + textRows * rowHeight;
  const int gap = std::clamp((innerH - used) / sections, 0, 56);

  const auto centered = [&](const int font, const int centre, const int y, const char* text,
                            const EpdFontFamily::Style style, const bool black = true) {
    renderer.drawText(font, centre - renderer.getTextWidth(font, text, style) / 2, y, text, black, style);
  };
  const auto drawChoice = [&](const int index, const int x, const int y, const int w, const char* label) {
    const bool selected = index == homeRow && rowCount > 1;
    if (selected) renderer.fillRoundedRect(x, y, w, rowHeight, 6, Color::Black);
    const auto style = selected ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const std::string fitted = renderer.truncatedText(UI_10_FONT_ID, label, w - 4, style);
    centered(UI_10_FONT_ID, x + w / 2, y + (rowHeight - renderer.getLineHeight(UI_10_FONT_ID)) / 2, fitted.c_str(),
             style, !selected);
  };

  int rowMiddle[HOME_ROWS] = {};
  int y = innerY;
  homeart::lattice(renderer, innerX, y, innerW, bandH);
  renderer.drawLine(innerX, y + bandH, innerX + innerW - 1, y + bandH, true);
  homeart::draw(renderer, cartouche, middle - cartouche.width / 2, y + (bandH - cartouche.height) / 2);
  if (I18N.getLanguage() == Language::AR && !missing) {
    homeart::draw(renderer, nameArt, middle - nameArt.width / 2, y + (bandH - nameArt.height) / 2);
  } else {
    const char* name = missing ? "Mushaf" : started ? shown.surah : "Al-Fatihah";
    const int room = cartouche.width - 64;
    const int font = renderer.getTextWidth(NOTOSANS_18_FONT_ID, name, EpdFontFamily::BOLD) <= room ? NOTOSANS_18_FONT_ID
                                                                                                   : UI_12_FONT_ID;
    const std::string title = renderer.truncatedText(font, name, room, EpdFontFamily::BOLD);
    centered(font, middle, y + (bandH - renderer.getLineHeight(font)) / 2, title.c_str(), EpdFontFamily::BOLD);
  }
  y += bandH + 8;
  const char* status = line;
  if (mushafStatus != mushafset::Status::Ready) {
    status = mushafStatus == mushafset::Status::Missing       ? tr(STR_MUSHAF_NOT_FOUND)
             : mushafStatus == mushafset::Status::Incomplete  ? tr(STR_MUSHAF_INCOMPLETE)
             : mushafStatus == mushafset::Status::OtherScreen ? tr(STR_MUSHAF_OTHER_SCREEN)
                                                              : tr(STR_MUSHAF_MIXED);
  } else if (!started) {
    snprintf(line, sizeof(line), "Mushaf al-Madinah");
  } else if (shown.juz != 0) {
    snprintf(line, sizeof(line), "Juz %u  \xC2\xB7  %u", static_cast<unsigned>(shown.juz),
             static_cast<unsigned>(shown.page));
  } else {
    snprintf(line, sizeof(line), "%u", static_cast<unsigned>(shown.page));
  }
  centered(SMALL_FONT_ID, middle, y, status, EpdFontFamily::REGULAR);
  y += heroHeight + gap;
  for (int i = 0; i < quranRows; i++) {
    const int8_t kind = kinds[i];
    const char* label = missing     ? tr(STR_GET_MUSHAF)
                        : kind == 0 ? (state.last.page != 0 ? "Continue" : "Start")
                                    : MushafState::markerName(static_cast<uint8_t>(kind - 1));
    drawChoice(i, middle - 90, y + i * rowHeight, 180, label);
    rowMiddle[i] = y + i * rowHeight + rowHeight / 2;
  }
  y += listHeight + gap;
  if (khatmah) {
    const int page = state.last.page;
    const int start = std::min<int>(state.khatmahStart, page);
    const int span = std::max(MushafState::PAGES - start, 1);
    const int barWidth = std::min(innerW - 80, 360);
    const int barX = middle - barWidth / 2;
    const int barY = y + 6;
    renderer.drawLine(barX, barY + 2, barX + barWidth, barY + 2, true);
    const int fill = barWidth * (page - start) / span;
    if (fill > 0) renderer.fillRect(barX, barY, fill, 5, true);
    const int today = std::max(page - static_cast<int>(state.khatmahDayStart), 0);
    if (page >= MushafState::PAGES) {
      snprintf(line, sizeof(line), "Khatmah complete");
    } else if (state.khatmahDay != 0 && state.khatmahDay == MushafMarks::today()) {
      snprintf(line, sizeof(line), "Khatmah   Today %d of %u pages", today, static_cast<unsigned>(state.khatmahDaily));
    } else {
      snprintf(line, sizeof(line), "Khatmah   %u pages a day", static_cast<unsigned>(state.khatmahDaily));
    }
    centered(SMALL_FONT_ID, middle, barY + 10, line, EpdFontFamily::REGULAR);
    y += khatmahHeight + gap;
  }
  const int bookY = y;
  if (lastBook) {
    const bool selected = activeKind == BOOK_ROW;
    const int x = innerX + 16;
    const int w = innerW - 32;
    if (selected) renderer.fillRoundedRect(x, bookY, w, rowHeight, 6, Color::Black);
    const auto style = selected ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const int textY = bookY + (rowHeight - renderer.getLineHeight(UI_10_FONT_ID)) / 2;
    renderer.drawText(UI_10_FONT_ID, x + 12, textY, "Book", !selected, style);
    const std::string fitted = renderer.truncatedText(UI_10_FONT_ID, lastBook->title.c_str(), w - 90, style);
    renderer.drawText(UI_10_FONT_ID, x + w - 12 - renderer.getTextWidth(UI_10_FONT_ID, fitted.c_str(), style), textY,
                      fitted.c_str(), !selected, style);
    y += bookHeight + gap;
  }
  if (adhkarRow) {
    const int index = quranRows + (lastBook ? 1 : 0);
    drawChoice(index, middle - 90, y, 180, adhkar::partName(adhkarPart));
    rowMiddle[index] = y + rowHeight / 2;
  }

  const int panelW = innerW - 12;
  const int panelX = innerX + 6;
  const int panelY = innerY + innerH - 4 - panelH;
  if (salahRow) {
    const bool selected = activeKind == SALAH_ROW;
    const char* city = prayers.cityName;
    char value[8];
    if (selected) renderer.drawRoundedRect(panelX, panelY, panelW, panelH, 2, 10, true);
    const int syncedX = panelX + panelW - 14 - renderer.getTextWidth(SMALL_FONT_ID, synced);
    const int cityRoom = std::min(160, syncedX - 16 - panelX - 14);
    const std::string cityLabel = renderer.truncatedText(SMALL_FONT_ID, city, cityRoom, EpdFontFamily::BOLD);
    renderer.drawText(SMALL_FONT_ID, panelX + 14, panelY + 8, cityLabel.c_str(), true, EpdFontFamily::BOLD);
    renderer.drawText(SMALL_FONT_ID, syncedX, panelY + 8, synced);
    if (timesReady) {
      const int column = (panelW - 16) / salah::TIMES;
      const int nameFont = landscape ? SMALL_FONT_ID : TINY_FONT_ID;
      const int nameY = panelY + 40 + (smallHeight - renderer.getLineHeight(nameFont)) / 2;
      for (int i = 0; i < salah::TIMES; i++) {
        const int columnX = panelX + 8 + i * column;
        const bool next = i == nextTime;
        if (next) renderer.fillRoundedRect(columnX + 1, panelY + 36, column - 2, 50, 6, Color::Black);
        salah::formatMinutes(times[i], use12Hour, value, sizeof(value));
        centered(nameFont, columnX + column / 2, nameY, salah::timeName(i), EpdFontFamily::REGULAR, !next);
        centered(UI_10_FONT_ID, columnX + column / 2, panelY + 60, value, EpdFontFamily::BOLD, !next);
      }
    } else {
      centered(UI_10_FONT_ID, panelX + panelW / 2, panelY + 50, salahHint, EpdFontFamily::REGULAR);
    }
  }

  int buttonX[4];
  int buttonY[4];
  for (int i = 0; i < 4; i++) {
    const int center = buttonCenter(renderer, i);
    buttonX[i] = landscape ? (leftHand ? strip / 2 : right + strip / 2) : center;
    buttonY[i] = landscape ? (leftHand ? center : height - center) - 12 : barTop + 22;
  }

  const char* firstLabel = activeKind != SALAH_ROW ? "Open" : prayers.hasCity() ? "Sync" : "Set up";
  const char* const labels[4] = {firstLabel, "Books", "Saved", "Settings"};
  if (activeKind == SALAH_ROW) {
    drawIcon(renderer, IconSwap, buttonX[0], buttonY[0]);
  } else {
    drawQuranIcon(renderer, buttonX[0], buttonY[0]);
  }
  renderer.drawIcon(LibraryIcon, buttonX[1] - 16, buttonY[1] - 16, 32);
  drawSavedIcon(renderer, buttonX[2], buttonY[2]);
  renderer.drawIcon(Settings2Icon, buttonX[3] - 16, buttonY[3] - 16, 32);
  for (int i = 0; i < 4; i++) {
    const int labelWidth = renderer.getTextWidth(UI_10_FONT_ID, labels[i]);
    renderer.drawText(UI_10_FONT_ID, buttonX[i] - labelWidth / 2, buttonY[i] + 24, labels[i]);
  }

  int rowY = rowMiddle[homeRow];
  if (activeKind == BOOK_ROW) rowY = bookY + rowHeight / 2;
  if (activeKind == SALAH_ROW) rowY = panelY + panelH / 2;
  const int startLeft = frameX - 6;
  const int startRight = frameX + frameW + 6;
  int xs[5];
  int ys[5];
  int points = 0;
  int headX = 0;
  int headY = 0;
  if (landscape) {
    const int startX = leftHand ? startLeft : startRight;
    const int endX = leftHand ? strip - 4 : right + 4;
    const int targetY = buttonY[0] + 12;
    const int turnX = leftHand ? (strip + 12 + startLeft) / 2 + 4 : (right - 12 + startRight) / 2 - 4;
    xs[0] = startX;
    ys[0] = rowY;
    xs[1] = turnX;
    ys[1] = rowY;
    xs[2] = turnX;
    ys[2] = targetY;
    xs[3] = endX;
    ys[3] = targetY;
    points = 4;
    headX = leftHand ? 1 : -1;
  } else {
    const int targetY = barTop - 10;
    xs[0] = startLeft;
    ys[0] = rowY;
    xs[1] = 28;
    ys[1] = rowY;
    xs[2] = 28;
    ys[2] = targetY - 20;
    xs[3] = buttonX[0];
    ys[3] = targetY - 20;
    xs[4] = buttonX[0];
    ys[4] = targetY;
    points = 5;
    headY = -1;
  }
  constexpr int bend = 10;
  int fromX = xs[0];
  int fromY = ys[0];
  for (int i = 1; i < points; i++) {
    if (i + 1 == points) {
      renderer.drawLine(fromX, fromY, xs[i], ys[i], 2, true);
      break;
    }
    const auto unit = [](const int v) { return v > 0 ? 1 : (v < 0 ? -1 : 0); };
    const int inX = unit(xs[i] - xs[i - 1]);
    const int inY = unit(ys[i] - ys[i - 1]);
    const int outX = unit(xs[i + 1] - xs[i]);
    const int outY = unit(ys[i + 1] - ys[i]);
    const int reach = std::min({bend, (std::abs(xs[i] - xs[i - 1]) + std::abs(ys[i] - ys[i - 1])) / 2,
                                (std::abs(xs[i + 1] - xs[i]) + std::abs(ys[i + 1] - ys[i])) / 2});
    const int ax = xs[i] - inX * reach;
    const int ay = ys[i] - inY * reach;
    const int bx = xs[i] + outX * reach;
    const int by = ys[i] + outY * reach;
    renderer.drawLine(fromX, fromY, ax, ay, 2, true);
    int px = ax;
    int py = ay;
    for (int step = 1; step <= 4; step++) {
      const int a = (4 - step) * (4 - step);
      const int b = 2 * (4 - step) * step;
      const int c = step * step;
      const int qx = (a * ax + b * xs[i] + c * bx + 8) / 16;
      const int qy = (a * ay + b * ys[i] + c * by + 8) / 16;
      renderer.drawLine(px, py, qx, qy, 2, true);
      px = qx;
      py = qy;
    }
    fromX = bx;
    fromY = by;
  }
  const int tipX = xs[points - 1];
  const int tipY = ys[points - 1];
  for (int wing = -1; wing <= 1; wing += 2) {
    renderer.drawLine(tipX, tipY, tipX + headX * 8 + (headY != 0 ? wing * 7 : 0),
                      tipY + headY * 8 + (headX != 0 ? wing * 7 : 0), 2, true);
  }

  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  renderer.displayBuffer(cleanInitialRefresh && !firstRenderDone ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  firstRenderDone = true;
}
