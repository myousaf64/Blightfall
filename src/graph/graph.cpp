#include "graph/graph.hpp"

#include <algorithm>
#include <initializer_list>
#include <stdexcept>
#include <utility>

namespace {

constexpr std::size_t kMaxNodes = 256;
constexpr std::size_t kMaxOutputs = 16;  // The command line writes one file for each output.

[[noreturn]] void fail(const Json& where, const std::string& message) {
    throw JsonError(where.line, where.column, message);
}

std::string quote(const std::string& text) { return "\"" + text + "\""; }

std::string node_suffix(const std::string& id) { return " (node " + quote(id) + ")"; }

void check_keys(const Json& object, std::initializer_list<std::string_view> known) {
    for (const auto& [key, value] : object.as_object()) {
        if (std::find(known.begin(), known.end(), key) == known.end()) {
            fail(value, "unknown key " + quote(key));
        }
    }
}

const Json& require_key(const Json& object, const char* key) {
    const Json* value = object.find(key);
    if (value == nullptr) {
        fail(object, "missing key " + quote(key));
    }
    return *value;
}

// Names become parts of file names, so this rule also stops path traversal.
void check_name(const Json& where, const std::string& name) {
    const bool valid = std::all_of(name.begin(), name.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
               c == '_' || c == '-';
    });
    if (!valid || name.empty() || name.size() > 64) {
        fail(where, "a name must have 1 to 64 letters, digits, '_' or '-'");
    }
}

// Returns steps.size() if no step has the id.
std::size_t find_step(const std::vector<Step>& steps, const std::string& id) {
    const auto same_id = [&](const Step& step) { return step.id == id; };
    return static_cast<std::size_t>(std::find_if(steps.begin(), steps.end(), same_id) -
                                    steps.begin());
}

void check_param(const Operator& op, const std::string& name, const Json& value) {
    const auto param = std::find_if(op.params.begin(), op.params.end(),
                                    [&](const Param& known) { return known.name == name; });
    if (param == op.params.end()) {
        fail(value, "unknown parameter " + quote(name));
    }
    const auto check = [&](bool ok, const char* expected) {
        if (!ok) {
            fail(value, quote(name) + " must be " + expected);
        }
    };
    const Json::Data& data = value.data;
    switch (param->type) {
        case ParamType::boolean: check(std::holds_alternative<bool>(data), "a boolean"); break;
        case ParamType::number: check(std::holds_alternative<double>(data), "a number"); break;
        case ParamType::string: check(std::holds_alternative<std::string>(data), "a string"); break;
        case ParamType::array: check(std::holds_alternative<Json::Array>(data), "an array"); break;
    }
}

Step read_step(const Json& node, const std::string& id, const std::vector<Step>& earlier,
               const std::vector<Operator>& operators) {
    if (find_step(earlier, id) != earlier.size()) {
        fail(require_key(node, "id"), "duplicate id");
    }
    check_keys(node, {"id", "op", "in", "params"});

    const Json& name = require_key(node, "op");
    const auto op = std::find_if(operators.begin(), operators.end(), [&](const Operator& known) {
        return known.name == name.as_string();
    });
    if (op == operators.end()) {
        fail(name, "unknown operator " + quote(name.as_string()));
    }
    Step step{id, node.line, node.column, *op, Json{node.line, node.column, Json::Object{}}, {}};

    const Json* in = node.find("in");
    const std::size_t count = in ? in->as_array().size() : 0;
    if (count < op->min_inputs || count > op->max_inputs) {
        fail(node, quote(op->name) + " needs " + std::to_string(op->min_inputs) + " to " +
                       std::to_string(op->max_inputs) + " inputs, got " + std::to_string(count));
    }
    for (std::size_t i = 0; i < count; ++i) {
        const Json& input = in->as_array()[i];
        step.inputs.push_back(find_step(earlier, input.as_string()));
        if (step.inputs.back() == earlier.size()) {
            fail(input, "no earlier node has the id " + quote(input.as_string()));
        }
    }

    if (const Json* params = node.find("params")) {
        for (const auto& [key, value] : params->as_object()) {
            check_param(*op, key, value);
        }
        step.params = *params;
    }
    return step;
}

}  // namespace

