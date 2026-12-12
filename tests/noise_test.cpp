#include "check.hpp"
#include "noise/noise.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

using Noise = float (*)(float, float, std::uint64_t);

static float value(float x, float y, std::uint64_t seed) { return value_noise(x, y, seed); }
static float perlin(float x, float y, std::uint64_t seed) { return perlin_noise(x, y, seed); }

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

static void check_noise(Noise noise, std::uint64_t expected) {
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
    CHECK(low < 0.1f && high > 0.9f);

    // A small step gives a small change, also across cell borders and zero.
    const float step = 1.0f / 1024.0f;
    for (int line = -20; line < 20; ++line) {
        const float y = static_cast<float>(line) * 0.29f;
        for (int i = -8192; i < 8192; ++i) {
            const float x = static_cast<float>(i) * step;
            const float here = noise(x, y, 7);
            CHECK(std::fabs(noise(x + step, y, 7) - here) < 0.01f);
            CHECK(std::fabs(noise(x, y + step, 7) - here) < 0.01f);
            // The same sweep in y.
            CHECK(std::fabs(noise(y, x + step, 7) - noise(y, x, 7)) < 0.01f);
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
        // There is no seam: the last cell blends into the first cell.
        const float before = shift - 1.0f / 1024.0f;
        for (int i = 0; i < 64; ++i) {
            const float other = static_cast<float>(i) * 0.13f;
            CHECK(std::fabs(noise(before, other, 7, period) - noise(shift, other, 7, period)) <
                  0.01f);
            CHECK(std::fabs(noise(other, before, 7, period) - noise(other, shift, 7, period)) <
                  0.01f);
        }
    }
    // With no wrap, the noise does not repeat. A period changes only the cells that wrap.
    CHECK(noise(0.3f, 0.4f, 7, 0) != noise(8.3f, 0.4f, 7, 0));
    CHECK(noise(0.3f, 0.4f, 7, 0) == noise(0.3f, 0.4f, 7, 8));
}

int main() {
    check_noise(value, 0x22e001a126fbeb97u);
    check_noise(perlin, 0xa31363ef01121565u);
    check_noise(simplex_noise, 0xc5c61e69d06f44d6u);
    check_period(value_noise);
    check_period(perlin_noise);
    for (int i = -5; i < 5; ++i) {
        CHECK(perlin_noise(static_cast<float>(i), 3.0f, 7) == 0.5f);
    }
    return 0;
}
