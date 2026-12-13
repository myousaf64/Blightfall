#include "check.hpp"
#include "ops/terrain.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>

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

int main() {
    test_heightmap();
    return 0;
}
