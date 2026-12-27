#pragma once

#include <cstddef>
#include <cstdint>
#include <ctime>

namespace salah {

constexpr int TIMES = 6;
enum Method : uint8_t { MethodAuto, MethodMwl, MethodIsna, MethodEgypt, MethodUmmAlQura, MethodKarachi, METHOD_COUNT };

struct Store {
  uint8_t enabled = 1;
  uint8_t method = MethodAuto;
  uint8_t hanafiAsr = 0;
  uint8_t cityMethod = MethodMwl;
  int16_t lat100 = 0;
  int16_t lon100 = 0;
  char cityName[34] = "";
  uint32_t lastSync = 0;

  static bool saved();
  bool load();
  bool save() const;
  bool hasCity() const;
};

const char* timeName(int index);
void selectPlace(Store& store, size_t country, size_t place, const char* name);
void noteSync();
bool compute(const Store& store, time_t utc, int16_t minutes[TIMES], int* nowMinutes = nullptr);
void formatMinutes(int minutes, bool use12Hour, char* buf, size_t size);

}  // namespace salah
