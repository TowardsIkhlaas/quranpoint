#pragma once

#include <cstdint>
#include <string>

namespace mushafset {

enum class Status : uint8_t { Ready, Missing, Incomplete, Mixed, OtherScreen };

uint32_t editionOf(const char* path);
Status check();
bool readable();
bool fitsScreen(const char* path);
bool matches(const std::string& bookPath, const char* extension);
bool isLibraryFile(const char* path);

}  // namespace mushafset
