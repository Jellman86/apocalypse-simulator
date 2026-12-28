#pragma once

#include <functional>

namespace impact
{
// Splits a loop between threads in many small blocks, taken in turn, because dense regions take longer and
// processor cores differ in speed. The threads stay for the next loop: to start new ones each time took a third of all the
// work of the simulations that step often.
void parallel(int threads, int count, const std::function<void(int, int)> &work, int smallest = 128);
} // namespace impact
