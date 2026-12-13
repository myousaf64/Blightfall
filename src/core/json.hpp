#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

// The line and the column start at 1. The column counts bytes.
struct JsonError : std::runtime_error {
    JsonError(std::size_t line, std::size_t column, const std::string& message)
        : std::runtime_error("line " + std::to_string(line) + ", column " +
                             std::to_string(column) + ": " + message) {}
};

struct Json {
    using Array = std::vector<Json>;
    using Object = std::vector<std::pair<std::string, Json>>;  // Keeps the file order.
    using Data = std::variant<std::nullptr_t, bool, double, std::string, Array, Object>;

    // The position of the first byte of the value.
    std::size_t line;
    std::size_t column;
    Data data;

    bool is_null() const { return std::holds_alternative<std::nullptr_t>(data); }
    // These functions throw JsonError if the value has a different type.
    bool as_bool() const { return get<bool>("a boolean"); }
    double as_number() const { return get<double>("a number"); }
    const std::string& as_string() const { return get<std::string>("a string"); }
    const Array& as_array() const { return get<Array>("an array"); }
    const Object& as_object() const { return get<Object>("an object"); }
    // Returns nullptr if the object does not have the key.
    const Json* find(std::string_view key) const;

private:
    template <typename T>
    const T& get(const char* expected) const {
        if (const T* value = std::get_if<T>(&data)) {
            return *value;
        }
        fail_type(expected);
    }
    [[noreturn]] void fail_type(const char* expected) const;
};

// Reads a strict subset of RFC 8259. Throws JsonError for bad input and also for:
// numbers out of the range of double, \u escapes, bytes above 0x7F, duplicate keys,
// more than 64 nested levels, and more than 1 MiB.
Json parse_json(std::string_view text);
