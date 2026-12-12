#include "check.hpp"
#include "core/image.hpp"
#include "noise/noise.hpp"
#include "ops/ops.hpp"

#include <algorithm>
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

// Checks that apply to each pattern. make(seed, size) gives the image.
template <typename Make>
static void check_pattern(Make make, std::uint64_t expected) {
    const Image image = make(42, 64);
    CHECK(image.size() == 64 && image.channels() == 1);
    CHECK(checksum(image) == expected);
    CHECK(checksum(make(42, 64)) == expected);
    CHECK(checksum(make(43, 64)) != expected);

    // Pixel (x, y) and pixel (3x + 1, 3y + 1) of the larger image have the same center.
    for (const int size : {1, 64}) {
        const Image small = make(42, size);
        const Image large = make(42, 3 * size);
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
                CHECK(small.at(x, y, 0) == large.at(3 * x + 1, 3 * y + 1, 0));
    }

    // The change across the tile border is not more than the largest change inside the tile.
    // One change is the sum along a full line of pixels.
    for (const bool flip : {false, true}) {
        double inside = 0.0;
        double border = 0.0;
        for (int x = 0; x < 64; ++x) {
            border = 0.0;  // The last step goes from pixel 63 to pixel 0.
            for (int y = 0; y < 64; ++y) {
                const int next = (x + 1) % 64;
                const float a = flip ? image.at(y, x, 0) : image.at(x, y, 0);
                const float b = flip ? image.at(y, next, 0) : image.at(next, y, 0);
                border += std::fabs(a - b);
            }
            if (x < 63) inside = std::max(inside, border);
        }
        CHECK(border <= inside);
    }
}

static void test_bricks() {
    // 2 x 2 bricks of 4 x 4 pixels. The second row moves by 2 pixels.
    const Image mask = bricks({2, 2, 0.25f, 0.5f, 0.0f, 0.0f}, 42, 8);
    const Image ramp = bricks({2, 2, 0.0f, 0.5f, 0.125f, 0.0f}, 42, 8);
    const Image varied = bricks({2, 2, 0.0f, 0.5f, 0.0f, 0.5f}, 42, 8);
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            const int left = y < 4 ? x : (x + 6) % 8;
            const bool inner = left % 4 % 3 != 0 && y % 4 % 3 != 0;
            CHECK(mask.at(x, y, 0) == (inner ? 1.0f : 0.0f));
            CHECK(ramp.at(x, y, 0) == (inner ? 1.0f : 0.5f));
            // Each brick has one value, also the brick that crosses the tile border.
            const float brick = value_noise(static_cast<float>(left / 4),
                                            static_cast<float>(y / 4), 42);
            CHECK(varied.at(x, y, 0) == 1.0f - 0.5f * brick);
        }
    }
    CHECK(bricks({1, 1, 0.5f, 0.0f, 0.0f, 0.0f}, 42, 1).at(0, 0, 0) == 1.0f);
    CHECK(bricks({1, 3, 0.1f, 0.0f, 0.0f, 0.0f}, 42, 4).at(0, 0, 0) == 1.0f);

    check_pattern([](std::uint64_t seed, int size) {
        return bricks({3, 4, 0.02f, 0.4f, 0.1f, 1.0f}, seed, size);
    }, 0x87e301f5c6489909u);

    const auto run = [](const BricksParams& params) { return bricks(params, 42, 1); };
    CHECK_THROWS(run({0, 2}));
    CHECK_THROWS(run({2, 0}));
    CHECK_THROWS(run({2, 3}));  // An odd row count with a row offset.
    CHECK_THROWS(run({2, 4, 0.25f}));
    CHECK_THROWS(run({4, 2, 0.25f}));
    for (const float bad : {-0.1f, 1.1f, kNan, kInf}) {
        CHECK_THROWS(run({2, 2, bad}));
        CHECK_THROWS(run({2, 2, 0.0f, bad}));
        CHECK_THROWS(run({2, 2, 0.0f, 0.5f, 0.0f, bad}));
    }
    for (const float bad : {-0.1f, kNan, kInf}) CHECK_THROWS(run({2, 2, 0.0f, 0.5f, bad}));
    CHECK_THROWS(bricks({}, 42, 0));
}

