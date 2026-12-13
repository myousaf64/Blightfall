#include "check.hpp"
#include "core/json.hpp"

#include <clocale>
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

static void test_numbers() {
    // This locale has a decimal comma. The call has no effect if the locale is not installed.
    std::setlocale(LC_ALL, "en_DK.utf8");
    const struct { const char* text; double value; } valid[] = {
        {"0", 0.0},
        {"7", 7.0},
        {"-12.5", -12.5},
        {"0.1", 0x1.999999999999ap-4},
        {"10.050", 10.05},
        {"1e3", 1000.0},
        {"1E+3", 1000.0},
        {"25e-2", 0.25},
        {"0e0", 0.0},
        {"1e00", 1.0},
        {"9007199254740993", 9007199254740992.0},
        {"1.7976931348623157e308", 0x1.fffffffffffffp+1023},
        {"2.2250738585072014e-308", 0x1p-1022},
        {"5e-324", 0x1p-1074},
    };
    for (const auto& item : valid) {
        std::printf("number: %s\n", item.text);
        CHECK(parse(item.text).as_number() == item.value);
    }
    CHECK(1.0 / parse("-0").as_number() < 0.0);
    const Json list = parse("[1,-2 ,3.5\n]");
    CHECK(list.as_array().size() == 3 && list.as_array()[2].as_number() == 3.5);
    rejects([&] { list.as_array()[1].as_bool(); },
            "line 1, column 4: expected a boolean, got a number");

    const struct { const char* text; const char* error; } invalid[] = {
        {"01", "line 1, column 2: a number cannot have a leading zero"},
        {"-00", "line 1, column 3: a number cannot have a leading zero"},
        {"+1", "line 1, column 1: expected a value"},
        {".5", "line 1, column 1: expected a value"},
        {"-", "line 1, column 2: unexpected end of input"},
        {"1.", "line 1, column 3: unexpected end of input"},
        {"1e+", "line 1, column 4: unexpected end of input"},
        {"-.5", "line 1, column 2: expected a digit"},
        {"- 1", "line 1, column 2: expected a digit"},
        {"-Infinity", "line 1, column 2: expected a digit"},
        {"-nan", "line 1, column 2: expected a digit"},
        {"[1.]", "line 1, column 4: expected a digit"},
        {"1.e5", "line 1, column 3: expected a digit"},
        {"[1e]", "line 1, column 4: expected a digit"},
        {"0x10", "line 1, column 2: text after the root value"},
        {"1,5", "line 1, column 2: text after the root value"},
        {"1.5.2", "line 1, column 4: text after the root value"},
        {"1e5.5", "line 1, column 4: text after the root value"},
        {"1e309", "line 1, column 1: the number is out of range"},
        {"[0,\n -1e309]", "line 2, column 2: the number is out of range"},
        {"1e-400", "line 1, column 1: the number is out of range"},
    };
    for (const auto& item : invalid) {
        rejects([&] { parse(item.text); }, item.error);
    }
}

int main() {
    test_numbers();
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
