#include "ImpactCore/Terrain.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <thread>

namespace impact
{
namespace
{
constexpr double kSteepest = 2.0;

double smooth(double from, double to, double x)
{
    const double t = std::clamp((x - from) / (to - from), 0.0, 1.0);
    return t * t * (3 - 2 * t);
}

template <typename Work> void onAllCores(int rows, const Work &work)
{
    const int threads = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 1, 1, 8);
    std::vector<std::thread> crew;
    for (int t = 0; t < threads; ++t)
        crew.emplace_back([&work, t, rows, threads] {
            for (int row = rows * t / threads; row < rows * (t + 1) / threads; ++row)
                work(row);
        });
    for (std::thread &one : crew)
        one.join();
}

// 1 4 6 4 1, one way and then the other.
void blur(std::vector<float> &heights)
{
    constexpr int n = Terrain::kSize;
    constexpr std::array<float, 5> weights = {1.F / 16, 4.F / 16, 6.F / 16, 4.F / 16, 1.F / 16};
    std::vector<float> across(heights.size());
    onAllCores(n, [&](int row) {
        for (int column = 0; column < n; ++column)
        {
            float sum = 0;
            for (int k = -2; k <= 2; ++k)
                sum += weights[static_cast<std::size_t>(k + 2)] * heights[static_cast<std::size_t>(row * n + std::clamp(column + k, 0, n - 1))];
            across[static_cast<std::size_t>(row * n + column)] = sum;
        }
    });
    onAllCores(n, [&](int row) {
        for (int column = 0; column < n; ++column)
        {
            float sum = 0;
            for (int k = -2; k <= 2; ++k)
                sum += weights[static_cast<std::size_t>(k + 2)] * across[static_cast<std::size_t>(std::clamp(row + k, 0, n - 1) * n + column)];
            heights[static_cast<std::size_t>(row * n + column)] = sum;
        }
    });
}
} // namespace

Terrain::Terrain(std::vector<Square> squares) : m_squares(std::move(squares))
{
    std::erase_if(m_squares, [](const Square &s) { return !(s.halfM > 0) || s.heights.size() != static_cast<std::size_t>(kSize) * kSize; });
    std::sort(m_squares.begin(), m_squares.end(), [](const Square &a, const Square &b) { return a.halfM > b.halfM; });
    for (Square &s : m_squares)
    {
        for (float &height : s.heights)
            if (!std::isfinite(height))
                height = 0;
        blur(s.heights);
        m_highestM = std::max(m_highestM, static_cast<double>(*std::max_element(s.heights.begin(), s.heights.end())));
    }
    m_placeM = heightM(0, 0);
}

double Terrain::sample(const Square &from, double eastM, double northM) const
{
    const double x = std::clamp((eastM / from.halfM + 1) * 0.5 * kSize - 0.5, 0.0, kSize - 1.0), y = std::clamp((1 - northM / from.halfM) * 0.5 * kSize - 0.5, 0.0, kSize - 1.0);
    const int i = std::min(static_cast<int>(x), kSize - 2), k = std::min(static_cast<int>(y), kSize - 2);
    const double fx = x - i, fy = y - k;
    const auto at = [&](int column, int row) { return static_cast<double>(from.heights[static_cast<std::size_t>(row * kSize + column)]); };
    return (1 - fy) * ((1 - fx) * at(i, k) + fx * at(i + 1, k)) + fy * ((1 - fx) * at(i, k + 1) + fx * at(i + 1, k + 1));
}

double Terrain::heightM(double eastM, double northM) const
{
    // From the smallest, which mostly is all it takes. One gives way to the next, and the last to the sea.
    double out = 0, left = 1;
    for (auto s = m_squares.rbegin(); s != m_squares.rend() && left > 0; ++s)
        if (const double away = std::max(std::abs(eastM), std::abs(northM)) / s->halfM; away < 1)
        {
            const double share = 1 - smooth(0.85, 1.0, away);
            out += left * share * sample(*s, eastM, northM);
            left *= 1 - share;
        }
    return out;
}

double Terrain::groundM(double eastM, double northM, double zeroM) const { return heightM(eastM, northM) - zeroM * (1 - smooth(0.1, 0.9, std::hypot(eastM, northM) / std::max(reachM(), 1.0))); }