static void test_cells() {
    // An independent script with a search of 13 x 13 cells gave these values.
    const auto check = [](CellsMode mode, const std::vector<float>& expected) {
        CHECK(cells({mode, 2}, 42, 2).data() == expected);
    };
    check(CellsMode::distance, {0x1.997618p-3f, 0x1.f52058p-2f, 0x1.1a8f84p-2f, 0x1.43486ep-2f});
    check(CellsMode::border, {0x1.a9aa5ep-1f, 0x1.bd40ep-3f, 0x1.5959a6p-1f, 0x1.922404p-3f});
    check(CellsMode::value, {0x1.ae6bd4p-2f, 0x1.a6441p-3f, 0x1.51b7f2p-1f, 0x1.2a735p-2f});

    const auto pattern = [](CellsMode mode) {
        return [mode](std::uint64_t seed, int size) { return cells({mode, 5}, seed, size); };
    };
    check_pattern(pattern(CellsMode::distance), 0x9c62c92975456a87u);
    check_pattern(pattern(CellsMode::border), 0xf9eaf80a705e6a6du);
    check_pattern(pattern(CellsMode::value), 0x30df2b24f4047abfu);

    // A true distance changes at most as much as the point moves. A cell search that is too
    // small makes jumps at the cell borders.
    const float step = 1.0f / 64.0f;
    for (int y = 0; y < 1280; ++y) {
        WorleyCell here = worley_cell(0.0f, static_cast<float>(y) * step, 7);
        for (int x = 1; x < 1280; ++x) {
            const WorleyCell next =
                worley_cell(static_cast<float>(x) * step, static_cast<float>(y) * step, 7);
            CHECK(std::fabs(next.f1 - here.f1) < 1.001f * step);
            CHECK(std::fabs(next.f2 - here.f2) < 1.001f * step);
            here = next;
        }
    }

    CHECK_THROWS(cells({CellsMode::border, 0}, 42, 1));
    CHECK_THROWS(cells({static_cast<CellsMode>(99), 2}, 42, 1));
    CHECK_THROWS(cells({}, 42, 0));
}

static void test_warp() {
    // 0.25 pixels in x and 0.5 pixels in y.
    Image tiny(2, 1);
    tiny.at(1, 0, 0) = 1.0f;
    tiny.at(0, 1, 0) = 2.0f;
    tiny.at(1, 1, 0) = 5.0f;
    const Image moved = warp(tiny, fill(2, 1, 0.625f), fill(2, 1, 0.75f), {1.0f});
    CHECK(moved.data() == std::vector<float>({1.5f, 2.5f, 1.5f, 2.5f}));

    // Each pixel has its own whole-pixel move, so the output is an exact wrapped copy.
    Image offset_x(8, 1);
    Image offset_y(8, 1);
    const auto move_x = [](int x, int y) { return (x + 2 * y) % 3 - 1; };
    const auto move_y = [](int x, int y) { return (x * y) % 4 - 2; };
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            offset_x.at(x, y, 0) = 0.5f + 0.25f * static_cast<float>(move_x(x, y));
            offset_y.at(x, y, 0) = 0.5f + 0.25f * static_cast<float>(move_y(x, y));
        }
    }
    for (int channels = 1; channels <= 4; ++channels) {
        Image input(8, channels);
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x)
                for (int c = 0; c < channels; ++c)
                    input.at(x, y, c) = static_cast<float>(100 * c + 8 * y + x) * 0.1f;
        const Image out = warp(input, offset_x, offset_y, {0.5f});
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x)
                for (int c = 0; c < channels; ++c)
                    CHECK(out.at(x, y, c) == input.at((x + move_x(x, y) + 8) % 8,
                                                      (y + move_y(x, y) + 8) % 8, c));
    }

    // No move keeps all bits, also the sign of zero and a pixel next to infinity.
    Image special = noise_image(42);
    special.at(0, 0, 0) = -0.0f;
    special.at(2, 0, 0) = kInf;
    const Image noise = noise_image(43);
    const std::uint64_t same = checksum(special);
    CHECK(checksum(warp(special, noise, noise, {0.0f})) == same);
    for (const float offset : {0.5f, kNan, kInf, -kInf}) {
        const Image none = fill(61, 1, offset);
        CHECK(checksum(warp(special, none, none, {0.3f})) == same);
    }
    // A very large move is a whole number of turns.
    const Image huge = fill(61, 1, 3e38f);
    const Image low = fill(61, 1, -3e38f);
    CHECK(checksum(warp(special, huge, low, {3e38f})) == same);

    const Image one = fill(1, 4, 0.3f);
    CHECK(warp(one, fill(1, 1, 0.9f), fill(1, 1, 0.2f), {0.7f}).data() == one.data());

    CHECK(checksum(warp(noise_image(42), noise, noise_image(44), {0.4f})) == 0x47b33b22034141c0u);

    const Image gray(2, 1);
    CHECK_THROWS(warp(gray, Image(1, 1), gray, {}));
    CHECK_THROWS(warp(gray, gray, Image(1, 1), {}));
    CHECK_THROWS(warp(gray, Image(2, 2), gray, {}));
    CHECK_THROWS(warp(gray, gray, Image(2, 2), {}));
    for (const float bad : {kNan, kInf, -kInf}) CHECK_THROWS(warp(gray, gray, gray, {bad}));
}

