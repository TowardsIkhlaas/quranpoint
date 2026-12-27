#include "MushafMarks.h"

#include <HalStorage.h>
#include <Logging.h>

#include <cstring>
#include <ctime>

#include "CrossPointSettings.h"

namespace {
constexpr char MARKS_DIR[] = "/.crosspoint";
constexpr char MARKS_PATH[] = "/.crosspoint/mushaf_marks.bin";
constexpr char MARKS_TMP_PATH[] = "/.crosspoint/mushaf_marks.tmp";
constexpr char STATE_PATH[] = "/.crosspoint/mushaf_state.bin";
constexpr char STATE_TMP_PATH[] = "/.crosspoint/mushaf_state.tmp";
constexpr size_t OLD_RECORD_BYTES = 5 + MushafMarks::TEXT_BYTES;
constexpr size_t RECORD_BYTES = OLD_RECORD_BYTES + 3;
constexpr size_t STATE_BYTES = 144;
constexpr uint8_t INTERVALS[MushafMarks::MAX_BOX + 1] = {1, 2, 4, 7, 14, 30};

uint32_t keyOf(const uint8_t chapter, const uint16_t verse, const uint8_t position) {
  return (static_cast<uint32_t>(chapter) << 24) | (static_cast<uint32_t>(verse) << 8) | position;
}
uint32_t keyOf(const MushafMarks::Entry& e) { return keyOf(e.chapter, e.verse, e.position); }

long civilDays(int year, const int month, const int day) {
  year -= month <= 2;
  const long era = (year >= 0 ? year : year - 399) / 400;
  const long yoe = year - era * 400;
  const long doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

bool matches(const MushafMarks::Entry& e, const uint8_t group) {
  if (group >= MushafMarks::LIST_GROUP) {
    return e.tag == MushafMarks::List && e.position == MushafMarks::LIST_POSITION + (group - MushafMarks::LIST_GROUP);
  }
  return e.tag == group;
}
}  // namespace

const char* MushafMarks::defaultListName(const uint8_t list) {
  static const char* const names[LIST_COUNT] = {"Jumu'ah", "Before sleep", "Morning", "Evening", "Duas", "Memorise"};
  return list < LIST_COUNT ? names[list] : "";
}

const char* MushafMarks::listName(const uint8_t list) {
  static_assert(LIST_COUNT == CrossPointSettings::VERSE_LISTS);
  if (list < LIST_COUNT && SETTINGS.verseListNames[list][0] != '\0') return SETTINGS.verseListNames[list];
  return defaultListName(list);
}

const char* MushafMarks::groupName(const uint8_t group) {
  return group >= LIST_GROUP ? listName(group - LIST_GROUP) : tagName(group);
}

uint16_t MushafMarks::today() {
  const time_t now = time(nullptr);
  if (now < 1735689600) return 0;
  struct tm local{};
  localtime_r(&now, &local);
  const long days = civilDays(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday) - civilDays(2025, 1, 1) + 1;
  return days > 0 && days < 65000 ? static_cast<uint16_t>(days) : 0;
}

const char* MushafMarks::tagName(const uint8_t tag) {
  switch (tag) {
    case Mistake:
      return "Mistake";
    case Unsure:
      return "Unsure";
    case Review:
      return "Review";
    case Favourite:
      return "Favourite";
    case Bookmark:
      return "Bookmarks";
    default:
      return "No tag";
  }
}

void MushafMarks::load() {
  if (loaded) return;
  loaded = true;
  entries.clear();
  if (!Storage.exists(MARKS_PATH)) return;
  HalFile file;
  if (!Storage.openFileForRead("MRK", MARKS_PATH, file)) return;
  uint8_t header[8];
  if (file.read(header, sizeof(header)) != static_cast<int>(sizeof(header)) || memcmp(header, "XMRK", 4) != 0 ||
      (header[4] != 1 && header[4] != 2)) {
    LOG_ERR("MRK", "Unsupported marks file");
    return;
  }
  options = header[5];
  size_t count = header[6] | (header[7] << 8);
  if (count > MAX_ENTRIES) count = MAX_ENTRIES;
  entries.reserve(count);
  const size_t recordBytes = header[4] == 1 ? OLD_RECORD_BYTES : RECORD_BYTES;
  uint8_t record[RECORD_BYTES] = {};
  for (size_t i = 0; i < count; i++) {
    if (file.read(record, recordBytes) != static_cast<int>(recordBytes)) break;
    Entry e;
    e.chapter = record[0];
    e.verse = static_cast<uint16_t>(record[1] | (record[2] << 8));
    e.position = record[3];
    e.tag = record[4];
    memcpy(e.text, record + 5, TEXT_BYTES);
    e.text[TEXT_BYTES - 1] = '\0';
    e.box = record[OLD_RECORD_BYTES];
    e.due = static_cast<uint16_t>(record[OLD_RECORD_BYTES + 1] | (record[OLD_RECORD_BYTES + 2] << 8));
    if (e.tag == None || e.tag >= TagCount) continue;
    if (!entries.empty() && keyOf(entries.back()) >= keyOf(e)) continue;
    entries.push_back(e);
  }
}

bool MushafMarks::save() const {
  Storage.ensureDirectoryExists(MARKS_DIR);
  {
    HalFile file;
    if (!Storage.openFileForWrite("MRK", MARKS_TMP_PATH, file)) return false;
    const uint8_t header[8] = {'X',
                               'M',
                               'R',
                               'K',
                               2,
                               options,
                               static_cast<uint8_t>(entries.size() & 0xFF),
                               static_cast<uint8_t>(entries.size() >> 8)};
    if (file.write(header, sizeof(header)) != sizeof(header)) return false;
    uint8_t record[RECORD_BYTES];
    for (const Entry& e : entries) {
      record[0] = e.chapter;
      record[1] = static_cast<uint8_t>(e.verse & 0xFF);
      record[2] = static_cast<uint8_t>(e.verse >> 8);
      record[3] = e.position;
      record[4] = e.tag;
      memcpy(record + 5, e.text, TEXT_BYTES);
      record[OLD_RECORD_BYTES] = e.box;
      record[OLD_RECORD_BYTES + 1] = static_cast<uint8_t>(e.due & 0xFF);
      record[OLD_RECORD_BYTES + 2] = static_cast<uint8_t>(e.due >> 8);
      if (file.write(record, sizeof(record)) != sizeof(record)) return false;
    }
    file.flush();
  }
  return Storage.replaceFile(MARKS_TMP_PATH, MARKS_PATH);
}

void MushafMarks::setOptions(const uint8_t value) {
  if (value == options) return;
  options = value;
  save();
}

size_t MushafMarks::lowerBound(const uint32_t key) const {
  size_t lo = 0;
  size_t hi = entries.size();
  while (lo < hi) {
    const size_t mid = lo + (hi - lo) / 2;
    if (keyOf(entries[mid]) < key) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }
  return lo;
}

uint8_t MushafMarks::tagOf(const uint8_t chapter, const uint16_t verse, const uint8_t position) const {
  const uint32_t key = keyOf(chapter, verse, position);
  const size_t i = lowerBound(key);
  return (i < entries.size() && keyOf(entries[i]) == key) ? entries[i].tag : static_cast<uint8_t>(None);
}

bool MushafMarks::setTag(const uint8_t chapter, const uint16_t verse, const uint8_t position, const uint8_t tag,
                         const char* text, const size_t textLength) {
  const uint32_t key = keyOf(chapter, verse, position);
  const size_t i = lowerBound(key);
  const bool exists = i < entries.size() && keyOf(entries[i]) == key;
  if (tag == None) {
    if (!exists) return true;
    entries.erase(entries.begin() + i);
    return save();
  }
  if (exists) {
    if (entries[i].tag != tag) {
      entries[i].box = 0;
      entries[i].due = 0;
    }
    entries[i].tag = tag;
    return save();
  }
  if (entries.size() >= MAX_ENTRIES) return false;
  Entry e{};
  e.chapter = chapter;
  e.verse = verse;
  e.position = position;
  e.tag = tag;
  size_t n = text ? textLength : 0;
  if (n > TEXT_BYTES - 1) {
    n = TEXT_BYTES - 1;
    while (n > 0 && (static_cast<uint8_t>(text[n]) & 0xC0) == 0x80) n--;
  }
  if (n) memcpy(e.text, text, n);
  entries.insert(entries.begin() + i, e);
  return save();
}

bool MushafMarks::toggleBookmark(const uint8_t chapter, const uint16_t verse) {
  return setTag(chapter, verse, 0, bookmarked(chapter, verse) ? None : Bookmark, nullptr, 0);
}

bool MushafMarks::toggleList(const uint8_t chapter, const uint16_t verse, const uint8_t list) {
  if (list >= LIST_COUNT) return false;
  return setTag(chapter, verse, LIST_POSITION + list, inList(chapter, verse, list) ? None : List, nullptr, 0);
}

uint16_t MushafMarks::countFor(const uint8_t group) const {
  uint16_t n = 0;
  for (const Entry& e : entries) {
    if (matches(e, group)) n++;
  }
  return n;
}

const MushafMarks::Entry* MushafMarks::entryFor(const uint8_t group, uint16_t index) const {
  for (const Entry& e : entries) {
    if (!matches(e, group)) continue;
    if (index == 0) return &e;
    index--;
  }
  return nullptr;
}

bool MushafMarks::isDue(const Entry& e) const {
  if (e.tag != Mistake && e.tag != Unsure) return false;
  if (e.position == 0 || e.position >= LIST_POSITION) return false;
  const uint16_t day = today();
  return scheduleOff() || day == 0 || e.due <= day;
}

uint16_t MushafMarks::dueCount() const {
  uint16_t n = 0;
  for (const Entry& e : entries) {
    if (isDue(e)) n++;
  }
  return n;
}

void MushafMarks::dueKeys(std::vector<uint32_t>& keys) const {
  keys.clear();
  for (const Entry& e : entries) {
    if (isDue(e)) keys.push_back(keyOf(e));
  }
}

const MushafMarks::Entry* MushafMarks::find(const uint32_t key) const {
  const size_t i = lowerBound(key);
  return (i < entries.size() && keyOf(entries[i]) == key) ? &entries[i] : nullptr;
}

bool MushafMarks::grade(const uint32_t key, const bool knew) {
  const size_t i = lowerBound(key);
  if (i >= entries.size() || keyOf(entries[i]) != key) return false;
  Entry& e = entries[i];
  e.box = knew ? static_cast<uint8_t>(e.box < MAX_BOX ? e.box + 1 : MAX_BOX) : 0;
  const uint16_t day = today();
  e.due = day ? static_cast<uint16_t>(day + INTERVALS[e.box]) : 0;
  return save();
}

const char* MushafState::markerName(const uint8_t marker) {
  static const char* const names[MARKERS] = {"Reading", "Memorising", "Revision"};
  return marker < MARKERS ? names[marker] : "";
}

namespace {
constexpr size_t PLACE_BYTES = 32;

void readPlace(const uint8_t* p, MushafState::Place& place) {
  place.page = static_cast<uint16_t>(p[0] | (p[1] << 8));
  place.chapter = p[2];
  place.juz = p[3];
  place.verse = static_cast<uint16_t>(p[4] | (p[5] << 8));
  memcpy(place.surah, p + 6, sizeof(place.surah));
  place.surah[sizeof(place.surah) - 1] = '\0';
}

void writePlace(uint8_t* p, const MushafState::Place& place) {
  p[0] = static_cast<uint8_t>(place.page & 0xFF);
  p[1] = static_cast<uint8_t>(place.page >> 8);
  p[2] = place.chapter;
  p[3] = place.juz;
  p[4] = static_cast<uint8_t>(place.verse & 0xFF);
  p[5] = static_cast<uint8_t>(place.verse >> 8);
  memcpy(p + 6, place.surah, sizeof(place.surah));
}
}  // namespace

bool MushafState::saved() { return Storage.exists(STATE_PATH); }

bool MushafState::load() {
  HalFile file;
  if (!Storage.exists(STATE_PATH) || !Storage.openFileForRead("MST", STATE_PATH, file)) return false;
  uint8_t raw[STATE_BYTES];
  if (file.read(raw, sizeof(raw)) != static_cast<int>(sizeof(raw)) || memcmp(raw, "XMST", 4) != 0 || raw[4] != 2) {
    return false;
  }
  lastScreen = static_cast<uint32_t>(raw[5]) | (static_cast<uint32_t>(raw[6]) << 8) |
               (static_cast<uint32_t>(raw[7]) << 16) | (static_cast<uint32_t>(raw[8]) << 24);
  khatmahDaily = raw[9];
  khatmahStart = static_cast<uint16_t>(raw[10] | (raw[11] << 8));
  khatmahDay = static_cast<uint16_t>(raw[12] | (raw[13] << 8));
  khatmahDayStart = static_cast<uint16_t>(raw[14] | (raw[15] << 8));
  readPlace(raw + 16, last);
  for (uint8_t i = 0; i < MARKERS; i++) readPlace(raw + 16 + (i + 1) * PLACE_BYTES, markers[i]);
  return true;
}

bool MushafState::save() const {
  Storage.ensureDirectoryExists(MARKS_DIR);
  uint8_t raw[STATE_BYTES] = {'X', 'M', 'S', 'T', 2};
  for (int b = 0; b < 4; b++) raw[5 + b] = static_cast<uint8_t>(lastScreen >> (8 * b));
  raw[9] = khatmahDaily;
  raw[10] = static_cast<uint8_t>(khatmahStart & 0xFF);
  raw[11] = static_cast<uint8_t>(khatmahStart >> 8);
  raw[12] = static_cast<uint8_t>(khatmahDay & 0xFF);
  raw[13] = static_cast<uint8_t>(khatmahDay >> 8);
  raw[14] = static_cast<uint8_t>(khatmahDayStart & 0xFF);
  raw[15] = static_cast<uint8_t>(khatmahDayStart >> 8);
  writePlace(raw + 16, last);
  for (uint8_t i = 0; i < MARKERS; i++) writePlace(raw + 16 + (i + 1) * PLACE_BYTES, markers[i]);
  {
    HalFile file;
    if (!Storage.openFileForWrite("MST", STATE_TMP_PATH, file)) return false;
    if (file.write(raw, sizeof(raw)) != sizeof(raw)) return false;
    file.flush();
  }
  return Storage.replaceFile(STATE_TMP_PATH, STATE_PATH);
}

void MushafState::rollDay() {
  if (khatmahDaily == 0) return;
  const uint16_t day = MushafMarks::today();
  if (day == 0 || day == khatmahDay) return;
  khatmahDay = day;
  khatmahDayStart = last.page;
}

void MushafState::setKhatmah(const uint8_t daily) {
  if (daily != 0 && khatmahDaily == 0) {
    const uint16_t start = last.page ? last.page : 1;
    khatmahStart = start;
    khatmahDay = MushafMarks::today();
    khatmahDayStart = start;
  }
  khatmahDaily = daily;
}
