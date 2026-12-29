#include "MushafSet.h"

#include <HalDisplay.h>
#include <HalStorage.h>
#include <Xtc.h>
#include <strings.h>

#include <cstring>

namespace mushafset {
namespace {
constexpr const char* const FILES[] = {"/Mushaf.xtc", "/Mushaf.wbw", "/Mushaf.vrs", "/Mushaf.trn"};
constexpr size_t MARK_BYTES = 8;
}  // namespace

uint32_t editionOf(const char* path) {
  HalFile file;
  if (!Storage.exists(path) || !Storage.openFileForRead("SET", path, file)) return 0;
  const uint64_t size = file.fileSize64();
  uint8_t raw[MARK_BYTES];
  if (size < sizeof(raw) || !file.seek64(size - sizeof(raw)) ||
      file.read(raw, sizeof(raw)) != static_cast<int>(sizeof(raw)) || memcmp(raw, "XEDN", 4) != 0) {
    return 0;
  }
  return static_cast<uint32_t>(raw[4]) | (static_cast<uint32_t>(raw[5]) << 8) | (static_cast<uint32_t>(raw[6]) << 16) |
         (static_cast<uint32_t>(raw[7]) << 24);
}

bool fitsScreen(const char* path) {
  HalFile file;
  xtc::XtcHeader header;
  xtc::PageTableEntry page;
  if (!Storage.openFileForRead("SET", path, file) ||
      file.read(&header, sizeof(header)) != static_cast<int>(sizeof(header)) || !file.seek64(header.pageTableOffset) ||
      file.read(&page, sizeof(page)) != static_cast<int>(sizeof(page))) {
    return false;
  }
  return page.width == display.getDisplayHeight() && page.height == display.getDisplayWidth();
}

Status check() {
  if (!Storage.exists(FILES[0])) return Status::Missing;
  for (const char* path : FILES) {
    if (!Storage.exists(path)) return Status::Incomplete;
  }
  if (!fitsScreen(FILES[0])) return Status::OtherScreen;
  const uint32_t edition = editionOf(FILES[0]);
  for (const char* path : FILES) {
    if (editionOf(path) != edition) return Status::Mixed;
  }
  return Status::Ready;
}

bool matches(const std::string& bookPath, const char* extension) {
  const std::string path = bookPath.substr(0, bookPath.rfind('.')) + extension;
  return Storage.exists(path.c_str()) && editionOf(path.c_str()) == editionOf(bookPath.c_str());
}

bool readable() { return Storage.exists(FILES[0]) && fitsScreen(FILES[0]) && matches(FILES[0], ".wbw"); }

bool isLibraryFile(const char* path) {
  for (const char* file : FILES) {
    if (strcasecmp(path, file) == 0) return true;
  }
  return strcasecmp(path, "/Adhkar.xtc") == 0;
}

}  // namespace mushafset
