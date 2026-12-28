#include "Parallel.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#ifdef _WIN32 // without all of windows.h
extern "C" __declspec(dllimport) void *__stdcall GetCurrentThread();
extern "C" __declspec(dllimport) int __stdcall SetThreadPriority(void *, int);
#endif

namespace impact
{
namespace
{
// The picture on the screen comes first. macOS sees to that by itself, because it can tell which threads draw.
void giveWay()
{
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), -1); // below normal
#endif
}

struct Loop
{
    const std::function<void(int, int)> *work = nullptr;
    int count = 0, block = 1;
    std::atomic<int> next{0}, helpers{0}; // helpers: threads that may still be at it, besides the one that asked
    void run()
    {
        for (int from = next.fetch_add(block); from < count; from = next.fetch_add(block))
            (*work)(from, std::min(count, from + block));
    }
};

// Tries for a while before it gives up. The next loop mostly comes sooner than a thread can go to sleep and wake up again.
template <typename Test> bool soon(const Test &test)
{
    const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(50);
    do
        for (int i = 0; i < 64; ++i)
            if (test())
                return true;
    while (std::chrono::steady_clock::now() < until);
    return false;
}

// A thread that helps with one loop after the other.
struct Hand
{
    std::atomic<Loop *> asked{nullptr};
    std::mutex lock;
    std::condition_variable wake;
    bool sleeps = false; // guarded by the lock
    void ask(Loop &loop)
    {
        asked.store(&loop);
        const std::lock_guard hold(lock);
        if (sleeps)
            wake.notify_one();
    }
    Loop *next()
    {
        const auto here = [this] { return asked.load(std::memory_order_relaxed) != nullptr; };
        if (!soon(here))
        {
            std::unique_lock hold(lock);
            sleeps = true;
            wake.wait(hold, here);
            sleeps = false;
        }
        return asked.exchange(nullptr);
    }
};

// Never taken down, because the end of a program is too late to wait for threads.
class Crew
{
  public:
    void share(Loop &loop, int helpers)
    {
        // Several simulations may be at work at the same time, some of them with loops that take long.
        const std::size_t most = 3 * std::max<std::size_t>(1, std::thread::hardware_concurrency());
        std::array<Hand *, 64> mine{};
        std::size_t count = 0;
        {
            const std::lock_guard hold(m_lock);
            for (; count < std::min(static_cast<std::size_t>(helpers), mine.size()); ++count)
            {
                if (m_idle.empty())
                {
                    if (m_all.size() >= most)
                        break;
                    m_all.push_back(std::make_unique<Hand>());
                    std::thread([this, hand = m_all.back().get()] { giveWay(), help(*hand); }).detach();
                    m_idle.push_back(m_all.back().get());
                }
                mine[count] = m_idle.back(), m_idle.pop_back();
            }
        }
        loop.helpers.store(static_cast<int>(count));
        for (std::size_t i = 0; i < count; ++i)
            mine[i]->ask(loop);
        loop.run();
        // Whoever has not started by now need not come.
        for (std::size_t i = 0; i < count; ++i)
            if (Loop *still = &loop; mine[i]->asked.compare_exchange_strong(still, nullptr))
            {
                const std::lock_guard hold(m_lock);
                m_idle.push_back(mine[i]);
                loop.helpers.fetch_sub(1);
            }
        const auto alone = [&] { return loop.helpers.load() == 0; };
        if (!soon(alone))
        {
            std::unique_lock hold(m_lock);
            m_done.wait(hold, alone);
        }
    }

  private:
    void help(Hand &hand)
    {
        while (true)
        {
            Loop *loop = hand.next();
            if (!loop) // called off
                continue;
            loop->run();
            {
                const std::lock_guard hold(m_lock);
                m_idle.push_back(&hand);
            }
            if (loop->helpers.fetch_sub(1) == 1) // the loop may be gone from here on
            {
                { const std::lock_guard hold(m_lock); }
                m_done.notify_all();
            }
        }
    }

    std::mutex m_lock;
    std::condition_variable m_done;
    std::vector<std::unique_ptr<Hand>> m_all;
    std::vector<Hand *> m_idle;
};
} // namespace

void parallel(int threads, int count, const std::function<void(int, int)> &work, int smallest)
{
    const int block = std::max(smallest, count / (std::max(threads, 1) * 16)), helpers = std::min(threads, (count + block - 1) / block) - 1;
    if (helpers < 1 || (count < 16 * smallest && smallest > 1))
        return work(0, count);
    static Crew &crew = *new Crew;
    Loop loop;
    loop.work = &work, loop.count = count, loop.block = block;
    crew.share(loop, helpers);
}
} // namespace impact
