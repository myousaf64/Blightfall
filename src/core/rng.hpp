#pragma once

#include <cstdint>

// PCG32 (XSH RR 64/32). Same output as pcg32_srandom_r and pcg32_random_r from pcg-random.org.
class Rng {
public:
    explicit Rng(std::uint64_t seed, std::uint64_t stream = 0) : inc_((stream << 1) | 1u) {
        next_u32();
        state_ += seed;
        next_u32();
    }

    std::uint32_t next_u32() {
        const std::uint64_t old = state_;
        state_ = old * 6364136223846793005ULL + inc_;
        const std::uint32_t xorshifted = static_cast<std::uint32_t>(((old >> 18) ^ old) >> 27);
        const std::uint32_t rot = static_cast<std::uint32_t>(old >> 59);
        return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
    }

    // [0, 1). A float holds 24 bits exactly, so the result never rounds to 1.
    float next_float() {
        return static_cast<float>(next_u32() >> 8) * 0x1p-24f;
    }

private:
    std::uint64_t state_ = 0;
    std::uint64_t inc_;
};
