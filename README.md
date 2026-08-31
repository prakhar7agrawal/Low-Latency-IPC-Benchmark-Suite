# IPC Benchmark Suite

A head-to-head latency + throughput comparison of five inter-process
communication mechanisms on Linux, all moving the same 64-byte messages
between two separate processes. Every mechanism is measured through the same
harness (same message struct, same TSC-based timing, same percentile
computation, same CSV output), so the only thing that varies between rows in
the final table is the transport itself.

## Mechanisms

| Binary | Transport | Sync | Notes |
|---|---|---|---|
| `spsc_shm_bench` | Anonymous shared memory (`mmap`) | Lock-free atomics | Reference: fastest possible; no syscalls on hot path |
| `mutex_shm_bench` | Anonymous shared memory (`mmap`) | pthread mutex + condvar (PROCESS_SHARED) | Same transport as SPSC; isolates the cost of blocking sync |
| `pipe_bench` | Anonymous pipe | Blocking `read()`/`write()`; `--spin` toggles nonblocking + busy-poll | The classic UNIX IPC |
| `uds_bench` | Unix domain socket (SOCK_STREAM via `socketpair`) | Same as pipe | Socket bookkeeping over the same in-kernel byte-stream idea |
| `tcp_bench` | TCP over 127.0.0.1 with `TCP_NODELAY` | Same as pipe | Full TCP stack even on loopback; upper bound of the comparison |

## Why these five, specifically

The point of the mutex+condvar shared-memory queue isn't to be "another
queue" — it's the crucial control experiment. Shared memory alone isn't why
the SPSC ring buffer wins; it wins because it never enters the kernel. The
mutex+condvar queue lives in the same shared memory (`mmap` + fork) and is
still orders of magnitude slower on p50 and p99, purely because of the futex
sleep/wake on every empty/full transition. That's the argument the whole
suite is built to make.

TCP loopback is included as the "what if this had to be a real network
protocol" upper bound. Even on 127.0.0.1 you pay the full TCP state machine
— sequence numbers, checksums, socket buffers, and (unless you set
`TCP_NODELAY`) Nagle's algorithm, which can add ~40 ms to a latency
benchmark. `TCP_NODELAY` is set on both sides in this suite.

## Requirements

- Linux (uses `MAP_ANONYMOUS`, `PTHREAD_PROCESS_SHARED`, `socketpair`).
- C++17 compiler (g++/clang++).
- Python 3 (for the aggregator).
- At least 2 CPUs. The busy-spin benchmarks (SPSC, `--spin` variants) burn
  100% of one CPU on each side; on a 1-CPU system they starve each other
  and produce nonsense numbers.

## Build

```bash
make            # builds all five benchmarks
make tsan       # ThreadSanitizer build for the SPSC atomics
make clean
```

## Run one benchmark

```bash
./spsc_shm_bench --messages 2000000 --warmup 500000 \
                 --csv results.csv --label spsc-shm
```

Common flags on every benchmark:

- `--messages N` — total messages (default 2 M)
- `--warmup N` — discarded from stats (default 100 k in the binary; 500 k in `run_all.sh`)
- `--csv PATH` — append one row to PATH (creates a header if new)
- `--label NAME` — label for the CSV row
- `--spin` — pipe/uds/tcp only: nonblocking + busy-poll instead of blocking

## Run everything and aggregate

```bash
./run_all.sh
```

That runs all five mechanisms (blocking versions), writes `results.csv`, and
prints the comparison table sorted by p50 latency.

Override defaults via env vars:

```bash
N=5000000 WARMUP=1000000 ./run_all.sh
```

## What to expect

**Rough p50 latency order on a typical Linux laptop:**

1. `spsc-shm`  — hundreds of nanoseconds to a few microseconds
2. `mutex-shm` — tens to hundreds of microseconds
3. `pipe`      — tens of microseconds
4. `uds`       — tens to hundreds of microseconds
5. `tcp`       — tens of microseconds p50 but very fat tail (TCP timers)

Absolute numbers vary heavily by CPU, background load, and CPU frequency
governor. Relative ordering is more meaningful than absolute values.

## The story the numbers tell

Three things become visible when you sort the CSV:

1. **Shared memory ≠ fast on its own.** `mutex-shm` uses shared memory too
   but is 10–100× slower than `spsc-shm`. Blocking synchronization is the
   bottleneck, not the transport.
2. **Syscalls are the second wall.** `pipe` (blocking) is much slower than
   `spsc-shm` because every message crosses the user/kernel boundary and
   the kernel copies bytes into and out of its own buffer.
3. **The network stack is another order of magnitude, even on loopback.**
   `tcp` p50 can look OK because TCP throttles itself (waits for ACKs), but
   p99.9 gets destroyed by TCP timers and congestion-control state.

## Optional: the `--spin` variants

The pipe/uds/tcp binaries all accept `--spin`, which sets the fd
non-blocking and busy-polls on `EAGAIN`. This removes kernel wakeup latency
but burns 100% CPU on both sides — the same cost model as the SPSC ring
buffer. Useful for isolating "cost of the syscall itself" from "cost of the
kernel wakeup." Not included in the default `run_all.sh` sweep because on a
CPU-constrained machine the two busy-spinning processes fight each other and
give misleading numbers. Try manually if you have spare cores:

```bash
./pipe_bench --messages 2000000 --warmup 500000 --spin --label pipe-spin
```

## Reducing measurement noise (optional)

For cleaner numbers, before benchmarking:

- Close other applications (browsers especially).
- If you have sudo, set the CPU governor to performance:
  `sudo cpupower frequency-set -g performance`
- Run each configuration 3 times and take the median-of-runs.

Without sudo, use a longer warmup (`WARMUP=500000` is the default in
`run_all.sh`) so the CPU has time to ramp up to full frequency before the
timed portion starts.

## Files

```
common/
  message.hpp     64-byte payload used by everyone
  clock.hpp       rdtsc + ticks/ns calibration
  stats.hpp       percentiles + CSV writer
  cli.hpp         arg parser
  fd_role.hpp     shared producer/consumer roles for pipe/uds/tcp
queues/
  shm_spsc_queue.hpp   lock-free SPSC ring
  shm_mutex_queue.hpp  cross-process mutex+condvar queue
spsc_shm_bench.cpp
mutex_shm_bench.cpp
pipe_bench.cpp
uds_bench.cpp
tcp_bench.cpp
run_all.sh
aggregate.py
Makefile
```
