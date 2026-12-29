#include "BookLibrary.h"

// clang-format off
#include "HttpDownloader.h"
#include <Arduino.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <LibraryBuilder.h>
#include <Logging.h>
#include <Memory.h>
#include <mbedtls/sha256.h>
// clang-format on

#include <algorithm>
#include <cstring>

#include "UpdateSignature.h"
#include "util/MushafSet.h"

namespace {
constexpr char LIST_DIR[] = "https://towardsikhlaas.com/quranpoint/";
constexpr char STAGING[] = "/.crosspoint/library";
constexpr char INSTALL_LIST[] = "/.crosspoint/library/install.txt";
constexpr char INSTALL_LIST_TMP[] = "/.crosspoint/library/install.tmp";
constexpr size_t MAX_LIST_BYTES = 12288;
constexpr size_t CHECK_BYTES = 4096;
constexpr int ATTEMPTS = 3;
constexpr char REPLACING = '+';
constexpr int NETWORK_TIMEOUT_MS = 20000;
constexpr unsigned long RETRY_MS = 1000;

class Sha {
 public:
  Sha() {
    mbedtls_sha256_init(&context);
    mbedtls_sha256_starts(&context, 0);
  }
  ~Sha() { mbedtls_sha256_free(&context); }
  Sha(const Sha&) = delete;
  Sha& operator=(const Sha&) = delete;
  void add(const uint8_t* data, const size_t length) { mbedtls_sha256_update(&context, data, length); }
  void finish(uint8_t* out) { mbedtls_sha256_finish(&context, out); }

 private:
  mbedtls_sha256_context context;
};

std::string listName() {
  const int width = display.getDisplayWidth();
  const int height = display.getDisplayHeight();
  if (width == 792 && height == 528) return "library.json";
  return "library-" + std::to_string(width) + "x" + std::to_string(height) + ".json";
}

std::string stagingDir(const BookLibrary::Book& book) {
  return std::string(STAGING) + "/" + book.id + "-" + std::to_string(book.edition);
}

void removeOldStaging(const BookLibrary::Book& book) {
  const std::string prefix = book.id + "-";
  const std::string keep = prefix + std::to_string(book.edition);
  std::vector<std::string> old;
  {
    HalFile dir = Storage.open(STAGING);
    if (!dir || !dir.isDirectory()) return;
    char name[64];
    for (HalFile entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
      if (entry.isDirectory() && entry.getName(name, sizeof(name)) > 0 &&
          strncmp(name, prefix.c_str(), prefix.size()) == 0 && keep != name) {
        old.push_back(std::string(STAGING) + "/" + name);
      }
    }
  }
  for (const std::string& path : old) Storage.removeDir(path.c_str());
}

bool place(const std::string& dir, const std::string& name, const bool replacing, bool& clean) {
  const std::string staged = dir + "/" + name;
  const std::string installed = "/" + name;
  const std::string old = staged + ".old";
  if (Storage.exists(staged.c_str())) {
    if (Storage.exists(installed.c_str())) {
      if (Storage.exists(old.c_str())) {
        clean = false;
        if (mushafset::editionOf(staged.c_str()) == mushafset::editionOf(installed.c_str())) return true;
        if (!Storage.remove(installed.c_str())) return false;
      } else if (!replacing) {
        clean = false;
        return true;
      } else if (!Storage.rename(installed.c_str(), old.c_str())) {
        return false;
      }
    }
    if (!Storage.rename(staged.c_str(), installed.c_str())) {
      if (clean && Storage.exists(old.c_str())) Storage.rename(old.c_str(), installed.c_str());
      return false;
    }
  }
  if (clean && Storage.exists(old.c_str()) && !Storage.remove(old.c_str())) clean = false;
  return true;
}

void setAside(const std::string& dir) {
  const std::string name = dir.substr(dir.rfind('/') + 1);
  for (int i = 0; i < 10; i++) {
    const std::string kept = std::string(STAGING) + "/kept-" + name + "-" + std::to_string(i);
    if (!Storage.exists(kept.c_str())) {
      Storage.rename(dir.c_str(), kept.c_str());
      return;
    }
  }
}

BookLibrary::Result networkError() {
  return HttpDownloader::lastStatus() == 0 ? BookLibrary::Result::Offline : BookLibrary::Result::Unavailable;
}

bool enoughMemory() {
  return ESP.getFreeHeap() >= HttpDownloader::MIN_TLS_FREE_HEAP &&
         ESP.getMaxAllocHeap() >= HttpDownloader::MIN_TLS_MAX_ALLOC;
}
}  // namespace

