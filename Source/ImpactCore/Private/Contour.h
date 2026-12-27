#pragma once

#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace impact
{
struct GridPoint
{
    double column = 0.0, row = 0.0;
};

// The lines on which a map crosses from below zero to above it, by marching squares. `high` gives the value at a point of
// the grid. A line that closes ends where it began. Those that run off the map stay open.
template <class High> std::vector<std::vector<GridPoint>> contours(int columns, int rows, const High &high)
{
    // Every crossing of an outline with a line of the grid has a number of its own, by which the short pieces are joined up.
    std::unordered_map<std::int64_t, std::vector<std::int64_t>> next;
    const auto number = [&](int column, int row, bool up) { return 2 * (static_cast<std::int64_t>(row) * columns + column) + (up ? 1 : 0); };
    for (int row = 0; row + 1 < rows; ++row)
        for (int column = 0; column + 1 < columns; ++column)
        {
            const bool in[4] = {high(column, row) >= 0, high(column + 1, row) >= 0, high(column + 1, row + 1) >= 0, high(column, row + 1) >= 0};
            const std::int64_t sides[4] = {number(column, row, false), number(column + 1, row, true), number(column, row + 1, false), number(column, row, true)};
            std::int64_t cut[4];
            int cuts = 0;
            for (int k = 0; k < 4; ++k)
                if (in[k] != in[(k + 1) % 4])
                    cut[cuts++] = sides[k];
            for (int k = 0; k + 1 < cuts; k += 2)
            {
                next[cut[k]].push_back(cut[k + 1]);
                next[cut[k + 1]].push_back(cut[k]);
            }
        }
    const auto position = [&](std::int64_t crossing) {
        const bool up = crossing & 1;
        const int column = static_cast<int>(crossing / 2 % columns), row = static_cast<int>(crossing / 2 / columns);
        const double a = high(column, row), b = high(column + (up ? 0 : 1), row + (up ? 1 : 0)), share = a / (a - b);
        return GridPoint{column + (up ? 0 : share), row + (up ? share : 0)};
    };
    std::vector<std::vector<GridPoint>> out;
    while (!next.empty())
    {
        std::vector<GridPoint> line;
        std::int64_t now = next.begin()->first;
        for (;;)
        {
            line.push_back(position(now));
            const auto found = next.find(now);
            if (found == next.end() || found->second.empty())
                break;
            const std::int64_t to = found->second.back();
            found->second.pop_back();
            if (found->second.empty())
                next.erase(found);
            if (const auto back = next.find(to); back != next.end())
            {
                back->second.erase(std::remove(back->second.begin(), back->second.end(), now), back->second.end());
                if (back->second.empty())
                    next.erase(back);
            }
            now = to;
        }
        if (line.size() > 2)
            out.push_back(std::move(line));
    }
    return out;
}
} // namespace impact
