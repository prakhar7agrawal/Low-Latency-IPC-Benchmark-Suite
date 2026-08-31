#pragma once

#include <chrono>
#include <cstdint>
#include <thread>

namespace ipcbench {

// x86-64: read the raw TSC via inline asm. One instruction, ~5-30 cycles.
inline uint64_t rdtsc() noexcept {
    unsigned int lo, hi;
    __asm__ __volatile__("rdtsc" : "=a"(lo), "=d"(hi));
    return (static_cast<uint64_t>(hi) << 32) | lo;
}

inline double calibrate_ticks_per_ns() {
    const auto t0_wall = std::chrono::steady_clock::now();
    const uint64_t t0_tsc = rdtsc();
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    const uint64_t t1_tsc = rdtsc();
    const auto t1_wall = std::chrono::steady_clock::now();

    const double ns = static_cast<double>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            t1_wall - t0_wall).count());
    return static_cast<double>(t1_tsc - t0_tsc) / ns;
}

}  // namespace ipcbench
