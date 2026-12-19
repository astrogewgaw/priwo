// Copyright 2026 The priwo Authors

#include "priwo/base/file.hpp"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>

namespace priwo {
namespace {

std::FILE* OpenFile(const std::filesystem::path& path, bool write) {
#ifdef _WIN32
  return _wfopen(path.c_str(), write ? L"wb" : L"rb");
#else
  return std::fopen(path.c_str(), write ? "wb" : "rb");
#endif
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
  internal::FilePtr file(OpenFile(path, /*write=*/false));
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
  std::filesystem::path temporary = path;
  temporary += ".priwo-tmp";
  internal::FilePtr file(OpenFile(temporary, /*write=*/true));
  if (file == nullptr) return ErrnoError("CREATE", temporary, errno);
  return AtomicOutputFile(std::move(file), path, std::move(temporary));
}

AtomicOutputFile::AtomicOutputFile(AtomicOutputFile&& other) noexcept
    : file_(std::move(other.file_)),
      target_(std::move(other.target_)),
      temporary_(std::move(other.temporary_)) {}

AtomicOutputFile& AtomicOutputFile::operator=(
    AtomicOutputFile&& other) noexcept {
  if (this != &other) {
    Discard();
    file_ = std::move(other.file_);
    target_ = std::move(other.target_);
    temporary_ = std::move(other.temporary_);
  }
  return *this;
}

AtomicOutputFile::~AtomicOutputFile() { Discard(); }

void AtomicOutputFile::Discard() {
  if (file_ == nullptr) return;
  file_.reset();
  std::error_code ignored;
  std::filesystem::remove(temporary_, ignored);
}

Status AtomicOutputFile::Write(const void* data, std::size_t size) {
  if (file_ == nullptr) return IoError("WRITE AFTER COMMIT. ABORT.");
  if (size == 0) return OkStatus();
  if (std::fwrite(data, 1, size, file_.get()) != size) {
    return ErrnoError("WRITE", temporary_, errno);
  }
  return OkStatus();
}

Status AtomicOutputFile::Commit() {
  if (file_ == nullptr) return IoError("DOUBLE COMMIT. ABORT.");
  if (std::fflush(file_.get()) != 0) {
    return ErrnoError("WRITE", temporary_, errno);
  }
  std::FILE* raw = file_.release();
  if (std::fclose(raw) != 0) {
    const int error = errno;
    std::error_code ignored;
    std::filesystem::remove(temporary_, ignored);
    return ErrnoError("WRITE", temporary_, error);
  }
  std::error_code error;
  std::filesystem::rename(temporary_, target_, error);
  if (error) {
    std::error_code ignored;
    std::filesystem::remove(temporary_, ignored);
    return ErrnoError("RENAME TO", target_, error.value());
  }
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
