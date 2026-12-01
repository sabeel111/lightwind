#pragma once
#include <algorithm>
#include <cstdint>
#include <thread>

namespace lw {

// Splits [0, count) into one contiguous range per core. For offline work, not frames.
template <typename F> void parallel_for(uint32_t count, F f) {
    constexpr uint32_t most = 64;
    const uint32_t n = std::clamp(std::thread::hardware_concurrency(), 1u, most);
    std::thread threads[most];
    for (uint32_t t = 0; t < n; t++)
        threads[t] = std::thread([=] {
            const auto begin = static_cast<uint32_t>(uint64_t{count} * t / n);
            const auto end = static_cast<uint32_t>(uint64_t{count} * (t + 1) / n);
            for (uint32_t i = begin; i < end; i++)
                f(i);
        });
    for (uint32_t t = 0; t < n; t++)
        threads[t].join();
}

} // namespace lw
