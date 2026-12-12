#include "check.hpp"
#include "core/image.hpp"
#include "noise/noise.hpp"
#include "ops/ops.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <vector>

#define CHECK_THROWS(...)                       \
    do {                                        \
        bool thrown = false;                    \
        try {                                   \
            (void)(__VA_ARGS__);                \
        } catch (const std::invalid_argument&) { \
            thrown = true;                      \
        }                                       \
        CHECK(thrown && #__VA_ARGS__);          \
    } while (false)

static const float kNan = std::numeric_limits<float>::quiet_NaN();
static const float kInf = std::numeric_limits<float>::infinity();

static Image fill(int size, int channels, float value) {
    Image image(size, channels);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
            for (int c = 0; c < channels; ++c) image.at(x, y, c) = value;
    return image;
}

static Image noise_image(std::uint64_t seed) {
    Image image(61, 1);
    for (int y = 0; y < 61; ++y)
        for (int x = 0; x < 61; ++x)
            image.at(x, y, 0) = value_noise(static_cast<float>(x) * 0.13f,
                                            static_cast<float>(y) * 0.13f, seed);
    return image;
}

// FNV-1a of the output bits. A fixed value fails if a compiler or a build type changes one bit.
static std::uint64_t checksum(const Image& image) {
    std::uint64_t hash = 0xcbf29ce484222325u;
    for (const float value : image.data()) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof bits);
        hash = (hash ^ bits) * 0x100000001b3u;
    }
    return hash;
}

static void test_blend() {
    const Image base = fill(1, 2, 0.5f);
    const Image top = fill(1, 2, 0.25f);
    const auto run = [&](BlendMode mode, float amount, const Image* mask = nullptr) {
        return blend(base, top, {mode, amount}, mask).at(0, 0, 1);
    };
    CHECK(run(BlendMode::mix, 1.0f) == 0.25f);
    CHECK(run(BlendMode::add, 1.0f) == 0.75f);
    CHECK(run(BlendMode::multiply, 1.0f) == 0.125f);
    CHECK(run(BlendMode::screen, 1.0f) == 0.625f);
    CHECK(run(BlendMode::mix, 0.0f) == 0.5f);
    CHECK(run(BlendMode::mix, 0.5f) == 0.375f);

    const Image half = fill(1, 1, 0.5f);
    const Image high = fill(1, 1, 7.0f);
    const Image low = fill(1, 1, -7.0f);
    CHECK(run(BlendMode::mix, 0.5f, &half) == 0.4375f);
    CHECK(run(BlendMode::mix, 1.0f, &high) == 0.25f);
    CHECK(run(BlendMode::mix, 1.0f, &low) == 0.5f);

    const Image large = fill(2, 1, 0.0f);
    for (const float amount : {-0.1f, 1.1f, kNan, kInf}) {
        CHECK_THROWS(run(BlendMode::mix, amount));
    }
    CHECK_THROWS(run(static_cast<BlendMode>(99), 1.0f));
    CHECK_THROWS(run(BlendMode::mix, 1.0f, &large));
    CHECK_THROWS(run(BlendMode::mix, 1.0f, &top));
    CHECK_THROWS(blend(half, large, {}));
    CHECK_THROWS(blend(half, top, {}));
}

// A pixel at the corner spreads to all 4 corners. kernel holds the weights for 1 axis.
static void check_corner(float radius, const std::vector<float>& kernel, float sum) {
    Image image(8, 2);
    image.at(0, 0, 1) = sum * sum;
    const Image out = blur(image, {radius});
    float total = 0.0f;
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            CHECK(out.at(x, y, 0) == 0.0f);
            CHECK(out.at(x, y, 1) == kernel[static_cast<std::size_t>(x)] *
                                         kernel[static_cast<std::size_t>(y)]);
            total += out.at(x, y, 1);
        }
    }
    CHECK(total == sum * sum);  // The mean does not change.
}

