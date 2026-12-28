#include "OwnPull.h"

#include "ImpactCore/StillEarth.h"
#include "Parallel.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace impact
{
namespace
{
constexpr double kPi = std::numbers::pi;
constexpr double kSeaWater = 1025, kEarth = 5514; // kg/m3
} // namespace

OwnPull::OwnPull(int columns, int rows, int degrees, bool rigid) : m_columns(columns), m_rows(rows), m_degrees(degrees)
{
    const std::size_t terms = term(degrees, degrees) + 1;
    m_legendre.resize(static_cast<std::size_t>(rows) * terms), m_turns.resize(static_cast<std::size_t>(2 * columns * (degrees + 1)));
    double area = 0;
    for (int y = 0; y < rows; ++y)
    {
        double *const p = &m_legendre[static_cast<std::size_t>(y) * terms];
        const double sine = std::sin(((y + 0.5) / rows - 0.5) * kPi), cosine = std::sqrt(1 - sine * sine);
        m_share.push_back(cosine), area += cosine * columns;
        p[0] = 1;
        for (int m = 1; m <= degrees; ++m)
            p[term(m, m)] = std::sqrt((2.0 * m + 1) / (2.0 * m) * (m == 1 ? 2 : 1)) * cosine * p[term(m - 1, m - 1)];
        for (int m = 0; m < degrees; ++m)
            p[term(m + 1, m)] = std::sqrt(2.0 * m + 3) * sine * p[term(m, m)];
        for (int m = 0; m <= degrees; ++m)
            for (int n = m + 2; n <= degrees; ++n)
            {
                const double a = std::sqrt((2.0 * n + 1) * (2.0 * n - 1) / ((n - m) * static_cast<double>(n + m)));
                const double b = std::sqrt((2.0 * n + 1) * (n + m - 1.0) * (n - m - 1.0) / ((n - m) * static_cast<double>(n + m) * (2.0 * n - 3)));
                p[term(n, m)] = a * sine * p[term(n - 1, m)] - b * p[term(n - 2, m)];
            }
    }
    for (double &s : m_share)
        s /= area;
    for (int m = 0; m <= degrees; ++m)
        for (int x = 0; x < columns; ++x)
        {
            const double angle = m * (x + 0.5) * 2 * kPi / columns;
            m_turns[static_cast<std::size_t>(2 * (m * columns + x))] = std::cos(angle);
            m_turns[static_cast<std::size_t>(2 * (m * columns + x) + 1)] = std::sin(angle);
        }
    m_factor.push_back(0);
    for (int n = 1; n <= degrees; ++n)
        m_factor.push_back(3 * kSeaWater / (kEarth * (2 * n + 1)) * (rigid ? 1 : StillEarth::loadFactor(n)));
}

void OwnPull::rise(const std::vector<double> &water, std::vector<double> &rise, int threads) const
{
    const std::size_t terms = term(m_degrees, m_degrees) + 1, wide = static_cast<std::size_t>(m_columns), waves = static_cast<std::size_t>(m_degrees) + 1;
    std::vector<double> parts(2 * terms, 0.0), rowParts(2 * static_cast<std::size_t>(m_rows) * waves);
    parallel(threads, m_rows, [&](int from, int to) {
        for (std::size_t y = static_cast<std::size_t>(from); y < static_cast<std::size_t>(to); ++y)
            for (std::size_t m = 0; m < waves; ++m)
            {
                double c = 0, s = 0;
                const double *turn = &m_turns[2 * m * wide], *here = &water[y * wide];
                for (std::size_t x = 0; x < wide; ++x)
                    c += here[x] * turn[2 * x], s += here[x] * turn[2 * x + 1];
                rowParts[2 * (y * waves + m)] = c, rowParts[2 * (y * waves + m) + 1] = s;
            }
    }, 4);
    for (std::size_t y = 0; y < static_cast<std::size_t>(m_rows); ++y)
        for (int n = 1; n <= m_degrees; ++n)
            for (int m = 0; m <= n; ++m)
                for (std::size_t k = 0; k < 2; ++k)
                    parts[2 * term(n, m) + k] += m_share[y] * m_factor[static_cast<std::size_t>(n)] * m_legendre[y * terms + term(n, m)] * rowParts[2 * (y * waves + static_cast<std::size_t>(m)) + k];
    parallel(threads, m_rows, [&](int from, int to) {
        for (std::size_t y = static_cast<std::size_t>(from); y < static_cast<std::size_t>(to); ++y)
        {
            const double *const p = &m_legendre[y * terms];
            double *const here = &rise[y * wide];
            std::fill(here, here + wide, 0.0);
            for (int m = 0; m <= m_degrees; ++m)
            {
                double c = 0, s = 0;
                for (int n = std::max(m, 1); n <= m_degrees; ++n)
                    c += parts[2 * term(n, m)] * p[term(n, m)], s += parts[2 * term(n, m) + 1] * p[term(n, m)];
                const double *turn = &m_turns[2 * static_cast<std::size_t>(m) * wide];
                for (std::size_t x = 0; x < wide; ++x)
                    here[x] += c * turn[2 * x] + s * turn[2 * x + 1];
            }
        }
    }, 4);
}
} // namespace impact