void BookLibrary::refresh() {
  for (Book& book : books) {
    book.present = true;
    book.installed = mushafset::editionOf(("/" + book.files.front().name).c_str());
    for (const File& file : book.files) {
      const std::string path = "/" + file.name;
      if (!Storage.exists(path.c_str())) {
        book.present = false;
      } else if (mushafset::editionOf(path.c_str()) != book.installed) {
        book.installed = 0;
      }
    }
  }
}

BookLibrary::Result BookLibrary::fetchList(const std::function<bool()>& keepGoing) {
  books.clear();
  auto json = makeUniqueNoThrow<char[]>(MAX_LIST_BYTES);
  if (!json || !enoughMemory()) return Result::LowMemory;
  bool cancelled = false;
  const auto fetch = [&](const std::string& url, char* out, const size_t limit, size_t& size) {
    size = 0;
    return HttpDownloader::fetchUrl(
        url,
        [&](const uint8_t* data, const size_t length) {
          if (length > limit - size) return false;
          memcpy(out + size, data, length);
          size += length;
          return true;
        },
        [&] { return cancelled = cancelled || !keepGoing(); }, NETWORK_TIMEOUT_MS);
  };
  const std::string name = listName();
  const std::string url = LIST_DIR + name;
  uint8_t signature[update_signature::MAX_SIGNATURE_BYTES];
  size_t signatureLength = 0;
  size_t length = 0;
  if (!fetch(url + ".sig", reinterpret_cast<char*>(signature), sizeof(signature), signatureLength) ||
      !fetch(url, json.get(), MAX_LIST_BYTES, length)) {
    return cancelled ? Result::Cancelled : networkError();
  }

  uint8_t digest[update_signature::DIGEST_BYTES];
  Sha sha;
  sha.add(reinterpret_cast<const uint8_t*>(json.get()), length);
  sha.finish(digest);
  if (!update_signature::verify(name.c_str(), digest, signature, signatureLength)) {
    LOG_ERR("LIBR", "Book list signature doesn't match");
    return Result::Untrusted;
  }
  bool tooNew = false;
  if (!booklist::parse(json.get(), length, books, base, partBytes, tooNew)) {
    LOG_ERR("LIBR", "Book list can't be read");
    books.clear();
    return tooNew ? Result::TooNew : Result::Unavailable;
  }
  refresh();
  return Result::Ok;
}

BookLibrary::Result BookLibrary::downloadFile(const std::string& dir, const File& file, const uint32_t before,
                                              const uint32_t total, const Progress& progress) const {
  const std::string path = dir + "/" + file.name;
  HalFile out = Storage.open(path.c_str(), O_RDWR | O_CREAT);
  if (!out) return Result::CardError;
  uint32_t have = static_cast<uint32_t>(std::min<uint64_t>(out.fileSize64(), file.size));
  if (have != file.size) have -= have % partBytes;

  int failures = 0;
  while (have < file.size) {
    if (!out.truncate(have) || !out.seek64(have)) return Result::CardError;
    const uint32_t part = have / partBytes;
    const uint32_t length = std::min(partBytes, file.size - have);
    char suffix[8];
    snprintf(suffix, sizeof(suffix), ".%03u", static_cast<unsigned>(part));
    uint32_t received = 0;
    bool cancelled = false;
    bool cardFailed = false;
    Sha sha;
    const auto stopped = [&] {
      return cancelled = cancelled || !progress(Phase::Download, before + have + received, total);
    };
    const bool fetched = enoughMemory() && HttpDownloader::fetchUrl(
                                               base + file.name + suffix,
                                               [&](const uint8_t* data, const size_t n) {
                                                 if (n > length - received) return false;
                                                 if (out.write(data, n) != n) {
                                                   cardFailed = true;
                                                   return false;
                                                 }
                                                 sha.add(data, n);
                                                 received += n;
                                                 return !stopped();
                                               },
                                               stopped, NETWORK_TIMEOUT_MS);
    if (cancelled) return Result::Cancelled;
    if (cardFailed) return Result::CardError;
    Digest digest;
    sha.finish(digest.data());
    if (fetched && received == length && digest == file.parts[part]) {
      out.flush();
      have += length;
      failures = 0;
      continue;
    }
    LOG_ERR("LIBR", "%s part %u failed: %u of %u bytes, status %d", file.name.c_str(), static_cast<unsigned>(part),
            static_cast<unsigned>(received), static_cast<unsigned>(length), HttpDownloader::lastStatus());
    if (++failures >= ATTEMPTS) {
      out.truncate(have);
      if (!enoughMemory()) return Result::LowMemory;
      return fetched && received == length ? Result::Untrusted : networkError();
    }
    for (const unsigned long since = millis(); millis() - since < RETRY_MS; delay(20)) {
      if (stopped()) return Result::Cancelled;
    }
  }
  return Result::Ok;
}

