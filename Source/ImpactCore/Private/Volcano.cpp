// Volcanic eruptions. Formulas of others carry their source, and assumptions of our own are marked as such.
//
// [A23] Aubry et al. (2023), Geophysical Research Letters 50, e2022GL102633: the height of 130 eruption columns.
// [C14] Costa et al. (2014), Frontiers in Earth Science 2, 16: the ash of Toba, 74,000 years ago.
// [E24] Enger et al. (2024), arXiv:2404.01675: eruptions of 26 to 3000 million tonnes in a large climate model.
// [EVA] Toohey et al. (2016), Geoscientific Model Development 9, 4049: where the haze goes and how long it stays.
// [FD]  FlowDat, US Geological Survey, https://doi.org/10.5066/P13CMDC2: volume, area and reach of ash flows.
// [NS]  Newhall, Self & Robock (2018), Geosphere 14, 572, doi:10.1130/GES01513.1: large eruptions still to come.
// [N15] Niemeier & Timmreck (2015), Atmospheric Chemistry and Physics 15, 9129, as written in [E24] Eq. 1.
// [P18] Papale (2018), Scientific Reports 8, 6838, doi:10.1038/s41598-018-25286-y: how often there are eruptions of each size.
// [R18] Rougier et al. (2018), Earth and Planetary Science Letters 482, 621, doi:10.1016/j.epsl.2017.11.015: the same.
#include "ImpactCore/Volcano.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace impact
{
namespace
{
constexpr double kVolcanoPi = 3.14159265358979323846, kVolcanoRad = kVolcanoPi / 180;
constexpr double kMonthDays = 365.25 / 12;
constexpr int kVolcanoMonths = static_cast<int>(Eruption::kYears * 12);

// [EVA] Sect. 3.2 and 3.3.
constexpr double kMakeDays = 180, kLoseDays = 330, kMixDays = 15 * kMonthDays, kPoleDays = 17 * kMonthDays, kSwing = 0.75;
constexpr double kTropicsDeg = 25;
// The width of the three belts in the sine of the latitude. The text gives 14 degrees for the outer ones, which is this times
// the root of 2, as their Fig. 2c shows. The inner one was measured on the curve in Fig. 2b.
constexpr double kInner = 0.27, kOuter = 0.342;

const std::array<double, 3> &beltSums()
{
    static const std::array<double, 3> sums = [] {
        std::array<double, 3> out{};
        constexpr int n = 2000;
        for (int i = 0; i < n; ++i)
        {
            const double s = -1 + 2 * (i + 0.5) / n, mid = std::sin(45 * kVolcanoRad);
            out[0] += std::exp(-s * s / (2 * kInner * kInner)) / n;
            out[1] += std::exp(-(s - mid) * (s - mid) / (2 * kOuter * kOuter)) / n;
        }
        out[2] = out[1];
        return out;
    }();
    return sums;
}

// How much heat from the sun is lost at the worst time, W/m2, by the sulphur in millions of tonnes. The two families of climate
// models that [E24] compares differ by three times, mostly because of how large they let the droplets grow. In between we take
// the middle of the two as a ratio, which is our own choice.
double weakest(double sulphurMt) { return 65 * std::exp(-std::pow(2246 / sulphurMt, 0.23)); } // [N15]
double strongest(double sulphurMt)
{
    static constexpr double mt[] = {13, 200, 814.5, 1500}, w[] = {6, 35.5, 59, 62}; // [E24] Fig. 4b, eruptions on the equator
    if (sulphurMt <= mt[0])
        return w[0] * sulphurMt / mt[0];
    std::size_t i = 0;
    while (i + 2 < std::size(mt) && sulphurMt > mt[i + 1])
        ++i;
    const double t = std::log(sulphurMt / mt[i]) / std::log(mt[i + 1] / mt[i]);
    return std::min(65.0, w[i] + (w[i + 1] - w[i]) * t);
}
constexpr double kOutsideTropics = 0.72; // [E24] Fig. 4b: the same sulphur at 56 degrees north
} // namespace

std::string validate(const VolcanoScenario &s)
{
    // Written as "not inside" so that NaN is rejected too.
    if (!(s.magmaKm3 >= 0.01 && s.magmaKm3 <= 10000))
        return "The volume must be between 0.01 and 10,000 km³.";
    if (!(s.hours >= 1 && s.hours <= 24 * 365))
        return "The eruption must last between an hour and a year.";
    if (!(s.sulphurMt >= 0 && s.sulphurMt <= 10000))
        return "The sulphur dioxide must be between 0 and 10 billion tonnes.";
    if (!(s.month >= 0 && s.month <= 11))
        return "The month must be between 1 and 12.";
    if (!(s.ashShare >= 0.05 && s.ashShare <= 1))
        return "The share of ash must be between 5% and 100%.";
    return "";
}

// Our own line through Pinatubo (5 km3 and 18 million tonnes) and Toba (5300 km3). For Toba the ice at the South Pole has 470
// [Crick et al. 2021, Climate of the Past 17, 2119] and the crystals in the rock up to 3500 [C14], and we take the middle as a
// ratio. Between them lie Tambora with 41 km3 and 56 million tonnes, and Samalas with 40 km3 and 119 [Toohey & Sigl 2017, Earth
// System Science Data 9, 809]. The line gives 65 and 64.
double usualSulphurMt(double magmaKm3) { return 6.7 * std::pow(magmaKm3, 0.612); }

const std::vector<FamousEruption> &famousEruptions()
{
    // Docs/VOLCANOES.md says where each number is from.
    static const std::vector<FamousEruption> list = {
        {"pinatubo", "Pinatubo, Philippines", "The largest eruption that satellites have watched from start to end", 1991, 15.14, 120.35, {5, 9, 18, 5, 0.4}},
        {"tambora", "Tambora, Indonesia", "The year without a summer came after it", 1815, -8.25, 118.0, {41, 24, 56, 3, 0.56}},
        {"toba", "Toba, Indonesia", "The largest eruption of the last two million years", -72000, 2.6, 98.8, {5300, 15, 1300, 6, 0.72}},
        {"yellowstone", "Yellowstone, United States", "As large as the last great one, 640,000 years ago", 0, 44.43, -110.67, {1000, 72, 460, 3, 0.33}},
    };
    return list;
}

Haze::Haze(double sulphurMt, double latitudeDeg, int month, double years)
{
    const std::size_t box = std::abs(latitudeDeg) < kTropicsDeg ? 0 : latitudeDeg > 0 ? 1 : 2;
    std::array<double, 3> gas{}, drops{};
    gas[box] = sulphurMt / 2; // half of the mass of sulphur dioxide is sulphur
    const int n = static_cast<int>(years * 365.25 / kStepDays);
    m_boxes.reserve(static_cast<std::size_t>(n));
    for (int k = 0; k < n; ++k)
    {
        std::array<double, 3> next = drops;
        for (std::size_t i = 0; i < 3; ++i)
        {
            const double made = gas[i] * kStepDays / kMakeDays;
            next[i] += made - drops[i] * kStepDays / kLoseDays;
            // The gas is lost at the same rate as the droplets. That makes the sum of the three their Eq. 4.
            gas[i] -= made + gas[i] * kStepDays / kLoseDays;
        }
        // Mixing and the slow flow towards the poles, strongest in the winter of each side. Eqs. 7 and 9
        const double turn = (month + k * kStepDays / kMonthDays) * kVolcanoPi / 6;
        for (const std::size_t side : {std::size_t{1}, std::size_t{2}})
        {
            const double pace = kStepDays * (1 + (side == 1 ? kSwing : -kSwing) * std::cos(turn));
            const double moved = (drops[0] - drops[side]) * pace / kMixDays + drops[0] * pace / kPoleDays;
            next[side] += moved, next[0] -= moved;
        }
        drops = next;
        m_boxes.push_back(drops);
    }
}

double Haze::sulphurAt(int step) const
{
    const std::array<double, 3> &m = m_boxes[static_cast<std::size_t>(step)];
    return m[0] + m[1] + m[2];
}

double Haze::shareAt(int step, double latitudeDeg) const
{
    const std::array<double, 3> &m = m_boxes[static_cast<std::size_t>(step)], &sums = beltSums();
    const double all = m[0] + m[1] + m[2], s = std::sin(latitudeDeg * kVolcanoRad), mid = std::sin(45 * kVolcanoRad);
    if (all <= 0)
        return 0;
    const auto belt = [s](double at, double width) { return std::exp(-(s - at) * (s - at) / (2 * width * width)); };
    return (m[0] * belt(0, kInner) / sums[0] + m[1] * belt(mid, kOuter) / sums[1] + m[2] * belt(-mid, kOuter) / sums[2]) / all;
}

Eruption::Eruption(const VolcanoScenario &scenario, double latitudeDeg, const std::vector<float> &land) : m_scenario(scenario), m_haze(2, latitudeDeg, scenario.month, kYears)
{
    const double sulphur = scenario.sulphurMt / 2;
    if (sulphur > 0)
    {
        m_dark.low = weakest(sulphur), m_dark.high = strongest(sulphur) * (std::abs(latitudeDeg) < kTropicsDeg ? 1 : kOutsideTropics);
        if (m_dark.low > m_dark.high)
            std::swap(m_dark.low, m_dark.high);
        m_dark.best = std::sqrt(m_dark.low * m_dark.high);
    }

    // The haze turns away sunlight where there is any, so its effect goes with the sunlight of the place and season.
    const Haze &haze = m_haze;
    std::vector<Climate::ByLatitude> heat(static_cast<std::size_t>(haze.steps()));
    double worst = 0;
    for (int k = 0; k < haze.steps(); ++k)
    {
        Climate::ByLatitude &now = heat[static_cast<std::size_t>(k)];
        m_thickest = std::max(m_thickest, haze.sulphurAt(k));
        for (int row = 0; row < Climate::kRows; ++row)
        {
            const double lat = Climate::latitudeOf(row);
            now[static_cast<std::size_t>(row)] = -haze.sulphurAt(k) * haze.shareAt(k, lat) * Climate::sunlight(lat, (scenario.month + 0.5) * kMonthDays + k * Haze::kStepDays) / 340.25;
        }
        worst = std::max(worst, -Climate::mean(now));
    }
    Climate climate(land, Haze::kStepDays * 86400);
    m_change.assign(static_cast<std::size_t>(kVolcanoMonths) * Climate::kCells, 0);
    m_world.assign(static_cast<std::size_t>(kVolcanoMonths), 0), m_landMean = m_world;
    std::vector<int> steps(static_cast<std::size_t>(kVolcanoMonths));
    for (int k = 0; k < haze.steps(); ++k)
    {
        for (double &v : heat[static_cast<std::size_t>(k)])
            v /= worst;
        climate.step(heat[static_cast<std::size_t>(k)]);
        const std::size_t month = std::min(static_cast<std::size_t>((k + 0.5) * Haze::kStepDays / kMonthDays), static_cast<std::size_t>(kVolcanoMonths - 1));
        ++steps[month];
        const std::vector<double> &now = climate.change();
        for (std::size_t i = 0; i < Climate::kCells; ++i)
            m_change[month * Climate::kCells + i] += static_cast<float>(now[i]);
        m_world[month] += climate.world(), m_landMean[month] += climate.overLand();
    }
    for (std::size_t month = 0; month < steps.size(); ++month)
    {
        const double n = std::max(1, steps[month]);
        for (std::size_t i = 0; i < Climate::kCells; ++i)
            m_change[month * Climate::kCells + i] /= static_cast<float>(n);
        m_world[month] /= n, m_landMean[month] /= n;
    }
    const auto least = std::min_element(m_world.begin(), m_world.end());
    m_when = (static_cast<double>(least - m_world.begin()) + 0.5) * kMonthDays * 86400;
    m_coldest = colderWorld(m_when);
}

double Eruption::ashKg() const { return m_scenario.ashShare * m_scenario.magmaKm3 * 1e9 * 2500; }

double Eruption::yearsBetween() const
{
    // Eruptions of 0.1, 1, 10, 100 and 1000 km3 of loose ash and pumice, which is 2.5 times as much as of solid rock. The
    // first three are the sums of the rates in Table 2 of [P18]. For the fourth [NS] have one or two in a thousand years, and
    // for the last [R18] have 17,000 years, give or take three times. [P18] gets 2,700 and 78,000 years for these two, which
    // does not go with the three of such size in the last 1,100 years. In between, the logarithms are on straight lines.
    static constexpr std::array<double, 5> kYearsBetween = {1.6, 11.4, 70, 670, 17000};
    const double at = std::log10(m_scenario.magmaKm3 / (kCountedKm3 / 1e4));
    if (at < 0)
        return 0;
    if (at >= 4)
        return kYearsBetween[4];
    const auto i = static_cast<std::size_t>(at);
    return kYearsBetween[i] * std::pow(kYearsBetween[i + 1] / kYearsBetween[i], at - static_cast<double>(i));
}

// Our own fits to the 41 flows in [FD] of 0.05 km3 and more that have a volume and an area, without those of collapsing
// domes and sideways blasts, and to the 38 of 1 km3 and more that have a reach.
Range Eruption::flowsM2() const
{
    const double km3 = (1 - m_scenario.ashShare) * m_scenario.magmaKm3, best = 409e6 * std::pow(km3, 0.483);
    return km3 <= 0 ? Range{} : Range{best / 3, best, best * 3};
}
Range Eruption::flowsReachM() const
{
    const double km3 = (1 - m_scenario.ashShare) * m_scenario.magmaKm3, best = 27e3 * std::pow(km3, 0.158);
    return km3 <= 0 ? Range{} : Range{best / 1.6, best, best * 1.6};
}
double Eruption::kgPerSecond() const { return ashKg() / (m_scenario.hours * 3600); }
// [A23], up to the height that fits the ash of Toba best. [C14]
double Eruption::columnM() const { return std::min(345 * std::pow(kgPerSecond(), 0.226), 42000.0); }

double Eruption::unit(const std::vector<double> &series, double seconds) const
{
    const double month = seconds / (kMonthDays * 86400) - 0.5;
    if (month <= -0.5 || month >= kVolcanoMonths)
        return 0;
    const double at = std::clamp(month, 0.0, kVolcanoMonths - 1.0);
    const std::size_t i = std::min(static_cast<std::size_t>(at), static_cast<std::size_t>(kVolcanoMonths - 2));
    const double t = at - static_cast<double>(i);
    return (series[i] * (1 - t) + series[i + 1] * t) * std::min(1.0, 2 * (month + 0.5));
}

Range Eruption::colderWorld(double seconds) const
{
    const double t = -unit(m_world, seconds);
    return {m_dark.low * t, m_dark.best * t, m_dark.high * t};
}

double Eruption::hazeDepth(double latitudeDeg, double seconds) const
{
    // What the haze says is how things stand at the end of each step, and in the beginning there is none.
    const double step = seconds / (Haze::kStepDays * 86400);
    const int k = static_cast<int>(step);
    if (seconds <= 0 || k >= m_haze.steps() || m_thickest <= 0)
        return 0;
    const auto after = [&](int i) { return i < 0 ? 0 : m_haze.sulphurAt(i) * m_haze.shareAt(i, latitudeDeg); };
    return m_dark.best / 20 / m_thickest * (after(k - 1) + (step - k) * (after(k) - after(k - 1)));
}

double Eruption::overLand(double seconds) const { return -m_dark.best * unit(m_landMean, seconds); }

Range Eruption::colder(double latitudeDeg, double longitudeDeg, double seconds) const
{
    const double month = seconds / (kMonthDays * 86400) - 0.5;
    if (month <= -0.5 || month >= kVolcanoMonths)
        return {};
    // Between the middles of the four cells around, and between two months.
    const double y = std::clamp((latitudeDeg + 87.5) / 5, 0.0, Climate::kRows - 1.0), turn = (longitudeDeg + 177.5) / 5, x = turn - std::floor(turn / Climate::kColumns) * Climate::kColumns;
    const double at = std::clamp(month, 0.0, kVolcanoMonths - 1.0);
    const int row = std::min(static_cast<int>(y), Climate::kRows - 2), column = static_cast<int>(x) % Climate::kColumns, first = std::min(static_cast<int>(at), kVolcanoMonths - 2);
    double t = 0;
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 2; ++i)
                t += (k ? at - first : 1 - at + first) * (j ? y - row : 1 - y + row) * (i ? x - std::floor(x) : 1 - x + std::floor(x)) *
                     static_cast<double>(m_change[static_cast<std::size_t>(((first + k) * Climate::kRows + row + j) * Climate::kColumns + (column + i) % Climate::kColumns)]);
    t *= -std::min(1.0, 2 * (month + 0.5));
    return {m_dark.low * t, m_dark.best * t, m_dark.high * t};
}
} // namespace impact
