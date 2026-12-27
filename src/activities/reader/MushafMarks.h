#pragma once

#include <cstdint>
#include <vector>

class MushafMarks {
 public:
  enum Tag : uint8_t {
    None = 0,
    Mistake = 1,
    Unsure = 2,
    Review = 3,
    Favourite = 4,
    Bookmark = 5,
    List = 6,
    TagCount = 7
  };
  static constexpr size_t TEXT_BYTES = 19;
  static constexpr size_t MAX_ENTRIES = 500;
  static constexpr uint8_t LIST_COUNT = 6;
  static constexpr uint8_t LIST_POSITION = 240;
  static constexpr uint8_t LIST_GROUP = 16;
  static constexpr uint8_t SCHEDULE_OFF = 0x40;
  static constexpr uint8_t MAX_BOX = 5;

  struct Entry {
    uint8_t chapter;
    uint8_t position;
    uint16_t verse;
    uint8_t tag;
    uint8_t box;
    uint16_t due;
    char text[TEXT_BYTES];
  };

  static const char* tagName(uint8_t tag);
  static const char* listName(uint8_t list);
  static const char* defaultListName(uint8_t list);
  static const char* groupName(uint8_t group);
  static uint16_t today();

  void load();
  bool empty() const { return entries.empty(); }
  uint8_t tagOf(uint8_t chapter, uint16_t verse, uint8_t position) const;
  bool bookmarked(uint8_t chapter, uint16_t verse) const { return tagOf(chapter, verse, 0) == Bookmark; }
  bool inList(uint8_t chapter, uint16_t verse, uint8_t list) const {
    return tagOf(chapter, verse, LIST_POSITION + list) == List;
  }
  bool setTag(uint8_t chapter, uint16_t verse, uint8_t position, uint8_t tag, const char* text, size_t textLength);
  bool toggleBookmark(uint8_t chapter, uint16_t verse);
  bool toggleList(uint8_t chapter, uint16_t verse, uint8_t list);
  uint16_t countFor(uint8_t group) const;
  const Entry* entryFor(uint8_t group, uint16_t index) const;
  uint8_t getOptions() const { return options; }
  void setOptions(uint8_t value);

  bool scheduleOff() const { return (options & SCHEDULE_OFF) != 0; }
  bool isDue(const Entry& e) const;
  uint16_t dueCount() const;
  void dueKeys(std::vector<uint32_t>& keys) const;
  const Entry* find(uint32_t key) const;
  bool grade(uint32_t key, bool knew);

 private:
  std::vector<Entry> entries;
  bool loaded = false;
  uint8_t options = 0;

  size_t lowerBound(uint32_t key) const;
  bool save() const;
};

struct MushafState {
  static constexpr uint8_t MARKERS = 3;
  static constexpr uint16_t PAGES = 604;
  static constexpr char BOOK_PATH[] = "/Mushaf.xtc";
  struct Place {
    uint16_t page = 0;
    uint8_t chapter = 0;
    uint8_t juz = 0;
    uint16_t verse = 0;
    char surah[26] = "";
  };

  uint32_t lastScreen = UINT32_MAX;
  Place last;
  Place markers[MARKERS];
  uint8_t khatmahDaily = 0;
  uint16_t khatmahStart = 0;
  uint16_t khatmahDay = 0;
  uint16_t khatmahDayStart = 0;

  static const char* markerName(uint8_t marker);
  static bool saved();
  bool load();
  bool save() const;
  void rollDay();
  void setKhatmah(uint8_t daily);
};
