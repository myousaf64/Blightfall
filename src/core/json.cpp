#include "core/json.hpp"

#include <set>

void Json::fail_type(const char* expected) const {
    static constexpr const char* kNames[] = {"null",     "a boolean", "a number",
                                             "a string", "an array",  "an object"};
    throw JsonError(line, column,
                    std::string("expected ") + expected + ", got " + kNames[data.index()]);
}

const Json* Json::find(std::string_view key) const {
    for (const auto& member : as_object()) {
        if (member.first == key) {
            return &member.second;
        }
    }
    return nullptr;
}

namespace {

struct Parser {
    std::string_view text;
    std::size_t pos = 0;
    std::size_t line = 1;
    std::size_t line_start = 0;

    Json parse_root() {
        require(text.size() <= std::size_t{1} << 20, "the input is larger than 1 MiB");
        Json root = parse_value(0);
        skip_space();
        require(pos == text.size(), "text after the root value");
        return root;
    }

    std::size_t column() const { return pos - line_start + 1; }

    void require(bool ok, const char* message) const {
        if (!ok) {
            throw JsonError(line, column(),
                            pos == text.size() ? "unexpected end of input" : message);
        }
    }

    // Returns 0 at the end. No caller accepts a 0 byte.
    char peek() const { return pos < text.size() ? text[pos] : '\0'; }

    // A newline is valid only here, so only this function counts lines.
    void skip_space() {
        for (char c = peek(); c == ' ' || c == '\t' || c == '\r' || c == '\n'; c = peek()) {
            ++pos;
            if (c == '\n') {
                ++line;
                line_start = pos;
            }
        }
    }

    bool accept(std::string_view word) {
        skip_space();
        const bool found = text.substr(pos, word.size()) == word;
        pos += found ? word.size() : 0;
        return found;
    }

    Json parse_value(int depth) {
        skip_space();
        // The braces evaluate from left to right, so the position is the start of the value.
        return Json{line, column(), parse_data(depth)};
    }

    Json::Data parse_data(int depth) {
        const char c = peek();
        require(depth < 64 || (c != '[' && c != '{'), "nesting is deeper than 64 levels");
        switch (c) {
            case '[': return parse_array(depth + 1);
            case '{': return parse_object(depth + 1);
            case '"': return parse_string();
        }
        const bool is_true = accept("true");
        if (is_true || accept("false")) {
            return is_true;
        }
        require(accept("null"), "expected a value");
        return nullptr;
    }

    Json::Array parse_array(int depth) {
        Json::Array items;
        ++pos;
        if (!accept("]")) {
            do {
                items.push_back(parse_value(depth));
            } while (accept(","));
            require(accept("]"), "expected ',' or ']'");
        }
        return items;
    }

    Json::Object parse_object(int depth) {
        Json::Object members;
        std::set<std::string> keys;  // A linear search is too slow for a large object.
        ++pos;
        if (!accept("}")) {
            do {
                skip_space();
                require(peek() == '"', "expected a string key");
                const std::size_t start = pos;
                std::string key = parse_string();
                pos = keys.insert(key).second ? pos : start;
                require(pos != start, "duplicate key");
                require(accept(":"), "expected ':'");
                members.emplace_back(std::move(key), parse_value(depth));
            } while (accept(","));
            require(accept("}"), "expected ',' or '}'");
        }
        return members;
    }

    std::string parse_string() {
        std::string out;
        for (++pos; peek() != '"'; ++pos) {
            const unsigned char byte = static_cast<unsigned char>(peek());
            require(byte >= 0x20, "control character in a string");
            require(byte <= 0x7F, "only ASCII characters are supported");
            out += byte == '\\' ? parse_escape() : peek();
        }
        ++pos;
        return out;
    }

    // Stops at the last character of the escape.
    char parse_escape() {
        ++pos;
        const std::size_t index = std::string_view("\"\\/bfnrt").find(peek());
        require(peek() != 'u', "\\u escapes are not supported");
        require(index != std::string_view::npos, "invalid escape");
        return "\"\\/\b\f\n\r\t"[index];
    }
};

}  // namespace

Json parse_json(std::string_view text) { return Parser{text}.parse_root(); }