static void test_blur() {
    check_corner(0.0f, {1, 0, 0, 0, 0, 0, 0, 0}, 1);
    check_corner(0.125f, {20, 15, 6, 1, 0, 1, 6, 15}, 64);  // Box of 2 pixels.
    check_corner(0.1875f, {7, 6, 3, 1, 0, 1, 3, 6}, 27);    // Box of 3 pixels.
    check_corner(0.5f, std::vector<float>(8, 1), 8);        // Box of the full image.
    check_corner(1e38f, std::vector<float>(8, 1), 8);

    for (const int size : {1, 2, 7, 64}) {
        for (const float radius : {0.0f, 0.01f, 0.3f, 0.5f, 3.0f}) {
            const Image image = fill(size, 3, 0.3f);
            CHECK(blur(image, {radius}).data() == image.data());
        }
    }

    // A box of 1 pixel keeps the low bits of a small pixel next to a large one.
    Image mixed(2, 1);
    mixed.at(0, 0, 0) = 1.0f;
    mixed.at(1, 0, 0) = 1e-20f;
    CHECK(blur(mixed, {0.0f}).data() == mixed.data());

    // The same stripe at 2 sizes gives the same picture.
    Image small(32, 1);
    Image large(64, 1);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 32; ++x) small.at(x / 2, y / 2, 0) = large.at(x, y, 0) = 1.0f;
    small = blur(small, {0.1f});
    large = blur(large, {0.1f});
    for (int x = 0; x < 32; ++x) {
        const float mean = (large.at(2 * x, 0, 0) + large.at(2 * x + 1, 0, 0)) / 2.0f;
        CHECK(std::fabs(mean - small.at(x, 0, 0)) < 0.01f);
    }

    CHECK(checksum(blur(noise_image(42), {0.037f})) == 0x4133d96ff5d47e16u);

    for (const float radius : {-0.1f, kNan, kInf}) CHECK_THROWS(blur(small, {radius}));
}

static void test_color_ramp() {
    // Two stops at 0.5 make a hard step.
    const ColorRampParams params{{{0.25f, {0.0f, 1.0f, 0.5f}},
                                  {0.5f, {1.0f, 0.0f, 0.5f}},
                                  {0.5f, {0.0f, 0.0f, 0.0f}},
                                  {1.0f, {0.5f, 1.0f, 2.0f}}}};
    const auto check = [&](float value, float r, float g, float b) {
        const Image out = color_ramp(fill(1, 1, value), params);
        CHECK(out.channels() == 3);
        CHECK(out.at(0, 0, 0) == r && out.at(0, 0, 1) == g && out.at(0, 0, 2) == b);
    };
    check(-kInf, 0.0f, 1.0f, 0.5f);
    check(0.25f, 0.0f, 1.0f, 0.5f);
    check(0.375f, 0.5f, 0.5f, 0.5f);
    check(0.5f, 0.0f, 0.0f, 0.0f);
    check(0.75f, 0.25f, 0.5f, 1.0f);
    check(1.0f, 0.5f, 1.0f, 2.0f);
    check(9.0f, 0.5f, 1.0f, 2.0f);
    check(kNan, 0.5f, 1.0f, 2.0f);

    const Image gray(1, 1);
    CHECK_THROWS(color_ramp(Image(1, 3), params));
    CHECK_THROWS(color_ramp(gray, {}));
    CHECK_THROWS(color_ramp(gray, {{{0.0f, {}}}}));
    CHECK_THROWS(color_ramp(gray, {{{0.6f, {}}, {0.5f, {}}}}));
    for (const float bad : {-0.1f, 1.1f, kNan}) {
        CHECK_THROWS(color_ramp(gray, {{{bad, {}}, {bad, {}}}}));
    }
    CHECK_THROWS(color_ramp(gray, {{{0.0f, {}}, {1.0f, {0.0f, kInf, 0.0f}}}}));
}

static void test_bits() {
    const Image noise = noise_image(42);
    const Image mask = noise_image(43);
    const ColorRampParams ramp{{{0.1f, {0.1f, 0.2f, 0.3f}}, {0.9f, {0.9f, 0.7f, 0.4f}}}};
    const Image out = blend(color_ramp(noise, ramp), color_ramp(mask, ramp),
                            {BlendMode::screen, 0.7f}, &mask);
    CHECK(checksum(out) == 0xf9e8b12314ed3bfbu);
}

int main() {
    test_blend();
    test_blur();
    test_color_ramp();
    test_bits();
    return 0;
}
