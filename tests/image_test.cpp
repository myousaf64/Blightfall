// Usage: image_test <folder for the output files>
#include "check.hpp"
#include "core/image.hpp"

#include <csignal>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <sys/resource.h>

static bool rejects(int size, int channels) {
    try {
        Image image(size, channels);
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

static std::string png_bytes(const Image& image, const std::string& path) {
    CHECK(write_png(image, path));
    std::ifstream file(path, std::ios::binary);
    CHECK(file.good());
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

static std::uint64_t fnv1a(const std::string& bytes) {
    std::uint64_t hash = 0xcbf29ce484222325ULL;
    for (char c : bytes) {
        hash = (hash ^ static_cast<unsigned char>(c)) * 0x100000001b3ULL;
    }
    return hash;
}

int main(int argc, char** argv) {
    CHECK(argc == 2);
    const std::string dir = argv[1];

    for (int size : {-1, 0, 8193, std::numeric_limits<int>::max()}) {
        CHECK(rejects(size, 1));
    }
    for (int channels : {-1, 0, 5}) {
        CHECK(rejects(1, channels));
    }
    CHECK(!rejects(8192, 1));

    const float inf = std::numeric_limits<float>::infinity();
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(to_byte(nan) == 0 && to_byte(-nan) == 0);
    CHECK(to_byte(-inf) == 0 && to_byte(-1.0f) == 0 && to_byte(-0.0f) == 0);
    CHECK(to_byte(inf) == 255 && to_byte(2.0f) == 255 && to_byte(1.0f) == 255);
    CHECK(to_byte(0x1.fffffep-1f) == 255);
    CHECK(to_byte(0.5f) == 128);
    for (int i = 0; i < 256; ++i) {
        CHECK(to_byte(static_cast<float>(i) / 255.0f) == i);
    }

    Image image(33, 3);
    CHECK(image.size() == 33 && image.channels() == 3);
    CHECK(image.at(32, 32, 2) == 0.0f);
    for (int y = 0; y < 33; ++y) {
        for (int x = 0; x < 33; ++x) {
            image.at(x, y, 0) = static_cast<float>(x) / 32.0f;
            image.at(x, y, 1) = static_cast<float>(y) / 32.0f;
            image.at(x, y, 2) = static_cast<float>(x * y % 7) / 3.0f - 0.5f;
        }
    }
    image.at(5, 9, 1) = nan;
    const std::string png = png_bytes(image, dir + "/image_a.png");
    // Signature, then IHDR: 33 x 33, 8 bits, RGB.
    CHECK(png.substr(0, 26) ==
          std::string("\x89PNG\r\n\x1a\n\0\0\0\rIHDR\0\0\0\x21\0\0\0\x21\x08\x02", 26));
    CHECK(png == png_bytes(image, dir + "/image_b.png"));
    // All compilers and build types must give these bytes.
    CHECK(fnv1a(png) == 0x7f8bfb681befe195ULL);

    for (int channels = 1; channels <= 4; ++channels) {
        const std::string one = png_bytes(Image(1, channels), dir + "/image_one.png");
        const char color_type[] = {0, 4, 2, 6};
        CHECK(one.size() > 26 && one[19] == 1 && one[23] == 1);
        CHECK(one[25] == color_type[channels - 1]);
    }

    CHECK(!write_png(image, dir + "/missing_folder/image.png"));

    // A file size limit of 0 makes each write fail after a successful open.
    std::signal(SIGXFSZ, SIG_IGN);
    rlimit limit;
    CHECK(getrlimit(RLIMIT_FSIZE, &limit) == 0);
    limit.rlim_cur = 0;
    CHECK(setrlimit(RLIMIT_FSIZE, &limit) == 0);
    CHECK(!write_png(image, dir + "/image_full.png"));
    return 0;
}
