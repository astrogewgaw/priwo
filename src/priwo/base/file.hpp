// Copyright 2026 The priwo Authors
//
// Checked file I/O. Readers report truncation as `kDataLoss`; writers go
// through `AtomicOutputFile`, so that a failed write never leaves a partial
// or truncated file behind.

#ifndef PRIWO_BASE_FILE_HPP_
#define PRIWO_BASE_FILE_HPP_

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "priwo/base/status.hpp"

namespace priwo {

namespace internal {
struct FileCloser {
  void operator()(std::FILE* file) const;
};
using FilePtr = std::unique_ptr<std::FILE, FileCloser>;
}  // namespace internal

// A file opened for reading, in binary mode.
class InputFile {
 public:
  static StatusOr<InputFile> Open(const std::filesystem::path& path);

  InputFile(InputFile&&) = default;
  InputFile& operator=(InputFile&&) = default;

  // Reads exactly `size` bytes into `buffer`. `what` names the data for the
  // error message, e.g. "SIGPROC HDR".
  Status ReadExact(void* buffer, std::size_t size, std::string_view what);

  // Reads everything from the current position to the end of the file.
  StatusOr<std::string> ReadRest();

  // The number of bytes from the current position to the end of the file.
  std::uint64_t Remaining() const { return size_ - position_; }
  std::uint64_t position() const { return position_; }
  std::uint64_t size() const { return size_; }

 private:
  InputFile(internal::FilePtr file, std::filesystem::path path,
            std::uint64_t size)
      : file_(std::move(file)), path_(std::move(path)), size_(size) {}

  internal::FilePtr file_;
  std::filesystem::path path_;
  std::uint64_t size_ = 0;
  std::uint64_t position_ = 0;
};

// A file written to a temporary path next to the target and renamed over the
// target by `Commit()`. If the target is a symlink, the file it points to is
// replaced, not the link. If it is destroyed without a successful `Commit()`,
// the temporary file is removed and the target is left untouched. An existing
// target must be writable, and keeps its mode. A device or a pipe is written
// directly, without a temporary file.
class AtomicOutputFile {
 public:
  static StatusOr<AtomicOutputFile> Create(const std::filesystem::path& path);

  AtomicOutputFile(AtomicOutputFile&& other) noexcept;
  AtomicOutputFile& operator=(AtomicOutputFile&& other) noexcept;
  ~AtomicOutputFile();

  Status Write(const void* data, std::size_t size);
  Status Write(std::string_view data) {
    return Write(data.data(), data.size());
  }
  // Ends the writing, and reports any error in it, before `Commit()`.
  Status Close();
  Status Commit();

 private:
  AtomicOutputFile(internal::FilePtr file, std::filesystem::path target,
                   std::filesystem::path temporary)
      : file_(std::move(file)),
        target_(std::move(target)),
        temporary_(std::move(temporary)) {}
  void Discard();

  internal::FilePtr file_;
  std::filesystem::path target_;
  std::filesystem::path temporary_;
};

// Reads a whole file.
StatusOr<std::string> ReadWholeFile(const std::filesystem::path& path);

// Writes `contents` to `path` atomically.
Status WriteWholeFile(const std::filesystem::path& path,
                      std::string_view contents);

}  // namespace priwo

#endif  // PRIWO_BASE_FILE_HPP_
