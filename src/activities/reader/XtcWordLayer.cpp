#include "XtcWordLayer.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstring>

namespace {
constexpr size_t HEADER_BYTES = 16;
constexpr size_t VIEW_BYTES = 12;
constexpr size_t infoBytes = 8;

uint16_t readU16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t readU32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}
}  // namespace

bool XtcWordLayer::open(const std::string& bookPath) {
  pageCount = 0;
  const size_t dot = bookPath.rfind('.');
  if (dot == std::string::npos) return false;
  path = bookPath.substr(0, dot) + ".wbw";

  if (!Storage.exists(path.c_str())) return false;
  HalFile file;
  if (!Storage.openFileForRead("WBW", path, file)) return false;

  uint8_t header[HEADER_BYTES];
  if (file.read(header, sizeof(header)) != static_cast<int>(sizeof(header)) || memcmp(header, "XWBW", 4) != 0 ||
      header[4] != 4 || header[13] == 0 || header[13] > MAX_VIEWS) {
    LOG_ERR("WBW", "Unsupported word file: %s", path.c_str());
    return false;
  }
  viewCount = header[13];
  for (uint8_t i = 0; i < viewCount; i++) {
    uint8_t raw[VIEW_BYTES];
    if (file.read(raw, sizeof(raw)) != static_cast<int>(sizeof(raw))) return false;
    views[i].flags = raw[0];
    views[i].hintWidth = raw[1];
    views[i].stripY = readU16(raw + 2);
    views[i].stripHeight = readU16(raw + 4);
    views[i].first = readU16(raw + 6);
    views[i].count = readU16(raw + 8);
  }
  tableStart = HEADER_BYTES + VIEW_BYTES * viewCount;
  pageCount = readU16(header + 10);
  return pageCount > 0;
}

uint8_t XtcWordLayer::viewOf(const uint32_t page) const {
  for (uint8_t i = 0; i < viewCount; i++) {
    if (page >= views[i].first && page < static_cast<uint32_t>(views[i].first) + views[i].count) return i;
  }
  return 0;
}

uint32_t XtcWordLayer::firstWordKey() const {
  Word word;
  if (!getWord(0, word)) return 0;
  return (static_cast<uint32_t>(word.chapter) << 24) | (static_cast<uint32_t>(word.verse) << 8) | word.position;
}

void XtcWordLayer::release() {
  block.reset();
  blockSize = 0;
  blockWords = 0;
  blockPage = UINT32_MAX;
  info = PageInfo{};
}

bool XtcWordLayer::loadPage(const uint32_t page) {
  if (page == blockPage && block) return true;
  release();
  if (page >= pageCount) return false;

  HalFile file;
  if (!Storage.openFileForRead("WBW", path, file)) return false;

  uint8_t offsets[8];
  if (!file.seek(tableStart + page * 4) || file.read(offsets, sizeof(offsets)) != static_cast<int>(sizeof(offsets))) {
    return false;
  }
  const uint32_t start = readU32(offsets);
  const uint32_t end = readU32(offsets + 4);
  if (end < start + infoBytes || end - start > MAX_BLOCK_BYTES) return false;

  const size_t size = end - start;
  auto buffer = makeUniqueNoThrow<uint8_t[]>(size);
  if (!buffer) {
    LOG_ERR("WBW", "OOM: word block (%u bytes)", static_cast<unsigned>(size));
    return false;
  }
  if (!file.seek(start) || file.read(buffer.get(), size) != static_cast<int>(size)) return false;

  block = std::move(buffer);
  blockSize = size;
  blockWords = readU16(block.get());
  info.mushafPage = readU16(block.get() + 2);
  info.part = block[4];
  info.parts = block[5];
  info.juz = block[6];
  info.chapter = block[7];
  blockPage = page;
  return true;
}

bool XtcWordLayer::getWord(const uint16_t index, Word& out) const {
  if (!block || index >= blockWords) return false;
  size_t pos = infoBytes;
  for (uint16_t i = 0;; i++) {
    if (pos + WORD_HEADER_BYTES > blockSize) return false;
    const uint8_t* p = block.get() + pos;
    const uint8_t meaningLength = p[12];
    const uint8_t readingLength = p[13];
    const size_t next = pos + WORD_HEADER_BYTES + meaningLength + readingLength;
    if (next > blockSize) return false;
    if (i == index) {
      out.x = readU16(p);
      out.y = readU16(p + 2);
      out.width = readU16(p + 4);
      out.height = readU16(p + 6);
      out.chapter = p[8];
      out.verse = readU16(p + 9);
      out.position = p[11];
      out.meaning = reinterpret_cast<const char*>(p + WORD_HEADER_BYTES);
      out.meaningLength = meaningLength;
      out.reading = out.meaning + meaningLength;
      out.readingLength = readingLength;
      return true;
    }
    pos = next;
  }
}

