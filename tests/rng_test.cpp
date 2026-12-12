#include "check.hpp"
#include "core/rng.hpp"

#include <cstdint>
#include <vector>

static std::vector<std::uint32_t> draw(Rng rng) {
    std::vector<std::uint32_t> values;
    for (int i = 0; i < 1000; ++i) {
        values.push_back(rng.next_u32());
    }
    return values;
}

int main() {
    // Round 1 of the official pcg32-demo: seed 42, stream 54.
    Rng reference(42, 54);
    for (std::uint32_t expected : {0xa15c02b7u, 0x7b47f409u, 0xba1d3330u,
                                   0x83d2f293u, 0xbfa4784bu, 0xcbed606eu}) {
        CHECK(reference.next_u32() == expected);
    }

    CHECK(draw(Rng(42)) == draw(Rng(42)));
    CHECK(draw(Rng(42)) != draw(Rng(43)));
    CHECK(draw(Rng(42, 1)) != draw(Rng(42, 2)));

    // The float is exactly the top 24 bits divided by 2^24.
    CHECK(Rng(42, 54).next_float() == static_cast<float>(0xa15c02) / 16777216.0f);
    Rng rng(42);
    for (int i = 0; i < 1000000; ++i) {
        const float value = rng.next_float();
        CHECK(value >= 0.0f && value < 1.0f);
    }
    return 0;
}