double Terrain::squeezed(double slope)
{
    const double most = std::sqrt(kSteepest), s = std::sqrt(std::min(std::abs(slope), kSteepest)) / most;
    return (128 + 127 * std::copysign(s, slope)) / 255;
}

double Terrain::unsqueezed(double byte)
{
    const double s = (byte * 255 - 128) / 127;
    return kSteepest * s * std::abs(s);
}

namespace
{
constexpr double kSunWide = 0.0093; // radians
constexpr double kStep = 1.05, kFarStep = 1.012; // from one place that is looked at to the next, further towards the Sun: at most about a cell while near, and
                                                 // no more than a ridge is wide further out
constexpr int kNear = 24;           // cells. What stands further away than that is looked for only every so many cells, and in between
constexpr int kApart = 8;           // follows from those around
constexpr int kNodes = Terrain::kSize / kApart + 1;
constexpr int kBlock = 32, kBlocks = Terrain::kSize / kBlock; // no smaller than kNear
} // namespace

std::vector<std::uint8_t> Terrain::sunlit(std::size_t square, double toEast, double toNorth, double toUp, const std::atomic<bool> *stop) const
{
    const Square &s = m_squares[square];
    const double cellM = 2 * s.halfM / kSize, level = std::max(std::hypot(toEast, toNorth), 1e-6), climb = toUp / level;
    std::vector<std::uint8_t> out(static_cast<std::size_t>(kSize) * kSize, 255);
    if (toUp <= -0.05 || climb > 5) // night, which is not the hills' doing, or hardly a shadow
        return out;
    const auto stopped = [stop] { return stop && stop->load(std::memory_order_relaxed); };
    const double endM = std::min(300e3, 2.9 * reachM()), edgeM = 0.85 * reachM();
    // How far the Sun stands clear of whatever is in between, as an angle, and what one more metre under one's feet adds to that.
    struct Clear
    {
        double angle = 1, perM = 0, fromM = 0;
    };
    const auto look = [&](double east, double north, double fromM, double startM, double untilM, double step, double highestM) {
        Clear least{1, 0, fromM};
        for (double away = startM; least.angle > -0.5 * kSunWide && away < untilM; away *= step)
        {
            // The Earth falls away below the line to the Sun.
            const double lineM = fromM + away * climb + away * away / (2 * kEarthRadiusM);
            const double e = east + toEast / level * away, n = north + toNorth / level * away;
            if (lineM > highestM + 0.5 * kSunWide * away || std::max(std::abs(e), std::abs(n)) > edgeM) // nothing is known of what lies beyond that
                break;
            if (const double angle = (lineM - heightM(e, n)) / away; angle < least.angle)
                least = {angle, 1 / away, fromM};
        }
        return least;
    };

    std::vector<Clear> far(static_cast<std::size_t>(kNodes) * kNodes);
    onAllCores(kNodes, [&](int row) {
        for (int column = 0; column < kNodes && !stopped(); ++column)
        {
            const double inside = 1 - 1e-9, east = (2.0 * column / (kNodes - 1) - 1) * s.halfM * inside, north = (1 - 2.0 * row / (kNodes - 1)) * s.halfM * inside;
            far[static_cast<std::size_t>(row * kNodes + column)] = look(east, north, sample(s, east, north), kNear * cellM, endM, kFarStep, m_highestM);
        }
    });

    // The highest ground within reach of each block, so that a plain is done with after a step or two.
    std::array<double, static_cast<std::size_t>(kBlocks) * kBlocks> block, around;
    block.fill(-1e9);
    for (int row = 0; row < kSize; ++row)
        for (int column = 0; column < kSize; ++column)
        {
            double &highest = block[static_cast<std::size_t>(row / kBlock * kBlocks + column / kBlock)];
            highest = std::max(highest, static_cast<double>(s.heights[static_cast<std::size_t>(row * kSize + column)]));
        }
    double rimM = -1e9; // and that of the next square around this one
    if (square > 0)
    {
        const Square &next = m_squares[square - 1];
        const int half = std::min(static_cast<int>(1.1 * s.halfM / next.halfM * kSize / 2) + 2, kSize / 2);
        for (int row = kSize / 2 - half; row < kSize / 2 + half; ++row)
            for (int column = kSize / 2 - half; column < kSize / 2 + half; ++column)
                rimM = std::max(rimM, static_cast<double>(next.heights[static_cast<std::size_t>(row * kSize + column)]));
    }
    for (int row = 0; row < kBlocks; ++row)
        for (int column = 0; column < kBlocks; ++column)
        {
            constexpr int kRim = 4; // blocks. There the next square has a say
            double &highest = around[static_cast<std::size_t>(row * kBlocks + column)];
            highest = std::min({row, column, kBlocks - 1 - row, kBlocks - 1 - column}) < kRim ? rimM : -1e9;
            for (int k = 0; k < 9; ++k)
                highest = std::max(highest, block[static_cast<std::size_t>(std::clamp(row + k / 3 - 1, 0, kBlocks - 1) * kBlocks + std::clamp(column + k % 3 - 1, 0, kBlocks - 1))]);
        }

    onAllCores(kSize, [&](int row) {
        for (int column = 0; column < kSize && !stopped(); ++column)
        {
            const double east = (2 * (column + 0.5) / kSize - 1) * s.halfM, north = (1 - 2 * (row + 0.5) / kSize) * s.halfM;
            const double fromM = static_cast<double>(s.heights[static_cast<std::size_t>(row * kSize + column)]);
            const double x = (column + 0.5) / kApart, y = (row + 0.5) / kApart;
            const int i = static_cast<int>(x), k = static_cast<int>(y);
            const auto from = [&](int a, int b) {
                const Clear &c = far[static_cast<std::size_t>((k + b) * kNodes + i + a)];
                return c.angle + (fromM - c.fromM) * c.perM;
            };
            double angle = std::lerp(std::lerp(from(0, 0), from(1, 0), x - i), std::lerp(from(0, 1), from(1, 1), x - i), y - k);
            if (angle > -0.5 * kSunWide)
                angle = std::min(angle, look(east, north, fromM + 0.1 * cellM, 1.5 * cellM, kNear * cellM, kStep, around[static_cast<std::size_t>(row / kBlock * kBlocks + column / kBlock)]).angle);
            out[static_cast<std::size_t>(row * kSize + column)] = static_cast<std::uint8_t>(std::lround(255 * std::clamp(angle / kSunWide + 0.5, 0.0, 1.0)));
        }
    });
    return out;
}

