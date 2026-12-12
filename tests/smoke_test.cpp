// Usage: smoke_test <path to blightgen> <version|usage>
#include "check.hpp"

#include <string>
#include <sys/wait.h>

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

int main(int argc, char** argv) {
    CHECK(argc == 3);
    const std::string exe = "'" + std::string(argv[1]) + "'";
    const std::string mode = argv[2];

    if (mode == "version") {
        const Result r = run(exe + " --version");
        CHECK(r.exit_code == 0);
        CHECK(r.output == "blightgen 0.1.0\n");
        return 0;
    }

    CHECK(mode == "usage");
    for (const char* args : {"", " --unknown", " --version extra"}) {
        // Capture stderr only.
        const Result r = run(exe + args + " 2>&1 >/dev/null");
        CHECK(r.exit_code == 2);
        CHECK(r.output.rfind("usage: blightgen", 0) == 0);
    }
    return 0;
}
