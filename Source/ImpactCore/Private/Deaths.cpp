#include "ImpactCore/Deaths.h"

#include <algorithm>
#include <cmath>

namespace impact
{
namespace
{
constexpr double kDeathPi = 3.14159265358979323846;
constexpr double kHalfWorldM = kDeathPi * kEarthRadiusM;

// Eq. 3 of Rumpf et al. (2017), arXiv:1702.05798: a chance that rises from 0 to most, half of it at the middle.
double rise(double amount, double middle, double steep, double most = 1)
{
    return most / (1 + std::exp(-steep * (amount - middle)));
}

// These curves are never quite zero, so with nothing happening at all they would still kill thousands of people around the
// world. We start each where its source says the harm starts.

// Table 1, from damage to the lungs. That starts at 12 psi ([GD] Table 12.38).
double killedByPressure(double pa) { return pa < 12 * kPascalPerPsi ? 0 : rise(pa, 4.404e5, 2.424e-5); }
// Falling houses and flying things. The paper works out six points from tornadoes and draws a curve near them (Table 3).
// Below 60 m/s that curve is 3 to 300 times higher than the points, so there we go by the points.
double killedByWind(double mps)
{
    constexpr double at[][2] = {{33.5, 4.4e-5}, {43.5, 1.5e-3}, {54.5, 0.013}, {67, 0.10}, {81.5, 0.17}, {89, 0.26}};
    if (mps < 29) // the weakest tornado
        return 0;
    if (mps <= at[0][0])
        return at[0][1];
    for (std::size_t i = 1; i < std::size(at); ++i)
        if (mps < at[i][0])
            return at[i - 1][1] * std::pow(at[i][1] / at[i - 1][1], (mps - at[i - 1][0]) / (at[i][0] - at[i - 1][0]));
    return std::max(at[5][1], rise(mps, 112.4, 5.483e-2));
}
// Table 5. The magnitude of an earthquake right there that shakes as hard.
double killedByShaking(double magnitude) { return magnitude <= 0 ? 0 : rise(magnitude, 8.686, 2.516); }
// Eq. 34. The load on the roof in kPa. Houses of medium strength.
double killedByDebris(double kPa) { return kPa <= 0 ? 0 : 0.078 * std::pow(1 + std::exp(-1.37 * (kPa - 3.14)), -4.6); }

// 22% are outdoors, and a third of the others sit where the light comes in through a window.
constexpr double kInTheLight = 0.47;
// Table 4, for a flash as long as that of 1 Mt. What it takes grows with the sixth root of the energy, as for all the
// other burns (Eq. 39 of Collins et al. 2005). Nobody dies of burns of the first degree, so it starts at the second.
double killedByFlash(double jm2, double energyJ)
{
    const double likeOneMt = jm2 / std::pow(std::max(energyJ, 1.0) / kJoulesPerMt, 1.0 / 6.0);
    return likeOneMt < 0.25e6 ? 0 : rise(likeOneMt, 7.316e5, 5.623e-6, kInTheLight);
}
// Heat that goes on for minutes or hours. The Health and Safety Laboratory (HSL/2004/04) counts it in (kW/m2)^(4/3) s:
// 2000 kills half, and 1000 kills 1 to 5%. The curve through those two is ours.
double killedByGlow(double fluxWm2, double jm2)
{
    if (fluxWm2 < 1000) // about as much as the sun
        return 0;
    const double dose = std::cbrt(fluxWm2 / 1000) * jm2 / 1000; // as if at its strongest throughout
    return kInTheLight * 0.5 * std::erfc(-std::log(dose / 2000) / 0.369 / std::sqrt(2.0));
}

// [OTA] US Congress, Office of Technology Assessment (1979), The Effects of Nuclear War, figure 1 on page 19: the share
// of people killed and injured by the blast between two circles.
constexpr struct
{
    double psi, killed, injured;
} kDeathBands[] = {{12, 0.98, 0.02}, {5, 0.50, 0.40}, {2, 0.05, 0.45}, {1, 0.00, 0.25}};

// The steps at which people are counted, out to the far side of the world.
constexpr int kCrowdSteps = 240;
constexpr double kCrowdFirstM = 100;
double crowdRadius(int step) { return kCrowdFirstM * std::pow(kHalfWorldM / kCrowdFirstM, static_cast<double>(step) / (kCrowdSteps - 1)); }

double capShare(double radiusM) // of the whole world
{
    const double half = std::sin(0.5 * std::min(radiusM, kHalfWorldM) / kEarthRadiusM);
    return half * half;
}
} // namespace

double killedByBlast(double overpressurePa)
{
    for (const auto &band : kDeathBands)
        if (overpressurePa >= band.psi * kPascalPerPsi)
            return band.killed;
    return 0;
}

double killedByDose(double gray)
{
    // [OTA] pages 19 and 20: 3 Gy kills about a tenth, 4.5 Gy half and 6 Gy nine tenths. From 2 Gy people are severely ill.
    constexpr double at[][2] = {{2, 0}, {3, 0.1}, {4.5, 0.5}, {6, 0.9}, {7.5, 1}};
    if (gray <= at[0][0])
        return 0;
    for (std::size_t i = 1; i < std::size(at); ++i)
        if (gray < at[i][0])
            return at[i - 1][1] + (at[i][1] - at[i - 1][1]) * (gray - at[i - 1][0]) / (at[i][0] - at[i - 1][0]);
    return 1;
}

Risk riskAt(const Simulation &impact, double distanceM)
{
    const Effects e = impact.effectsAt(distanceM);
    Risk r;
    r.buried = e.insideCrater ? 1 : 0;
    r.pressure = killedByPressure(e.overpressurePa);
    r.wind = killedByWind(e.windMps);
    r.heat = killedByFlash(e.thermalExposureJm2.best, impact.summary().surfaceEnergyJ);
    r.shaking = impact.summary().hasSeismic ? killedByShaking(e.effectiveMagnitude) : 0;
    r.debris = killedByDebris(e.ejectaThicknessM * 1600 * 9.80665 / 1000); // the density in Eq. 33
    return r;
}

std::vector<RiskRing> risks(const Simulation &impact, const Air &air, double craterM)
{
    constexpr int count = 64;
    constexpr double nearest = 1e5;
    std::vector<RiskRing> out(count);
    for (int i = 0; i < count; ++i)
    {
        RiskRing &ring = out[static_cast<std::size_t>(i)];
        ring.distanceM = nearest * std::pow(kHalfWorldM / nearest, static_cast<double>(i) / (count - 1));
        Risk &r = ring.risk;
        for (int turn = 0; turn < 4; ++turn)
        {
            const Outlook o = air.outlookAt(std::min(ring.distanceM, kHalfWorldM * (1 - 1e-9)), turn * kDeathPi / 2);
            if (o.buriedSeconds > 0 || o.airK.value == 0)
            {
                r.buried += 0.25;
                continue;
            }
            r.pressure += killedByPressure(o.overpressurePa.value) / 4;
            r.wind += killedByWind(o.windMps.value) / 4;
            r.heat += killedByGlow(o.groundFluxWm2.value, o.groundHeatJm2) / 4;
            r.debris += killedByDebris(o.rockKgM2 * 9.80665 / 1000) / 4;
        }
        if (ring.distanceM < craterM / 2)
            r.buried = 1;
        if (impact.summary().hasSeismic)
            r.shaking = killedByShaking(impact.effectsAt(ring.distanceM).effectiveMagnitude);
    }
    return out;
}

BombRisk bombRisk(const Nuclear &bomb)
{
    BombRisk out;
    for (std::size_t i = 0; i < out.blast.size(); ++i)
        out.blast[i] = {bomb.radiusOfOverpressure(kDeathBands[i].psi * kPascalPerPsi), kDeathBands[i].killed, kDeathBands[i].injured};
    out.burnM = bomb.radiusOfBurn(NuclearBurn::Second);
    for (std::size_t i = 0; i < out.doseM.size(); ++i)
    {
        // The dose at which the middle of this eighth dies.
        const double share = (static_cast<double>(i) + 0.5) / static_cast<double>(out.doseM.size());
        double low = 0, high = 10;
        for (int k = 0; k < 40; ++k)
            (killedByDose(0.5 * (low + high)) < share ? low : high) = 0.5 * (low + high);
        out.doseM[i] = bomb.radiusOfDose(high).value_or(0);
    }
    return out;
}

Risk BombRisk::at(double distanceM, double exposed) const
{
    Risk r;
    for (const Band &band : blast)
        if (distanceM <= band.radiusM)
        {
            r.pressure = band.killed;
            break;
        }
    r.heat = distanceM <= burnM ? exposed : 0;
    for (const double radius : doseM)
        r.radiation += distanceM <= radius ? 1.0 / static_cast<double>(doseM.size()) : 0;
    return r;
}

Crowd::Crowd(const People &people, double latitudeDeg, double longitudeDeg)
{
    std::vector<double> radii;
    for (int i = 0; i < kCrowdSteps; ++i)
        radii.push_back(crowdRadius(i));
    m_inside = people.within(latitudeDeg, longitudeDeg, radii);
}

double Crowd::within(double radiusM) const
{
    const double area = capShare(radiusM);
    if (m_inside.empty())
        return area;
    // Between two steps people are spread evenly.
    const double step = std::log(radiusM / kCrowdFirstM) / std::log(kHalfWorldM / kCrowdFirstM) * (kCrowdSteps - 1);
    if (!(step > 0))
        return m_inside.front() * area / capShare(kCrowdFirstM);
    const int i = std::min(static_cast<int>(step), kCrowdSteps - 2);
    const double a = capShare(crowdRadius(i)), b = capShare(crowdRadius(i + 1));
    const auto k = static_cast<std::size_t>(i);
    return m_inside[k] + (m_inside[k + 1] - m_inside[k]) * std::clamp((area - a) / (b - a), 0.0, 1.0);
}

std::vector<Crowd::Loss> Crowd::losses(const std::function<double(double)> &chance, const std::vector<double> &radiiM) const
{
    // Outwards in narrow rings. Every radius asked for is the edge of one of them.
    constexpr int perStep = 4;
    std::vector<double> edges = radiiM;
    const double most = radiiM.empty() ? 0 : *std::max_element(radiiM.begin(), radiiM.end());
    for (int i = 0; i < kCrowdSteps * perStep; ++i)
        if (const double r = kCrowdFirstM / 10 * std::pow(10 * kHalfWorldM / kCrowdFirstM, static_cast<double>(i) / (kCrowdSteps * perStep - 1)); r < most)
            edges.push_back(r);
    std::sort(edges.begin(), edges.end());
    struct Sum
    {
        double radiusM, people, killed, area, areaKilled;
    };
    std::vector<Sum> sums;
    Sum s{0, 0, 0, 0, 0};
    for (const double edge : edges)
    {
        if (edge <= s.radiusM)
            continue;
        const double people = within(edge), area = capShare(edge), here = chance(0.5 * (s.radiusM + edge));
        s = {edge, people, s.killed + here * std::max(0.0, people - s.people), area, s.areaKilled + here * (area - s.area)};
        sums.push_back(s);
    }
    std::vector<Loss> out;
    for (const double radius : radiiM)
    {
        const auto at = std::find_if(sums.begin(), sums.end(), [&](const Sum &sum) { return sum.radiusM >= radius; });
        if (at == sums.end())
            out.push_back({});
        else if (m_inside.empty() || at->people < 1)
            out.push_back({m_inside.empty() ? 0 : at->people, m_inside.empty() ? 0 : at->killed, at->areaKilled / at->area});
        else
            out.push_back({at->people, at->killed, at->killed / at->people});
    }
    return out;
}
} // namespace impact
