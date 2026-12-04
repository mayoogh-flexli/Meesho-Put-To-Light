/* Lock-free single-producer / single-consumer ring (core 1 writes, core 0 reads). */
#pragma once
#include <stdint.h>
#include <atomic>

template <class T, unsigned N>
struct Ring {
    static_assert((N & (N - 1)) == 0, "N must be a power of two");
    T buf[N];
    std::atomic<uint32_t> head{0}, tail{0};

    __attribute__((always_inline)) bool push(const T &v)
    {
        uint32_t h = head.load(std::memory_order_relaxed);
        if (h - tail.load(std::memory_order_acquire) >= N) return false;
        buf[h & (N - 1)] = v;
        head.store(h + 1, std::memory_order_release);
        return true;
    }
    __attribute__((always_inline)) bool pop(T &v)
    {
        uint32_t t = tail.load(std::memory_order_relaxed);
        if (t == head.load(std::memory_order_acquire)) return false;
        v = buf[t & (N - 1)];
        tail.store(t + 1, std::memory_order_release);
        return true;
    }
};
