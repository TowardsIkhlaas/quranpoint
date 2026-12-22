#pragma once

#include <cstddef>
#include <cstdint>

namespace salah {

struct Country {
  const char* name;
  uint16_t firstRegion;
  uint16_t regionCount;
  uint8_t method;
};

struct Region {
  const char* name;
  uint32_t names;
  uint16_t firstPlace;
  uint16_t count;
};

struct __attribute__((packed)) Place {
  int16_t lat100;
  int16_t lon100;
  uint8_t zone;
};

const Country* countries();
size_t countryCount();
const Region* regions();
const Place* places();
const char* placeNames();

}  // namespace salah
