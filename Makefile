# Makefile
# Builds every benchmark binary with the same flags so they're comparable.
#
# Requires C++17. -pthread pulls in libpthread (needed for the mutex/condvar
# queue) and enables the compiler's thread-safe code paths. -O2 is
# deliberate: we're measuring realistic optimized behavior, not debug code.

CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic -pthread -I.
LDLIBS   ?= -pthread

BINS = pipe_bench uds_bench tcp_bench spsc_shm_bench mutex_shm_bench

all: $(BINS)

pipe_bench: pipe_bench.cpp common/fd_role.hpp common/cli.hpp common/clock.hpp common/stats.hpp common/message.hpp
	$(CXX) $(CXXFLAGS) $< -o $@ $(LDLIBS)

uds_bench: uds_bench.cpp common/fd_role.hpp common/cli.hpp common/clock.hpp common/stats.hpp common/message.hpp
	$(CXX) $(CXXFLAGS) $< -o $@ $(LDLIBS)

tcp_bench: tcp_bench.cpp common/fd_role.hpp common/cli.hpp common/clock.hpp common/stats.hpp common/message.hpp
	$(CXX) $(CXXFLAGS) $< -o $@ $(LDLIBS)

spsc_shm_bench: spsc_shm_bench.cpp common/cli.hpp common/clock.hpp common/stats.hpp common/message.hpp queues/shm_spsc_queue.hpp
	$(CXX) $(CXXFLAGS) $< -o $@ $(LDLIBS)

mutex_shm_bench: mutex_shm_bench.cpp common/cli.hpp common/clock.hpp common/stats.hpp common/message.hpp queues/shm_mutex_queue.hpp
	$(CXX) $(CXXFLAGS) $< -o $@ $(LDLIBS)

# ThreadSanitizer build -- catches data races in the SPSC atomics logic.
# Only meaningful for the shared-memory benchmarks; the others use kernel
# primitives that TSan can't inspect anyway.
tsan: CXXFLAGS += -fsanitize=thread -g -O1
tsan: LDLIBS   += -fsanitize=thread
tsan: $(BINS)

clean:
	rm -f $(BINS) results.csv

.PHONY: all tsan clean
