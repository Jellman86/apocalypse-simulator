#include "ImpactCore/WarmYears.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace impact
{
namespace
{
constexpr double kNotedYear = 365.25;

// The last one at or before that day, the one after it, and how far the day is on the way to that.
template <typename Noted> struct Between
{
    Between(const std::vector<Noted> &all, double days)
    {
        const auto found = std::upper_bound(all.begin(), all.end(), days, [](double d, const Noted &n) { return d < n.days; });
        a = found == all.begin() ? 0 : static_cast<std::size_t>(found - all.begin()) - 1, b = std::min(a + 1, all.size() - 1);
        part = b > a ? std::clamp((days - all[a].days) / (all[b].days - all[a].days), 0.0, 1.0) : 0;
    }
    std::size_t a = 0, b = 0;
    double part = 0;
};
} // namespace

void WarmYears::begin(const Frost &frost, double dayOfYear)
{
    m_startOfYear = dayOfYear;
    m_usual.resize(Climate::kCells);
    for (std::size_t i = 0; i < m_usual.size(); ++i)
        for (int month = 0; month < 12; ++month)
            m_usual[i][static_cast<std::size_t>(month)] = static_cast<float>(frost.today(i, (month + 0.5) * kNotedYear / 12));
    double area = 0;
    std::array<double, 12> months{};
    for (std::size_t i = 0; i < m_usual.size(); ++i)
    {
        const double part = std::cos(Climate::latitudeOf(static_cast<int>(i) / Climate::kColumns) * 3.14159265358979 / 180);
        area += part;
        for (std::size_t m = 0; m < months.size(); ++m)
            months[m] += part * m_usual[i][m];
    }
    for (double &month : months)
        month /= area, m_usualWorld += month / 12;
    m_usualColdest = *std::min_element(months.begin(), months.end()), m_usualWarmest = *std::max_element(months.begin(), months.end());
}

void WarmYears::note(const Frost &frost, double days, bool withMap)
{
    m_whole.push_back({days, frost.world(), frost.frozenSea()});
    if (!withMap)
        return;
    Map &map = m_maps.emplace_back();
    map.days = days;
    map.fades = static_cast<float>(frost.winds());
    map.warmth.resize(Climate::kCells), map.ice.resize(Climate::kCells);
    for (std::size_t i = 0; i < map.warmth.size(); ++i)
    {
        map.warmth[i] = static_cast<std::int16_t>(std::clamp(frost.map()[i] * 50, 0.0, 32767.0));
        map.ice[i] = static_cast<std::uint8_t>(std::min(255.0, std::ceil(10 * std::sqrt(frost.ice()[i]))));
    }
}

double WarmYears::world(double days) const
{
    const Between<Whole> at(m_whole, days);
    return std::lerp(m_whole[at.a].world, m_whole[at.b].world, at.part);
}

double WarmYears::frozenSea(double days) const
{
    const Between<Whole> at(m_whole, days);
    return std::lerp(m_whole[at.a].frozenSea, m_whole[at.b].frozenSea, at.part);
}

// The four cells around a place, and how much each of them counts.
struct WarmYears::Around
{
    Around(double latitudeDeg, double longitudeDeg)
    {
        const double y = std::clamp((latitudeDeg + 90) / 5 - 0.5, 0.0, Climate::kRows - 1.0), x = (longitudeDeg + 180) / 5 - 0.5;
        const double row = std::min(std::floor(y), Climate::kRows - 2.0), column = std::floor(x);
        for (int k = 0; k < 4; ++k)
        {
            const bool up = k > 1, right = k % 2 != 0;
            cells[k] = Frost::cellOf(-87.5 + 5 * (row + up), -177.5 + 5 * (column + right));
            parts[k] = (up ? y - row : 1 - (y - row)) * (right ? x - column : 1 - (x - column));
        }
    }
    std::array<std::size_t, 4> cells;
    std::array<double, 4> parts;
};

double WarmYears::usual(double latitudeDeg, double longitudeDeg, double days) const
{
    return m_weather->celsius(std::fmod(m_startOfYear - 1 + std::max(days, 0.0), kNotedYear) / kNotedYear * 12, latitudeDeg, longitudeDeg);
}

double WarmYears::celsius(double latitudeDeg, double longitudeDeg, double days) const
{
    const Between<Map> at(m_maps, days);
    const std::size_t a = at.a, b = at.b;
    const double part = at.part;
    const double fades = m_maps[a].fades * (1 - part) + m_maps[b].fades * part;
    // What sets this place apart from its cell, such as its height, matters as long as there is weather.
    const double month = std::fmod(m_startOfYear - 1 + std::max(days, 0.0), kNotedYear) / kNotedYear * 12 - 0.5;
    const int before = static_cast<int>(std::floor(month));
    const std::size_t last = static_cast<std::size_t>((before + 12) % 12), next = static_cast<std::size_t>((before + 1) % 12);
    const Around near(latitudeDeg, longitudeDeg);
    double sum = usual(latitudeDeg, longitudeDeg, days) * fades;
    for (std::size_t k = 0; k < 4; ++k)
    {
        const std::size_t i = near.cells[k];
        const double warmth = (m_maps[a].warmth[i] * (1 - part) + m_maps[b].warmth[i] * part) / 50 - 273.15;
        sum += near.parts[k] * (warmth - fades * (m_usual[i][last] * (1 - (month - before)) + m_usual[i][next] * (month - before)));
    }
    return sum;
}

double WarmYears::iceM(double latitudeDeg, double longitudeDeg, double days) const
{
    const std::size_t i = Between<Map>(m_maps, days).a;
    const Around near(latitudeDeg, longitudeDeg);
    double root = 0;
    for (std::size_t k = 0; k < 4; ++k)
        root += near.parts[k] * m_maps[i].ice[near.cells[k]] / 10.0;
    return root * root;
}

double WarmYears::firstDay(double latitudeDeg, double longitudeDeg, double limit, bool colder) const
{
    double before = celsius(latitudeDeg, longitudeDeg, 0);
    for (double days = kStepDays; days <= lastDays(); days += kStepDays)
    {
        const double now = celsius(latitudeDeg, longitudeDeg, days);
        if (colder ? now < limit : now > limit)
            return days - kStepDays * std::clamp((now - limit) / (now - before + 1e-12), 0.0, 1.0);
        before = now;
    }
    return -1;
}

} // namespace impact
