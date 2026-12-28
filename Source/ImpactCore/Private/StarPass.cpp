#include "ImpactCore/StarPass.h"

#include <algorithm>
#include <cmath>

namespace impact
{
namespace
{
constexpr double kPassYear = 365.25;
} // namespace

std::string validate(const PassingStar &s)
{
    // Written as "not inside" so that NaN is rejected too.
    if (!(s.massSuns >= 0.001 && s.massSuns <= 20))
        return "The star must have between 0.001 and 20 times the mass of the Sun.";
    if (!(s.speedKmS >= 5 && s.speedKmS <= 200))
        return "The speed must be between 5 and 200 km/s.";
    if (!(s.closestAu >= 0.05 && s.closestAu <= 100))
        return "The star must pass between 0.05 and 100 times as far from the Sun as the Earth is.";
    if (!(s.fromLongitudeDeg >= -360 && s.fromLongitudeDeg <= 360 && s.fromLatitudeDeg >= -90 && s.fromLatitudeDeg <= 90 && s.turnDeg >= -360 && s.turnDeg <= 360))
        return "The direction must be given in degrees.";
    if (!(s.day >= -36525 && s.day <= 109575))
        return "The date must be between 1900 and 2300.";
    return "";
}

StarPass::StarPass(const PassingStar &star, const Relief &relief, const Weather &weather, std::atomic<float> *progress, const std::atomic<bool> *stop)
    : m_passage(star), m_weather(&weather)
{
    const double light = starOf(star).light, last = m_passage.closestDays() + kAfterYears * kPassYear;
    const auto dayOfYear = [&](double days) { return std::fmod(std::fmod(m_passage.startDay() + days, kPassYear) + kPassYear, kPassYear) + 1; };
    m_startOfYear = dayOfYear(0);
    Frost frost(relief, weather, m_startOfYear);
    m_usual.resize(Climate::kCells);
    for (std::size_t i = 0; i < m_usual.size(); ++i)
        for (int month = 0; month < 12; ++month)
            m_usual[i][static_cast<std::size_t>(month)] = static_cast<float>(frost.today(i, (month + 0.5) * kPassYear / 12));
    double area = 0;
    for (std::size_t i = 0; i < m_usual.size(); ++i)
    {
        const double part = std::cos(Climate::latitudeOf(static_cast<int>(i) / Climate::kColumns) * 3.14159265358979 / 180);
        area += part;
        for (const float month : m_usual[i])
            m_usualWorld += part * month / 12;
    }
    m_usualWorld /= area;
    Bodies b = m_passage.at(0);
    double leaving = -1;
    for (double days = 0;; days += kStepDays)
    {
        Moment m;
        const auto far = [&](Orb a) { return length(b.at[static_cast<std::size_t>(a)] - b.at[static_cast<std::size_t>(Orb::Earth)]); };
        m.sun = lampOf(b, Orb::Sun, 1), m.star = lampOf(b, Orb::Visitor, light);
        m.sunAu = far(Orb::Sun), m.starAu = far(Orb::Visitor), m.moonKm = far(Orb::Moon) * kAuM / 1000;
        m.world = frost.world(), m.frozenSea = frost.frozenSea();
        m.tide = tideOf(b, Orb::Visitor);
        m.fate = m_passage.fate(days);
        m_moments.push_back(m);
        // For good is what lasts until the end.
        if (m.fate == Fate::WithTheSun)
            leaving = -1;
        else if (leaving < 0)
            leaving = days;
        if ((m_moments.size() - 1) % kEvery == 0)
        {
            Map &map = m_maps.emplace_back();
            map.fades = static_cast<float>(frost.winds());
            map.warmth.resize(Climate::kCells), map.ice.resize(Climate::kCells);
            for (std::size_t i = 0; i < map.warmth.size(); ++i)
            {
                map.warmth[i] = static_cast<std::int16_t>(std::clamp(frost.map()[i] * 50, 0.0, 32767.0));
                map.ice[i] = static_cast<std::uint8_t>(std::min(255.0, std::ceil(10 * std::sqrt(frost.ice()[i]))));
            }
        }
        if (progress)
            progress->store(static_cast<float>(days / last));
        if (days >= last || m.fate == Fate::Burnt || (stop && *stop))
            break;
        // One day at a time where a day makes a difference.
        const int parts = m.sun.share + m.star.share > 2 || std::min(m.sunAu, m.starAu) < 0.5 ? 5 : 1;
        for (int n = 0; n < parts; ++n)
        {
            m_passage.reach(days + kStepDays * (n + 1) / parts);
            b = m_passage.at(days + kStepDays * (n + 0.5) / parts);
            frost.step(kStepDays / parts, lampOf(b, Orb::Sun, 1), lampOf(b, Orb::Visitor, light));
        }
        b = m_passage.at(days + kStepDays);
    }
    m_left = leaving;
    b = m_passage.at(lastDays());
    m_orbit = orbitOf(b, Orb::Earth, fate() == Fate::WithTheStar ? Orb::Visitor : Orb::Sun);
    const OrbitShape moon = orbitOf(b, Orb::Moon, Orb::Earth);
    m_moon = moon.closed && moon.farthestAu < 0.01;
}

double StarPass::yearsBetween(const PassingStar &s)
{
    // Within 100 au about 1% in a billion years (Raymond et al. 2024, https://arxiv.org/abs/2311.12171, for a typical 40.2 km/s). For a smaller
    // target the chance shrinks with its area, less what the pull of both adds by bending the path.
    const auto area = [&s](double au, double kmS) { return au * au + 2 * 887.1 * (1 + s.massSuns) * au / (kmS * kmS); };
    return 1e11 * area(100, 40.2) / area(s.closestAu, s.speedKmS);
}

// The four cells around a place, and how much each of them counts.
struct StarPass::Around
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

StarPass::Moment StarPass::at(double days) const
{
    const double step = std::clamp(days / kStepDays, 0.0, static_cast<double>(m_moments.size() - 1));
    const std::size_t i = static_cast<std::size_t>(step), j = std::min(i + 1, m_moments.size() - 1);
    const double part = step - static_cast<double>(i);
    const Moment &a = m_moments[i], &b = m_moments[j];
    const auto mix = [part](double x, double y) { return x + (y - x) * part; };
    Moment m = part < 0.5 ? a : b;
    m.sun = {mix(a.sun.share, b.sun.share), mix(a.sun.northDeg, b.sun.northDeg)}, m.star = {mix(a.star.share, b.star.share), mix(a.star.northDeg, b.star.northDeg)};
    m.sunAu = mix(a.sunAu, b.sunAu), m.starAu = mix(a.starAu, b.starAu), m.moonKm = mix(a.moonKm, b.moonKm);
    m.world = mix(a.world, b.world), m.frozenSea = mix(a.frozenSea, b.frozenSea), m.tide = mix(a.tide, b.tide);
    return m;
}

double StarPass::usual(double latitudeDeg, double longitudeDeg, double days) const
{
    return m_weather->celsius(std::fmod(m_startOfYear - 1 + std::max(days, 0.0), kPassYear) / kPassYear * 12, latitudeDeg, longitudeDeg);
}

double StarPass::celsius(double latitudeDeg, double longitudeDeg, double days) const
{
    const double step = std::clamp(days / (kStepDays * kEvery), 0.0, static_cast<double>(m_maps.size() - 1));
    const std::size_t a = static_cast<std::size_t>(step), b = std::min(a + 1, m_maps.size() - 1);
    const double part = step - static_cast<double>(a);
    const double fades = m_maps[a].fades * (1 - part) + m_maps[b].fades * part;
    // What sets this place apart from its cell, such as its height, matters as long as there is weather.
    const double month = std::fmod(m_startOfYear - 1 + std::max(days, 0.0), kPassYear) / kPassYear * 12 - 0.5;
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

double StarPass::iceM(double latitudeDeg, double longitudeDeg, double days) const
{
    const std::size_t i = std::min(static_cast<std::size_t>(std::max(0.0, days / (kStepDays * kEvery))), m_maps.size() - 1);
    const Around near(latitudeDeg, longitudeDeg);
    double root = 0;
    for (std::size_t k = 0; k < 4; ++k)
        root += near.parts[k] * m_maps[i].ice[near.cells[k]] / 10.0;
    return root * root;
}

double StarPass::firstDay(double latitudeDeg, double longitudeDeg, double limit, bool colder) const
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

const std::vector<ImaginedPass> &imaginedPasses()
{
    // Found among thousands of random passages.
    static const std::vector<ImaginedPass> all = {
        {"dark", "Alone in the dark", "A star like the Sun comes from the south. The Earth is thrown out and never sees a warm day again.", {1, 30, 0.5, 110, -29, 80, 12391}},
        {"taken", "A new sun", "The star takes the Earth along. A year there has 16 months.", {1, 30, 0.5, 52, -40, 253, 11938}},
        {"oval", "Years of extremes", "A small red star passes. The Earth stays with the Sun, but its orbit is now an oval.", {0.3, 25, 0.4, 210, 51, 338, 12535}},
        {"furnace", "Too close to the Sun", "The star pushes the Earth inwards, closer to the Sun than Mercury is.", {1, 30, 0.5, 136, -9, 33, 10641}},
        {"moon", "The Moon falls", "The Earth stays with the Sun, but the orbit of the Moon is upset. Two years later it hits.", {1, 30, 0.5, 321, -30, 257, 10920}},
        {"planet", "A lost planet", "Ten times as heavy as Jupiter, and dark. It passes closer to us than Venus is, on average, and the Earth hardly notices.", {0.01, 40, 0.6, 30, 5, 90, 11000, false}},
    };
    return all;
}
} // namespace impact
