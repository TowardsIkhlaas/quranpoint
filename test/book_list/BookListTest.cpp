#include <BookList.h>
#include <gtest/gtest.h>

#include <string>

namespace {

struct Parsed {
  bool ok = false;
  bool tooNew = false;
  std::vector<booklist::Book> books;
  std::string base;
  uint32_t part = 0;
};

Parsed parse(const std::string& json) {
  Parsed out;
  out.ok = booklist::parse(json.data(), json.size(), out.books, out.base, out.part, out.tooNew);
  return out;
}

std::string list(const std::string& name, const std::string& size, const std::string& parts,
                 const std::string& id = "mushaf", const std::string& base = "https://example.com/a/") {
  return R"({"v":1,"base":")" + base + R"(","part":65536,"books":[{"id":")" + id +
         R"(","title":"Mushaf","edition":7,"files":[{"name":")" + name + R"(","size":)" + size + R"(,"parts":[)" +
         parts + "]}]}]}";
}

const std::string HASH = "\"00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff\"";

TEST(BookList, ReadsBooks) {
  const Parsed p = parse(list("Mushaf.xtc", "65537", HASH + "," + HASH));
  ASSERT_TRUE(p.ok);
  ASSERT_EQ(p.books.size(), 1u);
  EXPECT_EQ(p.books[0].edition, 7u);
  EXPECT_EQ(p.books[0].size(), 65537u);
  ASSERT_EQ(p.books[0].files[0].parts.size(), 2u);
  EXPECT_EQ(p.books[0].files[0].parts[1][1], 0x11);
}

TEST(BookList, RejectsBadEntries) {
  EXPECT_FALSE(parse(list("../Mushaf.xtc", "10", HASH)).ok);
  EXPECT_FALSE(parse(list(".crosspoint.xtc", "10", HASH)).ok);
  EXPECT_FALSE(parse(list("firmware.bin", "10", HASH)).ok);
  EXPECT_FALSE(parse(list("Mushaf.xtc", "0", HASH)).ok);
  EXPECT_FALSE(parse(list("Mushaf.xtc", "65537", HASH)).ok);
  EXPECT_FALSE(parse(list("Mushaf.xtc", "10", "\"0011\"")).ok);
  EXPECT_FALSE(parse(list("Mushaf.xtc", "10", HASH, "../x")).ok);
  EXPECT_FALSE(parse(list("Mushaf.xtc", "10", HASH, "mushaf", "http://example.com/a/")).ok);
  EXPECT_FALSE(parse("[]").ok);
  EXPECT_FALSE(parse("{").ok);
}

TEST(BookList, ReportsNewerFormat) {
  const Parsed p = parse(R"({"v":2})");
  EXPECT_FALSE(p.ok);
  EXPECT_TRUE(p.tooNew);
}

}  // namespace
