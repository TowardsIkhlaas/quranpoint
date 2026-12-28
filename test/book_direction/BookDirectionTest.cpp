#include <gtest/gtest.h>

#include "activities/reader/BookDirection.h"

TEST(BookDirection, RightToLeftLanguages) {
  for (const char* tag : {"ar", "AR", "ar-SA", "ar_EG", "ara", "arb", "ur", "ur-PK", "urd", "fa", "fas", "per", "pes", "prs", "he", "heb",
                          "iw", "ps", "sd", "ug", "yi", "dv", "ckb"}) {
    EXPECT_TRUE(ReaderUtils::isRtlBookLanguage(tag)) << tag;
  }
}

TEST(BookDirection, OtherLanguages) {
  for (const char* tag : {"", "-", "a", "en", "en-US", "eng", "fr", "tr", "id", "ms", "arg", "arn", "hr", "e-ar"}) {
    EXPECT_FALSE(ReaderUtils::isRtlBookLanguage(tag)) << tag;
  }
}
