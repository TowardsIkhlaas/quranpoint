#include <HalStorage.h>
#include <XtcParser.h>
#include <gtest/gtest.h>

#include <cstring>
#include <limits>
#include <utility>
#include <vector>

using namespace xtc;

namespace {

constexpr const char* kPath = "/book.xtc";
constexpr uint16_t kSide = 8;
constexpr uint8_t kFill = 0x55;

// 1-bit pages are row-major ((w+7)/8 * h); 2-bit pages are two column-major planes (w * ceil(h/8) * 2).
uint32_t payloadSize(uint32_t pageMagic) { return pageMagic == XTH_MAGIC ? kSide * ((kSide + 7) / 8) * 2 : 8; }

// One-page book: header, one page table entry, one page.
std::vector<uint8_t> buildBook(uint32_t containerMagic, uint32_t pageMagic) {
  XtcHeader header{};
  header.magic = containerMagic;
  header.versionMajor = 1;
  header.pageCount = 1;
  header.pageTableOffset = sizeof(XtcHeader);
  header.dataOffset = sizeof(XtcHeader) + sizeof(PageTableEntry);

  XtgPageHeader page{};
  page.magic = pageMagic;
  page.width = kSide;
  page.height = kSide;
  page.dataSize = payloadSize(pageMagic);

  PageTableEntry entry{header.dataOffset, static_cast<uint32_t>(sizeof(XtgPageHeader) + page.dataSize), kSide, kSide};

  std::vector<uint8_t> bytes(header.dataOffset + sizeof(XtgPageHeader) + page.dataSize, kFill);
  std::memcpy(bytes.data(), &header, sizeof(header));
  std::memcpy(bytes.data() + header.pageTableOffset, &entry, sizeof(entry));
  std::memcpy(bytes.data() + header.dataOffset, &page, sizeof(page));
  return bytes;
}

PageTableEntry* firstEntry(std::vector<uint8_t>& bytes) {
  return reinterpret_cast<PageTableEntry*>(bytes.data() + sizeof(XtcHeader));
}

struct DepthCase {
  const char* name;
  uint32_t containerMagic;
  uint32_t pageMagic;
  uint8_t expectedDepth;
};

class XtcParserDepth : public ::testing::TestWithParam<DepthCase> {};

TEST(XtcParserCompression, DeflatedPageLoads) {
  const std::vector<uint8_t> body = {0x01, 0x08, 0x00, 0xf7, 0xff, 1, 2, 3, 4, 5, 6, 7, 8};
  auto bytes = buildBook(XTC_MAGIC, XTG_MAGIC);
  bytes.resize(bytes.size() - 8);
  auto* page = reinterpret_cast<XtgPageHeader*>(bytes.data() + bytes.size() - sizeof(XtgPageHeader));
  page->compression = 1;
  page->dataSize = body.size();
  firstEntry(bytes)->dataSize = sizeof(XtgPageHeader) + body.size();
  bytes.insert(bytes.end(), body.begin(), body.end());
  Storage.setFile(kPath, bytes);

  XtcParser parser;
  ASSERT_EQ(parser.open(kPath), XtcError::OK);
  uint8_t buffer[8]{};
  ASSERT_EQ(parser.loadPage(0, buffer, sizeof(buffer)), 8u);
  for (int i = 0; i < 8; i++) EXPECT_EQ(buffer[i], i + 1);

  bytes.resize(bytes.size() - 4);
  Storage.setFile(kPath, bytes);
  XtcParser cut;
  if (cut.open(kPath) == XtcError::OK) EXPECT_EQ(cut.loadPage(0, buffer, sizeof(buffer)), 0u);
}

TEST(XtcParserMetadata, LanguageIsRead) {
  auto bytes = buildBook(XTC_MAGIC, XTG_MAGIC);
  bytes.resize(sizeof(XtcHeader) + 1024);
  auto* header = reinterpret_cast<XtcHeader*>(bytes.data());
  header->hasMetadata = 1;
  std::memcpy(bytes.data() + 0x118, "ar\0", 3);
  Storage.setFile(kPath, bytes);
  XtcParser parser;
  ASSERT_EQ(parser.open(kPath), XtcError::OK);
  EXPECT_EQ(parser.getLanguage(), "ar");

  header->hasMetadata = 0;
  Storage.setFile(kPath, bytes);
  XtcParser plain;
  ASSERT_EQ(plain.open(kPath), XtcError::OK);
  EXPECT_EQ(plain.getLanguage(), "");
}

TEST(XtcParserLandscape, PartsPerPageFollowTheTag) {
  const auto parts = [](const uint32_t tag, const uint16_t stored, const uint32_t pageMagic = XTG_MAGIC) {
    auto bytes = buildBook(XTC_MAGIC, pageMagic);
    auto* header = reinterpret_cast<XtcHeader*>(bytes.data());
    header->layoutTag = tag;
    header->pageCount = stored;
    bytes.resize(bytes.size() + stored * sizeof(PageTableEntry));
    Storage.setFile(kPath, bytes);
    XtcParser parser;
    EXPECT_EQ(parser.open(kPath), XtcError::OK);
    EXPECT_EQ(parser.hasLandscapePages(), parser.landscapeParts() > 0);
    return std::make_pair(static_cast<int>(parser.landscapeParts()), static_cast<int>(parser.getPageCount()));
  };
  EXPECT_EQ(parts(0, 6), std::make_pair(0, 6));
  EXPECT_EQ(parts(LANDSCAPE_PAIRS, 6), std::make_pair(1, 3));
  EXPECT_EQ(parts(LANDSCAPE_PAIRS, 7), std::make_pair(0, 7));
  EXPECT_EQ(parts(LANDSCAPE_HALVES, 6), std::make_pair(2, 2));
  EXPECT_EQ(parts(LANDSCAPE_HALVES, 7), std::make_pair(0, 7));
  EXPECT_EQ(parts(LANDSCAPE_HALVES, 6, XTH_MAGIC), std::make_pair(0, 6));
}

// Matching files keep working, and mismatched ones (xtctool writes "XTC\0" around
// "XTH\0" pages) follow the bit depth of their pages.
TEST_P(XtcParserDepth, BitDepthFollowsPagesAndPageLoads) {
  const DepthCase& c = GetParam();
  Storage.setFile(kPath, buildBook(c.containerMagic, c.pageMagic));

  XtcParser parser;
  ASSERT_EQ(parser.open(kPath), XtcError::OK);
  EXPECT_EQ(parser.getBitDepth(), c.expectedDepth);

  PageInfo info{};
  ASSERT_TRUE(parser.getPageInfo(0, info));
  EXPECT_EQ(info.bitDepth, c.expectedDepth);

  const size_t expected = payloadSize(c.pageMagic);
  uint8_t buffer[64]{};
  ASSERT_EQ(parser.loadPage(0, buffer, sizeof(buffer)), expected);
  for (size_t i = 0; i < expected; i++) EXPECT_EQ(buffer[i], kFill) << "byte " << i;

  EXPECT_EQ(parser.loadPage(0, buffer, expected - 1), 0u);
  EXPECT_EQ(parser.getLastError(), XtcError::MEMORY_ERROR);

  size_t streamed = 0;
  const XtcError status = parser.loadPageStreaming(
      0,
      [&](const uint8_t* data, size_t size, size_t offset) {
        EXPECT_EQ(offset, streamed);
        for (size_t i = 0; i < size; i++) EXPECT_EQ(data[i], kFill);
        streamed += size;
      },
      3);
  EXPECT_EQ(status, XtcError::OK);
  EXPECT_EQ(streamed, expected);
}

INSTANTIATE_TEST_SUITE_P(Containers, XtcParserDepth,
                         ::testing::Values(DepthCase{"XtcWithXtgPages", XTC_MAGIC, XTG_MAGIC, 1},
                                           DepthCase{"XtchWithXthPages", XTCH_MAGIC, XTH_MAGIC, 2},
                                           DepthCase{"XtcWithXthPages", XTC_MAGIC, XTH_MAGIC, 2},
                                           DepthCase{"XtchWithXtgPages", XTCH_MAGIC, XTG_MAGIC, 1}),
                         [](const ::testing::TestParamInfo<DepthCase>& info) { return info.param.name; });

// An unknown first-page magic does not override the container; the page is still rejected.
TEST(XtcParser, UnknownPageMagicKeepsContainerDepth) {
  for (const uint32_t container : {XTC_MAGIC, XTCH_MAGIC}) {
    Storage.setFile(kPath, buildBook(container, 0x12345678));
    XtcParser parser;
    ASSERT_EQ(parser.open(kPath), XtcError::OK);
    EXPECT_EQ(parser.getBitDepth(), container == XTCH_MAGIC ? 2 : 1);
    uint8_t buffer[64]{};
    EXPECT_EQ(parser.loadPage(0, buffer, sizeof(buffer)), 0u);
    EXPECT_EQ(parser.getLastError(), XtcError::INVALID_MAGIC);
  }
}

// A first-page offset beyond the file (including one that would overflow offset + 4)
// is ignored by the probe: open still succeeds with the container depth, the page fails.
TEST(XtcParser, OutOfRangeFirstPageOffsetKeepsContainerDepth) {
  for (const uint64_t offset : {uint64_t{1} << 40, std::numeric_limits<uint64_t>::max() - 1}) {
    auto bytes = buildBook(XTC_MAGIC, XTH_MAGIC);
    firstEntry(bytes)->dataOffset = offset;
    Storage.setFile(kPath, std::move(bytes));
    XtcParser parser;
    ASSERT_EQ(parser.open(kPath), XtcError::OK);
    EXPECT_EQ(parser.getBitDepth(), 1);
    uint8_t buffer[64]{};
    EXPECT_EQ(parser.loadPage(0, buffer, sizeof(buffer)), 0u);
  }
}

// A first page cut off inside its magic is ignored the same way.
TEST(XtcParser, TruncatedFirstPageKeepsContainerDepth) {
  auto bytes = buildBook(XTC_MAGIC, XTH_MAGIC);
  bytes.resize(sizeof(XtcHeader) + sizeof(PageTableEntry) + 2);
  Storage.setFile(kPath, std::move(bytes));
  XtcParser parser;
  ASSERT_EQ(parser.open(kPath), XtcError::OK);
  EXPECT_EQ(parser.getBitDepth(), 1);
  uint8_t buffer[64]{};
  EXPECT_EQ(parser.loadPage(0, buffer, sizeof(buffer)), 0u);
}

}  // namespace
