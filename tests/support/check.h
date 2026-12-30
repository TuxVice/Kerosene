/**
 * the linux tests' one tool: CHECK names each failed condition and counts it, and RESULT ends main with the count
 */
#pragma once

#include <cstdio>

namespace kero::test {

inline int failures = 0;

}  // namespace kero::test

#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            kero::test::failures++;                                                       \
        }                                                                                 \
    } while (0)

#define RESULT()                                                                                 \
    do {                                                                                         \
        if (kero::test::failures) std::fprintf(stderr, "%d failed\n", kero::test::failures);     \
        return kero::test::failures ? 1 : 0;                                                     \
    } while (0)
