#pragma once

#include <algorithm>
#include <cctype>
#include <iterator>
#include <string_view>

namespace ReaderUtils {

inline bool isRtlBookLanguage(std::string_view tag) {
  static constexpr std::string_view languages[] = {"ar", "ara", "arb", "he",  "heb", "iw", "fa",  "fas", "per", "pes", "prs", "ur",
                                                   "urd", "ps",  "pus", "sd",  "snd", "ug", "uig", "yi",  "yid",
                                                   "dv",  "div", "ckb"};
  const std::string_view primary = tag.substr(0, tag.find_first_of("-_"));
  return std::any_of(std::begin(languages), std::end(languages), [primary](const std::string_view language) {
    return std::equal(primary.begin(), primary.end(), language.begin(), language.end(),
                      [](const char a, const char b) { return std::tolower(static_cast<unsigned char>(a)) == b; });
  });
}

}  // namespace ReaderUtils