BookLibrary::Result BookLibrary::checkFile(const std::string& path, const File& file, const uint32_t before,
                                           const uint32_t total, const Progress& progress) const {
  HalFile in;
  if (!Storage.openFileForRead("LIBR", path, in) || in.fileSize64() != file.size) return Result::CardError;
  auto buffer = makeUniqueNoThrow<uint8_t[]>(CHECK_BYTES);
  if (!buffer) return Result::LowMemory;
  uint32_t done = 0;
  for (const Digest& expected : file.parts) {
    const uint32_t end = std::min(done + partBytes, file.size);
    Sha sha;
    while (done < end) {
      const size_t want = std::min<size_t>(CHECK_BYTES, end - done);
      if (in.read(buffer.get(), want) != static_cast<int>(want)) return Result::CardError;
      sha.add(buffer.get(), want);
      done += want;
      if (!progress(Phase::Check, before + done, total)) return Result::Cancelled;
    }
    Digest digest;
    sha.finish(digest.data());
    if (digest != expected) {
      in.close();
      HalFile bad = Storage.open(path.c_str(), O_RDWR);
      if (bad) bad.truncate((end - 1) / partBytes * partBytes);
      return Result::CardError;
    }
  }
  return Result::Ok;
}

BookLibrary::Result BookLibrary::download(const Book& book, const Progress& progress) {
  if (!finishInstall()) return Result::CardError;
  const std::string dir = stagingDir(book);
  removeOldStaging(book);
  if (!Storage.exists(dir.c_str()) && !Storage.mkdir(dir.c_str())) return Result::CardError;
  const uint32_t total = book.size();
  uint32_t before = 0;
  for (const File& file : book.files) {
    const Result result = downloadFile(dir, file, before, total, progress);
    if (result != Result::Ok) return result;
    before += file.size;
  }
  before = 0;
  for (const File& file : book.files) {
    const Result result = checkFile(dir + "/" + file.name, file, before, total, progress);
    if (result != Result::Ok) return result;
    before += file.size;
  }

  std::string pending = dir + "\n";
  for (const File& file : book.files) {
    if (Storage.exists(("/" + file.name).c_str())) pending += REPLACING;
    pending += file.name + "\n";
  }
  {
    HalFile out;
    if (!Storage.openFileForWrite("LIBR", INSTALL_LIST_TMP, out)) return Result::CardError;
    if (out.write(reinterpret_cast<const uint8_t*>(pending.data()), pending.size()) != pending.size()) {
      return Result::CardError;
    }
    out.flush();
  }
  if (!Storage.replaceFile(INSTALL_LIST_TMP, INSTALL_LIST)) return Result::CardError;
  const bool installed = finishInstall();
  refresh();
  return installed ? Result::Ok : Result::CardError;
}

bool BookLibrary::finishInstall() {
  if (!Storage.exists(INSTALL_LIST)) return true;
  char raw[640];
  int length = 0;
  {
    HalFile in;
    if (!Storage.openFileForRead("LIBR", INSTALL_LIST, in)) return false;
    length = in.read(raw, sizeof(raw) - 1);
  }
  if (length <= 0) {
    return Storage.remove(INSTALL_LIST);
  }
  raw[length] = '\0';
  const char* line = raw;
  std::string dir;
  bool clean = true;
  while (const char* end = strchr(line, '\n')) {
    std::string text(line, end - line);
    line = end + 1;
    if (dir.empty()) {
      if (text.rfind(STAGING, 0) != 0) break;
      dir = text;
      continue;
    }
    const bool replacing = !text.empty() && text.front() == REPLACING;
    if (replacing) text.erase(0, 1);
    if (!booklist::validName(text)) continue;
    if (!place(dir, text, replacing, clean)) {
      LOG_ERR("LIBR", "Can't move %s into place", text.c_str());
      return false;
    }
    if (library::isLibraryBookFile(text.c_str())) library::markLibraryIndexDirty();
  }
  if (!dir.empty() && (!clean || !Storage.removeDir(dir.c_str()))) setAside(dir);
  if (!Storage.remove(INSTALL_LIST)) return false;
  LOG_INF("LIBR", "Installed %s", dir.c_str());
  return true;
}
