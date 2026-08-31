// mutex_shm_bench.cpp
// -----------------------------------------------------------------------------
// Benchmark: cross-process mutex+condvar-guarded ring buffer, in shared
// memory. Same transport as the SPSC bench (shared memory), but blocking
// synchronization instead of lock-free atomics.
//
// This is the interesting comparison point. Both benchmarks move the bytes
// through the same shared-memory region. The SPSC version never enters the
// kernel; this version enters the kernel every time the consumer would
// otherwise have to wait (futex sleep) and every time the producer has to
// wake it (futex wake). The gap between the two isolates "cost of blocking
// synchronization" cleanly from "cost of any-other-kind-of-transport."
//
// Expected: p50 latency in the microseconds, throughput 1-3 orders of
// magnitude lower than the SPSC version. Not because shared memory is bad,
// but because every wakeup is a syscall and a context switch.
// -----------------------------------------------------------------------------

#include "common/cli.hpp"
#include "common/clock.hpp"
#include "common/message.hpp"
#include "common/stats.hpp"
#include "queues/shm_mutex_queue.hpp"

#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace ipcbench;
using Queue = ShmMutexQueue<Message, 1024>;

static void producer_role(Queue* q, const BenchArgs& a) {
    Message m{};
    const uint64_t total = a.warmup + a.messages;
    for (uint64_t i = 0; i < total; ++i) {
        m.seq = i;
        m.tsc_at_send = rdtsc();
        q->push(m);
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
        q->pop(m);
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

    void* mem = ::mmap(nullptr, sizeof(Queue),
                       PROT_READ | PROT_WRITE,
                       MAP_ANONYMOUS | MAP_SHARED, -1, 0);
    if (mem == MAP_FAILED) { std::perror("mmap"); return 1; }
    Queue* q = static_cast<Queue*>(mem);
    // Parent inits the mutex/condvar attrs to PROCESS_SHARED and zeroes the
    // cursors -- child inherits everything through the shared mapping.
    Queue::init(q);

    const pid_t pid = ::fork();
    if (pid < 0) { std::perror("fork"); return 1; }
    if (pid == 0) {
        producer_role(q, a);
        std::_Exit(0);
    }
    const Stats s = consumer_role(q, a, ticks_per_ns);
    int status;
    ::waitpid(pid, &status, 0);

    print_stats_human(s, a.label);
    if (!a.csv.empty()) append_csv_row(a.csv, a.label, s);

    ::munmap(mem, sizeof(Queue));
    return 0;
}
