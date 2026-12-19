// Copyright 2026 The priwo Authors

#include "priwo/base/status.hpp"

#include <string>
#include <utility>

namespace priwo {

Status::Status(StatusCode code, std::string message)
    : code_(code), message_(std::move(message)) {}

Status InvalidArgumentError(std::string message) {
  return Status(StatusCode::kInvalidArgument, std::move(message));
}

Status TypeMismatchError(std::string message) {
  return Status(StatusCode::kTypeMismatch, std::move(message));
}

Status DataLossError(std::string message) {
  return Status(StatusCode::kDataLoss, std::move(message));
}

Status NotFoundError(std::string message) {
  return Status(StatusCode::kNotFound, std::move(message));
}

Status IoError(std::string message) {
  return Status(StatusCode::kIoError, std::move(message));
}

Status UnimplementedError(std::string message) {
  return Status(StatusCode::kUnimplemented, std::move(message));
}

}  // namespace priwo
