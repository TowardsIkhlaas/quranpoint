#include "BookList.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cstring>

namespace booklist {
namespace {
constexpr size_t MAX_BOOKS = 32;
constexpr size_t MAX_FILES = 8;
constexpr uint32_t MIN_PART_BYTES = 65536;

bool validId(const std::string& id) {
  return !id.empty() && id.size() <= 24 &&
         std::all_of(id.begin(), id.end(), [](const char c) { return (c >= 'a' && c <= 'z') || c == '-'; });
}

bool readDigest(const char* hex, Digest& out) {
  if (!hex || strlen(hex) != out.size() * 2) return false;
  const auto nibble = [](const char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
  };
  for (size_t i = 0; i < out.size(); i++) {
    const int high = nibble(hex[2 * i]);
    const int low = nibble(hex[2 * i + 1]);
    if (high < 0 || low < 0) return false;
    out[i] = static_cast<uint8_t>(high << 4 | low);
  }
  return true;
}
}  // namespace

bool validName(const std::string& name) {
  if (name.empty() || name.size() > 48 || name.front() == '.') return false;
  const size_t dot = name.rfind('.');
  if (dot == std::string::npos) return false;
  const std::string extension = name.substr(dot);
  if (extension != ".xtc" && extension != ".wbw" && extension != ".vrs" && extension != ".trn") {
    return false;
  }
  return std::all_of(name.begin(), name.end(), [](const char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' ||
           c == '_';
  });
}

uint32_t Book::size() const {
  uint32_t total = 0;
  for (const File& file : files) total += file.size;
  return total;
}

bool parse(const char* json, const size_t length, std::vector<Book>& books, std::string& base, uint32_t& partBytes,
           bool& tooNew) {
  books.clear();
  tooNew = false;
  JsonDocument doc;
  if (deserializeJson(doc, json, length)) return false;
  const int version = doc["v"] | 0;
  if (version > 1) {
    tooNew = true;
    return false;
  }
  base = doc["base"] | "";
  partBytes = doc["part"] | 0u;
  const JsonArrayConst list = doc["books"].as<JsonArrayConst>();
  if (version != 1 || base.rfind("https://", 0) != 0 || base.back() != '/' || partBytes < MIN_PART_BYTES ||
      list.size() > MAX_BOOKS) {
    return false;
  }
  for (const JsonObjectConst entry : list) {
    Book book;
    book.id = entry["id"] | "";
    book.title = entry["title"] | "";
    book.titleArabic = entry["title_ar"] | book.title.c_str();
    book.edition = entry["edition"] | 0u;
    const JsonArrayConst files = entry["files"].as<JsonArrayConst>();
    if (!validId(book.id) || book.title.empty() || book.edition == 0 || files.size() == 0 || files.size() > MAX_FILES) {
      return false;
    }
    uint64_t total = 0;
    for (const JsonObjectConst item : files) {
      File file;
      file.name = item["name"] | "";
      file.size = item["size"] | 0u;
      const JsonArrayConst parts = item["parts"].as<JsonArrayConst>();
      if (!validName(file.name) || file.size == 0 ||
          parts.size() != (static_cast<uint64_t>(file.size) + partBytes - 1) / partBytes) {
        return false;
      }
      file.parts.resize(parts.size());
      for (size_t i = 0; i < parts.size(); i++) {
        if (!readDigest(parts[i].as<const char*>(), file.parts[i])) return false;
      }
      total += file.size;
      book.files.push_back(std::move(file));
    }
    if (total > INT32_MAX) return false;
    books.push_back(std::move(book));
  }
  return true;
}

}  // namespace booklist
