#pragma once

#include <HalStorage.h>

#include <cstddef>
#include <cstdint>

struct XtcProgress {
  static constexpr size_t BYTES = 17;

  uint32_t page = 0;
  uint32_t verseView = 0;
  uint32_t edition = 0;
  uint32_t firstWord = 0;
  uint8_t view = UINT8_MAX;

  void encode(uint8_t (&raw)[BYTES]) const {
    const uint32_t words[4] = {page, verseView, edition, firstWord};
    for (size_t i = 0; i < 16; i++) raw[i] = static_cast<uint8_t>(words[i / 4] >> (8 * (i % 4)));
    raw[16] = view;
  }

  bool read(HalFile& file) {
    uint8_t raw[BYTES] = {};
    const int size = file.read(raw, sizeof(raw));
    if (size < 4) return false;
    const auto word = [&raw](const size_t at) {
      return raw[at] | (raw[at + 1] << 8) | (raw[at + 2] << 16) | (static_cast<uint32_t>(raw[at + 3]) << 24);
    };
    page = word(0);
    verseView = word(4);
    edition = word(8);
    firstWord = word(12);
    view = size == static_cast<int>(BYTES) ? raw[16] : UINT8_MAX;
    return true;
  }
};
