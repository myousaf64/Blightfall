#include "check.hpp"
#include "core/image.hpp"
#include "noise/noise.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <limits>
#include <string>

using Noise = float (*)(float, float, std::uint64_t);

static float value(float x, float y, std::uint64_t seed) { return value_noise(x, y, seed); }
static float perlin(float x, float y, std::uint64_t seed) { return perlin_noise(x, y, seed); }
static float worley(float x, float y, std::uint64_t seed) { return worley_noise(x, y, seed); }
static float fbm(float x, float y, std::uint64_t seed) { return fbm_noise(x, y, seed); }
static float ridged(float x, float y, std::uint64_t seed) { return ridged_noise(x, y, seed); }
static float warp(float x, float y, std::uint64_t seed) { return warp_noise(x, y, seed); }

// FNV-1a of the output bits on a grid with negative and positive coordinates.
static std::uint64_t checksum(Noise noise, std::uint64_t seed) {
    std::uint64_t hash = 0xcbf29ce484222325u;
    for (int y = -64; y < 64; ++y) {
        for (int x = -64; x < 64; ++x) {
            const float sample = noise(static_cast<float>(x) * 0.37f,
                                       static_cast<float>(y) * 0.37f, seed);
            std::uint32_t bits = 0;
            std::memcpy(&bits, &sample, sizeof bits);
            hash = (hash ^ bits) * 0x100000001b3u;
        }
    }
    return hash;
}

// margin: the output must come this close to 0 and to 1.
static void check_noise(Noise noise, std::uint64_t expected, float margin = 0.1f) {
    // The fixed checksum fails if a compiler or a build type changes one bit.
    const std::uint64_t actual = checksum(noise, 42);
    CHECK(actual == expected);
    CHECK(checksum(noise, 42) == actual);
    CHECK(checksum(noise, 43) != actual);
    CHECK(checksum(noise, 42 + (std::uint64_t{1} << 32)) != actual);

    // The output stays in the range and uses most of it.
    float low = 1.0f;
    float high = 0.0f;
    for (int y = -500; y < 500; ++y) {
        for (int x = -500; x < 500; ++x) {
            const float sample = noise(static_cast<float>(x) * 0.13f,
                                       static_cast<float>(y) * 0.13f, 7);
            CHECK(sample >= 0.0f && sample <= 1.0f);
            low = std::min(low, sample);
            high = std::max(high, sample);
        }
    }
    CHECK(low < margin && high > 1.0f - margin);

    // A small step gives a small change, also across cell borders and zero.
    const float step = 1.0f / 1024.0f;
    for (int line = -20; line < 20; line += 4) {
        const float y = static_cast<float>(line) * 0.29f;
        float here = noise(-8.0f, y, 7);
        float here_y = noise(y, -8.0f, 7);
        for (int i = -8192; i < 8192; ++i) {
            const float x = static_cast<float>(i) * step;
            const float next = noise(x + step, y, 7);
            CHECK(std::fabs(next - here) < 0.01f);
            CHECK(std::fabs(noise(x, y + step, 7) - here) < 0.01f);
            here = next;
            // The same sweep in y.
            const float next_y = noise(y, x + step, 7);
            CHECK(std::fabs(next_y - here_y) < 0.01f);
            here_y = next_y;
        }
    }

    // Large coordinates are in the range. UBSan checks the integer conversions.
    const float huge = std::numeric_limits<float>::max();
    for (float x : {-huge, -1e10f, -4294967296.0f, 2147483648.0f, 4294967296.0f, 1e20f, huge}) {
        for (float y : {-huge, -0.5f, 0.0f, huge}) {
            const float sample = noise(x, y, 7);
            CHECK(sample >= 0.0f && sample <= 1.0f);
        }
    }
}