int XtcWordLayer::findWord(const uint8_t chapter, const uint16_t verse, const uint8_t position) const {
  Word word;
  for (uint16_t i = 0; i < blockWords; i++) {
    if (!getWord(i, word)) break;
    if (word.chapter == chapter && word.verse == verse && (position == 0 || word.position == position)) return i;
  }
  return -1;
}

bool XtcWordLayer::firstKey(HalFile& file, const uint32_t page, uint32_t& key, uint16_t& mushafPage) {
  uint8_t offsets[8];
  if (!file.seek(tableStart + page * 4) || file.read(offsets, sizeof(offsets)) != static_cast<int>(sizeof(offsets))) {
    return false;
  }
  const uint32_t start = readU32(offsets);
  const uint32_t end = readU32(offsets + 4);
  uint8_t head[infoBytes + WORD_HEADER_BYTES] = {};
  if (end < start + infoBytes) return false;
  const size_t need = std::min<size_t>(end - start, sizeof(head));
  if (!file.seek(start) || file.read(head, need) != static_cast<int>(need)) return false;
  mushafPage = readU16(head + 2);
  key = 0;
  if (readU16(head) != 0 && need == sizeof(head)) {
    const uint8_t* p = head + infoBytes;
    key = (static_cast<uint32_t>(p[8]) << 24) | (static_cast<uint32_t>(readU16(p + 9)) << 8) | p[11];
  }
  return true;
}

bool XtcWordLayer::findPage(const uint8_t viewIndex, const uint8_t chapter, const uint16_t verse,
                            const uint8_t position, uint32_t& page) {
  if (viewIndex >= viewCount) return false;
  HalFile file;
  if (!Storage.openFileForRead("WBW", path, file)) return false;
  const uint32_t target =
      (static_cast<uint32_t>(chapter) << 24) | (static_cast<uint32_t>(verse) << 8) | (position ? position : 1);

  const uint32_t first = views[viewIndex].first;
  const uint32_t end = first + views[viewIndex].count;
  uint32_t lo = first;
  uint32_t hi = end;
  uint32_t best = first;
  while (lo < hi) {
    const uint32_t mid = lo + (hi - lo) / 2;
    uint32_t probe = mid;
    uint32_t key = 0;
    uint16_t mushafPage = 0;
    while (probe < hi && !(firstKey(file, probe, key, mushafPage) && key != 0)) probe++;
    if (probe >= hi) {
      hi = mid;
    } else if (key <= target) {
      best = probe;
      lo = probe + 1;
    } else {
      hi = mid;
    }
  }
  page = best;
  return true;
}

bool XtcWordLayer::findScreen(const uint8_t viewIndex, const uint16_t mushafPage, const uint32_t key, uint32_t& page) {
  if (viewIndex >= viewCount) return false;
  HalFile file;
  if (!Storage.openFileForRead("WBW", path, file)) return false;
  const uint32_t first = views[viewIndex].first;
  const uint32_t end = first + views[viewIndex].count;
  uint32_t lo = first;
  uint32_t hi = end;
  while (lo < hi) {
    const uint32_t mid = lo + (hi - lo) / 2;
    uint32_t probeKey = 0;
    uint16_t probePage = 0;
    if (!firstKey(file, mid, probeKey, probePage)) return false;
    if (probePage < mushafPage) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }
  if (lo >= end) return false;
  page = lo;
  for (uint32_t next = lo + 1; next < end; next++) {
    uint32_t probeKey = 0;
    uint16_t probePage = 0;
    if (!firstKey(file, next, probeKey, probePage) || probePage != mushafPage) break;
    if (probeKey != 0 && probeKey > key) break;
    page = next;
  }
  return true;
}

bool MushafTranslation::open(const std::string& bookPath) {
  ready = false;
  const size_t dot = bookPath.rfind('.');
  if (dot == std::string::npos) return false;
  path = bookPath.substr(0, dot) + ".trn";
  if (!Storage.exists(path.c_str())) return false;
  HalFile file;
  if (!Storage.openFileForRead("TRN", path, file)) return false;
  uint8_t header[8];
  if (file.read(header, sizeof(header)) != static_cast<int>(sizeof(header)) || memcmp(header, "XTRN", 4) != 0 ||
      header[4] != 1 || readU16(header + 6) != CHAPTERS) {
    LOG_ERR("TRN", "Unsupported translation file: %s", path.c_str());
    return false;
  }
  uint8_t raw[CHAPTERS * 2];
  if (file.read(raw, sizeof(raw)) != static_cast<int>(sizeof(raw))) return false;
  for (uint8_t i = 0; i < CHAPTERS; i++) counts[i] = readU16(raw + i * 2);
  ready = true;
  return true;
}

