// [T07] Toon et al. (2007), Atmospheric Chemistry and Physics 7, 1973: Eq. 5 and Sect. 6.1.
// [X22] Xia et al. (2022), Nature Food 3, 586. CC BY 4.0. The runs are those of Coupe et al. (2019) and Toon et al. (2019).
#include "ImpactCore/Winter.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <unordered_map>

namespace impact
{
namespace
{
constexpr double kWinterMonthS = 365.25 * 86400 / 12, kWinterStepDays = 5;
constexpr double kGrowingC = 5; // as in Aftermath.cpp
constexpr double kFuelKg = 1.1e4, kFuelScatterKg = 0.4e4; // that burns for each person. [T07] Sect. 6.1
constexpr double kSootShare = 0.016;                      // of the fuel. [T07] Table 9
constexpr double kNotRainedOut = 0.8;                     // R in [T07] Eq. 5
constexpr double kHiroshimaBurntM2 = 13e6;                // [T07] Sect. 6.1

double between(double a, double b, double f) { return a + (b - a) * f; }

double alongMonths(const std::vector<double> &line, double seconds)
{
    if (seconds < 0 || line.empty())
        return 0;
    const double m = std::clamp(seconds / kWinterMonthS, 0.0, static_cast<double>(line.size() - 1));
    const std::size_t a = std::min(static_cast<std::size_t>(m), line.size() - 2);
    return between(line[a], line[a + 1], m - static_cast<double>(a));
}

std::size_t cellAt(double latitudeDeg, double longitudeDeg)
{
    const int row = std::clamp(static_cast<int>(std::floor((latitudeDeg + 90) / 5)), 0, Climate::kRows - 1);
    const int column = static_cast<int>(std::floor((std::remainder(longitudeDeg, 360.0) + 180) / 5)) % Climate::kColumns;
    return static_cast<std::size_t>(row * Climate::kColumns + column);
}
} // namespace

double burntRadiusM(const Nuclear &bomb)
{
    static const double edge = [] {
        const auto &known = nuclearPresets();
        const auto hiroshima = std::find_if(known.begin(), known.end(), [](const NuclearPreset &p) { return std::string(p.id) == "hiroshima"; });
        return Nuclear(hiroshima->scenario).effectsAt(std::sqrt(kHiroshimaBurntM2 / 3.14159265358979323846)).heat.exposureJm2;
    }();
    return bomb.radiusOfHeat(edge);
}

Soot sootOf(const Strike &strike, const People &people)
{
    // Every cell once, with the largest part of it that one circle covers.
    struct Cell
    {
        double people = 0;
    };
    std::unordered_map<std::uint64_t, Cell> cells;
    Soot out;
    for (std::size_t i = 0; i < strike.bursts().size(); ++i)
    {
        const Burst &b = strike.bursts()[i];
        const double reach = burntRadiusM(strike.weapon(i));
        if (reach > 0)
            people.visit(b.latitudeDeg, b.longitudeDeg, reach, [&](double lat, double lon, double, double number) {
                const std::uint64_t key = (static_cast<std::uint64_t>(std::llround((lat + 90) * 240)) << 32) | static_cast<std::uint32_t>(std::llround((std::remainder(lon, 360.0) + 360) * 240));
                Cell &cell = cells[key];
                cell.people = std::max(cell.people, number);
            });
    }
    for (const auto &[key, cell] : cells)
        out.people += cell.people;
    const double each = kSootShare * kNotRainedOut / 1e9;
    out.mt.best = out.people * kFuelKg * each;
    out.mt.low = out.people * (kFuelKg - kFuelScatterKg) * each, out.mt.high = out.people * (kFuelKg + kFuelScatterKg) * each;
    return out;
}

std::optional<SmokeRuns> SmokeRuns::read(const void *data, std::size_t bytes)
{
    int counts[2] = {};
    const auto *p = static_cast<const char *>(data);
    constexpr std::size_t head = 12;
    if (bytes < head || std::memcmp(p, "SMK1", 4) != 0)
        return std::nullopt;
    std::memcpy(counts, p + 4, sizeof counts);
    if (counts[0] < 1 || counts[0] > 100 || counts[1] != kMonths)
        return std::nullopt;
    const std::size_t runs = static_cast<std::size_t>(counts[0]), values = kLines * runs * kMonths;
    if (bytes != head + (runs + 2 + values) * sizeof(float))
        return std::nullopt;
    std::vector<float> all(runs + 2 + values);
    std::memcpy(all.data(), p + head, all.size() * sizeof(float));
    if (!std::all_of(all.begin(), all.end(), [](float v) { return std::isfinite(v); }) || !std::is_sorted(all.begin(), all.begin() + counts[0]))
        return std::nullopt;
    SmokeRuns out;
    out.m_soot.assign(all.begin(), all.begin() + counts[0]);
    out.m_usual = {static_cast<double>(all[runs]), static_cast<double>(all[runs + 1])};
    out.m_values.assign(all.begin() + counts[0] + 2, all.end());
    return out;
}

std::optional<SmokeRuns> SmokeRuns::load(const std::string &path)
{
    std::ifstream file(path, std::ios::binary);
    const std::vector<char> data{std::istreambuf_iterator<char>(file), {}};
    return read(data.data(), data.size());
}

double SmokeRuns::at(Line line, double sootMt, double month) const
{
    if (m_values.empty() || sootMt <= 0 || month < 0)
        return 0;
    const double m = std::clamp(month - 0.5, 0.0, kMonths - 1.0); // each value is the average of its month
    const std::size_t m0 = std::min(static_cast<std::size_t>(m), static_cast<std::size_t>(kMonths - 2));
    const auto run = [&](std::size_t r) {
        const std::size_t first = (static_cast<std::size_t>(line) * m_soot.size() + r) * kMonths + m0;
        return between(static_cast<double>(m_values[first]), static_cast<double>(m_values[first + 1]), m - static_cast<double>(m0));
    };
    std::size_t r = 0;
    while (r < m_soot.size() && static_cast<double>(m_soot[r]) < sootMt)
        ++r;
    if (r == m_soot.size())
        return run(r - 1);
    const double below = r ? static_cast<double>(m_soot[r - 1]) : 0;
    return between(r ? run(r - 1) : 0, run(r), (sootMt - below) / (static_cast<double>(m_soot[r]) - below));
}

std::vector<float> Winter::peopleOf(const People &people)
{
    std::vector<float> out(Climate::kCells);
    people.visit(0, 0, 2.1e7, [&](double lat, double lon, double, double number) { out[cellAt(lat, lon)] += static_cast<float>(number); });
    return out;
}

Winter::Winter(const SmokeRuns &runs, double sootMt, const std::vector<float> &land, const std::vector<float> &people) : m_soot(sootMt)
{
    // The published lines are averages. Our own map of heat says how they are spread: it gets as much darker as at sea, and that
    // costs the most where and when the sun shines most. Then all of the land is moved until the farms agree, and all of the sea.
    const double start = SmokeRuns::kWarDay / 365.25 * 12;
    const int months = static_cast<int>(kYears * 12) + 1;
    const auto lost = [&](double seconds) { return -runs.at(SmokeRuns::SeaLight, sootMt, start + seconds / kWinterMonthS) / runs.usualLight(true); };
    Climate climate(land, kWinterStepDays * 86400);
    std::vector<double> sums(static_cast<std::size_t>(months) * Climate::kCells);
    std::vector<int> counts(static_cast<std::size_t>(months));
    for (int k = 0; k * kWinterStepDays * 86400 < (months + 0.5) * kWinterMonthS; ++k)
    {
        const double seconds = (k + 0.5) * kWinterStepDays * 86400;
        Climate::ByLatitude heat;
        for (int row = 0; row < Climate::kRows; ++row)
            heat[static_cast<std::size_t>(row)] = -std::max(0.0, lost(seconds)) * Climate::sunlight(Climate::latitudeOf(row), SmokeRuns::kWarDay + seconds / 86400);
        climate.step(heat);
        // The value of a month is the average of half a month to either side.
        const int month = static_cast<int>(seconds / kWinterMonthS + 0.5);
        if (month < months)
        {
            ++counts[static_cast<std::size_t>(month)];
            for (std::size_t i = 0; i < Climate::kCells; ++i)
                sums[static_cast<std::size_t>(month) * Climate::kCells + i] += climate.change()[i];
        }
    }
    m_change.assign(sums.size(), 0), m_worst.assign(Climate::kCells, 0);
    for (int month = 0; month < months; ++month)
    {
        const std::size_t first = static_cast<std::size_t>(month) * Climate::kCells;
        const double when = start + month, seconds = month * kWinterMonthS;
        double farms = 0, farmers = 0, sea = 0, water = 0, all = 0, area = 0;
        for (std::size_t i = 0; i < Climate::kCells; ++i)
        {
            const double width = std::cos(Climate::latitudeOf(static_cast<int>(i) / Climate::kColumns) * 3.14159265358979323846 / 180);
            const double wet = width * (1 - static_cast<double>(land[i])), value = sums[first + i] / std::max(1, counts[static_cast<std::size_t>(month)]);
            farms += static_cast<double>(people[i]) * value, farmers += static_cast<double>(people[i]);
            sea += wet * value, water += wet;
        }
        // At the very start nothing has cooled yet, and there is nothing to share out.
        const double wantFarms = month ? runs.at(SmokeRuns::FarmDegrees, sootMt, when) : 0, wantSea = month ? runs.at(SmokeRuns::SeaDegrees, sootMt, when) : 0;
        const double onLand = farms < 0 ? wantFarms / (farms / farmers) : 0, atSea = sea < 0 ? wantSea / (sea / water) : 0;
        for (std::size_t i = 0; i < Climate::kCells; ++i)
        {
            const double width = std::cos(Climate::latitudeOf(static_cast<int>(i) / Climate::kColumns) * 3.14159265358979323846 / 180);
            const double value = sums[first + i] / std::max(1, counts[static_cast<std::size_t>(month)]) * between(atSea, onLand, static_cast<double>(land[i]));
            m_change[first + i] = static_cast<float>(value);
            m_worst[i] = std::min(m_worst[i], m_change[first + i]);
            all += width * value, area += width;
        }
        m_world.push_back(-all / area), m_farms.push_back(-wantFarms), m_sea.push_back(-wantSea), m_dark.push_back(std::max(0.0, lost(seconds)));
        if (m_world.back() > m_coldest)
            m_coldest = m_world.back(), m_when = seconds;
    }
}

double Winter::over(const float *cells, double latitudeDeg, double longitudeDeg)
{
    const double y = std::clamp((latitudeDeg + 87.5) / 5, 0.0, Climate::kRows - 1.0), x = (std::remainder(longitudeDeg, 360.0) + 177.5) / 5 + Climate::kColumns;
    const int y0 = std::min(static_cast<int>(y), Climate::kRows - 2), x0 = static_cast<int>(x);
    const auto cell = [&](int row, int column) { return static_cast<double>(cells[row * Climate::kColumns + column % Climate::kColumns]); };
    return between(between(cell(y0, x0), cell(y0, x0 + 1), x - x0), between(cell(y0 + 1, x0), cell(y0 + 1, x0 + 1), x - x0), y - y0);
}

double Winter::colder(double latitudeDeg, double longitudeDeg, double seconds) const
{
    if (seconds < 0)
        return 0;
    const double m = std::clamp(seconds / kWinterMonthS, 0.0, static_cast<double>(m_world.size() - 1));
    const std::size_t m0 = std::min(static_cast<std::size_t>(m), m_world.size() - 2);
    const auto map = [&](std::size_t month) { return over(&m_change[month * Climate::kCells], latitudeDeg, longitudeDeg); };
    return -between(map(m0), map(m0 + 1), m - static_cast<double>(m0));
}

double Winter::coldest(double latitudeDeg, double longitudeDeg) const { return -over(m_worst.data(), latitudeDeg, longitudeDeg); }

Winter::Growing Winter::growing(const Weather &weather, double latitudeDeg, double longitudeDeg) const
{
    Growing out;
    for (int month = 0; month < 12; ++month)
    {
        const double usual = weather.celsius(month + 0.5, latitudeDeg, longitudeDeg);
        const double colderThen = colder(latitudeDeg, longitudeDeg, (12 + month + 0.5 - SmokeRuns::kWarDay / 365.25 * 12) * kWinterMonthS);
        out.usual += usual > kGrowingC, out.months += usual - colderThen > kGrowingC;
        out.add(usual - colderThen, usual);
    }
    return out;
}

double Winter::colderWorld(double seconds) const { return alongMonths(m_world, seconds); }
double Winter::colderFarms(double seconds) const { return alongMonths(m_farms, seconds); }
double Winter::colderSea(double seconds) const { return alongMonths(m_sea, seconds); }
double Winter::darker(double seconds) const { return alongMonths(m_dark, seconds); }

double Winter::hungry() const
{
    // The last column of the table over the 6.7 billion people that the study counts. [X22] Table 1
    constexpr double mt[] = {0, 5, 16, 27, 37, 47, 150}, millions[] = {0, 255, 926, 1426, 2081, 2512, 5341};
    for (std::size_t i = 1; i < std::size(mt); ++i)
        if (m_soot <= mt[i])
            return between(millions[i - 1], millions[i], (m_soot - mt[i - 1]) / (mt[i] - mt[i - 1])) / 6700;
    return millions[6] / 6700;
}
} // namespace impact
