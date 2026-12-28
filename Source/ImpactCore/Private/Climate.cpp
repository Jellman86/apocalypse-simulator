// The change of temperature T at a place, after a change of heat F:
//   C dT/dt = F - L T - G (T - Tdeep) + div(D grad T),   Cdeep dTdeep/dt = G (T - Tdeep)
// The first is the energy balance model of [SMS] Eq. 1, written for changes and in two dimensions. The deep sea is from [G13].
//
// [G13] Geoffroy et al. (2013), Journal of Climate 26, 1841, Table 4: averages of 16 large climate models.
// [SMS] Spiegel, Menou & Scharf (2009), Astrophysical Journal 691, 596, Sects. 2 and 3.
// [WK]  Williams & Kasting (1997), Icarus 129, 254: the heat that air over land holds, as [SMS] uses it.
#include "ImpactCore/Climate.h"

#include <algorithm>
#include <cmath>

namespace impact
{
namespace
{
constexpr double kClimatePi = 3.14159265358979323846, kClimateRad = kClimatePi / 180, kClimateYearS = 365.25 * 86400;
constexpr double kSpread = 0.5394;                   // D, W/m2 per degree. [SMS] Sect. 2
constexpr double kFeedback = 1.13;                   // L, W/m2 per degree. [G13]
constexpr double kDeepShare = 0.73;                  // G for the whole world. [G13]
constexpr double kMixedJ = 7.3 * kClimateYearS;      // what the air, land and upper sea hold together, J/m2 per degree. [G13]
constexpr double kDeepJ = 106 * kClimateYearS;       // and the deep sea. [G13]
constexpr double kLandJ = 5.25e6;                    // the air over land. [WK]
constexpr double kSeaShare = 0.71;                   // of the globe. The sea gets whatever [G13] leaves once the land has its part
constexpr double kSeaJ = (kMixedJ - (1 - kSeaShare) * kLandJ) / kSeaShare;
constexpr double kCell = 5 * kClimateRad;

double width(int row) { return std::cos(Climate::latitudeOf(row) * kClimateRad); }
} // namespace

std::vector<float> Climate::landOf(const Relief &relief)
{
    std::vector<float> land(kCells);
    const int across = relief.columns() / kColumns, up = relief.rows() / kRows;
    for (int row = 0; row < kRows; ++row)
        for (int column = 0; column < kColumns; ++column)
        {
            int dry = 0;
            for (int j = 0; j < up; ++j)
                for (int i = 0; i < across; ++i)
                    dry += !relief.cell(column * across + i, row * up + j).ocean;
            land[static_cast<std::size_t>(row * kColumns + column)] = static_cast<float>(dry) / static_cast<float>(across * up);
        }
    return land;
}

double Climate::mean(const ByLatitude &values)
{
    double sum = 0, area = 0;
    for (int row = 0; row < kRows; ++row)
        sum += width(row) * values[static_cast<std::size_t>(row)], area += width(row);
    return sum / area;
}

double Climate::sunlight(double latitudeDeg, double day)
{
    const double a = latitudeDeg * kClimateRad, d = 23.44 * kClimateRad * std::sin(2 * kClimatePi * (day - 80) / 365.25);
    const double half = std::acos(std::clamp(-std::tan(a) * std::tan(d), -1.0, 1.0)); // of the day, as an angle
    return 1361 / kClimatePi * (half * std::sin(a) * std::sin(d) + std::cos(a) * std::cos(d) * std::sin(half));
}

void Climate::Line::prepare(std::vector<double> below, std::vector<double> middle, std::vector<double> above, bool closed)
{
    const std::size_t n = middle.size();
    ring = closed;
    double corner = 0, last = 0;
    if (ring)
    {
        // Sherman and Morrison: a ring is a line with a correction.
        corner = -middle[0], last = above[n - 1], end = below[0] / corner;
        middle[0] -= corner;
        middle[n - 1] -= last * end;
    }
    before = std::move(below), after = std::move(above), gain.resize(n);
    for (std::size_t i = 0; i < n; ++i)
    {
        gain[i] = 1 / (middle[i] - (i ? before[i] * after[i - 1] : 0));
        after[i] *= gain[i];
    }
    if (!ring)
        return;
    round.assign(n, 0);
    round[0] = corner * gain[0], round[n - 1] = last;
    for (std::size_t i = 1; i < n; ++i)
        round[i] = (round[i] - before[i] * round[i - 1]) * gain[i];
    for (std::size_t i = n - 1; i--;)
        round[i] -= after[i] * round[i + 1];
    closing = 1 / (1 + round[0] + end * round[n - 1]);
}

void Climate::Line::solve(double *x, int stride, std::vector<double> &work) const
{
    const std::size_t n = gain.size(), s = static_cast<std::size_t>(stride);
    work[0] = x[0] * gain[0];
    for (std::size_t i = 1; i < n; ++i)
        work[i] = (x[i * s] - before[i] * work[i - 1]) * gain[i];
    for (std::size_t i = n - 1; i--;)
        work[i] -= after[i] * work[i + 1];
    const double shift = ring ? (work[0] + end * work[n - 1]) * closing : 0;
    for (std::size_t i = 0; i < n; ++i)
        x[i * s] = work[i] - (ring ? shift * round[i] : 0);
}

Climate::Climate(const std::vector<float> &land, double stepSeconds)
    : m_step(stepSeconds), m_land(land), m_air(kCells), m_deep(kCells), m_holds(kCells), m_sinks(kCells), m_along(kRows), m_across(kColumns), m_work(static_cast<std::size_t>(std::max(kColumns, kRows)))
{
    const auto at = [](int row, int column) { return static_cast<std::size_t>(row * kColumns + column); };
    for (std::size_t i = 0; i < kCells; ++i)
    {
        const double sea = 1 - static_cast<double>(m_land[i]);
        m_holds[i] = ((1 - sea) * kLandJ + sea * kSeaJ) / stepSeconds;
        m_sinks[i] = kDeepShare / kSeaShare * sea;
    }
    // Half of what is lost, or passed to the deep sea, belongs to each of the two directions.
    for (int row = 0; row < kRows; ++row)
    {
        const double pass = kSpread / (width(row) * width(row) * kCell * kCell);
        std::vector<double> middle(kColumns), side(kColumns, -pass);
        for (int column = 0; column < kColumns; ++column)
            middle[static_cast<std::size_t>(column)] = m_holds[at(row, column)] + 2 * pass + 0.5 * (kFeedback + m_sinks[at(row, column)]);
        m_along[static_cast<std::size_t>(row)].prepare(side, middle, side, true);
    }
    for (int column = 0; column < kColumns; ++column)
    {
        std::vector<double> below(kRows), middle(kRows), above(kRows);
        for (int row = 0; row < kRows; ++row)
        {
            const auto edge = [&](int k) { return kSpread * std::cos((-90 + 5 * k) * kClimateRad) / (width(row) * kCell * kCell); };
            const double south = row ? edge(row) : 0, north = row + 1 < kRows ? edge(row + 1) : 0;
            const std::size_t r = static_cast<std::size_t>(row);
            below[r] = -south, above[r] = -north, middle[r] = m_holds[at(row, column)] + south + north + 0.5 * (kFeedback + m_sinks[at(row, column)]);
        }
        m_across[static_cast<std::size_t>(column)].prepare(below, middle, above, false);
    }
}

void Climate::step(const ByLatitude &extraHeat)
{
    // First along the circles of latitude, then along the meridians, each with half of the heat.
    const auto feed = [&] {
        for (int row = 0; row < kRows; ++row)
            for (int column = 0; column < kColumns; ++column)
            {
                const std::size_t i = static_cast<std::size_t>(row * kColumns + column);
                m_air[i] = m_holds[i] * m_air[i] + 0.5 * (extraHeat[static_cast<std::size_t>(row)] + m_sinks[i] * m_deep[i]);
            }
    };
    feed();
    for (int row = 0; row < kRows; ++row)
        m_along[static_cast<std::size_t>(row)].solve(&m_air[static_cast<std::size_t>(row * kColumns)], 1, m_work);
    feed();
    for (int column = 0; column < kColumns; ++column)
        m_across[static_cast<std::size_t>(column)].solve(&m_air[static_cast<std::size_t>(column)], kColumns, m_work);
    for (std::size_t i = 0; i < kCells; ++i)
        if (m_sinks[i] > 0)
            m_deep[i] += m_step * (kDeepShare / kDeepJ) * (m_air[i] - m_deep[i]);
}

double Climate::world() const
{
    double sum = 0, area = 0;
    for (int row = 0; row < kRows; ++row)
        for (int column = 0; column < kColumns; ++column)
            sum += width(row) * m_air[static_cast<std::size_t>(row * kColumns + column)], area += width(row);
    return sum / area;
}

double Climate::overLand() const
{
    double sum = 0, area = 0;
    for (int row = 0; row < kRows; ++row)
        for (int column = 0; column < kColumns; ++column)
        {
            const std::size_t i = static_cast<std::size_t>(row * kColumns + column);
            const double part = width(row) * static_cast<double>(m_land[i]);
            sum += part * m_air[i], area += part;
        }
    return area > 0 ? sum / area : 0;
}
} // namespace impact
