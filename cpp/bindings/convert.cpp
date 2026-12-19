// Copyright 2026 The priwo Authors

#include "bindings/convert.hpp"

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/string.h>

#include <array>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace nb = nanobind;

namespace priwo::bindings {
namespace {

[[noreturn]] void Raise(PyObject* type, const std::string& message) {
  PyErr_SetString(type, message.c_str());
  throw nb::python_error();
}

nb::dlpack::dtype ToDlpack(DType dtype) {
  switch (dtype) {
    case DType::kUint8:
      return nb::dtype<std::uint8_t>();
    case DType::kInt8:
      return nb::dtype<std::int8_t>();
    case DType::kUint16:
      return nb::dtype<std::uint16_t>();
    case DType::kInt16:
      return nb::dtype<std::int16_t>();
    case DType::kFloat32:
      return nb::dtype<float>();
    case DType::kFloat64:
      return nb::dtype<double>();
    case DType::kComplex64:
      return nb::dtype<std::complex<float>>();
  }
  return nb::dtype<std::uint8_t>();
}

}  // namespace

void ThrowTypeError(const std::string& message) {
  Raise(PyExc_TypeError, message);
}

void ThrowValueError(const std::string& message) {
  Raise(PyExc_ValueError, message);
}

void ThrowIfError(const Status& status) {
  switch (status.code()) {
    case StatusCode::kOk:
      return;
    case StatusCode::kInvalidArgument:
    case StatusCode::kDataLoss:
      Raise(PyExc_ValueError, status.message());
    case StatusCode::kTypeMismatch:
      Raise(PyExc_TypeError, status.message());
    case StatusCode::kNotFound:
      Raise(PyExc_FileNotFoundError, status.message());
    case StatusCode::kIoError:
      Raise(PyExc_OSError, status.message());
  }
  Raise(PyExc_RuntimeError, status.message());
}

ArrayView ToArrayView(const InputArray& array) {
  constexpr std::array kTypes = {
      DType::kUint8,   DType::kInt8,    DType::kUint16,   DType::kInt16,
      DType::kFloat32, DType::kFloat64, DType::kComplex64};
  ArrayView view;
  bool known = false;
  for (DType dtype : kTypes) {
    if (array.dtype() == ToDlpack(dtype)) {
      view.dtype = dtype;
      known = true;
      break;
    }
  }
  if (!known) ThrowTypeError("DATA OF WRONG TYPE. ABORT.");
  const auto item = static_cast<std::int64_t>(ItemSize(view.dtype));
  view.data = static_cast<const std::byte*>(array.data());
  for (std::size_t axis = 0; axis < array.ndim(); ++axis) {
    view.shape.push_back(array.shape(axis));
    view.strides.push_back(array.stride(axis) * item);
  }
  return view;
}

OwnedBuffer::OwnedBuffer(std::size_t nbytes)
    : data_(new std::byte[nbytes > 0 ? nbytes : 1]()), size_(nbytes) {}

OutputArray OwnedBuffer::Release(DType dtype, std::vector<std::size_t> shape,
                                 std::vector<std::int64_t> strides) && {
  std::byte* data = data_.get();
  nb::capsule owner(data, [](void* pointer) noexcept {
    delete[] static_cast<std::byte*>(pointer);
  });
  static_cast<void>(data_.release());  // Now owned by `owner`.
  return OutputArray(data, shape.size(), shape.data(), owner, strides.data(),
                     ToDlpack(dtype));
}

nb::handle Require(const nb::dict& meta, const char* key) {
  if (!meta.contains(key)) {
    ThrowValueError(std::string("MISSING KEY \"") + key + "\". ABORT.");
  }
  return meta[key];
}

std::int64_t RequireInt(const nb::dict& meta, const char* key) {
  nb::handle value = Require(meta, key);
  std::int64_t integer = 0;
  if (nb::isinstance<nb::float_>(value) || !nb::try_cast(value, integer)) {
    ThrowTypeError(std::string("WRONG TYPE FOR KEY \"") + key + "\". ABORT.");
  }
  return integer;
}

double RequireDouble(const nb::dict& meta, const char* key) {
  nb::handle value = Require(meta, key);
  double number = 0.0;
  if (nb::isinstance<nb::str>(value) || !nb::try_cast(value, number)) {
    ThrowTypeError(std::string("WRONG TYPE FOR KEY \"") + key + "\". ABORT.");
  }
  return number;
}

std::string RequireString(const nb::dict& meta, const char* key) {
  nb::handle value = Require(meta, key);
  if (!nb::isinstance<nb::str>(value)) {
    ThrowTypeError(std::string("WRONG TYPE FOR KEY \"") + key + "\". ABORT.");
  }
  return nb::cast<std::string>(value);
}

nb::dict RequireDict(const nb::dict& meta, const char* key) {
  nb::handle value = Require(meta, key);
  if (!nb::isinstance<nb::dict>(value)) {
    ThrowTypeError(std::string("WRONG TYPE FOR KEY \"") + key + "\". ABORT.");
  }
  return nb::borrow<nb::dict>(value);
}

std::string GetString(const nb::dict& meta, const char* key,
                      const char* fallback) {
  if (!meta.contains(key)) return fallback;
  nb::handle value = meta[key];
  if (!nb::isinstance<nb::str>(value)) {
    ThrowTypeError(std::string("WRONG TYPE FOR KEY \"") + key + "\". ABORT.");
  }
  return nb::cast<std::string>(value);
}

}  // namespace priwo::bindings
