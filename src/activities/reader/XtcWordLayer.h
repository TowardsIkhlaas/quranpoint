#pragma once

#include <HalStorage.h>

#include <cstdint>
#include <memory>
#include <string>

class XtcWordLayer {
 public:
  struct Word {
    uint16_t x;
    uint16_t y;
    uint16_t width;
    uint16_t height;
    uint8_t chapter;
    uint16_t verse;
    uint8_t position;
    const char* meaning;
    uint8_t meaningLength;
    const char* reading;
    uint8_t readingLength;
  };

  struct PageInfo {
    uint16_t mushafPage = 0;
    uint8_t part = 0;
    uint8_t parts = 0;
    uint8_t juz = 0;
    uint8_t chapter = 0;
  };

  struct View {
    uint8_t flags = 0;
    uint8_t hintWidth = 0;
    uint16_t stripY = 0;
    uint16_t stripHeight = 0;
    uint16_t first = 0;
    uint16_t count = 0;
    bool landscape() const { return (flags & 1) != 0; }
    bool gloss() const { return (flags & 2) != 0; }
  };
  static constexpr uint8_t MAX_VIEWS = 4;

  bool open(const std::string& bookPath);
  bool available() const { return pageCount > 0; }
  uint8_t getViewCount() const { return viewCount; }
  const View& view(uint8_t index) const { return views[index < viewCount ? index : 0]; }
  uint8_t viewOf(uint32_t page) const;
  const PageInfo& pageInfo() const { return info; }
  bool findPage(uint8_t viewIndex, uint8_t chapter, uint16_t verse, uint8_t position, uint32_t& page);
  bool findScreen(uint8_t viewIndex, uint16_t mushafPage, uint32_t key, uint32_t& page);
  uint32_t firstWordKey() const;
  int findWord(uint8_t chapter, uint16_t verse, uint8_t position) const;

  bool loadPage(uint32_t page);
  void release();
  uint32_t loadedPage() const { return blockPage; }
  uint16_t wordCount() const { return blockWords; }
  bool getWord(uint16_t index, Word& out) const;

 private:
  static constexpr size_t MAX_BLOCK_BYTES = 16384;
  static constexpr size_t WORD_HEADER_BYTES = 14;

  std::string path;
  uint16_t pageCount = 0;
  uint8_t viewCount = 0;
  View views[MAX_VIEWS];
  uint32_t tableStart = 0;
  PageInfo info;

  bool firstKey(HalFile& file, uint32_t page, uint32_t& key, uint16_t& mushafPage);

  std::unique_ptr<uint8_t[]> block;
  size_t blockSize = 0;
  uint16_t blockWords = 0;
  uint32_t blockPage = UINT32_MAX;
};

class MushafTranslation {
 public:
  static constexpr uint8_t CHAPTERS = 114;

  bool open(const std::string& bookPath);
  bool available() const { return ready; }
  uint16_t verseCount(uint8_t chapter) const { return chapter >= 1 && chapter <= CHAPTERS ? counts[chapter - 1] : 0; }
  bool read(uint8_t chapter, uint16_t verse, std::string& out) const;

 private:
  static constexpr size_t MAX_TEXT_BYTES = 4096;

  std::string path;
  bool ready = false;
  uint16_t counts[CHAPTERS] = {};
};

class MushafVerses {
 public:
  static constexpr uint8_t CHAPTERS = 114;
  struct Glyph {
    int16_t left;
    int8_t top;
    uint16_t width;
    uint8_t height;
    uint16_t bytes;
  };

  bool open(const std::string& bookPath);
  bool available() const { return ready; }
  uint8_t lineHeight() const { return line; }
  uint16_t verseCount(uint8_t chapter) const { return chapter >= 1 && chapter <= CHAPTERS ? counts[chapter - 1] : 0; }
  bool hasHeads() const { return heads != 0; }
  bool begin(HalFile& file, uint8_t chapter, uint16_t verse, uint16_t* advances, uint8_t& count) const;
  bool beginHead(HalFile& file, uint8_t head, uint16_t* advances, uint8_t& count) const;
  static bool glyph(HalFile& file, Glyph& out);

 private:
  std::string path;
  bool ready = false;
  uint8_t line = 0;
  uint32_t heads = 0;

  bool beginAt(HalFile& file, uint32_t entry, uint16_t* advances, uint8_t& count) const;
  uint16_t counts[CHAPTERS] = {};
};
