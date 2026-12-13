#include "check.hpp"
#include "graph/graph.hpp"

#include <stdexcept>

namespace {

const std::vector<Operator> kOperators = {
    {"fill", 0, 0, {{"value", ParamType::number}, {"tile", ParamType::boolean}}, nullptr},
    {"add", 1, 2, {}, nullptr},
    {"fail", 0, 0, {{"mode", ParamType::string}, {"list", ParamType::array}}, nullptr},
};

std::string error_of(const std::string& recipe) {
    try {
        read_recipe(recipe, kOperators);
    } catch (const std::runtime_error& error) {
        return error.what();
    }
    return "no error";
}

// Puts the text on line 2, after a valid first node.
std::string second_node(const std::string& node) {
    return "{\"outputs\":{\"o\":\"a\"},\"nodes\":[{\"id\":\"a\",\"op\":\"fill\"},\n" + node + "]}";
}

std::string with_outputs(const std::string& outputs) {
    return "{\"nodes\":[{\"id\":\"a\",\"op\":\"fill\"}],\n\"outputs\":" + outputs + "}";
}

void test_errors() {
    const std::string long_name(65, 'x');
    std::string many = R"({"id":"n","op":"fill"})";
    for (int i = 0; i < 256; ++i) {
        many += R"(,{"id":"n","op":"fill"})";
    }
    std::string outputs = R"("n":"a")";
    for (int i = 0; i < 15; ++i) {
        outputs += ",\"n" + std::to_string(i) + "\":\"a\"";
    }
    const std::string bad_name = "a name must have 1 to 64 letters, digits, '_' or '-'";
    const struct {
        std::string recipe;
        std::string error;
    } cases[] = {
        {"{", "line 1, column 2: unexpected end of input"},
        {"[]", "line 1, column 1: expected an object, got an array"},
        {"{}", "line 1, column 1: missing key \"nodes\""},
        {R"({"nodes":[],"outputs":{}})", "line 1, column 10: a recipe must have 1 to 256 nodes"},
        {"{\"nodes\":[" + many + "]}", "line 1, column 10: a recipe must have 1 to 256 nodes"},
        {R"({"nodes":[],"x":1})", "line 1, column 17: unknown key \"x\""},
        {second_node("7"), "line 2, column 1: expected an object, got a number"},
        {second_node(R"({"op":"fill"})"), "line 2, column 1: missing key \"id\""},
        {second_node(R"({"id":"../b","op":"fill"})"), "line 2, column 7: " + bad_name},
        {second_node(R"({"id":"a","op":"fill"})"), "line 2, column 7: duplicate id (node \"a\")"},
        {second_node(R"({"id":"b"})"), "line 2, column 1: missing key \"op\" (node \"b\")"},
        {second_node(R"({"id":"b","op":"fill","x":1})"),
         "line 2, column 27: unknown key \"x\" (node \"b\")"},
        {second_node(R"({"id":"b","op":"nope"})"),
         "line 2, column 16: unknown operator \"nope\" (node \"b\")"},
        {second_node(R"({"id":"b","op":"fill","in":"a"})"),
         "line 2, column 28: expected an array, got a string (node \"b\")"},
        {second_node(R"({"id":"b","op":"add"})"),
         "line 2, column 1: \"add\" needs 1 to 2 inputs, got 0 (node \"b\")"},
        {second_node(R"({"id":"b","op":"add","in":["a","a","a"]})"),
         "line 2, column 1: \"add\" needs 1 to 2 inputs, got 3 (node \"b\")"},
        {second_node(R"({"id":"b","op":"add","in":["b"]})"),
         "line 2, column 28: no earlier node has the id \"b\" (node \"b\")"},
        {second_node(R"({"id":"b","op":"fill","params":[]})"),
         "line 2, column 32: expected an object, got an array (node \"b\")"},
        {second_node(R"({"id":"b","op":"fill","params":{"x":1}})"),
         "line 2, column 37: unknown parameter \"x\" (node \"b\")"},
        {second_node(R"({"id":"b","op":"fill","params":{"value":"1"}})"),
         "line 2, column 41: expected a number, got a string (node \"b\")"},
        {second_node(R"({"id":"b","op":"fill","params":{"tile":1}})"),
         "line 2, column 40: expected a boolean, got a number (node \"b\")"},
        {second_node(R"({"id":"b","op":"fail","params":{"mode":1}})"),
         "line 2, column 40: expected a string, got a number (node \"b\")"},
        {second_node(R"({"id":"b","op":"fail","params":{"list":1}})"),
         "line 2, column 40: expected an array, got a number (node \"b\")"},
        {with_outputs("{}"), "line 2, column 11: a recipe must have 1 to 16 outputs"},
        {with_outputs("{" + outputs + R"(,"o":"a"})"),
         "line 2, column 11: a recipe must have 1 to 16 outputs"},
        {with_outputs(R"({"o":"z"})"), "line 2, column 16: output \"o\" names an unknown node"},
        {with_outputs(R"({"":"a"})"), "line 2, column 15: " + bad_name},
        {with_outputs(R"({"a/b":"a"})"), "line 2, column 18: " + bad_name},
        {with_outputs("{\"" + long_name + "\":\"a\"}"), "line 2, column 80: " + bad_name},
    };
    for (const auto& test : cases) {
        const std::string error = error_of(test.recipe);
        if (error != test.error) {
            std::fprintf(stderr, "recipe: %.200s\nexpected: %s\ngot:      %s\n",
                         test.recipe.c_str(), test.error.c_str(), error.c_str());
        }
        CHECK(error == test.error);
    }
    CHECK(error_of(std::string(65, '[')).find("line 1, column 65: ") == 0);
    CHECK(error_of(with_outputs("{" + outputs + "}")) == "no error");
}

void test_recipe() {
    // The recipe stays valid after the text and the operator table are gone.
    const Recipe recipe = read_recipe(std::string(R"({"nodes":[
{"id":"a","op":"fill","in":[],"params":{"value":0.25}},
 {"id":"b","op":"add","in":["a"]},
{"id":"c","op":"add","in":["b","a"]}],
"outputs":{"albedo":"c","copy_2":"c","height-1":"a"}})"),
                                      std::vector<Operator>(kOperators));
    CHECK(recipe.steps.size() == 3);
    CHECK(recipe.steps[0].id == "a" && recipe.steps[0].op.name == "fill");
    CHECK(recipe.steps[0].inputs.empty());
    CHECK(recipe.steps[0].params.find("value")->as_number() == 0.25);
    CHECK(recipe.steps[1].line == 3 && recipe.steps[1].column == 2);
    CHECK(recipe.steps[1].params.as_object().empty());
    CHECK(recipe.steps[2].inputs == std::vector<std::size_t>{1, 0});
    CHECK(recipe.outputs ==
          std::map<std::string, std::size_t>{{"albedo", 2}, {"copy_2", 2}, {"height-1", 0}});
}

}  // namespace

int main() {
    test_errors();
    test_recipe();
}