template <typename Tiled>
static void check_period(Tiled noise) {
    for (std::uint32_t period : {1u, 3u, 8u}) {
        const float shift = static_cast<float>(period);
        // Steps of 1/8 are exact in float, so x + period has no rounding error.
        for (int i = -100; i < 100; ++i) {
            for (int j = -100; j < 100; ++j) {
                const float x = static_cast<float>(i) * 0.125f;
                const float y = static_cast<float>(j) * 0.125f;
                const float here = noise(x, y, 7, period);
                CHECK(noise(x + shift, y, 7, period) == here);
                CHECK(noise(x, y + shift, 7, period) == here);
            }
        }
        // There is no seam in the tile or at its border. The last step ends at the border.
        // fBm shifts each octave, so a broken wrap can show at any x.
        const float step = 1.0f / 1024.0f;
        for (int line = 0; line < 16; ++line) {
            const float other = static_cast<float>(line) * 0.53f;
            float here_x = noise(0.0f, other, 7, period);
            float here_y = noise(other, 0.0f, 7, period);
            for (float at = 0.0f; at < shift; at += step) {
                const float next_x = noise(at + step, other, 7, period);
                const float next_y = noise(other, at + step, 7, period);
                CHECK(std::fabs(next_x - here_x) < 0.01f);
                CHECK(std::fabs(next_y - here_y) < 0.01f);
                here_x = next_x;
                here_y = next_y;
            }
        }
    }
    // With no wrap, the noise does not repeat. A period changes only the cells that wrap.
    CHECK(noise(0.3f, 0.4f, 7, 0) != noise(8.3f, 0.4f, 7, 0));
    CHECK(noise(3.3f, 3.4f, 7, 0) == noise(3.3f, 3.4f, 7, 8));
}

// Writes one tile of 8 x 8 cells next to the test program, which is in the build folder.
template <typename Sample>
static void check_png(const std::string& program, const std::string& name, Sample noise) {
    for (int size : {1, 512}) {
        Image image(size, 1);
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                const float scale = 8.0f / static_cast<float>(size);
                image.at(x, y, 0) = noise((static_cast<float>(x) + 0.5f) * scale,
                                          (static_cast<float>(y) + 0.5f) * scale);
            }
        }
        const auto path = std::filesystem::path(program).replace_filename(
            "noise_" + name + "_" + std::to_string(size) + ".png");
        std::filesystem::remove(path);
        CHECK(write_png(image, path.string()));
        CHECK(std::filesystem::file_size(path) > 0);
        const auto range = std::minmax_element(image.data().begin(), image.data().end());
        CHECK(size == 1 || to_byte(*range.second) - to_byte(*range.first) > 100);
    }
}

int main(int, char** argv) {
    check_noise(value, 0x22e001a126fbeb97u);
    check_noise(perlin, 0xa31363ef01121565u);
    check_noise(simplex_noise, 0xc5c61e69d06f44d6u);
    check_noise(worley, 0x9a141bc45b935d22u);
    check_noise(fbm, 0x0655109d07bd9bafu, 0.2f);
    check_noise(ridged, 0xe85f072b63e7c652u, 0.2f);
    check_noise(warp, 0xda2bf233f5bade34u, 0.2f);
    check_period(value_noise);
    check_period(perlin_noise);
    check_period(worley_noise);
    check_period([](auto... args) { return fbm_noise(args...); });
    check_period([](auto... args) { return ridged_noise(args...); });
    check_period([](auto... args) { return warp_noise(args...); });
    for (int i = -5; i < 5; ++i) {
        CHECK(perlin_noise(static_cast<float>(i), 3.0f, 7) == 0.5f);
    }

    // The octave count is clamped. An octave with a period above 2^32 - 1 is left out.
    CHECK(fbm_noise(0.3f, 0.4f, 7, 0, -1) == fbm_noise(0.3f, 0.4f, 7, 0, 1));
    CHECK(fbm_noise(0.3f, 0.4f, 7, 0, 99) == fbm_noise(0.3f, 0.4f, 7, 0, 16));
    CHECK(fbm_noise(0.3f, 0.4f, 7, 0, 1) != fbm_noise(0.3f, 0.4f, 7, 0, 2));
    const std::uint32_t large = 7u << 29;
    CHECK(fbm_noise(0.0f, 0.4f, 7, large, 16) == fbm_noise(0x7p29f, 0.4f, 7, large, 16));
    CHECK(warp_noise(0.3f, 0.4f, 7, 0, 5, 0.0f) != warp_noise(0.3f, 0.4f, 7));

    const std::string program = argv[0];
    check_png(program, "value", [](float x, float y) { return value_noise(x, y, 42, 8); });
    check_png(program, "perlin", [](float x, float y) { return perlin_noise(x, y, 42, 8); });
    check_png(program, "simplex", [](float x, float y) { return simplex_noise(x, y, 42); });
    check_png(program, "worley", [](float x, float y) { return worley_noise(x, y, 42, 8); });
    check_png(program, "fbm", [](float x, float y) { return fbm_noise(x, y, 42, 8); });
    check_png(program, "ridged", [](float x, float y) { return ridged_noise(x, y, 42, 8); });
    check_png(program, "warp", [](float x, float y) { return warp_noise(x, y, 42, 8); });
    return 0;
}
