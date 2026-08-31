
#pragma once

#include "cli.hpp"
#include "clock.hpp"
#include "message.hpp"
#include "stats.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>

namespace ipcbench {

inline void set_nonblock(int fd) {
    int fl = ::fcntl(fd, F_GETFL);
    ::fcntl(fd, F_SETFL, fl | O_NONBLOCK);
}

// Runs in the child process. Sends warmup + messages Messages to `wfd`.
inline void fd_producer_role(int wfd, const BenchArgs& a) {
    if (a.spin) set_nonblock(wfd);

    Message m{};
    const uint64_t total = a.warmup + a.messages;
    for (uint64_t i = 0; i < total; ++i) {
        m.seq = i;
        m.tsc_at_send = rdtsc();
        const char* p = reinterpret_cast<const char*>(&m);
        std::size_t left = sizeof(m);
        while (left > 0) {
            ssize_t w = ::write(wfd, p, left);
            if (w < 0) {
                if (errno == EAGAIN || errno == EINTR) continue;
                std::perror("producer write");
                std::_Exit(1);
            }
            p    += w;
            left -= static_cast<std::size_t>(w);
        }
    }
}

// Runs in the parent process. Receives warmup + messages Messages from `rfd`.
inline Stats fd_consumer_role(int rfd, const BenchArgs& a, double ticks_per_ns) {
    if (a.spin) set_nonblock(rfd);

    std::vector<uint64_t> lats;
    lats.reserve(a.messages);
    Message m{};
    uint64_t expected = 0;
    const uint64_t total = a.warmup + a.messages;
    std::chrono::steady_clock::time_point post_warmup{};

    for (uint64_t i = 0; i < total; ++i) {
        char* p = reinterpret_cast<char*>(&m);
        std::size_t left = sizeof(m);
        while (left > 0) {
            ssize_t r = ::read(rfd, p, left);
            if (r < 0) {
                if (errno == EAGAIN || errno == EINTR) continue;
                std::perror("consumer read");
                std::_Exit(1);
            }
            if (r == 0) {
                std::fprintf(stderr, "unexpected EOF at msg %llu\n",
                             (unsigned long long)i);
                std::_Exit(1);
            }
            p    += r;
            left -= static_cast<std::size_t>(r);
        }
        const uint64_t now = rdtsc();

        if (m.seq != expected) {
            std::fprintf(stderr,
                "sequence error: got %llu, expected %llu\n",
                (unsigned long long)m.seq, (unsigned long long)expected);
            std::_Exit(1);
        }
        ++expected;

        if (i == a.warmup) {
            post_warmup = std::chrono::steady_clock::now();
        }
        if (i >= a.warmup) {
            lats.push_back(now - m.tsc_at_send);
        }
    }

    const auto end = std::chrono::steady_clock::now();
    const double sec =
        std::chrono::duration_cast<std::chrono::duration<double>>(
            end - post_warmup).count();
    return compute_stats(lats, ticks_per_ns, sec);
}

}  // namespace ipcbench
