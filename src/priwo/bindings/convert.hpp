// Copyright 2026 The priwo Authors
//
// Shared helpers for the nanobind layer: Status -> Python exception, numpy
// arrays <-> priwo::ArrayView, and new numpy arrays that own their memory.
//
// This directory is the only place where C++ exceptions are used: nanobind
// reports Python errors by throwing.

#ifndef PRIWO_BINDINGS_CONVERT_HPP_
#define PRIWO_BINDINGS_CONVERT_HPP_

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "priwo/base/array.hpp"
#include "priwo/base/record.hpp"
#include "priwo/base/status.hpp"
#include "priwo/bindings/string_caster.hpp"

namespace priwo::bindings {

// The numpy array type accepted by writers.
using InputArray = nanobind::ndarray<nanobind::ro, nanobind::device::cpu>;
// The numpy array type returned by readers.
using OutputArray = nanobind::ndarray<nanobind::numpy>;
// A contiguous float64 array.
using DoubleArray =
    nanobind::ndarray<const double, nanobind::c_contig, nanobind::device::cpu>;

// Converts any array-like to a numpy array in native byte order. Raises
// TypeError naming `what` if it is not array-like.
InputArray ToInputArray(nanobind::handle data, const char* what);

// Converts any array-like to a flat, contiguous float64 array.
DoubleArray ToDoubleArray(nanobind::handle data, const char* what);

// Converts any array-like to a contiguous array of numpy dtype `dtype`.
InputArray ToTypedArray(nanobind::handle data, const char* dtype,
                        const char* what);

// Converts a Record to a dict, keeping its order.
nanobind::dict RecordToDict(const Record& record);

// Converts the entries of `meta` whose key satisfies `wanted` to a Record.
// NumPy scalars and arrays are treated as Python numbers and lists. Raises
// TypeError, naming the key, for a value that no Record can hold.
Record DictToRecord(const nanobind::dict& meta,
                    bool (*wanted)(std::string_view));

// Raises the Python exception that matches `status`, if it is not OK.
void ThrowIfError(const Status& status);

template <typename T>
T ValueOrThrow(StatusOr<T> result) {
  ThrowIfError(result.status());
  return std::move(result).value();
}

// Raises TypeError / ValueError with `message`.
[[noreturn]] void ThrowTypeError(const std::string& message);
[[noreturn]] void ThrowValueError(const std::string& message);

// Describes a numpy array as an ArrayView. Raises TypeError for a dtype that
// no format supports.
ArrayView ToArrayView(const InputArray& array);

// An uninitialised buffer that a numpy array can take ownership of.
class OwnedBuffer {
 public:
  explicit OwnedBuffer(std::size_t nbytes);
  std::span<std::byte> bytes() { return {data_.get(), size_}; }
  // Wraps the buffer in a numpy array with the given shape and strides (in
  // elements). The array owns the memory afterwards.
  OutputArray Release(DType dtype, std::vector<std::size_t> shape,
                      std::vector<std::int64_t> strides) &&;

 private:
  std::unique_ptr<std::byte[]> data_;  // NOLINT(modernize-avoid-c-arrays)
  std::size_t size_;
};

// Typed access to required dict entries. A missing key raises ValueError
// and a value of the wrong type raises TypeError, both naming the key.
nanobind::handle Require(const nanobind::dict& meta, const char* key);
std::int64_t RequireInt(const nanobind::dict& meta, const char* key);
double RequireDouble(const nanobind::dict& meta, const char* key);
std::string RequireString(const nanobind::dict& meta, const char* key);
nanobind::dict RequireDict(const nanobind::dict& meta, const char* key);

// An optional number: None in Python, or a missing key, is no value.
nanobind::object OrNone(const std::optional<double>& value);
std::optional<double> OptionalDouble(const nanobind::dict& meta,
                                     const char* key);

// Calls `read`, which must not touch Python, while other threads may run.
template <typename Function>
void ReadWithoutGil(const Function& read) {
  Status status;
  {
    const nanobind::gil_scoped_release release;
    status = read();
  }
  ThrowIfError(status);
}

// Reads `meta[key]` as a string, or returns `fallback` if it is missing.
std::string GetString(const nanobind::dict& meta, const char* key,
                      const char* fallback);

}  // namespace priwo::bindings

#endif  // PRIWO_BINDINGS_CONVERT_HPP_
