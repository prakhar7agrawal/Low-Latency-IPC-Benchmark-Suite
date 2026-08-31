
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace shm_ipc {


inline constexpr std::size_t kCacheLine = 64;

template <typename T, std::size_t Capacity>
struct ShmSpscQueue {
    static_assert(std::is_trivially_copyable_v<T>,
                  "T must be trivially copyable to live in shared memory");
    static_assert(Capacity > 0 && (Capacity & (Capacity - 1)) == 0,
                  "Capacity must be a power of two");

    std::atomic<uint32_t> initialized_;

    
    alignas(kCacheLine) std::atomic<uint64_t> head_;  // producer writes
    alignas(kCacheLine) std::atomic<uint64_t> tail_;  // consumer writes
    
    alignas(kCacheLine) T slots_[Capacity];

    // ---- Producer side ------------------------------------------------------
    // Returns false if the queue is full. Never blocks.
    bool try_push(const T& value) noexcept {
     
        const uint64_t head = head_.load(std::memory_order_relaxed);

        const uint64_t tail = tail_.load(std::memory_order_acquire);

        if (head - tail >= Capacity) {
            return false;  // full
        }

        std::memcpy(&slots_[head & (Capacity - 1)], &value, sizeof(T));

        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    // ---- Consumer side ------------------------------------------------------
    // Returns false if the queue is empty. Never blocks.
    bool try_pop(T& out) noexcept {
        const uint64_t tail = tail_.load(std::memory_order_relaxed);

        const uint64_t head = head_.load(std::memory_order_acquire);

        if (tail == head) {
            return false;  // empty
        }

     
        std::memcpy(&out, &slots_[tail & (Capacity - 1)], sizeof(T));

        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

    std::size_t size_approx() const noexcept {
        const uint64_t h = head_.load(std::memory_order_acquire);
        const uint64_t t = tail_.load(std::memory_order_acquire);
        return static_cast<std::size_t>(h - t);
    }

    static constexpr std::size_t capacity() noexcept { return Capacity; }
};

}  // namespace shm_ipc
