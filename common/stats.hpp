
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace ipcbench {

struct Stats {
    uint64_t count = 0;
    double throughput_mmsg_per_s = 0.0;
    double mean_ns   = 0.0;
    double stddev_ns = 0.0;
    double p50_ns    = 0.0;
    double p90_ns    = 0.0;
    double p99_ns    = 0.0;
    double p999_ns   = 0.0;
    double p9999_ns  = 0.0;
    double max_ns    = 0.0;
};

inline Stats compute_stats(std::vector<uint64_t>& lats_ticks,
                           double ticks_per_ns,
                           double wall_seconds) {
    Stats s;
    if (lats_ticks.empty()) return s;

    std::sort(lats_ticks.begin(), lats_ticks.end());
    auto pct_ticks = [&](double p) -> uint64_t {
        std::size_t idx = static_cast<std::size_t>(p * (lats_ticks.size() - 1));
        return lats_ticks[idx];
    };

    s.count = lats_ticks.size();
    s.throughput_mmsg_per_s = static_cast<double>(s.count) / wall_seconds / 1e6;

    // mean / stddev on the tick series, converted once at the end.
    double sum = 0.0;
    for (uint64_t v : lats_ticks) sum += static_cast<double>(v);
    const double mean_ticks = sum / static_cast<double>(s.count);
    double var = 0.0;
    for (uint64_t v : lats_ticks) {
        const double d = static_cast<double>(v) - mean_ticks;
        var += d * d;
    }
    var /= static_cast<double>(s.count);

    s.mean_ns   = mean_ticks / ticks_per_ns;
    s.stddev_ns = std::sqrt(var) / ticks_per_ns;
    s.p50_ns    = pct_ticks(0.50)    / ticks_per_ns;
    s.p90_ns    = pct_ticks(0.90)    / ticks_per_ns;
    s.p99_ns    = pct_ticks(0.99)    / ticks_per_ns;
    s.p999_ns   = pct_ticks(0.999)   / ticks_per_ns;
    s.p9999_ns  = pct_ticks(0.9999)  / ticks_per_ns;
    s.max_ns    = static_cast<double>(lats_ticks.back()) / ticks_per_ns;
    return s;
}

inline void print_stats_human(const Stats& s, const std::string& label) {
    std::printf("=== %s ===\n", label.c_str());
    std::printf("  messages       : %llu\n", (unsigned long long)s.count);
    std::printf("  throughput     : %.3f M msg/s\n", s.throughput_mmsg_per_s);
    std::printf("  latency mean   : %.1f ns (stddev %.1f)\n", s.mean_ns, s.stddev_ns);
    std::printf("  latency p50    : %.1f ns\n", s.p50_ns);
    std::printf("  latency p90    : %.1f ns\n", s.p90_ns);
    std::printf("  latency p99    : %.1f ns\n", s.p99_ns);
    std::printf("  latency p99.9  : %.1f ns\n", s.p999_ns);
    std::printf("  latency p99.99 : %.1f ns\n", s.p9999_ns);
    std::printf("  latency max    : %.1f ns\n", s.max_ns);
}

inline void append_csv_row(const std::string& path,
                           const std::string& label,
                           const Stats& s) {
    struct stat st;
    const bool needs_header = (::stat(path.c_str(), &st) != 0);
    FILE* f = std::fopen(path.c_str(), "a");
    if (!f) {
        std::perror("fopen csv");
        return;
    }
    if (needs_header) {
        std::fprintf(f,
            "label,count,throughput_mmsg_per_s,mean_ns,stddev_ns,"
            "p50_ns,p90_ns,p99_ns,p999_ns,p9999_ns,max_ns\n");
    }
    std::fprintf(f,
        "%s,%llu,%.3f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f\n",
        label.c_str(),
        (unsigned long long)s.count,
        s.throughput_mmsg_per_s,
        s.mean_ns, s.stddev_ns,
        s.p50_ns, s.p90_ns, s.p99_ns,
        s.p999_ns, s.p9999_ns, s.max_ns);
    std::fclose(f);
}

}  // namespace ipcbench
