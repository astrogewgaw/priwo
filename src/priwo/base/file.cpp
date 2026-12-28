// Copyright 2026 The priwo Authors

#include "priwo/base/file.hpp"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <random>
#include <string>
#include <system_error>
#include <utility>

namespace priwo {
namespace {

// `mode` is "rb", "wb" or "r+b".
std::FILE* OpenFile(const std::filesystem::path& path, const char* mode) {
#ifdef _WIN32
  return _wfopen(path.c_str(), std::filesystem::path(mode).c_str());
#else
  return std::fopen(path.c_str(), mode);
#endif
}

// A name that no other writer uses, even on another machine.
std::string TemporarySuffix() {
  std::random_device random;
  return "." + std::to_string(random()) + "-" + std::to_string(random()) +
         ".priwo-tmp";
}

std::string Quoted(const std::filesystem::path& path) {
  return "\"" + path.string() + "\"";
}

Status ErrnoError(const char* action, const std::filesystem::path& path,
                  int error) {
  std::string message = std::string("CANNOT ") + action + " " + Quoted(path) +
                        " (" + std::strerror(error) + "). ABORT.";
  if (error == ENOENT) return NotFoundError(std::move(message));
  return IoError(std::move(message));
}

}  // namespace

namespace internal {
void FileCloser::operator()(std::FILE* file) const {
  if (file != nullptr) std::fclose(file);
}
}  // namespace internal

StatusOr<InputFile> InputFile::Open(const std::filesystem::path& path) {
  std::error_code error;
  if (std::filesystem::is_directory(path, error)) {
    return IoError("CANNOT READ " + Quoted(path) + " (IS A DIRECTORY). ABORT.");
  }
  internal::FilePtr file(OpenFile(path, "rb"));
  if (file == nullptr) return ErrnoError("OPEN", path, errno);
  const std::uintmax_t size = std::filesystem::file_size(path, error);
  if (error) return IoError("CANNOT STAT " + Quoted(path) + ". ABORT.");
  return InputFile(std::move(file), path, size);
}

Status InputFile::ReadExact(void* buffer, std::size_t size,
                            std::string_view what) {
  if (size == 0) return OkStatus();
  const std::size_t got = std::fread(buffer, 1, size, file_.get());
  position_ += got;
  if (got == size) return OkStatus();
  if (std::ferror(file_.get())) return ErrnoError("READ", path_, errno);
  return DataLossError("UNEXPECTED END OF " + std::string(what) + ". ABORT.");
}

StatusOr<std::string> InputFile::ReadRest() {
  std::string contents(static_cast<std::size_t>(Remaining()), '\0');
  PRIWO_RETURN_IF_ERROR(ReadExact(contents.data(), contents.size(), "FILE"));
  return contents;
}

StatusOr<AtomicOutputFile> AtomicOutputFile::Create(
    const std::filesystem::path& path) {
  std::error_code error;
  const std::filesystem::file_status status =
      std::filesystem::status(path, error);
  const bool exists = std::filesystem::exists(status);
  if (exists && !std::filesystem::is_regular_file(status)) {
    // A device or a pipe cannot be replaced, so write to it directly.
    internal::FilePtr file(OpenFile(path, "wb"));
    if (file == nullptr) return ErrnoError("WRITE", path, errno);
    return AtomicOutputFile(std::move(file), path, {});
  }
  // A rename would replace even a file that may not be written.
  if (exists && internal::FilePtr(OpenFile(path, "r+b")) == nullptr) {
    return ErrnoError("WRITE", path, errno);
  }
  constexpr int kMaxLinks = 40;  // As in Linux; ends a loop of links.
  std::filesystem::path target = path;
  for (int i = 0; i < kMaxLinks && std::filesystem::is_symlink(target, error);
       ++i) {
    target =
        target.parent_path() / std::filesystem::read_symlink(target, error);
  }
  std::filesystem::path temporary = target;
  temporary += TemporarySuffix();
  internal::FilePtr file(OpenFile(temporary, "wb"));
  if (file == nullptr) return ErrnoError("CREATE", temporary, errno);
  AtomicOutputFile out(std::move(file), std::move(target),
                       std::move(temporary));
  if (exists) {
    std::filesystem::permissions(out.temporary_, status.permissions(), error);
    if (error) return ErrnoError("SET MODE OF", out.temporary_, error.value());
  }
  return out;
}

AtomicOutputFile::AtomicOutputFile(AtomicOutputFile&& other) noexcept
    : file_(std::move(other.file_)),
      target_(std::move(other.target_)),
      temporary_(std::exchange(other.temporary_, {})) {}

AtomicOutputFile& AtomicOutputFile::operator=(
    AtomicOutputFile&& other) noexcept {
  if (this != &other) {
    Discard();
    file_ = std::move(other.file_);
    target_ = std::move(other.target_);
    temporary_ = std::exchange(other.temporary_, {});
  }
  return *this;
}

AtomicOutputFile::~AtomicOutputFile() { Discard(); }

void AtomicOutputFile::Discard() {
  file_.reset();
  if (temporary_.empty()) return;
  std::error_code ignored;
  std::filesystem::remove(temporary_, ignored);
  temporary_.clear();
}

Status AtomicOutputFile::Write(const void* data, std::size_t size) {
  if (file_ == nullptr) return IoError("WRITE AFTER CLOSE. ABORT.");
  if (size == 0) return OkStatus();
  if (std::fwrite(data, 1, size, file_.get()) != size) {
    return ErrnoError("WRITE", target_, errno);
  }
  return OkStatus();
}

Status AtomicOutputFile::Close() {
  if (file_ != nullptr && std::fclose(file_.release()) != 0) {
    return ErrnoError("WRITE", target_, errno);
  }
  return OkStatus();
}

Status AtomicOutputFile::Commit() {
  PRIWO_RETURN_IF_ERROR(Close());
  if (temporary_.empty()) return OkStatus();
  std::error_code error;
  std::filesystem::rename(temporary_, target_, error);
  if (error) return ErrnoError("RENAME TO", target_, error.value());
  temporary_.clear();
  return OkStatus();
}

StatusOr<std::string> ReadWholeFile(const std::filesystem::path& path) {
  PRIWO_ASSIGN_OR_RETURN(InputFile file, InputFile::Open(path));
  return file.ReadRest();
}

Status WriteWholeFile(const std::filesystem::path& path,
                      std::string_view contents) {
  PRIWO_ASSIGN_OR_RETURN(AtomicOutputFile file, AtomicOutputFile::Create(path));
  PRIWO_RETURN_IF_ERROR(file.Write(contents));
  return file.Commit();
}

}  // namespace priwo
