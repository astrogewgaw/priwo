// Copyright 2026 The priwo Authors
//
// Error reporting for the priwo core library.
//
// The core follows the Google C++ Style Guide and does not use exceptions.
// Every fallible function returns a `Status` or a `StatusOr<T>`; only the
// Python binding layer turns these into Python exceptions.

#ifndef PRIWO_BASE_STATUS_HPP_
#define PRIWO_BASE_STATUS_HPP_

#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace priwo {

// The kind of failure. The binding layer maps each code to a Python
// exception type.
enum class StatusCode {
  kOk = 0,
  kInvalidArgument,  // Bad content in a file or in a value to write.
  kTypeMismatch,     // Wrong dtype, shape or Python type.
  kDataLoss,         // Truncated or incomplete file.
  kNotFound,         // A file that does not exist.
  kIoError,          // Any other operating-system I/O failure.
  kUnimplemented,    // A function that is not implemented yet.
};

// The result of an operation that returns no value.
//
// Messages follow priwo's convention: uppercase, ending in "ABORT.".
class [[nodiscard]] Status {
 public:
  Status() = default;
  Status(StatusCode code, std::string message);

  bool ok() const { return code_ == StatusCode::kOk; }
  StatusCode code() const { return code_; }
  const std::string& message() const { return message_; }

 private:
  StatusCode code_ = StatusCode::kOk;
  std::string message_;
};

inline Status OkStatus() { return Status(); }
Status InvalidArgumentError(std::string message);
Status TypeMismatchError(std::string message);
Status DataLossError(std::string message);
Status NotFoundError(std::string message);
Status IoError(std::string message);
Status UnimplementedError(std::string message);

// Either a value of type `T` or a non-OK `Status`.
template <typename T>
class [[nodiscard]] StatusOr {
 public:
  // Implicit, like absl::StatusOr, so that `return value;` and
  // `return SomeError(...);` both work.
  StatusOr(Status status)  // NOLINT(google-explicit-constructor)
      : status_(std::move(status)) {
    // An OK status without a value is a programming error.
    if (status_.ok()) std::abort();
  }
  StatusOr(T value)  // NOLINT(google-explicit-constructor)
      : value_(std::move(value)) {}

  bool ok() const { return status_.ok(); }
  const Status& status() const { return status_; }

  // Accessing the value of a non-OK `StatusOr` aborts the program.
  // `CheckOk()` guarantees that `value_` is set.
  T& value() & {
    CheckOk();
    return *value_;  // NOLINT(bugprone-unchecked-optional-access)
  }
  const T& value() const& {
    CheckOk();
    return *value_;  // NOLINT(bugprone-unchecked-optional-access)
  }
  T&& value() && {
    CheckOk();
    return std::move(*value_);  // NOLINT(bugprone-unchecked-optional-access)
  }
  T& operator*() & { return value(); }
  const T& operator*() const& { return value(); }
  T&& operator*() && { return std::move(*this).value(); }
  T* operator->() { return &value(); }
  const T* operator->() const { return &value(); }

 private:
  void CheckOk() const {
    if (!status_.ok()) std::abort();
  }

  Status status_;
  std::optional<T> value_;
};

}  // namespace priwo

#define PRIWO_STATUS_CONCAT_INNER(x, y) x##y
#define PRIWO_STATUS_CONCAT(x, y) PRIWO_STATUS_CONCAT_INNER(x, y)

// Evaluates `expr`, a `Status`, and returns it from the enclosing function
// if it is not OK.
#define PRIWO_RETURN_IF_ERROR(expr)                \
  do {                                             \
    ::priwo::Status priwo_status_ = (expr);        \
    if (!priwo_status_.ok()) return priwo_status_; \
  } while (false)

// Evaluates `expr`, a `StatusOr<T>`. Returns its status from the enclosing
// function if it is not OK; otherwise moves its value into `lhs`, which may
// be a declaration such as `auto x`.
#define PRIWO_ASSIGN_OR_RETURN(lhs, expr)                                     \
  PRIWO_ASSIGN_OR_RETURN_IMPL(PRIWO_STATUS_CONCAT(priwo_statusor_, __LINE__), \
                              lhs, expr)
// `lhs` may be a declaration, so it cannot be parenthesised.
// NOLINTBEGIN
#define PRIWO_ASSIGN_OR_RETURN_IMPL(tmp, lhs, expr) \
  auto tmp = (expr);                                \
  if (!tmp.ok()) return tmp.status();               \
  lhs = std::move(tmp).value()
// NOLINTEND

#endif  // PRIWO_BASE_STATUS_HPP_
