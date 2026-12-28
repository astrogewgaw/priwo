// Copyright 2026 The priwo Authors

#include "priwo/bindings/convert.hpp"

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/vector.h>

#include <array>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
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
    case StatusCode::kUnimplemented:
      Raise(PyExc_NotImplementedError, status.message());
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
    : data_(new std::byte[nbytes > 0 ? nbytes : 1]), size_(nbytes) {}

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

namespace {

nb::object Numpy() { return nb::module_::import_("numpy"); }

template <typename Array>
Array CastArray(nb::handle array, const char* what) {
  Array out;
  if (!nb::try_cast(array, out, /*convert=*/false)) {
    ThrowTypeError(std::string(what) + " OF WRONG TYPE. ABORT.");
  }
  return out;
}

}  // namespace

InputArray ToInputArray(nb::handle data, const char* what) {
  nb::object array = Numpy().attr("asarray")(data);
  nb::object dtype = array.attr("dtype");
  if (!nb::cast<bool>(dtype.attr("isnative"))) {
    array = array.attr("astype")(dtype.attr("newbyteorder")("="));
  }
  return CastArray<InputArray>(array, what);
}

DoubleArray ToDoubleArray(nb::handle data, const char* what) {
  nb::object array =
      Numpy().attr("ascontiguousarray")(data, "float64").attr("ravel")();
  return CastArray<DoubleArray>(array, what);
}

InputArray ToTypedArray(nb::handle data, const char* dtype, const char* what) {
  nb::object array = Numpy().attr("ascontiguousarray")(data, dtype);
  return CastArray<InputArray>(array, what);
}

nb::dict RecordToDict(const Record& record) {
  nb::dict out;
  for (const auto& [key, value] : record.fields()) {
    const char* name = key.c_str();
    std::visit(
        [&](const auto& item) {
          using T = std::decay_t<decltype(item)>;
          if constexpr (std::is_same_v<T, std::monostate>) {
            out[name] = nb::none();
          } else if constexpr (std::is_same_v<T, NumberMap>) {
            nb::dict nested;
            for (const auto& [inner, number] : item) {
              nested[inner.c_str()] = number;
            }
            out[name] = nested;
          } else if constexpr (std::is_same_v<T, std::vector<NumberMap>>) {
            nb::list rows;
            for (const NumberMap& row : item) {
              nb::dict nested;
              for (const auto& [inner, number] : row) {
                nested[inner.c_str()] = number;
              }
              rows.append(nested);
            }
            out[name] = rows;
          } else if constexpr (std::is_same_v<T, std::vector<bool>>) {
            nb::list flags;
            for (bool flag : item) flags.append(flag);
            out[name] = flags;
          } else {
            out[name] = item;
          }
        },
        value);
  }
  return out;
}

namespace {

// Turns NumPy scalars and arrays into Python numbers and lists.
nb::object ToPlain(nb::handle value) {
  if (nb::hasattr(value, "tolist")) return value.attr("tolist")();
  return nb::borrow(value);
}

[[noreturn]] void ThrowWrongType(const std::string& key) {
  ThrowTypeError("WRONG TYPE FOR KEY \"" + key + "\". ABORT.");
}

NumberMap ToNumberMap(const nb::dict& dict, const std::string& key) {
  NumberMap out;
  for (auto [inner, item] : dict) {
    const nb::object number = ToPlain(item);
    if (!nb::isinstance<nb::str>(inner) ||
        !(nb::isinstance<nb::int_>(number) ||
          nb::isinstance<nb::float_>(number))) {
      ThrowWrongType(key);
    }
    out.emplace_back(nb::cast<std::string>(inner), nb::cast<double>(number));
  }
  return out;
}

RecordValue ToListValue(const nb::object& list, const std::string& key) {
  std::vector<std::string> strings;
  std::vector<bool> flags;
  std::vector<double> numbers;
  std::vector<NumberMap> maps;
  std::size_t size = 0;
  for (nb::handle element : list) {
    const nb::object item = ToPlain(element);
    ++size;
    if (nb::isinstance<nb::str>(item)) {
      strings.push_back(nb::cast<std::string>(item));
    } else if (nb::isinstance<nb::bool_>(item)) {
      flags.push_back(nb::cast<bool>(item));
    } else if (nb::isinstance<nb::dict>(item)) {
      maps.push_back(ToNumberMap(nb::borrow<nb::dict>(item), key));
    } else if (nb::isinstance<nb::int_>(item) ||
               nb::isinstance<nb::float_>(item)) {
      numbers.push_back(nb::cast<double>(item));
    } else {
      ThrowWrongType(key);
    }
  }
  // An empty list does not tell its type; only "beams" holds dicts.
  if (size == 0 && key == "beams") return maps;
  if (strings.size() == size) return strings;
  if (flags.size() == size) return flags;
  if (maps.size() == size) return maps;
  if (numbers.size() == size) return numbers;
  ThrowWrongType(key);
}

RecordValue ToRecordValue(const nb::object& value, const std::string& key) {
  if (value.is_none()) return std::monostate();
  // A bool is an int in Python, so it comes first.
  if (nb::isinstance<nb::bool_>(value)) return nb::cast<bool>(value);
  if (nb::isinstance<nb::int_>(value)) {
    std::int64_t integer = 0;
    if (!nb::try_cast(value, integer)) ThrowWrongType(key);
    return integer;
  }
  if (nb::isinstance<nb::float_>(value)) return nb::cast<double>(value);
  if (nb::isinstance<nb::str>(value)) return nb::cast<std::string>(value);
  if (nb::isinstance<nb::dict>(value)) {
    return ToNumberMap(nb::borrow<nb::dict>(value), key);
  }
  if (nb::isinstance<nb::list>(value) || nb::isinstance<nb::tuple>(value)) {
    return ToListValue(value, key);
  }
  ThrowWrongType(key);
}

}  // namespace

Record DictToRecord(const nb::dict& meta, bool (*wanted)(std::string_view)) {
  Record out;
  for (auto [name, value] : meta) {
    if (!nb::isinstance<nb::str>(name)) continue;
    const auto key = nb::cast<std::string>(name);
    if (wanted(key)) out.Set(key, ToRecordValue(ToPlain(value), key));
  }
  return out;
}

nb::object OrNone(const std::optional<double>& value) {
  if (!value.has_value()) return nb::none();
  return nb::float_(*value);
}

std::optional<double> OptionalDouble(const nb::dict& meta, const char* key) {
  if (!meta.contains(key) || meta[key].is_none()) return std::nullopt;
  return RequireDouble(meta, key);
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
