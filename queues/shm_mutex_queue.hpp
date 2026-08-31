
#pragma once

#include <pthread.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <type_traits>

namespace ipcbench {

template <typename T, std::size_t Capacity>
struct ShmMutexQueue {
    static_assert(std::is_trivially_copyable_v<T>,
                  "T must be trivially copyable to live in shared memory");
    static_assert(Capacity > 0 && (Capacity & (Capacity - 1)) == 0,
                  "Capacity must be a power of two");

    pthread_mutex_t mtx;
    pthread_cond_t  not_empty;
    pthread_cond_t  not_full;
    uint64_t head = 0;   // producer-owned; guarded by mtx while updating
    uint64_t tail = 0;   // consumer-owned; guarded by mtx while updating
    T slots[Capacity];

    static void init(ShmMutexQueue* q) {
        pthread_mutexattr_t ma;
        pthread_mutexattr_init(&ma);
        pthread_mutexattr_setpshared(&ma, PTHREAD_PROCESS_SHARED);
        if (pthread_mutex_init(&q->mtx, &ma) != 0) {
            throw std::runtime_error("pthread_mutex_init failed");
        }
        pthread_mutexattr_destroy(&ma);

        pthread_condattr_t ca;
        pthread_condattr_init(&ca);
        pthread_condattr_setpshared(&ca, PTHREAD_PROCESS_SHARED);
        if (pthread_cond_init(&q->not_empty, &ca) != 0 ||
            pthread_cond_init(&q->not_full,  &ca) != 0) {
            throw std::runtime_error("pthread_cond_init failed");
        }
        pthread_condattr_destroy(&ca);

        q->head = 0;
        q->tail = 0;
    }

    // Blocking push. Waits on `not_full` if the queue is at capacity.
    void push(const T& v) noexcept {
        pthread_mutex_lock(&mtx);
        while (head - tail >= Capacity) {
            pthread_cond_wait(&not_full, &mtx);
        }
        std::memcpy(&slots[head & (Capacity - 1)], &v, sizeof(T));
        ++head;
        const bool was_empty = ((head - tail) == 1);
        pthread_mutex_unlock(&mtx);
        if (was_empty) pthread_cond_signal(&not_empty);
    }

    // Blocking pop. Waits on `not_empty` if the queue is empty.
    void pop(T& out) noexcept {
        pthread_mutex_lock(&mtx);
        while (head == tail) {
            pthread_cond_wait(&not_empty, &mtx);
        }
        std::memcpy(&out, &slots[tail & (Capacity - 1)], sizeof(T));
        ++tail;
        // Symmetric: signal only when we transition full -> not-full.
        const bool was_full = ((head - tail) == (Capacity - 1));
        pthread_mutex_unlock(&mtx);
        if (was_full) pthread_cond_signal(&not_full);
    }
};

}  // namespace ipcbench