std::vector<std::uint8_t> Terrain::shading(std::size_t square) const
{
    const Square &s = m_squares[square];
    const double cellM = 2 * s.halfM / kSize;
    std::vector<std::uint8_t> out(static_cast<std::size_t>(kSize) * kSize * 4);
    onAllCores(kSize, [&](int row) {
        const auto at = [&](int column, int line) { return static_cast<double>(s.heights[static_cast<std::size_t>(std::clamp(line, 0, kSize - 1) * kSize + std::clamp(column, 0, kSize - 1))]); };
        for (int column = 0; column < kSize; ++column)
        {
            const double here = at(column, row);
            const double east = (at(column + 1, row) - at(column - 1, row)) / (2 * cellM), north = (at(column, row - 1) - at(column, row + 1)) / (2 * cellM);
            // How high the hills stand in eight directions. A level place sees the whole sky, one with hills up to an angle h all around the share
            // cos^2(h) of the light from an even one.
            double open = 0;
            for (int way = 0; way < 8; ++way)
            {
                static constexpr std::array<std::array<int, 2>, 8> ways = {{{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}}};
                const auto [dx, dy] = ways[static_cast<std::size_t>(way)];
                double steepest = 0;
                for (int step = 1; step <= 32; step *= 2)
                    steepest = std::max(steepest, (at(column + step * dx, row + step * dy) - here) / (step * cellM * std::hypot(dx, dy)));
                open += 1 / (1 + steepest * steepest) / 8;
            }
            std::uint8_t *to = &out[static_cast<std::size_t>(row * kSize + column) * 4];
            const auto byte = [](double share) { return static_cast<std::uint8_t>(std::lround(255 * std::clamp(share, 0.0, 1.0))); };
            to[0] = byte(squeezed(east)), to[1] = byte(squeezed(north)), to[2] = byte(open), to[3] = 255;
        }
    });
    return out;
}
} // namespace impact
