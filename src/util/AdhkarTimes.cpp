#include "AdhkarTimes.h"

#include <HalClock.h>
#include <HalStorage.h>

#include <cstring>
#include <ctime>

#include "CrossPointSettings.h"
#include "util/SalahTimes.h"

namespace adhkar {
namespace {
constexpr char DIR[] = "/.crosspoint";
constexpr char PATH[] = "/.crosspoint/adhkar.bin";
constexpr char TMP_PATH[] = "/.crosspoint/adhkar.tmp";
constexpr size_t BYTES = 10;
constexpr uint8_t VERSION = 1;
constexpr int DAY = 24 * 60;

Part partAt(const time_t now, const struct tm& local) {
  int morningStart = 4 * 60;
  int morningEnd = 12 * 60;
  int eveningStart = 16 * 60;
  int eveningEnd = DAY;
  const int minutes = local.tm_hour * 60 + local.tm_min;
  salah::Store store;
  store.load();
  int16_t times[salah::TIMES];
  if (salah::compute(store, now, times)) {
    morningStart = times[0] < times[2] ? times[0] : 0;
    morningEnd = times[2];
    eveningStart = times[3];
    eveningEnd = times[5] > times[3] ? times[5] : DAY;
  }
  if (minutes >= morningStart && minutes < morningEnd) return PartMorning;
  if (minutes >= eveningStart && minutes < eveningEnd) return PartEvening;
  return PartNone;
}
}  // namespace

void Session::load() {
  *this = Session();
  time_t now = 0;
  struct tm local{};
  if (!SETTINGS.clockHasBeenSynced || !halClock.utcNow(now) || !halClock.localTime(local)) return;
  part = partAt(now, local);
  if (part == PartNone) return;
  key = (static_cast<uint32_t>(local.tm_year) * 366u + static_cast<uint32_t>(local.tm_yday)) * 2u +
        static_cast<uint32_t>(part);

  HalFile file;
  if (!Storage.exists(PATH) || !Storage.openFileForRead("ADH", PATH, file)) return;
  uint8_t raw[BYTES];
  if (file.read(raw, sizeof(raw)) != static_cast<int>(sizeof(raw)) || memcmp(raw, "XADH", 4) != 0 ||
      raw[4] != VERSION) {
    return;
  }
  const uint32_t saved = static_cast<uint32_t>(raw[5]) | (static_cast<uint32_t>(raw[6]) << 8) |
                         (static_cast<uint32_t>(raw[7]) << 16) | (static_cast<uint32_t>(raw[8]) << 24);
  if (saved != key) return;
  started = true;
  done = raw[9] != 0;
}

bool Session::save() const {
  Storage.ensureDirectoryExists(DIR);
  uint8_t raw[BYTES] = {'X', 'A', 'D', 'H', VERSION};
  for (int b = 0; b < 4; b++) raw[5 + b] = static_cast<uint8_t>(key >> (8 * b));
  raw[9] = done ? 1 : 0;
  {
    HalFile file;
    if (!Storage.openFileForWrite("ADH", TMP_PATH, file)) return false;
    if (file.write(raw, sizeof(raw)) != sizeof(raw)) return false;
    file.flush();
  }
  return Storage.replaceFile(TMP_PATH, PATH);
}

const char* partName(const Part part) {
  switch (part) {
    case PartMorning:
      return "Morning adhkar";
    case PartEvening:
      return "Evening adhkar";
    default:
      return "";
  }
}

}  // namespace adhkar
