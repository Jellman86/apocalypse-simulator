#include "ImpactCore/Zones.h"

#include "ImpactCore/Strike.h"

#include <algorithm>
#include <cmath>

namespace impact
{
namespace
{
constexpr double kFarSideM = 3.14159265358979323846 * kEarthRadiusM;

struct Level
{
    double least;
    const char *name, *limit;
    bool main;
};

// Table 4 of Collins et al. (2005), and Gi et al. (2018) for the weakest.
constexpr Level kBlastPa[] = {
    {42600, "Brick buildings collapse", "42.6 kPa", false},
    {26800, "Wooden houses and most trees fall", "26.8 kPa", true},
    {6900, "Most windows shatter", "6.9 kPa", true},
    {kWindowBreakPa, "Some windows break", "0.7 kPa", false},
};
// Table 1 of the same paper, for an explosion of 1 Mt. The amounts grow with the sixth root of the energy (Eq. 39).
constexpr Level kHeatMJm2[] = {
    {1.0, "Clothing catches fire", "", false},
    {0.42, "Third-degree burns", "", true},
    {0.25, "Second-degree burns", "", false},
    {0.13, "First-degree burns", "", true},
};
// The same table as secondsToBurn().
constexpr Level kHeatWm2[] = {
    {12000, "Skin blisters within 11 seconds", "12 kW/m²", true},
    {5000, "Skin blisters within 40 seconds", "5 kW/m²", false},
    {kBearableWm2, "Skin blisters in about 2 minutes", "2.5 kW/m²", true},
};
constexpr Level kIntensity[] = { // 8 begins at 7.5, as in shakingText()
    {7.5, "Shaking partly collapses buildings", "intensity 8 of 12", true},
    {5.5, "Shaking felt by all, slight damage", "intensity 6 of 12", false},
    {3.5, "Shaking felt indoors", "intensity 4 of 12", false},
};
constexpr Level kDebrisM[] = {
    {1.0, "Debris a metre deep", "1 m", false},
    {0.1, "Debris 10 cm deep", "10 cm", true},
    {0.01, "Debris 1 cm deep", "1 cm", false},
};

// What the nuclear radiation of the first minute does, without medical care. [OTA] page 20: 4.5 Gy kills half. [GD] Table 12.108 for the second.
constexpr Level kDoseGy[] = {
    {4.5, "Radiation kills most people within weeks", "4.5 Gy", true},
    {1, "Radiation makes some people ill", "1 Gy", false},
};

// Two rings on top of each other cannot be told apart, so only the worse one is kept.
void add(std::vector<Zone> &out, ZoneKind kind, const Level &level, double radiusM, double seconds)
{
    if (!(radiusM > 0))
        return;
    if (!out.empty() && out.back().kind == kind && radiusM < 1.02 * out.back().radiusM)
        out.back().main |= level.main;
    else
        out.push_back({kind, level.name, level.limit, radiusM, seconds, level.main});
}

void addShaking(std::vector<Zone> &out, const Simulation &impact)
{
    if (!impact.summary().hasSeismic)
        return;
    for (const Level &l : kIntensity)
    {
        const double r = reach([&](double d) { return impact.effectsAt(d).shakingIntensity; }, l.least);
        add(out, ZoneKind::Shaking, l, r, impact.effectsAt(r).seismicArrivalSeconds);
    }
}
} // namespace

const char *toString(ZoneKind kind)
{
    constexpr const char *names[] = {"Ground", "Blast", "Heat", "Shaking", "Falling debris", "Radiation", "Fallout"};
    static_assert(sizeof names / sizeof *names == kZoneKinds);
    return names[static_cast<int>(kind)];
}

double reach(const std::function<double(double)> &amount, double least)
{
    // Step inwards from the far side of the world to the first place that has enough, then close in on the edge.
    constexpr int steps = 160;
    const double ratio = std::pow(kFarSideM, 1.0 / steps);
    double outer = kFarSideM, inner = outer;
    if (amount(outer) >= least)
        return outer;
    do
    {
        outer = inner;
        inner = outer / ratio;
        if (inner < 1)
            return 0;
    } while (!(amount(inner) >= least));
    for (int i = 0; i < 24; ++i)
    {
        const double middle = 0.5 * (inner + outer);
        (amount(middle) >= least ? inner : outer) = middle;
    }
    return inner;
}

std::vector<Zone> zones(const Simulation &impact)
{
    const Summary &s = impact.summary();
    std::vector<Zone> out;
    if (s.craterDiameterM.best > 0)
        out.push_back({ZoneKind::Ground, "Crater", "rim", s.craterDiameterM.best / 2, s.settledSeconds, true});
    if (s.fireballRadiusM > 0)
        out.push_back({ZoneKind::Ground, "Fireball", "at its widest", s.fireballRadiusM, s.fireballPeakSeconds, true});
    for (const Level &l : kBlastPa)
    {
        const double r = impact.radiusOfOverpressure(l.least);
        add(out, ZoneKind::Blast, l, r, r > 0 ? impact.blastArrival(r) : 0);
    }
    if (s.fireballRadiusM > 0)
    {
        const double scale = 1e6 * std::pow(s.surfaceEnergyJ / kJoulesPerMt, 1.0 / 6.0);
        for (const Level &l : kHeatMJm2)
            add(out, ZoneKind::Heat, l, reach([&](double d) { return impact.effectsAt(d).thermalExposureJm2.best; }, l.least * scale), s.fireballPeakSeconds);
    }
    if (impact.sky())
        for (const Level &l : kHeatWm2)
        {
            const double r = reach([&](double d) { return impact.effectsAt(d).skyFluxWm2; }, l.least);
            add(out, ZoneKind::Heat, l, r, impact.effectsAt(r).skyFluxSeconds);
        }
    addShaking(out, impact);
    for (const Level &l : kDebrisM)
    {
        const double r = reach([&](double d) { return impact.effectsAt(d).ejectaThicknessM; }, l.least);
        add(out, ZoneKind::Debris, l, r, impact.effectsAt(r).ejectaArrivalSeconds);
    }
    return out;
}

double edge(const Simulation &impact, const Zone &zone, double bearing)
{
    if (zone.kind != ZoneKind::Blast || zone.radiusM > 0.999 * kFarSideM)
        return zone.radiusM;
    return impact.radiusOfOverpressure(impact.overpressureAt(zone.radiusM), bearing);
}

std::vector<Zone> zones(const Simulation &impact, const Air &air, double craterM)
{
    // The worst of the whole day at each distance, averaged over four directions.
    struct Ring
    {
        double distanceM = 0, seconds[3] = {}, amount[3] = {}; // blast, heat, debris
        bool buried = false;
        double buriedSeconds = 0;
    };
    constexpr int count = 48;
    constexpr double nearest = 2e5;
    std::vector<Ring> rings(count);
    for (int i = 0; i < count; ++i)
    {
        Ring &r = rings[static_cast<size_t>(i)];
        r.distanceM = nearest * std::pow(kFarSideM / nearest, double(i) / (count - 1));
        for (int turn = 0; turn < 4; ++turn)
        {
            const Outlook o = air.outlookAt(std::min(r.distanceM, kFarSideM * (1 - 1e-9)), turn * kFarSideM / kEarthRadiusM / 2);
            r.buried = o.buriedSeconds > 0 || o.airK.value == 0;
            r.buriedSeconds = o.buriedSeconds;
            r.amount[0] += o.overpressurePa.value / 4, r.seconds[0] += o.overpressurePa.seconds / 4;
            r.amount[1] += o.groundFluxWm2.value / 4, r.seconds[1] += o.groundFluxWm2.seconds / 4;
            r.amount[2] += o.rockKgM2 / 2700 / 4;
        }
        r.seconds[2] = air.until();
    }
    // Outwards until there is too little for the first time. Waves meet again on the far side of the world, so
    // looking from there would find another edge.
    const auto edge = [&](int which, double least, double &seconds) {
        size_t i = 0;
        while (i < rings.size() && (rings[i].buried || rings[i].amount[which] >= least))
            ++i;
        if (i == 0)
            return 0.0;
        const Ring &a = rings[i - 1];
        seconds = a.buried ? a.buriedSeconds : a.seconds[which];
        if (i == rings.size() || a.buried)
            return a.distanceM;
        const Ring &b = rings[i];
        const double share = std::log(a.amount[which] / least) / std::log(a.amount[which] / std::max(b.amount[which], 1e-3 * least));
        seconds += share * (b.seconds[which] - a.seconds[which]);
        return a.distanceM * std::pow(b.distanceM / a.distanceM, std::clamp(share, 0.0, 1.0));
    };

    std::vector<Zone> out;
    if (craterM > 0)
        out.push_back({ZoneKind::Ground, "Crater", "at its widest", craterM / 2, impact.summary().excavationSeconds, true});
    double buried = 0, when = 0;
    for (const Ring &r : rings)
        if (r.buried)
            buried = r.distanceM, when = r.buriedSeconds;
    if (buried > craterM / 2)
        out.push_back({ZoneKind::Ground, "Buried by flying rock", "", buried, when, true});
    const auto addAll = [&](ZoneKind kind, int which, const auto &levels) {
        for (const Level &l : levels)
        {
            double seconds = 0;
            const double r = edge(which, l.least, seconds);
            add(out, kind, l, r, seconds);
        }
    };
    addAll(ZoneKind::Blast, 0, kBlastPa);
    addAll(ZoneKind::Heat, 1, kHeatWm2);
    addShaking(out, impact);
    addAll(ZoneKind::Debris, 2, kDebrisM);
    return out;
}

std::vector<Zone> zones(const Nuclear &bomb, bool all)
{
    const NuclearSummary &m = bomb.summary();
    std::vector<Zone> every;
    every.push_back({ZoneKind::Ground, "Crater", "rim", m.craterRadiusM.best, 1.0, true});
    every.push_back({ZoneKind::Ground, "Fireball", "at its widest", m.fireballTouchesGround ? m.fireballRadiusM : 0, m.brightestSeconds, true});
    const auto blast = [&](const Level &l) {
        const double r = bomb.radiusOfOverpressure(l.least);
        const std::optional<NuclearBlast> there = bomb.effectsAt(r).blast;
        every.push_back({ZoneKind::Blast, l.name, l.limit, r, there ? there->arrivalSeconds : 0, l.main});
    };
    // [OTA] chapter II: at 20 psi even multistorey buildings of reinforced concrete are demolished.
    blast({20 * kPascalPerPsi, "Concrete buildings destroyed", "20 psi", false});
    for (const Level &l : kBlastPa)
        blast(l);
    struct Burns
    {
        NuclearBurn burn;
        const char *name;
        bool main;
    };
    for (const Burns &b : {Burns{NuclearBurn::Third, "Third-degree burns", true}, Burns{NuclearBurn::Second, "Second-degree burns", false}, Burns{NuclearBurn::First, "First-degree burns", true}})
    {
        const double r = bomb.radiusOfBurn(b.burn);
        every.push_back({ZoneKind::Heat, b.name, "", r, bomb.effectsAt(r).heat.seconds, b.main});
    }
    for (const Level &l : kDoseGy)
        every.push_back({ZoneKind::Radiation, l.name, l.limit, bomb.radiusOfDose(l.least).value_or(0), 60, l.main});
    if (all)
        return every;
    std::vector<Zone> out;
    for (const Zone &z : every)
        add(out, z.kind, {0, z.name, z.limit, z.main}, z.radiusM, z.seconds);
    return out;
}
} // namespace impact
