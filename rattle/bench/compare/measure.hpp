// What the C++ programs here share: the components, and the same timing loop as `../src/main.rt`.
#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>

inline constexpr std::int64_t entity_count = 65536;
inline constexpr std::int64_t sparse_stride = 10;
inline constexpr std::int64_t sparse_count = (entity_count + sparse_stride - 1) / sparse_stride;

template <int>
struct Component {
    std::int64_t value;
};
using C0 = Component<0>;
using C1 = Component<1>;
using C2 = Component<2>;
using C3 = Component<3>;
using C4 = Component<4>;
using C5 = Component<5>;
using C6 = Component<6>;
using C7 = Component<7>;

template <typename T>
void keep(const T& value) {
    asm volatile("" : : "r,m"(value) : "memory");
}

// Prints the nanoseconds for each of `items`, from a run of at least 200 ms.
template <typename Body>
void measure(const char* name, std::int64_t items, Body body) {
    using Clock = std::chrono::steady_clock;
    std::int64_t iterations = 1;
    for (;;) {
        const auto start = Clock::now();
        for (std::int64_t left = iterations; left > 0; --left) {
            body();
        }
        const double elapsed = std::chrono::duration<double, std::nano>(Clock::now() - start).count();
        if (elapsed >= 200e6) {
            std::printf("%s %.4f\n", name, elapsed / static_cast<double>(iterations) / static_cast<double>(items));
            return;
        }
        iterations = std::max(iterations + 1, static_cast<std::int64_t>(iterations * std::min(10.0, 280e6 / elapsed)));
    }
}
