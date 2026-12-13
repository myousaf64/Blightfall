#include "check.hpp"
#include "core/json.hpp"

#include <functional>
#include <string>
#include <vector>

// The heap copy has the exact size, so ASan finds a read after the end.
static Json parse(const std::string& text) {
    const std::vector<char> bytes(text.begin(), text.end());
    return parse_json({bytes.data(), bytes.size()});
}

// Returns the error text, or "" if there is no error.
static std::string error_of(const std::function<void()>& action) {
    try {
        action();
    } catch (const JsonError& error) {
        return error.what();
    }
    return "";
}

static void rejects(const std::function<void()>& action, const std::string& expected) {
    const std::string actual = error_of(action);
    std::printf("expected: %s\nactual:   %s\n", expected.c_str(), actual.c_str());
    CHECK(actual == expected);
}

int main() {
    CHECK(parse("null").is_null() && !parse("false").is_null());
    CHECK(parse(" \t\r\ntrue ").as_bool() && !parse("false").as_bool());
    CHECK(parse("\"\"").as_string().empty() && parse("\"\x7F\"").as_string() == "\x7F");
    CHECK(parse(R"("\"\\\/\b\f\n\r\t")").as_string() == "\"\\/\b\f\n\r\t");
    CHECK(parse("[ ]").as_array().empty() && parse("{ }").as_object().empty());
    // The same key in two different objects is not a duplicate.
    const std::string document = R"({"z": ["a\n", null], "a": {"a": true}, "": false})";
    const Json root = parse(document);
    const Json::Object& members = root.as_object();
    CHECK(members.size() == 3 && members[0].second.as_array().size() == 2);
    CHECK(members[0].first == "z" && members[1].first == "a" && members[2].first.empty());
    CHECK(members[0].second.as_array()[0].as_string() == "a\n");
    CHECK(root.find("a")->find("a")->as_bool() && root.find("b") == nullptr);
    for (std::size_t size = 0; size < document.size(); ++size) {
        CHECK(!error_of([&] { parse(document.substr(0, size)); }).empty());
    }

    const Json list = parse("[null,\n true, \"s\", [], {}]");
    const Json::Array& items = list.as_array();
    CHECK(items[1].line == 2 && items[1].column == 2);
    rejects([&] { items[0].as_bool(); }, "line 1, column 2: expected a boolean, got null");
    rejects([&] { items[1].as_number(); }, "line 2, column 2: expected a number, got a boolean");
    rejects([&] { items[3].as_string(); }, "line 2, column 13: expected a string, got an array");
    rejects([&] { items[4].as_array(); }, "line 2, column 17: expected an array, got an object");
    rejects([&] { items[2].find("a"); }, "line 2, column 8: expected an object, got a string");

    const std::string brackets(64, '[');
    const std::string spaces((std::size_t{1} << 20) - 4, ' ');
    CHECK(parse(brackets + std::string(64, ']')).as_array().size() == 1);
    CHECK(parse("true" + spaces).as_bool());

    const struct { std::string text; const char* error; } cases[] = {
        {"", "line 1, column 1: unexpected end of input"},
        {" \n ", "line 2, column 2: unexpected end of input"},
        {"nul", "line 1, column 1: expected a value"},
        {"True", "line 1, column 1: expected a value"},
        {"NaN", "line 1, column 1: expected a value"},
        {"Infinity", "line 1, column 1: expected a value"},
        {"'a'", "line 1, column 1: expected a value"},
        {"// a\ntrue", "line 1, column 1: expected a value"},
        {"\xEF\xBB\xBF{}", "line 1, column 1: expected a value"},
        {"{}\n x", "line 2, column 2: text after the root value"},
        {"[true,]", "line 1, column 7: expected a value"},
        {"[true null]", "line 1, column 7: expected ',' or ']'"},
        {"{\"a\": null,\r\n}", "line 2, column 1: expected a string key"},
        {"{\"a\" null}", "line 1, column 6: expected ':'"},
        {"{\"a\": null \"b\"}", "line 1, column 12: expected ',' or '}'"},
        {"{\n  \"a\": null,\n  \"a\": true}", "line 3, column 3: duplicate key"},
        {R"("\x")", "line 1, column 3: invalid escape"},
        {"\"\\" "u0041\"", "line 1, column 3: \\u escapes are not supported"},
        {"\"a\n\"", "line 1, column 3: control character in a string"},
        {"\"\x1F\"", "line 1, column 2: control character in a string"},
        {{'"', '\0', '"'}, "line 1, column 2: control character in a string"},
        {"\"\x80\"", "line 1, column 2: only ASCII characters are supported"},
        {"\"\xC3\xA9\"", "line 1, column 2: only ASCII characters are supported"},
        {"\"\xFF\"", "line 1, column 2: only ASCII characters are supported"},
        {brackets + "[", "line 1, column 65: nesting is deeper than 64 levels"},
        {brackets + "{", "line 1, column 65: nesting is deeper than 64 levels"},
        {"true " + spaces, "line 1, column 1: the input is larger than 1 MiB"},
    };
    for (const auto& item : cases) {
        rejects([&] { parse(item.text); }, item.error);
    }
}
