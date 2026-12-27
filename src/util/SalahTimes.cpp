#include "SalahTimes.h"

#include <HalClock.h>
#include <HalStorage.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"
#include "util/SalahCities.h"
#include "util/Timezones.h"

namespace salah {
namespace {
constexpr char DIR[] = "/.crosspoint";
constexpr char PATH[] = "/.crosspoint/salah.bin";
constexpr char TMP_PATH[] = "/.crosspoint/salah.tmp";
constexpr size_t BYTES = 52;
constexpr uint8_t VERSION = 2;
constexpr double RAD = 3.14159265358979323846 / 180.0;

double fix(const double value, const double range) {
  const double out = std::fmod(value, range);
  return out < 0 ? out + range : out;
}

long daysFromCivil(int y, const int m, const int d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153u * static_cast<unsigned>(m + (m > 2 ? -3 : 9)) + 2u) / 5u + static_cast<unsigned>(d) - 1u;
  const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
  return static_cast<long>(era) * 146097L + static_cast<long>(doe) - 719468L;
}
}  // namespace

bool Store::saved() { return Storage.exists(PATH); }

bool Store::load() {
  HalFile file;
  if (!Storage.exists(PATH) || !Storage.openFileForRead("SLH", PATH, file)) return false;
  uint8_t raw[BYTES];
  if (file.read(raw, sizeof(raw)) != static_cast<int>(sizeof(raw)) || memcmp(raw, "XSLH", 4) != 0 ||
      raw[4] != VERSION) {
    return false;
  }
  enabled = raw[5];
  method = raw[6] < METHOD_COUNT ? raw[6] : static_cast<uint8_t>(MethodAuto);
  hanafiAsr = raw[7];
  cityMethod = raw[8] > MethodAuto && raw[8] < METHOD_COUNT ? raw[8] : static_cast<uint8_t>(MethodMwl);
  lat100 = static_cast<int16_t>(raw[10] | (raw[11] << 8));
  lon100 = static_cast<int16_t>(raw[12] | (raw[13] << 8));
  lastSync = static_cast<uint32_t>(raw[14]) | (static_cast<uint32_t>(raw[15]) << 8) |
             (static_cast<uint32_t>(raw[16]) << 16) | (static_cast<uint32_t>(raw[17]) << 24);
  memcpy(cityName, raw + 18, sizeof(cityName));
  cityName[sizeof(cityName) - 1] = '\0';
  return true;
}

bool Store::save() const {
  Storage.ensureDirectoryExists(DIR);
  uint8_t raw[BYTES] = {'X', 'S', 'L', 'H', VERSION, enabled, method, hanafiAsr, cityMethod};
  raw[10] = static_cast<uint8_t>(lat100 & 0xFF);
  raw[11] = static_cast<uint8_t>((lat100 >> 8) & 0xFF);
  raw[12] = static_cast<uint8_t>(lon100 & 0xFF);
  raw[13] = static_cast<uint8_t>((lon100 >> 8) & 0xFF);
  for (int b = 0; b < 4; b++) raw[14 + b] = static_cast<uint8_t>(lastSync >> (8 * b));
  memcpy(raw + 18, cityName, sizeof(cityName));
  {
    HalFile file;
    if (!Storage.openFileForWrite("SLH", TMP_PATH, file)) return false;
    if (file.write(raw, sizeof(raw)) != sizeof(raw)) return false;
    file.flush();
  }
  return Storage.replaceFile(TMP_PATH, PATH);
}

bool Store::hasCity() const { return cityName[0] != '\0'; }

const char* timeName(const int index) {
  static const char* const names[TIMES] = {"Fajr", "Sunrise", "Dhuhr", "Asr", "Maghrib", "Isha"};
  return index >= 0 && index < TIMES ? names[index] : "";
}

void selectPlace(Store& store, const size_t country, const size_t place, const char* name) {
  const Place& chosen = places()[place];
  store.lat100 = chosen.lat100;
  store.lon100 = chosen.lon100;
  store.cityMethod = countries()[country].method;
  snprintf(store.cityName, sizeof(store.cityName), "%s", name);
  store.save();
  if (chosen.zone < timezones::count()) {
    SETTINGS.clockTimezone = chosen.zone;
    SETTINGS.clockDst = CrossPointSettings::CLOCK_DST_AUTO;
    SETTINGS.saveToFile();
    timezones::applyToClock();
  }
}

