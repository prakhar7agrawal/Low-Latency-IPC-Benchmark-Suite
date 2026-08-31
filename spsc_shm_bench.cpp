// spsc_shm_bench.cpp
// -----------------------------------------------------------------------------
// Benchmark: lock-free single-producer/single-consumer ring buffer in shared
// memory. This is the reference "best case" -- no syscalls on the hot path,
// no locks, no wakeups.
//
// The queue implementation itself (queues/shm_spsc_queue.hpp) is unchanged
// from the standalone project. What's different here:
//   1. We use MAP_ANONYMOUS|MAP_SHARED + fork(), so the parent and child
//      share the same mapping without needing shm_open + /dev/shm. This
//      makes benchmarking cleaner: no stale segments to clean up between
//      runs, and the exact same launcher pattern as pipe/uds/tcp.
//   2. Producer and consumer can be pinned to specific cores via --pin-*.
//   3. Warmup phase excluded from stats.
//   4. Consumer records rdtsc at pop time, subtracts message.tsc_at_send,
//      and computes percentiles across the post-warmup portion.
//
// Expected result on a modern x86-64 box, pinned to two same-socket cores:
//   throughput ~50-200 M msg/s, p50 latency ~50-150 ns.
// -----------------------------------------------------------------------------

#include "common/cli.hpp"
#include "common/clock.hpp"
#include "common/message.hpp"
#include "common/stats.hpp"
#include "queues/shm_spsc_queue.hpp"

#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>

using namespace ipcbench;
using Queue = shm_ipc::ShmSpscQueue<Message, 1024>;

static void producer_role(Queue* q, const BenchArgs& a) {
    Message m{};
    const uint64_t total = a.warmup + a.messages;
    for (uint64_t i = 0; i < total; ++i) {
        m.seq = i;
        m.tsc_at_send = rdtsc();
        // Tight spin on backpressure -- fine for a benchmark.
        while (!q->try_push(m)) { /* spin */ }
    }
}

static Stats consumer_role(Queue* q, const BenchArgs& a, double ticks_per_ns) {
    std::vector<uint64_t> lats;
    lats.reserve(a.messages);
    Message m{};
    uint64_t expected = 0;
    const uint64_t total = a.warmup + a.messages;
    std::chrono::steady_clock::time_point post_warmup{};

    for (uint64_t i = 0; i < total; ++i) {
        while (!q->try_pop(m)) { /* spin */ }
        const uint64_t now = rdtsc();
        if (m.seq != expected) {
            std::fprintf(stderr,
                "sequence error: got %llu expected %llu\n",
                (unsigned long long)m.seq, (unsigned long long)expected);
            std::_Exit(1);
        }
        ++expected;
        if (i == a.warmup) post_warmup = std::chrono::steady_clock::now();
        if (i >= a.warmup) lats.push_back(now - m.tsc_at_send);
    }

    const auto end = std::chrono::steady_clock::now();
    const double sec =
        std::chrono::duration_cast<std::chrono::duration<double>>(
            end - post_warmup).count();
    return compute_stats(lats, ticks_per_ns, sec);
}

int main(int argc, char** argv) {
    const auto a = parse_args(argc, argv);
    const double ticks_per_ns = calibrate_ticks_per_ns();

    // Anonymous shared mapping: shared across fork(), zero-filled, no file.
    void* mem = ::mmap(nullptr, sizeof(Queue),
                       PROT_READ | PROT_WRITE,
                       MAP_ANONYMOUS | MAP_SHARED, -1, 0);
    if (mem == MAP_FAILED) { std::perror("mmap"); return 1; }

    Queue* q = static_cast<Queue*>(mem);
    // Explicitly construct the atomics at their addresses. The mapping is
    // zero-filled so the underlying storage is already 0, but placement-new
    // makes the C++ object model happy.
    new (&q->initialized_) std::atomic<uint32_t>(2);
    new (&q->head_)        std::atomic<uint64_t>(0);
    new (&q->tail_)        std::atomic<uint64_t>(0);

    const pid_t pid = ::fork();
    if (pid < 0) { std::perror("fork"); return 1; }
    if (pid == 0) {
        // Child: producer.
        producer_role(q, a);
        std::_Exit(0);
    }
    // Parent: consumer.
    const Stats s = consumer_role(q, a, ticks_per_ns);
    int status;
    ::waitpid(pid, &status, 0);

    print_stats_human(s, a.label);
    if (!a.csv.empty()) append_csv_row(a.csv, a.label, s);

    ::munmap(mem, sizeof(Queue));
    return 0;
}
