// Copyright 2026 The priwo Authors
//
// Converts std::string to and from str as nanobind/stl/string.h does, which it
// replaces, but keeps bytes that are not UTF-8 (such as Latin-1 names in old
// headers) with Python's "surrogateescape", so that they are written back.

#ifndef PRIWO_BINDINGS_STRING_CASTER_HPP_
#define PRIWO_BINDINGS_STRING_CASTER_HPP_

#include <nanobind/nanobind.h>

#include <cstddef>
#include <cstdint>
#include <string>

namespace nanobind::detail {

template <>
struct type_caster<std::string> {
  NB_TYPE_CASTER(std::string, const_name("str"))

  bool from_python(handle src, std::uint8_t, cleanup_list*) noexcept {
    // The macro expands to a signed bitwise operation.
    // NOLINTNEXTLINE(bugprone-signed-bitwise)
    if (!PyUnicode_Check(src.ptr())) return false;
    PyObject* bytes =
        PyUnicode_AsEncodedString(src.ptr(), "utf-8", "surrogateescape");
    if (bytes == nullptr) {
      PyErr_Clear();
      return false;
    }
    value.assign(PyBytes_AsString(bytes),
                 static_cast<std::size_t>(PyBytes_Size(bytes)));
    Py_DECREF(bytes);
    return true;
  }

  static handle from_cpp(const std::string& value, rv_policy,
                         cleanup_list*) noexcept {
    return PyUnicode_DecodeUTF8(
        value.data(), static_cast<Py_ssize_t>(value.size()), "surrogateescape");
  }
};

}  // namespace nanobind::detail

#endif  // PRIWO_BINDINGS_STRING_CASTER_HPP_