void noteSync() {
  time_t now;
  if (!halClock.utcNow(now)) return;
  Store store;
  store.load();
  store.lastSync = static_cast<uint32_t>(now);
  store.save();
}

bool compute(const Store& store, const time_t utc, int16_t minutes[TIMES], int* nowMinutes) {
  if (!store.hasCity()) return false;
  struct tm local;
  localtime_r(&utc, &local);
  const long localDays = daysFromCivil(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
  const long localSeconds = localDays * 86400L + local.tm_hour * 3600L + local.tm_min * 60L + local.tm_sec;
  const double zone = static_cast<double>(localSeconds - static_cast<long>(utc)) / 3600.0;
  if (nowMinutes) *nowMinutes = local.tm_hour * 60 + local.tm_min;

  const double lat = store.lat100 / 100.0;
  const double lon = store.lon100 / 100.0;
  const double days = static_cast<double>(localDays) - 10957.5 + 0.5 - lon / 360.0;
  const double g = fix(357.529 + 0.98560028 * days, 360.0) * RAD;
  const double q = fix(280.459 + 0.98564736 * days, 360.0);
  const double sunLon = fix(q + 1.915 * std::sin(g) + 0.020 * std::sin(2 * g), 360.0) * RAD;
  const double tilt = (23.439 - 0.00000036 * days) * RAD;
  const double ascension = fix(std::atan2(std::cos(tilt) * std::sin(sunLon), std::cos(sunLon)) / RAD, 360.0) / 15.0;
  const double decl = std::asin(std::sin(tilt) * std::sin(sunLon));
  double equation = q / 15.0 - ascension;
  if (equation > 12.0) equation -= 24.0;
  if (equation < -12.0) equation += 24.0;
  const double noon = 12.0 + zone - lon / 15.0 - equation;

  const double latRad = lat * RAD;
  const auto hourAngle = [&](const double altitudeSine) {
    const double value = (altitudeSine - std::sin(latRad) * std::sin(decl)) / (std::cos(latRad) * std::cos(decl));
    if (value < -1.0 || value > 1.0) return -1.0;
    return std::acos(value) / RAD / 15.0;
  };

  uint8_t method = store.method;
  if (method == MethodAuto || method >= METHOD_COUNT) method = store.cityMethod;
  static constexpr float fajrAngles[METHOD_COUNT] = {18.0f, 18.0f, 15.0f, 19.5f, 18.5f, 18.0f};
  static constexpr float ishaAngles[METHOD_COUNT] = {17.0f, 17.0f, 15.0f, 17.5f, 0.0f, 18.0f};

  double rise = hourAngle(std::sin(-0.833 * RAD));
  if (rise < 0) rise = 6.0;
  const double night = 24.0 - 2.0 * rise;
  double fajr = hourAngle(std::sin(-fajrAngles[method] * RAD));
  if (fajr < 0) fajr = rise + night * fajrAngles[method] / 60.0;
  double isha;
  if (method == MethodUmmAlQura) {
    isha = rise + 1.5;
  } else {
    isha = hourAngle(std::sin(-ishaAngles[method] * RAD));
    if (isha < 0) isha = rise + night * ishaAngles[method] / 60.0;
  }
  const double shadow = (store.hanafiAsr ? 2.0 : 1.0) + std::tan(std::fabs(latRad - decl));
  double asr = hourAngle(std::sin(std::atan(1.0 / shadow)));
  if (asr < 0) asr = rise / 2.0;

  const double hours[TIMES] = {noon - fajr, noon - rise, noon, noon + asr, noon + rise, noon + isha};
  for (int i = 0; i < TIMES; i++) {
    minutes[i] = static_cast<int16_t>(static_cast<int>(std::floor(fix(hours[i], 24.0) * 60.0 + 0.5)) % 1440);
  }
  return true;
}

void formatMinutes(const int minutes, const bool use12Hour, char* buf, const size_t size) {
  const int hour = (minutes / 60) % 24;
  const int minute = minutes % 60;
  if (use12Hour) {
    snprintf(buf, size, "%d:%02d", hour % 12 == 0 ? 12 : hour % 12, minute);
  } else {
    snprintf(buf, size, "%02d:%02d", hour, minute);
  }
}

}  // namespace salah
