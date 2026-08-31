#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace ipcbench {

struct BenchArgs {
    uint64_t messages = 2'000'000;
    uint64_t warmup   = 100'000;
    std::string csv;            
    std::string label = "run";
    bool spin         = false;
};

inline void print_usage(const char* prog) {
    std::fprintf(stderr,
        "Usage: %s [options]\n"
        "  --messages N    (default 2000000)\n"
        "  --warmup N      (default 100000)\n"
        "  --csv PATH      append CSV row to PATH\n"
        "  --label NAME    label for the CSV row (default 'run')\n"
        "  --spin          non-blocking + busy-poll (pipe/uds/tcp only)\n",
        prog);
}

inline BenchArgs parse_args(int argc, char** argv) {
    BenchArgs a;
    for (int i = 1; i < argc; ++i) {
        auto eq = [&](const char* s) { return std::strcmp(argv[i], s) == 0; };
        auto next = [&](const char* w) -> const char* {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "missing value for %s\n", w);
                std::exit(1);
            }
            return argv[++i];
        };
        if      (eq("--messages"))  a.messages = std::stoull(next("--messages"));
        else if (eq("--warmup"))    a.warmup   = std::stoull(next("--warmup"));
        else if (eq("--csv"))       a.csv      = next("--csv");
        else if (eq("--label"))     a.label    = next("--label");
        else if (eq("--spin"))      a.spin     = true;
        else if (eq("--help") || eq("-h")) { print_usage(argv[0]); std::exit(0); }
        else {
            std::fprintf(stderr, "unknown arg: %s\n", argv[i]);
            print_usage(argv[0]);
            std::exit(1);
        }
    }
    return a;
}

}  // namespace ipcbench
