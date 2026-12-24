#pragma once

#include <cstdint>

namespace adhkar {

inline constexpr char BOOK_PATH[] = "/Adhkar.xtc";

enum Part : int8_t { PartNone = -1, PartMorning = 0, PartEvening = 1 };

struct Session {
  Part part = PartNone;
  uint32_t key = 0;
  bool started = false;
  bool done = false;

  void load();
  bool save() const;
};

const char* partName(Part part);

}  // namespace adhkar
