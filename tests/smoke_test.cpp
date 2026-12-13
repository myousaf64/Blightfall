// Usage: smoke_test <path to blightgen> <version|usage|render>
#include "check.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/wait.h>
#include <utility>

namespace fs = std::filesystem;

struct Result {
    int exit_code;
    std::string output;
};

static Result run(const std::string& command) {
    FILE* pipe = popen(command.c_str(), "r");
    CHECK(pipe != nullptr);
    std::string output;
    for (int c = std::fgetc(pipe); c != EOF; c = std::fgetc(pipe)) {
        output += static_cast<char>(c);
    }
    const int status = pclose(pipe);
    CHECK(WIFEXITED(status));
    return {WEXITSTATUS(status), output};
}

static void write_file(const std::string& path, const std::string& text) {
    std::ofstream file(path, std::ios::binary);
    file << text;
    file.close();
    CHECK(file.good());
}

static std::string read_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    CHECK(file.good());
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// Checks for exit code 1, an empty stdout, and one stderr line that starts with the prefix.
static void check_error(const std::string& command, const std::string& prefix) {
    const Result r = run(command + " 2>&1 >stdout.txt");
    CHECK(r.exit_code == 1);
    CHECK(r.output.rfind(prefix, 0) == 0);
    CHECK(r.output.find('\n') == r.output.size() - 1);
    CHECK(read_file("stdout.txt").empty());
}

// Uses the folder cli_test in the current folder, which is the build folder.
static void test_render(const std::string& exe) {
    fs::create_directories("cli_test/recipes");
    fs::current_path("cli_test");
    // Remove the output of an earlier run.
    if (fs::is_directory("out")) {
        for (const auto& entry : fs::directory_iterator("out")) {
            fs::remove(entry.path());
        }
    }
    fs::remove("out");

    const std::string noise = R"({"nodes": [{"id": "n", "op": "value_noise"},
        {"id": "c", "op": "color_ramp", "in": ["n"])";
    const std::string outputs = R"(}], "outputs": {"height": "n", "albedo": "c"}})";
    write_file("recipes/two.v1.json",
               noise + R"(, "params": {"stops": [[0, 0, 0, 0], [1, 1, 0.5, 0]]})" + outputs);

    // Bad recipes. None of them creates out/.
    check_error(exe + " missing.json 1 1", "missing.json: ");
    check_error(exe + " recipes 1 1", "recipes: ");
    const std::pair<std::string, std::string> bad_recipes[] = {
        {"", ": line 1, column 1: "},
        {"{\n  oops", ": line 2, column 3: "},
        {R"({"nodes": [{"id": "n", "op": "nope"}], "outputs": {"a": "n"}})", ": line 1, column 30: unknown op"},
        {std::string((1 << 20) + 1, ' '), ": line 1, column 1: the input is larger than 1 MiB"},
        // The ramp has no stops. It fails after the noise runs.
        {noise + outputs, ": line 2, column 9: "},
    };
    for (const auto& [text, error] : bad_recipes) {
        write_file("recipes/bad.json", text);
        check_error(exe + " recipes/bad.json 1 4", "recipes/bad.json" + error);
    }
    CHECK(!fs::exists("out"));

    const std::string render = exe + " recipes/two.v1.json ";
    write_file("out", "");
    check_error(render + "1 1", "out: ");
    fs::remove("out");

    const std::string albedo = "out/two.v1_18446744073709551615_16_albedo.png";
    const std::string height = "out/two.v1_18446744073709551615_16_height.png";
    Result r = run(render + "18446744073709551615 16 2>&1");
    CHECK(r.exit_code == 0);
    CHECK(r.output == albedo + "\n" + height + "\n");
    const std::string albedo_png = read_file(albedo);
    const std::string height_png = read_file(height);
    // Signature, then IHDR: 16 x 16, 8 bits, RGB or gray.
    const std::string header("\x89PNG\r\n\x1a\n\0\0\0\rIHDR\0\0\0\x10\0\0\0\x10\x08", 25);
    CHECK(albedo_png.substr(0, 26) == header + '\2');
    CHECK(height_png.substr(0, 26) == header + '\0');

    // A second run writes the same bytes. A different seed does not.
    fs::remove(albedo);
    CHECK(run(render + "18446744073709551615 16").exit_code == 0);
    CHECK(read_file(albedo) == albedo_png && read_file(height) == height_png);
    CHECK(run(render + "0 16").exit_code == 0);
    CHECK(read_file("out/two.v1_0_16_height.png") != height_png);

    r = run(render + "007 1");
    CHECK(r.exit_code == 0);
    CHECK(r.output == "out/two.v1_7_1_albedo.png\nout/two.v1_7_1_height.png\n");

    // A folder has the name of the first output file.
    fs::create_directory("out/two.v1_9_1_albedo.png");
    check_error(render + "9 1", "out/two.v1_9_1_albedo.png: ");
    CHECK(run(render + "1 1 2>/dev/null >/dev/full").exit_code == 1);
}

int main(int argc, char** argv) {
    CHECK(argc == 3);
    const std::string exe = "'" + std::string(argv[1]) + "'";
    const std::string mode = argv[2];

    if (mode == "version") {
        const Result r = run(exe + " --version");
        CHECK(r.exit_code == 0);
        CHECK(r.output == "blightgen 0.2.0\n");
        return 0;
    }

    if (mode == "render") {
        test_render(exe);
        return 0;
    }

    CHECK(mode == "usage");
    for (const char* args :
         {"", " --unknown", " --version extra", " r.json 1", " r.json 1 1 1", " r.json '' 1",
          " r.json -1 1", " r.json +1 1", " r.json ' 1' 1", " r.json '1 ' 1", " r.json 0x1 1",
          " r.json 18446744073709551616 1", " r.json 1 ''", " r.json 1 0", " r.json 1 -1",
          " r.json 1 +1", " r.json 1 8193", " r.json 1 1.5", " r.json 1 4294967297"}) {
        // Capture stderr only.
        const Result r = run(exe + args + " 2>&1 >/dev/null");
        CHECK(r.exit_code == 2);
        CHECK(r.output.rfind("usage: blightgen", 0) == 0);
    }
    return 0;
}
