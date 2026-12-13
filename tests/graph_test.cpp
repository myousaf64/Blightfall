#include "check.hpp"
#include "graph/graph.hpp"

#include <stdexcept>

namespace {

std::vector<std::uint64_t> seeds;
std::vector<std::weak_ptr<const Image>> seen;
std::vector<std::string> lives;  // For each "add" run: 'L' = a seen input is live, '.' = released.

Image fill(const std::vector<ImagePtr>&, const Json& params, std::uint64_t seed, int size) {
    seeds.push_back(seed);
    const Json* value = params.find("value");
    Image out(size, 1);
    out.at(size - 1, size - 1, 0) = value ? static_cast<float>(value->as_number()) : 1.0f;
    return out;
}

Image add(const std::vector<ImagePtr>& inputs, const Json&, std::uint64_t, int size) {
    seen.insert(seen.end(), inputs.begin(), inputs.end());
    lives.emplace_back();
    for (const auto& image : seen) {
        lives.back() += image.expired() ? '.' : 'L';
    }
    Image out(size, 1);
    for (const ImagePtr& input : inputs) {
        out.at(size - 1, size - 1, 0) += input->at(size - 1, size - 1, 0);
    }
    return out;
}

Image fail(const std::vector<ImagePtr>&, const Json& params, std::uint64_t, int) {
    if (const Json* list = params.find("list")) {
        list->as_array().at(0).as_number();
    }
    throw std::invalid_argument("bad value");
}

Image grow(const std::vector<ImagePtr>&, const Json&, std::uint64_t, int size) {
    return Image(size + 1, 1);
}

const std::vector<Operator> kOperators = {
    {"fill", 0, 0, {{"value", ParamType::number}, {"tile", ParamType::boolean}}, fill},
    {"add", 1, 2, {}, add},
    {"fail", 0, 0, {{"mode", ParamType::string}, {"list", ParamType::array}}, fail},
    {"grow", 0, 0, {}, grow},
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

std::string run_error(const std::string& node) {
    const Recipe recipe = read_recipe(second_node(node), kOperators);
    try {
        evaluate(recipe, 0, 4);
    } catch (const std::runtime_error& error) {
        return error.what();
    }
    return "no error";
}

void test_run_errors() {
    CHECK(run_error(R"({"id":"b","op":"fail"})") ==
          "line 2, column 1: bad value (node \"b\")");
    CHECK(run_error(R"({"id":"b","op":"fail","params":{"list":[true]}})") ==
          "line 2, column 41: expected a number, got a boolean (node \"b\")");
    CHECK(run_error(R"({"id":"b","op":"grow"})") ==
          "line 2, column 1: \"grow\" returned an image of size 5, expected 4 (node \"b\")");
    const Recipe recipe = read_recipe(second_node(R"({"id":"b","op":"fill"})"), kOperators);
    for (const int size : {0, Image::kMaxSize + 1}) {
        bool thrown = false;
        try {
            evaluate(recipe, 0, size);
        } catch (const std::invalid_argument&) {
            thrown = true;
        }
        CHECK(thrown);
    }
}

void test_evaluate() {
    const Recipe recipe = read_recipe(R"({"nodes":[
        {"id":"a","op":"fill","params":{"value":0.25}},
        {"id":"b","op":"add","in":["a"]},
        {"id":"c","op":"add","in":["a","b"]},
        {"id":"d","op":"add","in":["c"]}],
        "outputs":{"albedo":"d","height":"b","copy":"b"}})", kOperators);
    for (const int size : {1, 4}) {
        seen.clear();
        lives.clear();
        const auto images = evaluate(recipe, 0, size);
        CHECK(images.size() == 3);
        CHECK(images.at("albedo")->size() == size);
        CHECK(images.at("albedo")->at(size - 1, size - 1, 0) == 0.5f);
        CHECK(images.at("height")->at(size - 1, size - 1, 0) == 0.25f);
        CHECK(images.at("copy") == images.at("height"));
        // The inputs in order: a, then a and b, then c. Node d runs after the release of a.
        CHECK(lives == std::vector<std::string>{"L", "LLL", "..LL"});
        CHECK(seen[3].expired());
    }
}

void test_seeds() {
    // The expected values come from a separate Python version of the hash.
    CHECK(node_seed(0, "a") == 0x02c0bdbf481420f8u);
    CHECK(node_seed(0, "b") == 0x3e35b21bfb9b6405u);
    CHECK(node_seed(7, "a") == 0x0c556c997d01e47bu);
    seeds.clear();
    evaluate(read_recipe(second_node(R"({"id":"b","op":"fill"})"), kOperators), 7, 1);
    CHECK(seeds == std::vector<std::uint64_t>{node_seed(7, "a"), node_seed(7, "b")});
}

}  // namespace

int main() {
    test_errors();
    test_recipe();
    test_run_errors();
    test_evaluate();
    test_seeds();
}