bool MushafTranslation::read(const uint8_t chapter, const uint16_t verse, std::string& out) const {
  out.clear();
  if (!ready || verse == 0 || verse > verseCount(chapter)) return false;
  uint32_t index = verse - 1;
  for (uint8_t i = 0; i + 1 < chapter; i++) index += counts[i];
  HalFile file;
  if (!Storage.openFileForRead("TRN", path, file)) return false;
  uint8_t offsets[8];
  if (!file.seek(8 + CHAPTERS * 2 + index * 4) ||
      file.read(offsets, sizeof(offsets)) != static_cast<int>(sizeof(offsets))) {
    return false;
  }
  const uint32_t start = readU32(offsets);
  const uint32_t end = readU32(offsets + 4);
  if (end <= start || end - start > MAX_TEXT_BYTES) return false;
  out.resize(end - start);
  if (!file.seek(start) || file.read(reinterpret_cast<uint8_t*>(&out[0]), out.size()) != static_cast<int>(out.size())) {
    out.clear();
    return false;
  }
  return true;
}

bool MushafVerses::open(const std::string& bookPath) {
  ready = false;
  const size_t dot = bookPath.rfind('.');
  if (dot == std::string::npos) return false;
  path = bookPath.substr(0, dot) + ".vrs";
  if (!Storage.exists(path.c_str())) return false;
  HalFile file;
  if (!Storage.openFileForRead("VRS", path, file)) return false;
  uint8_t header[8];
  if (file.read(header, sizeof(header)) != static_cast<int>(sizeof(header)) || memcmp(header, "XVRS", 4) != 0 ||
      header[4] != 1 || readU16(header + 6) != CHAPTERS) {
    LOG_ERR("VRS", "Unsupported verse file: %s", path.c_str());
    return false;
  }
  uint8_t raw[CHAPTERS * 2];
  if (file.read(raw, sizeof(raw)) != static_cast<int>(sizeof(raw))) return false;
  for (uint8_t i = 0; i < CHAPTERS; i++) counts[i] = readU16(raw + i * 2);
  line = header[5];
  uint32_t total = 0;
  for (const uint16_t count : counts) total += count;
  uint8_t end[4];
  heads = 0;
  if (file.seek(8 + CHAPTERS * 2 + total * 4) && file.read(end, sizeof(end)) == static_cast<int>(sizeof(end)) &&
      file.seek(readU32(end)) && file.read(header, 4) == 4 && memcmp(header, "XHDS", 4) == 0) {
    heads = readU32(end) + 4;
  }
  ready = true;
  return true;
}

bool MushafVerses::begin(HalFile& file, const uint8_t chapter, const uint16_t verse, uint16_t* advances,
                         uint8_t& count) const {
  count = 0;
  if (!ready || chapter < 1 || chapter > CHAPTERS || verse == 0 || verse > counts[chapter - 1]) return false;
  uint32_t index = verse - 1;
  for (uint8_t i = 0; i + 1 < chapter; i++) index += counts[i];
  return beginAt(file, 8 + CHAPTERS * 2 + index * 4, advances, count);
}

bool MushafVerses::beginHead(HalFile& file, const uint8_t head, uint16_t* advances, uint8_t& count) const {
  count = 0;
  return ready && heads != 0 && head <= CHAPTERS && beginAt(file, heads + head * 4, advances, count);
}

bool MushafVerses::beginAt(HalFile& file, const uint32_t entry, uint16_t* advances, uint8_t& count) const {
  if (!Storage.openFileForRead("VRS", path, file)) return false;
  uint8_t offset[4];
  if (!file.seek(entry) || file.read(offset, sizeof(offset)) != static_cast<int>(sizeof(offset))) {
    return false;
  }
  const int glyphs = file.seek(readU32(offset)) ? file.read() : -1;
  if (glyphs <= 0) return false;
  uint8_t raw[255 * 2];
  if (file.read(raw, glyphs * 2) != glyphs * 2) return false;
  for (int i = 0; i < glyphs; i++) advances[i] = readU16(raw + i * 2);
  count = static_cast<uint8_t>(glyphs);
  return true;
}

bool MushafVerses::glyph(HalFile& file, Glyph& out) {
  uint8_t raw[8];
  if (file.read(raw, sizeof(raw)) != static_cast<int>(sizeof(raw))) return false;
  out.left = static_cast<int16_t>(readU16(raw));
  out.top = static_cast<int8_t>(raw[2]);
  out.width = readU16(raw + 3);
  out.height = raw[5];
  out.bytes = readU16(raw + 6);
  return true;
}
