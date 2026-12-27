// [C05] Collins, Melosh & Marcus (2005), Meteoritics & Planetary Science 40(6), 817-840: how much rock lands how far
//       away, and when.
// [M90] Melosh, Schneider, Zahnle & Latham (1990), Ignition of global wildfires at the Cretaceous/Tertiary boundary,
//       Nature 343, 251-254: the same approach, for one impact.
#include "ImpactCore/Reentry.h"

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
