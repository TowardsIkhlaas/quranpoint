#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace booklist {

using Digest = std::array<uint8_t, 32>;

struct File {
  std::string name;
  uint32_t size = 0;
  std::vector<Digest> parts;
};
struct Book {
  std::string id;
  std::string title;
  std::string titleArabic;
  uint32_t edition = 0;
  uint32_t installed = 0;
  bool present = false;
  std::vector<File> files;

  uint32_t size() const;
  bool current() const { return present && installed == edition; }
};

bool validName(const std::string& name);
bool parse(const char* json, size_t length, std::vector<Book>& books, std::string& base, uint32_t& partBytes,
           bool& tooNew);

}  // namespace booklist
