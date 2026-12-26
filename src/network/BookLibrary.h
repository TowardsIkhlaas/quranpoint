#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "BookList.h"

class BookLibrary {
 public:
  using Digest = booklist::Digest;
  using File = booklist::File;
  using Book = booklist::Book;
  enum class Result : uint8_t { Ok, Offline, Unavailable, Untrusted, TooNew, LowMemory, CardError, Cancelled };
  enum class Phase : uint8_t { Download, Check };
  using Progress = std::function<bool(Phase phase, uint32_t done, uint32_t total)>;

  Result fetchList(const std::function<bool()>& keepGoing);
  Result download(const Book& book, const Progress& progress);
  const std::vector<Book>& getBooks() const { return books; }
  void refresh();

  static bool finishInstall();

 private:
  std::vector<Book> books;
  std::string base;
  uint32_t partBytes = 0;

  Result downloadFile(const std::string& dir, const File& file, uint32_t before, uint32_t total,
                      const Progress& progress) const;
  Result checkFile(const std::string& path, const File& file, uint32_t before, uint32_t total,
                   const Progress& progress) const;
};
