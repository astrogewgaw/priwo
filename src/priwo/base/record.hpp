// Copyright 2026 The priwo Authors
//
// An ordered set of named values of mixed types, for text headers whose
// fields map directly to a Python dict (GMRT, SPOTLIGHT).

#ifndef PRIWO_BASE_RECORD_HPP_
#define PRIWO_BASE_RECORD_HPP_

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace priwo {

// A (name, number) list, returned to Python as a nested dict.
using NumberMap = std::vector<std::pair<std::string, double>>;

// `std::monostate` is Python's None.
using RecordValue =
    std::variant<std::monostate, bool, std::int64_t, double, std::string,
                 std::vector<std::string>, std::vector<bool>,
                 std::vector<double>, NumberMap, std::vector<NumberMap>>;

class Record {
 public:
  using Field = std::pair<std::string, RecordValue>;

  // Sets `key`, keeping its position if it already exists.
  void Set(std::string_view key, RecordValue value) {
    for (Field& field : fields_) {
      if (field.first == key) {
        field.second = std::move(value);
        return;
      }
    }
    fields_.emplace_back(std::string(key), std::move(value));
  }

  const RecordValue* Find(std::string_view key) const {
    for (const Field& field : fields_) {
      if (field.first == key) return &field.second;
    }
    return nullptr;
  }

  template <typename T>
  const T* Get(std::string_view key) const {
    const RecordValue* value = Find(key);
    return value == nullptr ? nullptr : std::get_if<T>(value);
  }

  const std::vector<Field>& fields() const { return fields_; }

 private:
  std::vector<Field> fields_;
};

}  // namespace priwo

#endif  // PRIWO_BASE_RECORD_HPP_