static void test_normal() {
    const auto is = [](const Image& image, int x, int y, float r, float g, float b) {
        return image.at(x, y, 0) == r && image.at(x, y, 1) == g && image.at(x, y, 2) == b;
    };
    // A ridge with a slope of 1 on each side. A strength of 0.75 gives a 3-4-5 triangle. The
    // values are equal at each size. The border pixel is flat only if the edges wrap.
    for (const int size : {8, 16, 64}) {
        Image across(size, 1);
        Image down(size, 1);
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
                across.at(x, y, 0) = down.at(y, x, 0) =
                    static_cast<float>(std::min(x, size - x)) / static_cast<float>(size);
        const Image normal_x = normal_from_height(across, {0.75f});
        const Image normal_y = normal_from_height(down, {0.75f});
        CHECK(normal_x.size() == size && normal_x.channels() == 3);
        for (int i = 0; i < size; ++i) {
            for (int j = 0; j < size; ++j) {
                const bool flat = i % (size / 2) == 0;
                const bool rises = i < size / 2;
                const float blue = flat ? 1.0f : 0.9f;
                // A rise to the right points left. A rise to the bottom points to the top.
                CHECK(is(normal_x, i, j, flat ? 0.5f : rises ? 0.2f : 0.8f, 0.5f, blue));
                CHECK(is(normal_y, j, i, 0.5f, flat ? 0.5f : rises ? 0.8f : 0.2f, blue));
            }
        }
    }

    for (const float height : {0.0f, 0.3f, -7.0f, kNan, kInf}) {
        for (const int size : {1, 2, 5}) {
            const Image flat = normal_from_height(fill(size, 1, height), {3.0f});
            for (int y = 0; y < size; ++y)
                for (int x = 0; x < size; ++x) CHECK(is(flat, x, y, 0.5f, 0.5f, 1.0f));
        }
    }

    const Image out = normal_from_height(noise_image(42), {0.2f});
    for (int y = 0; y < 61; ++y) {
        for (int x = 0; x < 61; ++x) {
            float sum = 0.0f;
            for (int c = 0; c < 3; ++c) {
                const float n = out.at(x, y, c) * 2.0f - 1.0f;
                sum += n * n;
            }
            CHECK(std::fabs(std::sqrt(sum) - 1.0f) < 1e-6f);
        }
    }
    CHECK(checksum(out) == 0x2509847ca582b584u);

    CHECK_THROWS(normal_from_height(Image(1, 3), {}));
    for (const float bad : {kNan, kInf, -kInf}) {
        CHECK_THROWS(normal_from_height(Image(1, 1), {bad}));
    }
}

int main() {
    test_blend();
    test_blur();
    test_color_ramp();
    test_bits();
    test_bricks();
    test_cells();
    test_warp();
    test_normal();
    return 0;
}