Recipe read_recipe(std::string_view text, const std::vector<Operator>& operators) {
    const Json root = parse_json(text);
    check_keys(root, {"nodes", "outputs"});
    const Json& nodes = require_key(root, "nodes");
    if (nodes.as_array().empty() || nodes.as_array().size() > kMaxNodes) {
        fail(nodes, "a recipe must have 1 to 256 nodes");
    }

    Recipe recipe;
    for (const Json& node : nodes.as_array()) {
        const Json& id = require_key(node, "id");
        check_name(id, id.as_string());
        try {
            recipe.steps.push_back(read_step(node, id.as_string(), recipe.steps, operators));
        } catch (const JsonError& error) {
            throw std::runtime_error(error.what() + node_suffix(id.as_string()));
        }
    }

    const Json& outputs = require_key(root, "outputs");
    if (outputs.as_object().empty() || outputs.as_object().size() > kMaxOutputs) {
        fail(outputs, "a recipe must have 1 to 16 outputs");
    }
    for (const auto& [name, id] : outputs.as_object()) {
        check_name(id, name);
        const std::size_t index = find_step(recipe.steps, id.as_string());
        if (index == recipe.steps.size()) {
            fail(id, "output " + quote(name) + " names an unknown node");
        }
        recipe.outputs[name] = index;
    }
    return recipe;
}

std::uint64_t node_seed(std::uint64_t recipe_seed, std::string_view id) {
    // FNV-1a of the id, then the SplitMix64 finalizer. std::hash differs between platforms.
    std::uint64_t hash = 0xcbf29ce484222325u;
    for (const char c : id) {
        hash = (hash ^ static_cast<unsigned char>(c)) * 0x100000001b3u;
    }
    hash ^= recipe_seed;
    hash = (hash ^ (hash >> 30)) * 0xbf58476d1ce4e5b9u;
    hash = (hash ^ (hash >> 27)) * 0x94d049bb133111ebu;
    return hash ^ (hash >> 31);
}

std::map<std::string, ImagePtr> evaluate(const Recipe& recipe, std::uint64_t seed, int size) {
    if (size < 1 || size > Image::kMaxSize) {
        throw std::invalid_argument("image size must be 1 to 8192, got " + std::to_string(size));
    }
    const std::vector<Step>& steps = recipe.steps;
    // The index of the last step that reads each image. An unused image goes after its own step.
    std::vector<std::size_t> last_use(steps.size());
    for (std::size_t i = 0; i < steps.size(); ++i) {
        last_use[i] = i;
        for (const std::size_t input : steps[i].inputs) {
            last_use[input] = i;
        }
    }
    for (const auto& output : recipe.outputs) {
        last_use[output.second] = steps.size();  // No step has this index, so the image stays.
    }

    std::vector<ImagePtr> images(steps.size());
    for (std::size_t i = 0; i < steps.size(); ++i) {
        const Step& step = steps[i];
        std::vector<ImagePtr> inputs;
        for (const std::size_t input : step.inputs) {
            inputs.push_back(images[input]);
        }
        try {
            Image image = step.op.run(inputs, step.params, node_seed(seed, step.id), size);
            if (image.size() != size) {
                throw std::invalid_argument(quote(step.op.name) + " returned an image of size " +
                                            std::to_string(image.size()) + ", expected " +
                                            std::to_string(size));
            }
            images[i] = std::make_shared<const Image>(std::move(image));
        } catch (const JsonError& error) {
            throw std::runtime_error(error.what() + node_suffix(step.id));
        } catch (const std::invalid_argument& error) {
            throw JsonError(step.line, step.column, error.what() + node_suffix(step.id));
        }
        for (std::size_t j = 0; j <= i; ++j) {
            if (last_use[j] == i) {
                images[j].reset();
            }
        }
    }

    std::map<std::string, ImagePtr> result;
    for (const auto& [name, index] : recipe.outputs) {
        result[name] = images[index];
    }
    return result;
}
