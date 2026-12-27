#pragma once

#include <atomic>

namespace impact
{
// Shared between a long calculation and whoever waits for it.
struct Work
{
    std::atomic<float> done{0};     // how far it has got, from 0 to 1
    std::atomic<bool> stop{false}; // set this when nobody needs it any more. It returns soon, with a result to throw away
};
} // namespace impact
