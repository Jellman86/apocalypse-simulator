#pragma once

#include <algorithm>
#include <atomic>
#include <functional>
#include <thread>
#include <vector>

namespace impact
{
// Splits a loop between threads in many small blocks, taken in turn, because dense regions take longer and
// processor cores differ in speed.
inline void parallel(int threads, int count, const std::function<void(int, int)> &work, int smallest = 128)
{
    if (threads <= 1 || count < 16 * smallest)
        if (threads <= 1 || smallest > 1)
            return work(0, count);
    const int block = std::max(smallest, count / (threads * 16));
    std::atomic<int> next{0};
    const auto run = [&] {
        for (int from = next.fetch_add(block); from < count; from = next.fetch_add(block))
            work(from, std::min(count, from + block));
    };
    std::vector<std::thread> pool;
    for (int i = 1; i < threads; ++i)
        pool.emplace_back(run);
    run();
    for (std::thread &t : pool)
        t.join();
}
} // namespace impact
