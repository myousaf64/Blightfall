#include "check.hpp"
#include "ops/terrain.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <stdexcept>
#include <utility>

static const float kNan = std::numeric_limits<float>::quiet_NaN();
static const float kInf = std::numeric_limits<float>::infinity();

template <typename Run>
static bool throws(Run run) {
    try {
        (void)run();
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

static Image fill(int size, float value) {
    Image image(size, 1);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) image.at(x, y, 0) = value;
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

// The change across the tile border is not larger than the largest change between 2 lines inside.
static bool tiles(const Image& image) {
    const int size = image.size();
    float inside = 0.0f;
    for (int j = 0; j < size; ++j) {
        const int next = (j + 1) % size;
        float across = 0.0f;
        float down = 0.0f;
        for (int i = 0; i < size; ++i) {
            across += std::fabs(image.at(next, i, 0) - image.at(j, i, 0));
            down += std::fabs(image.at(i, next, 0) - image.at(i, j, 0));
        }
        if (next == 0) return std::max(across, down) <= inside;
        inside = std::max({inside, across, down});
    }
    return false;
}

static bool is(const Image& image, int x, int y, Biome biome) {
    const auto& color = kBiomeColors[static_cast<std::size_t>(biome)];
    return image.at(x, y, 0) == color[0] && image.at(x, y, 1) == color[1] &&
           image.at(x, y, 2) == color[2];
}

static void test_heightmap() {
    for (const int size : {1, 2, 17}) {
        for (const float warp : {0.0f, 1.0f, -3.0f, 1e38f}) {
            const Image out = heightmap({3, 4, warp}, 7, size);
            CHECK(out.size() == size && out.channels() == 1);
            for (const float value : out.data()) CHECK(value >= 0.0f && value <= 1.0f);
        }
    }
    const Image out = heightmap({}, 42, 64);
    CHECK(out.data() == heightmap({}, 42, 64).data());
    CHECK(out.data() != heightmap({}, 43, 64).data());
    CHECK(checksum(out) == 0x4258408b0924bc48u);
    CHECK(tiles(heightmap({3, 2, 0.5f}, 42, 64)));

    // Each pixel center of size 16 is also a pixel center of size 48.
    const Image small = heightmap({}, 42, 16);
    const Image large = heightmap({}, 42, 48);
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x)
            CHECK(std::fabs(small.at(x, y, 0) - large.at(3 * x + 1, 3 * y + 1, 0)) < 1e-4f);

    for (const HeightmapParams& bad :
         {HeightmapParams{0, 6, 0.5f}, {-1, 6, 0.5f}, {4, 0, 0.5f}, {4, 17, 0.5f}, {4, 6, kNan},
          {4, 6, kInf}}) {
        CHECK(throws([&] { return heightmap(bad, 1, 1); }));
    }
    CHECK(throws([] { return heightmap({}, 1, 0); }));
}

static void test_biomes() {
    // Flat images. A height that is equal to a limit belongs to the biome above the limit.
    BiomesParams params{0.125f, 0.25f, 0.375f, 0.625f, 0.75f};
    const auto flat = [&](std::initializer_list<float> heights, Biome biome) {
        for (const float height : heights) {
            CHECK(is(biomes(fill(1, height), params, 3), 0, 0, biome));
            CHECK(is(biomes(fill(5, height), params, 3), 4, 2, biome));
        }
    };
    flat({kNan, -kInf, 0.0f, 0.124f}, Biome::deep_water);
    flat({0.125f, 0.249f}, Biome::shallow_water);
    flat({0.25f, 0.374f}, Biome::sand);
    flat({0.625f, 0.749f}, Biome::rock);
    flat({0.75f, 1.0f, kInf}, Biome::snow);
    params.forest = 0.0f;
    flat({0.375f, 0.624f}, Biome::forest);
    params.forest = 1.0f;
    flat({0.375f, 0.624f}, Biome::grass);

    // A ridge with a slope of 1 at each size, in x and in y. With a wrap, the foot at 0 is flat and
    // the last pixel has the full slope. With a clamp, both have a slope of 0.5.
    for (const int size : {8, 64}) {
        Image across(size, 1);
        Image down(size, 1);
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
                across.at(x, y, 0) = down.at(y, x, 0) =
                    0.375f + static_cast<float>(std::min(x, size - x)) / static_cast<float>(size);
        for (const float limit : {0.4f, 0.9f, 1.1f}) {
            params.rock_slope = limit;
            const Biome side = limit < 1.0f ? Biome::rock : Biome::grass;
            for (const int i : {size / 8, size - 1}) {
                CHECK(is(biomes(across, params, 3), i, 0, side));
                CHECK(is(biomes(down, params, 3), 0, i, side));
            }
            CHECK(is(biomes(across, params, 3), 0, 0, Biome::grass));
            CHECK(is(biomes(down, params, 3), 0, 0, Biome::grass));
        }
    }

    // At size 2 both neighbors are the same pixel, so the slope is 0.
    Image pair = fill(2, 0.375f);
    pair.at(1, 0, 0) = 0.5f;
    pair.at(0, 1, 0) = 0.5625f;
    params.rock_slope = 0.0f;
    for (int i = 0; i < 4; ++i) CHECK(is(biomes(pair, params, 3), i % 2, i / 2, Biome::grass));

    const Image height = heightmap({}, 42, 64);
    const Image out = biomes(height, {}, 42);
    CHECK(out.size() == 64 && out.channels() == 3);
    for (const float value : out.data()) CHECK(value >= 0.0f && value <= 1.0f);
    CHECK(out.data() == biomes(height, {}, 42).data());
    CHECK(out.data() != biomes(height, {}, 43).data());
    CHECK(checksum(out) == 0xe2bdd4cc0cd5e6c1u);
    CHECK(tiles(biomes(fill(64, 0.5f), {}, 42)));  // Only the moisture makes a change here.

    const auto rejects = [](const BiomesParams& bad) {
        return throws([&] { return biomes(Image(1, 1), bad, 1); });
    };
    CHECK(throws([] { return biomes(Image(1, 3), {}, 1); }));
    CHECK(rejects({0.3f, 0.2f, 0.4f, 0.6f, 0.8f}));
    CHECK(rejects({0.1f, 0.5f, 0.4f, 0.6f, 0.8f}));
    CHECK(rejects({0.1f, 0.2f, 0.7f, 0.6f, 0.8f}));
    CHECK(rejects({0.1f, 0.2f, 0.4f, 0.9f, 0.8f}));
    CHECK(!rejects({0.5f, 0.5f, 0.5f, 0.5f, 0.5f}));
    for (const auto field : {&BiomesParams::deep_water, &BiomesParams::shallow_water,
                             &BiomesParams::sand, &BiomesParams::rock, &BiomesParams::snow,
                             &BiomesParams::rock_slope, &BiomesParams::forest}) {
        for (const float value : {kNan, kInf, -1.0f}) {
            BiomesParams bad;
            bad.*field = value;
            CHECK(rejects(bad));
        }
    }
    BiomesParams bad;
    bad.moisture_scale = 0;
    CHECK(rejects(bad));
}

static double sum(const Image& image) {
    double total = 0.0;
    for (const float value : image.data()) total += double{value};
    return total;
}

static void test_erode() {
    const Image height = heightmap({}, 42, 64);
    const Image out = erode(height, {}, 42);
    CHECK(out.size() == 64 && out.channels() == 1);
    CHECK(out.data() != height.data());
    for (const float value : out.data()) CHECK(value >= 0.0f && value <= 1.0f);
    CHECK(out.data() == erode(height, {}, 42).data());
    CHECK(out.data() != erode(height, {}, 43).data());
    CHECK(checksum(out) == 0xd00c8d34de182437u);
    CHECK(tiles(out));

    ErodeParams none;
    none.density = 0.0f;
    CHECK(erode(height, none, 42).data() == height.data());
    CHECK(erode(fill(1, 0.3f), {}, 42).data() == fill(1, 0.3f).data());
    for (const float value : {0.0f, 0.3f, 1.0f})
        CHECK(erode(fill(16, value), {}, 42).data() == fill(16, value).data());

    // A cone: the peak gets lower, the foot gets higher, and no material is lost.
    Image cone(64, 1);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            const float dx = static_cast<float>(x - 32);
            const float dy = static_cast<float>(y - 32);
            cone.at(x, y, 0) = std::max(0.1f, 0.9f - std::sqrt(dx * dx + dy * dy) / 32.0f);
        }
    const Image worn = erode(cone, {}, 42);
    CHECK(worn.at(32, 32, 0) < cone.at(32, 32, 0) - 0.01f);
    double foot = 0.0;
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            if (cone.at(x, y, 0) == 0.1f) foot += double{worn.at(x, y, 0)} - 0.1f;
    CHECK(foot > 0.1);
    CHECK(std::fabs(sum(worn) - sum(cone)) < 1e-3);

    // A ramp goes down to the border from each of the 4 sides. The land behind the border is flat
    // at 0. Each run has 1 droplet, so only a droplet that wraps can carry material to the third
    // line behind the border.
    ErodeParams one;
    one.radius = 0;
    one.lifetime = 12;  // Too short to go around the tile the other way.
    one.density = 1.0f / 256.0f;
    for (const bool flip : {false, true}) {
        for (const bool swap : {false, true}) {
            const auto line = [&](Image& image, int i, int j) -> float& {
                const int k = flip ? 31 - i : i;
                return swap ? image.at(j, k, 0) : image.at(k, j, 0);
            };
            Image ramp(32, 1);
            for (int j = 0; j < 32; ++j)
                for (int i = 24; i < 32; ++i) line(ramp, i, j) = static_cast<float>(32 - i) / 10.0f;
            float behind = 0.0f;
            for (std::uint64_t seed = 0; seed < 32; ++seed) {
                Image carried = erode(ramp, one, seed);
                for (int j = 0; j < 32; ++j) behind += line(carried, 2, j);
            }
            CHECK(behind > 0.0f);
        }
    }

    // Bad heights, and a brush that is larger than the image.
    ErodeParams wide;
    wide.radius = 16;
    for (const int size : {1, 2, 3, 16}) {
        Image dirty = heightmap({}, 42, size);
        int i = 0;
        for (const float value : {kNan, kInf, -kInf, 1e38f, -1e38f}) {
            dirty.at(i % size, i / size % size, 0) = value;
            ++i;
        }
        const Image clean = erode(dirty, wide, 42);
        for (const float value : clean.data()) CHECK(value >= 0.0f && value <= 1.0f);
    }
    CHECK(erode(fill(1, kNan), {}, 1).at(0, 0, 0) == 0.0f);
    CHECK(erode(fill(1, kInf), {}, 1).at(0, 0, 0) == 1.0f);

    const auto rejects = [](const ErodeParams& bad) {
        return throws([&] { return erode(Image(1, 1), bad, 1); });
    };
    CHECK(throws([] { return erode(Image(1, 3), {}, 1); }));
    for (const auto field : {&ErodeParams::density, &ErodeParams::inertia, &ErodeParams::capacity,
                             &ErodeParams::erosion, &ErodeParams::deposition,
                             &ErodeParams::evaporation}) {
        for (const float value : {kNan, kInf, -0.1f, 1.1f}) {
            if (field == &ErodeParams::capacity && value == 1.1f) continue;
            ErodeParams bad;
            bad.*field = value;
            CHECK(rejects(bad));
        }
    }
    for (const auto& [radius, lifetime] : {std::pair{-1, 64}, {17, 64}, {3, 0}, {3, 1025}}) {
        ErodeParams bad;
        bad.radius = radius;
        bad.lifetime = lifetime;
        CHECK(rejects(bad));
    }
}

int main() {
    test_heightmap();
    test_biomes();
    test_erode();
    return 0;
}
