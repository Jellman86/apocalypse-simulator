// Exploding stars. Formulas of others carry their source, and assumptions of our own are marked as such.
//
// [B23] Brunton et al. (2023), Astrophysical Journal 947, 42: supernovae bright in X-rays.
// [G03] Gehrels et al. (2003), Astrophysical Journal 585, 1169: the ozone layer after a supernova nearby.
// [F23] Frederiks et al. (2023), Astrophysical Journal Letters 949, L7: the burst of 9 October 2022.
// [H05] Hurley et al. (2005), Nature 434, 1098: the flare of 27 December 2004.
// [I07] Inan et al. (2007), Geophysical Research Letters 34, L08103: where it stood overhead, and how far.
// [J20] Joyce et al. (2020), Astrophysical Journal 902, 63: how far away Betelgeuse is.
// [M07] Madronich (2007), Photochemistry and Photobiology 83, 1537: the UV index of a clear sky.
// [P14] Piran & Jimenez (2014), Physical Review Letters 113, 231102: how often bursts strike.
// [R14] Richardson et al. (2014), Astronomical Journal 147, 118: how bright supernovae are.
// [SSW] Smith, Scalo & Wheeler (2004), Icarus 171, 229: ultraviolet light from air that stops gamma rays.
// [T05] Thomas et al. (2005), Astrophysical Journal 634, 509: the ozone layer after a gamma-ray burst.
// [VH]  Van Heuklon (1979), Solar Energy 22, 63: the ozone layer by place and day.
#include "ImpactCore/Star.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>

