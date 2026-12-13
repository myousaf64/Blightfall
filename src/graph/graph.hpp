#pragma once

#include "core/image.hpp"
#include "core/json.hpp"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

using ImagePtr = std::shared_ptr<const Image>;

enum class ParamType { boolean, number, string, array };

struct Param {
    std::string name;
    ParamType type;
};

struct Operator {
    std::string name;
    std::size_t min_inputs;
    std::size_t max_inputs;
    std::vector<Param> params;
    // params is a JSON object. It holds only known names with the correct types. Each one is
    // optional. The function throws std::invalid_argument or JsonError for a bad value.
    Image (*run)(const std::vector<ImagePtr>& inputs, const Json& params, std::uint64_t seed,
                 int size);
};

// A checked node. It owns copies, so it does not depend on the recipe text or the operator table.
struct Step {
    std::string id;
    std::size_t line;  // The position of the node in the recipe.
    std::size_t column;
    Operator op;
    Json params;
    std::vector<std::size_t> inputs;  // Indexes of earlier steps.
};

struct Recipe {
    std::vector<Step> steps;                     // In file order.
    std::map<std::string, std::size_t> outputs;  // From the output name to the index of a step.
};

// The operators that a recipe can use. docs/ARCHITECTURE.md lists the parameters and their ranges.
const std::vector<Operator>& operators();

// Checks the whole recipe and runs no operator. Throws std::runtime_error for a bad recipe, with
// the line, the column, and the id of the bad node.
Recipe read_recipe(std::string_view text, const std::vector<Operator>& operators);

// The seed depends only on the recipe seed and the node id, so a new node changes no other node.
std::uint64_t node_seed(std::uint64_t recipe_seed, std::string_view id);

// Runs the steps of a recipe from read_recipe in order. Returns the images by output name.
// Releases each other image after its last use. Throws std::invalid_argument for a bad size.
// Throws std::runtime_error with the position and the node id if an operator fails or returns an
// image of a different size.
std::map<std::string, ImagePtr> evaluate(const Recipe& recipe, std::uint64_t seed, int size);
