#pragma once

#include <cstdio>
#include <cstdlib>

// Works in Release builds, where NDEBUG disables assert.
#define CHECK(...)                                                                  \
    do {                                                                            \
        if (!(__VA_ARGS__)) {                                                       \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__,   \
                         #__VA_ARGS__);                                             \
            std::exit(1);                                                           \
        }                                                                           \
    } while (false)
