// Rows of an image split over a few threads: the stocking generator's (stockings_gen.h, stocking_tiles.h) worker thread
// in the game, and the host tools. Pure C++.
#pragma once
#include <algorithm>
#include <thread>
#include <vector>

// Runs work(begin, end) over rows 0..count in up to kMaxThreads threads, each range a multiple of `step` rows (a chunk of
// the coordinate map) but the last. The rows' results go to disjoint places, so the outcome is that of one thread.
#ifndef STOCKING_THREADS
#define STOCKING_THREADS 4 // a 32-bit game process: a few workers, each with its own scratch (the host bench sets 1)
#endif
constexpr unsigned kMaxThreads = STOCKING_THREADS;
// The threads a split takes at most: kMaxThreads, fewer on a machine with fewer.
inline unsigned worker_threads() { return std::min<unsigned>(kMaxThreads, std::max(1u, std::thread::hardware_concurrency())); }
template <class Work>
inline void parallel_rows(int count, int step, Work work) {
    int units = (count + step - 1) / step, threads = (int)worker_threads();
    threads = std::min(threads, units);
    if (threads <= 1)
        return work(0, count);
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; t++) {
        int a = units * t / threads * step, b = std::min(count, units * (t + 1) / threads * step);
        pool.emplace_back([=, &work] { work(a, b); });
    }
    for (std::thread &t : pool)
        t.join();
}
// parallel_rows in `bands` bands one after another, after(end row) between them (progress, from the calling thread).
template <class Work, class After>
inline void parallel_bands(int count, int bands, Work work, After after) {
    for (int b = 0; b < bands; b++) {
        int y0 = count * b / bands, y1 = count * (b + 1) / bands;
        if (y1 > y0)
            parallel_rows(y1 - y0, 1, [&](int a, int z) { work(y0 + a, y0 + z); });
        after(y1);
    }
}
