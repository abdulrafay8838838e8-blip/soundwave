#pragma once
#include <iostream>
inline int failures = 0, checks = 0;
#define CHECK(x)                                                                    \
    do {                                                                            \
        ++checks;                                                                   \
        if (!(x)) {                                                                 \
            ++failures;                                                             \
            std::cout << "FAIL " << __FILE__ << ":" << __LINE__ << "  " #x << "\n"; \
        }                                                                           \
    } while (0)
#define SECTION(name) std::cout << "- " << name << "\n"
inline int finish() {
    std::cout << checks - failures << "/" << checks << " checks passed\n";
    return failures ? 1 : 0;
}