namespace impact
{
namespace
{
constexpr double kStarPi = 3.14159265358979323846, kStarRad = kStarPi / 180;
constexpr double kRunJm2 = 100e3; // what the runs of [T05] received
constexpr int kBursts = 5, kSeasons = 4, kBands = 18, kMonths = 48;

double bandAt(int i) { return -85 + 10.0 * i; }

// How the loss of the whole world dies away after four years, against that at four years. [T05] Fig. 7, the middle of their
// twenty curves, by the year.
constexpr double kLeftAfter[] = {1, 0.71, 0.45, 0.25, 0.15, 0.084, 0.047, 0.03, 0.02, 0.013};
double leftAfter(double months)
{
    const double years = months / 12 - 4, last = std::size(kLeftAfter) - 1.0;
    if (years <= 0)
        return 1;
    if (years >= last)
        return kLeftAfter[std::size(kLeftAfter) - 1] * std::exp((last - years) * 0.43);
    const int i = static_cast<int>(years);
    return kLeftAfter[i] * std::pow(kLeftAfter[i + 1] / kLeftAfter[i], years - i);
}

double declination(double day) { return 23.44 * kStarRad * std::sin(2 * kStarPi * (day - 80) / 365.25); }

// The share of the ozone that is left goes with this power of the energy. [T05] ran three: 10, 100 and 1000 kJ/m2 took 16,
// 36 and 65% of the world's ozone, which this fits within 2 points. Written this way it can never take more than all of it.
// Below the least of those the loss is taken to go with the energy itself, because then the rays make less nitrogen oxide than
// the stratosphere has anyway. That is our assumption.
constexpr double kLeastRunJm2 = 10e3;
double powerOf(double raysJm2) { return std::pow(std::max(raysJm2, kLeastRunJm2) / kRunJm2, 0.39) * std::min(1.0, raysJm2 / kLeastRunJm2); }

double between(double a, double b, double t) { return a + (b - a) * t; }
} // namespace

const char *toString(StarKind kind)
{
    switch (kind)
    {
    case StarKind::Burst: return "Gamma-ray burst";
    case StarKind::Supernova: return "Supernova";
    case StarKind::BrightSupernova: return "Supernova bright in X-rays";
    case StarKind::Flare: return "Flare of a neutron star";
    }
    return "";
}

StarScenario typicalStar(StarKind kind)
{
    switch (kind)
    {
    case StarKind::Burst: return {kind, 6500, 5e45, 10};              // [T05] Sect. 2.2: 5e44 W for 10 s
    case StarKind::Supernova: return {kind, 26, 1.8e40, 300 * 86400}; // [G03] 1.8e47 erg over 300 days
    case StarKind::BrightSupernova: return {kind, 65, 1e43, 180 * 86400}; // [B23] Table 1: up to about 1e50 erg in half a year
    case StarKind::Flare: return {kind, 4, 2e39, 0.2};                // [H05] 2e46 erg in the first 0.2 s
    }
    return {};
}

const std::vector<FamousStar> &famousStars()
{
    static const std::vector<FamousStar> all = {
        // 15 kiloparsecs, at 21:30 UTC.
        {"flare2004", "Flare from a dead star", 2004, -20.4, -146.2, {StarKind::Flare, 49000, 2e39, 0.2, 362}},
        // [F23]: 1.2e55 erg from 745 megaparsecs, at 13:17 UTC. Overhead at right ascension 288.3 and declination 19.8 degrees.
        {"burst2022", "The brightest burst ever seen", 2022, 19.8, 70.9, {StarKind::Burst, 2.43e9, 1.2e48, 300, 282}},
        // About 8000 light years by most accounts. Whether it can burst at all, and points at us, is not known. A burst of the usual energy.
        {"wr104", "A burst from WR 104", 0, -23.6, 20, {StarKind::Burst, 8000, 5e45, 10, 172}},
        // [J20]: 168 parsecs.
        {"betelgeuse", "Betelgeuse explodes", 0, 7.4, 20, {StarKind::Supernova, 548, 1.8e40, 300 * 86400, 1}},
    };
    return all;
}

Reach reachOf(StarKind kind)
{
    switch (kind)
    {
    case StarKind::Burst: return {300, 33000};
    case StarKind::Supernova:
    case StarKind::BrightSupernova: return {15, 700};
    case StarKind::Flare: return {1, 160};
    }
    return {};
}

std::string validate(const StarScenario &s)
{
    // Written as "not inside" so that NaN is rejected too.
    if (!(s.distanceLy >= 1 && s.distanceLy <= 1e10))
        return "The distance must be between 1 light year and 10 billion light years.";
    if (!(s.raysJ >= 1e35 && s.raysJ <= 1e49))
        return "The energy of the rays is out of range.";
    if (!(s.seconds >= 0.001 && s.seconds <= 10 * kYearS))
        return "The rays must last between a millisecond and ten years.";
    if (!(s.day >= 1 && s.day <= 366))
        return "The day must be between 1 and 366.";
    return "";
}

std::optional<Ozone> Ozone::read(const void *data, std::size_t bytes)
{
    constexpr std::size_t head = 12, cells = static_cast<std::size_t>(kBursts) * kSeasons * kBands * kMonths;
    const auto *p = static_cast<const std::uint8_t *>(data);
    const std::uint8_t want[head] = {'O', 'Z', '0', '1', kBursts, 0, kSeasons, 0, kBands, 0, kMonths, 0};
    if (bytes != head + cells || std::memcmp(p, want, head) != 0 || std::any_of(p + head, p + bytes, [](std::uint8_t v) { return v > 200; }))
        return std::nullopt;
    Ozone out;
    out.m_half.assign(p + head, p + bytes);
    return out;
}

std::optional<Ozone> Ozone::load(const std::string &path)
{
    std::ifstream file(path, std::ios::binary);
    const std::vector<char> data{std::istreambuf_iterator<char>(file), {}};
    return read(data.data(), data.size());
}

double Ozone::lost(double underDeg, double season, double latitudeDeg, double months) const
{
    if (months < 0 || m_half.empty())
        return 0;
    const double b = std::clamp((90 - underDeg) / 45, 0.0, kBursts - 1.0), s = season - std::floor(season / kSeasons) * kSeasons;
    const double i = std::clamp((latitudeDeg + 85) / 10, 0.0, kBands - 1.0), m = std::clamp(months - 0.5, 0.0, kMonths - 1.0);
    const int b0 = std::min(static_cast<int>(b), kBursts - 2), s0 = static_cast<int>(s) % kSeasons;
    const int i0 = std::min(static_cast<int>(i), kBands - 2), m0 = std::min(static_cast<int>(m), kMonths - 2);
    const auto cell = [&](int B, int S, int I, int M) { return static_cast<double>(m_half[static_cast<std::size_t>(((B * kSeasons + S % kSeasons) * kBands + I) * kMonths + M)]) / 200; };
    const auto month = [&](int B, int S, int I) { return between(cell(B, S, I, m0), cell(B, S, I, m0 + 1), m - m0); };
    const auto band = [&](int B, int S) { return between(month(B, S, i0), month(B, S, i0 + 1), i - i0); };
    const auto time = [&](int B) { return between(band(B, s0), band(B, s0 + 1), s - s0); };
    return between(time(b0), time(b0 + 1), b - b0) * leftAfter(months);
}

// [VH] Eq. 4 with its constants for either half of the world. The numbers are also in Karavana-Papadimou et al. (2013), Global
// NEST Journal 15, 152. East of Greenwich they turn the pattern by 20 degrees. Here that comes in evenly over the 40 degrees
// around Greenwich and around the date line, because a jump would be a line on the map that is not there.
double usualOzone(double latitudeDeg, double longitudeDeg, double day)
{
    const bool north = latitudeDeg >= 0;
    const double swing = north ? 40 * std::sin(0.9865 * (day - 30) * kStarRad) : 30 * std::sin(0.9865 * (day + 152.625) * kStarRad);
    const double turn = std::abs(longitudeDeg) < 90 ? std::clamp(longitudeDeg + 20, 0.0, 40.0) / 2 : std::clamp((longitudeDeg > 0 ? 180 - longitudeDeg : -180 - longitudeDeg) + 20, 0.0, 40.0) / 2;
    const double along = north ? 20 * std::sin(3 * (longitudeDeg + turn) * kStarRad) : 20 * std::sin(2 * (longitudeDeg - 75) * kStarRad);
    const double s = std::sin((north ? 1.28 : 1.5) * latitudeDeg * kStarRad);
    return 235 + ((north ? 150 : 100) + swing + along) * s * s;
}

double noonSun(double latitudeDeg, double day) { return std::cos(latitudeDeg * kStarRad - declination(day)); }

double uvIndex(double sineOfSun, double ozone) { return sineOfSun <= 0 || ozone <= 0 ? 0 : 12.5 * std::pow(sineOfSun, 2.42) * std::pow(ozone / 300, -1.23); }

// An index of 1 is 25 mW/m2, weighted by how each colour reddens skin. The fairest skin takes about 250 J/m2 of that.
double burnSeconds(double index) { return index > 0 ? 250 / (0.025 * index) : std::numeric_limits<double>::infinity(); }

Star::Star(const StarScenario &scenario, double latitudeDeg, double longitudeDeg, const Ozone *ozone) : m_scenario(scenario), m_latitude(latitudeDeg), m_longitude(longitudeDeg)
{
    const double metres = scenario.distanceLy * kLightYearM;
    m_rays = scenario.raysJ / (4 * kStarPi * metres * metres);
    // [B23] Sect. 2: four times as much is needed of the soft X-rays of a supernova.
    m_power = powerOf(m_rays * (scenario.kind == StarKind::BrightSupernova ? 0.25 : 1));
    if (!ozone)
        return;
    constexpr int months = 12 * 16;
    m_lost.resize(static_cast<std::size_t>(kBands) * months);
    for (int i = 0; i < kBands; ++i)
        for (int m = 0; m < months; ++m)
        {
            const double run = std::min(ozone->lost(latitudeDeg, (scenario.day - 80) / 365.25 * 4, bandAt(i), m + 0.5), 0.99);
            const double lost = 1 - std::pow(1 - run, m_power);
            m_lost[static_cast<std::size_t>(i * months + m)] = static_cast<float>(lost);
            m_worstAnywhere = std::max(m_worstAnywhere, lost);
        }
    for (int m = 0; m < months; ++m)
    {
        const double world = worldLost((m + 0.5) * kMonthS);
        m_worstOfWorld = std::max(m_worstOfWorld, world);
        if (world > 0.01)
            m_recovered = (m + 1) * kMonthS;
    }
}

double Star::lost(double latitudeDeg, double seconds) const
{
    if (m_lost.empty() || seconds < 0)
        return 0;
    const int months = static_cast<int>(m_lost.size()) / kBands;
    // Rays that go on for months do their damage bit by bit. [T05] let theirs arrive at once.
    const double month = seconds / kMonthS, m = month - 0.5;
    if (m > months - 1)
        return 0;
    const double i = std::clamp((latitudeDeg + 85) / 10, 0.0, kBands - 1.0), at = std::max(m, 0.0);
    const int i0 = std::min(static_cast<int>(i), kBands - 2), m0 = std::min(static_cast<int>(at), months - 2);
    const auto cell = [&](int I, int M) { return static_cast<double>(m_lost[static_cast<std::size_t>(I * months + M)]); };
    const auto along = [&](int I) { return between(cell(I, m0), cell(I, m0 + 1), at - m0); };
    const double arrived = std::min(1.0, seconds / std::max(m_scenario.seconds, 86400.0));
    return between(along(i0), along(i0 + 1), i - i0) * arrived;
}

double Star::lostAtWorst(double latitudeDeg) const
{
    double most = 0;
    for (std::size_t m = 0; m < m_lost.size() / kBands; ++m)
        most = std::max(most, lost(latitudeDeg, (static_cast<double>(m) + 0.5) * kMonthS));
    return most;
}

double Star::worldLost(double seconds) const
{
    double sum = 0, area = 0;
    for (int i = 0; i < kBands; ++i)
    {
        const double a = std::cos(bandAt(i) * kStarRad);
        sum += a * lost(bandAt(i), seconds), area += a;
    }
    return sum / area;
}

Sunburn Star::sun(double latitudeDeg, double longitudeDeg, double seconds) const
{
    const double day = m_scenario.day + seconds / 86400, usual = usualOzone(latitudeDeg, longitudeDeg, day), height = noonSun(latitudeDeg, day);
    Sunburn out;
    out.seconds = seconds, out.lost = lost(latitudeDeg, seconds);
    out.usualIndex = uvIndex(height, usual), out.index = uvIndex(height, usual * (1 - out.lost));
    return out;
}

double Star::heightOf(double latitudeDeg, double longitudeDeg) const
{
    const double a = latitudeDeg * kStarRad, b = m_latitude * kStarRad;
    return std::sin(a) * std::sin(b) + std::cos(a) * std::cos(b) * std::cos((longitudeDeg - m_longitude) * kStarRad);
}

bool Star::everRises(double latitudeDeg) const { return std::cos((latitudeDeg - m_latitude) * kStarRad) > 0; }

double Star::worstIndex(double latitudeDeg, double longitudeDeg) const
{
    double most = 0;
    for (double days = 0; days < 3652; days += 10)
        most = std::max(most, sun(latitudeDeg, longitudeDeg, days * 86400).index);
    return most;
}

StarHere Star::at(double latitudeDeg, double longitudeDeg) const
{
    StarHere out;
    const double a = latitudeDeg * kStarRad, b = m_latitude * kStarRad;
    out.height = heightOf(latitudeDeg, longitudeDeg);
    // Rays that last for days see the whole Earth turn under them.
    if (m_scenario.seconds >= 86400)
    {
        const double x = std::clamp(-std::tan(a) * std::tan(b), -1.0, 1.0), half = std::acos(x);
        out.raysJm2 = m_rays * std::max(0.0, (half * std::sin(a) * std::sin(b) + std::cos(a) * std::cos(b) * std::sin(half)) / kStarPi);
    }
    else
    {
        out.raysJm2 = m_rays * std::max(0.0, out.height);
        out.flashJm2 = {2e-3 * out.raysJm2, std::sqrt(2e-3 * 4e-2) * out.raysJm2, 4e-2 * out.raysJm2}; // [SSW] abstract
    }
    constexpr double step = 5; // days
    for (double days = 0; days < 3652; days += step)
    {
        const Sunburn now = sun(latitudeDeg, longitudeDeg, days * 86400);
        if (now.index > out.worst.index)
            out.worst = now;
        if (now.lost > out.mostLost)
            out.mostLost = now.lost, out.mostLostSeconds = now.seconds;
        out.daysOver += now.index >= 11 ? step : 0;
        out.usualDaysOver += now.usualIndex >= 11 ? step : 0;
    }
    return out;
}

// [R14] Table 1, blue light: types IIP and IIn.
std::optional<double> Star::magnitude() const
{
    if (m_scenario.kind != StarKind::Supernova && m_scenario.kind != StarKind::BrightSupernova)
        return std::nullopt;
    const double parsecs = m_scenario.distanceLy / 3.2616;
    return (m_scenario.kind == StarKind::Supernova ? -16.75 : -18.53) + 5 * std::log10(parsecs / 10);
}

std::optional<double> Star::fullMoons() const
{
    const std::optional<double> m = magnitude();
    return m ? std::optional(std::pow(10, -0.4 * (*m + 12.7))) : std::nullopt;
}

double Star::yearsBetween() const
{
    const double parsecs = m_scenario.distanceLy / 3.2616;
    switch (m_scenario.kind)
    {
    case StarKind::Burst: return 5e8 / std::log(2.0) * std::pow(2000 / parsecs, 2); // [P14] even odds of one within 2 kpc in 500 million years
    case StarKind::Supernova: return 1e6 / 2 * std::pow(100 / parsecs, 3);           // Beech (2011), Astrophys. Space Sci. 336, 287
    default: return 0;
    }
}
} // namespace impact
