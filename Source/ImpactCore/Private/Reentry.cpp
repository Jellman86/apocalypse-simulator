// [C05] Collins, Melosh & Marcus (2005), Meteoritics & Planetary Science 40(6), 817-840: how much rock lands how far
//       away, and when.
// [M90] Melosh, Schneider, Zahnle & Latham (1990), Ignition of global wildfires at the Cretaceous/Tertiary boundary,
//       Nature 343, 251-254: the same approach, for one impact.
#include "ImpactCore/Reentry.h"

#include "ImpactCore/Ash.h"

#include <algorithm>
#include <cmath>

namespace impact
{
namespace
{
constexpr double kReentryPi = 3.14159265358979323846, kFarM = kReentryPi * kEarthRadiusM;
constexpr double kStoppedJ = 200 * kJoulesPerMt; // [C05]: the atmosphere confines the debris of anything weaker

// The orbit of a stone thrown up at 45 degrees that comes down this far round the world, as an angle at Earth's centre:
// how fast it leaves, which is also how fast it returns, and how long it is away. The same orbits as [C05] Eqs. 49 to 52,
// written so that they also hold beyond a quarter of the way round.
struct Throw
{
    double speedMps, seconds;
};
Throw throwTo(double angle)
{
    const double t = std::tan(angle / 2), x = 2 * t / (1 + t); // speed squared over that of a circular orbit
    const double a = kEarthRadiusM / (2 - x), e = std::sqrt(1 - 0.5 * x * (2 - x));
    const double leaves = 2 * std::atan(std::sqrt((1 - e) / (1 + e)) / std::tan(angle / 4)); // eccentric anomaly
    return {std::sqrt(x * kGravity * kEarthRadiusM), 2 * (kReentryPi - leaves + e * std::sin(leaves)) * std::sqrt(a / kGravity) * a / kEarthRadiusM};
}
} // namespace

double debrisFallSeconds(double diameterM)
{
    constexpr double from = 70000, step = 500;
    const auto falls = [](double d) {
        double seconds = 0;
        for (double z = step / 2; z < from; z += step)
            seconds += step / fallSpeed(d, 2700, 1, z);
        return seconds;
    };
    static const double droplets = falls(AirSettings{}.dropletM); // by far the most asked for
    return diameterM <= AirSettings{}.dropletM ? droplets : falls(diameterM);
}

// A grain slowed down by air that thins out by e every H metres meets the most power at rho = sin(a) (m/A) 2 / (3 Cd H), when it has lost a
// factor of e^(1/3) of its speed V: V^3 (m/A) sin(a) / (3 e Cd H) on its cross-section, from its equation of motion. So high up every molecule
// leaves its energy behind (Cd = 2), and the grain is so small that it sends it out again at once, in all directions.
double enteringGrainK(double speedMps)
{
    constexpr double heavy = 2.0 / 3 * 2700, thins = 5900; // kg/m3, and m at 200 K
    const double perArea = heavy * AirSettings{}.dropletM;
    const double power = std::pow(speedMps, 3) * perArea * std::sin(kReentryPi / 4) / (3 * std::exp(1.0) * 2 * thins);
    return std::pow(power / (4 * 5.670374e-8), 0.25);
}

// Planck's law, seen by the eye: 683 lm/W at best, and the usual bell curve for the CIE 1924 response, 1.019 exp(-285.4 (x - 0.559)^2) in micrometres.
double glowLuminance(double temperatureK)
{
    constexpr double from = 300, step = 20;
    static const std::vector<double> logs = [] {
        std::vector<double> out;
        for (double kelvin = from; kelvin <= 8000; kelvin += step)
        {
            double sum = 0;
            constexpr double wide = 0.01;
            for (double x = 0.385; x < 0.78; x += wide)
                sum += 1.019 * std::exp(-285.4 * (x - 0.559) * (x - 0.559)) * 1.191043e8 / (std::pow(x, 5) * std::expm1(14387.77 / (x * kelvin))) * wide; // W/m2/sr
            out.push_back(std::log(683 * sum));
        }
        return out;
    }();
    if (!(temperatureK > from))
        return 0;
    const double place = std::min((temperatureK - from) / step, static_cast<double>(logs.size()) - 1.001);
    const std::size_t i = static_cast<std::size_t>(place);
    return std::exp(logs[i] + (logs[i + 1] - logs[i]) * (place - static_cast<double>(i)));
}

// Sunlight on the ground: 100,000 lux and 1000 W/m2.
double seenOfHeat(double temperatureK)
{
    return temperatureK > 300 ? kReentryPi * glowLuminance(temperatureK) / (5.670374e-8 * std::pow(temperatureK, 4)) / 100 : 0;
}

// The droplets are dark glass and stop what hits them. That three tenths of it bounce off is our own.
double throughDebris(double aloftKgM2, double diameterM) { return lightThrough(1.5 * std::max(aloftKgM2, 0.0) / (2700 * diameterM), 0.3); }

DebrisGlow debrisGlow(double groundFluxWm2, double aloftKgM2, double distanceM)
{
    if (!(groundFluxWm2 > 0))
        return {};
    const double sheet = std::pow(groundFluxWm2 / 5.670374e-8, 0.25), grains = std::max(sheet, enteringGrainK(throwTo(std::clamp(distanceM / kEarthRadiusM, 0.02, 3.1)).speedMps));
    return {glowLuminance(grains) * std::pow(sheet / grains, 4) * throughDebris(aloftKgM2), grains};
}

std::vector<RingFall> ringFalls(const Simulation &impact)
{
    std::vector<RingFall> out;
    if (!Reentry::suits(impact))
        return out;
    constexpr int count = 200;
    const Summary &s = impact.summary();
    const double wide = s.transientDiameterM.best, inner = 0.525 * wide, outer = 0.98 * kFarM;
    const double density = impact.scenario().waterDepthM > 0 ? 2700.0 : impact.scenario().targetDensityKgM3;
    for (int i = 0; i < count; ++i)
    {
        const double from = inner * std::pow(outer / inner, double(i) / count), to = inner * std::pow(outer / inner, (i + 1.0) / count);
        // Eq. 47 over the ring. It was meant for a flat Earth. On the globe the same rock lands on less ground, so
        // that it piles up again at the far side.
        const double volume = 2 * kReentryPi / 112 * std::pow(wide, 4) * (1 / from - 1 / to);
        const Throw flight = throwTo((std::sqrt(from * to) - 0.5 * wide) / kEarthRadiusM);
        // Launch speeds and angles differ, so not all of it arrives at once. Half of the time either way is our
        // assumption, as for the lumps in Air.cpp.
        out.push_back({from, to, 0.5 * flight.seconds, 1.5 * flight.seconds, density * volume, 0.5 * density * volume * flight.speedMps * flight.speedMps});
    }
    return out;
}

bool Reentry::suits(const Simulation &impact)
{
    return impact.summary().groundEnergyJ >= kStoppedJ && impact.summary().transientDiameterM.best > 0;
}

Reentry::Reentry(const Simulation &impact, double untilSeconds, Work *work)
    : m_nearestM(std::max(1000.0, 0.5 * impact.summary().transientDiameterM.best)), m_cavityM(0.5 * impact.summary().transientDiameterM.best)
{
    AirSettings settings;
    settings.skyDistances = 90;
    settings.finestM = m_nearestM;
    m_air = std::make_shared<const Air>(ringFalls(impact), untilSeconds, settings, work);
    for (int i = 0; i < kSteps; ++i)
        m_table.push_back(m_air->outlookAt(std::min(m_nearestM * std::pow(kFarM / m_nearestM, i / (kSteps - 1.0)), kFarM * (1 - 1e-9)), 0));
}

double Reentry::flightSeconds(double distanceM) const
{
    return throwTo(std::clamp(distanceM - m_cavityM, 1.0, 0.98 * kFarM) / kEarthRadiusM).seconds;
}

Outlook Reentry::at(double distanceM) const
{
    const double place = std::clamp(std::log(std::max(distanceM, 1.0) / m_nearestM) / std::log(kFarM / m_nearestM), 0.0, 1.0) * (kSteps - 1);
    const size_t i = std::min(static_cast<size_t>(place), static_cast<size_t>(kSteps - 2));
    const double f = place - static_cast<double>(i);
    const Outlook &a = m_table[i], &b = m_table[i + 1];
    const auto mix = [f](double from, double to) { return from + f * (to - from); };
    const auto peak = [&](const Outlook::Peak &p, const Outlook::Peak &q) { return Outlook::Peak{mix(p.value, q.value), mix(p.seconds, q.seconds)}; };
    Outlook o;
    o.overpressurePa = peak(a.overpressurePa, b.overpressurePa);
    o.windMps = peak(a.windMps, b.windMps);
    o.airK = peak(a.airK, b.airK);
    o.groundFluxWm2 = peak(a.groundFluxWm2, b.groundFluxWm2);
    o.groundHeatJm2 = mix(a.groundHeatJm2, b.groundHeatJm2);
    o.rockKgM2 = mix(a.rockKgM2, b.rockKgM2);
    return o;
}
} // namespace impact
