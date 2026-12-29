// Where the numbers come from: the curves of Deaths.cpp and Quake.cpp, turned round. What those do not cover has its
// source beside it.
#include "ImpactCore/Danger.h"

#include "ImpactCore/Ash.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>
#include <vector>

namespace impact
{
namespace
{
constexpr double kNoDanger = std::numeric_limits<double>::quiet_NaN();
constexpr double kRockDensity = 2700; // kg/m3, as the maps of simulated rock have it
constexpr double kAcross = 1.57079632679489662; // at right angles to the way the asteroid travels

// The least amount that kills this share, for a curve that only rises. No number if it does not get there by `high`.
double least(const std::function<double(double)> &killed, double share, double low, double high)
{
    if (!(killed(high) >= share))
        return kNoDanger;
    for (int i = 0; i < 60; ++i)
    {
        const double middle = std::sqrt(low * high);
        (killed(middle) >= share ? high : low) = middle;
    }
    return high;
}

Danger turned(const std::function<double(double)> &killed, double low, double high, const char *how)
{
    Danger d;
    d.some = least(killed, Danger::kFew, low, high), d.most = least(killed, Danger::kHalf, low, high), d.how = how;
    return d;
}

// What no curve of ours covers, from the sources beside each. Docs/DEATHS.md has them in full.
Danger limits(double some, double most, bool below, const char *how)
{
    Danger d;
    d.some = some, d.most = most, d.below = below, d.how = how;
    return d;
}
constexpr double kUsualAirC = 15;     // near the ground, averaged over the Earth and the year
// About as warm as skin. Hotter air heats the body, which then has only its sweat to cool it, day and night. In France 1 in 4,000 people
// died of nine days in August 2003 that were 29 on average, 38 by day and 21 at night (NOAA, GHCN-Daily, 14 stations).
constexpr double kAsWarmAsSkinC = 35;
// At 50 degrees and 35% humidity a wet cloth is no colder than 35 degrees, so that not even sweat cools anybody any more: Sherwood & Huber (2010)
constexpr double kNoSweatHelpsC = 50;
constexpr double kThreeHoursC = 60;   // which even healthy people in dry air stand for less than an hour in light clothes, and two and a half in others: ISO 13571
constexpr double kWinterClothesC = -10; // sitting still without heating, winter clothes no longer keep one warm: TB MED 508 (2005) Fig. 3-2
constexpr double kColdestTownC = -46; // Oymyakon in January, the coldest place where people live all year
constexpr double kFaintPa = 50700;    // 5,500 m up, where people who are not used to it begin to faint: NASA SP-3006 (1973)
constexpr double kDeathZonePa = 35600; // 8,000 m up, where even climbers who are used to it do not last: Firth et al. (2008)
constexpr double kSweptAwayM = 0.5;   // flowing at 1 m/s: "danger for some" in the flood hazard rating of FD2321 (2006)

// Heat that lasts for a while, and in some places for longer than in others. So the limits are the weakest heat by which that many
// die anywhere from ground zero outwards. Between two places next to each other both the heat and how long it lasts change evenly.
Danger underTheSky(const std::vector<std::pair<double, double>> &places) // the strongest, W/m2, and in all, J/m2, in order
{
    Danger d;
    d.how = "Burns, for people outdoors, as this heat can last for hours";
    const auto limit = [&places](double share) {
        double weakest = std::numeric_limits<double>::infinity();
        for (std::size_t i = 1; i < places.size(); ++i)
        {
            const auto &[fluxA, heatA] = places[i - 1];
            const auto &[fluxB, heatB] = places[i];
            if (!(fluxA > 0 && heatA > 0 && fluxB > 0 && heatB > 0))
                continue;
            const auto flux = [&](double way) { return fluxA * std::pow(fluxB / fluxA, way); };
            const auto dies = [&](double way) { return killedInTheOpen(flux(way), heatA * std::pow(heatB / heatA, way)) >= share; };
            const bool first = dies(0);
            if (first)
                weakest = std::min(weakest, fluxA);
            if (dies(1))
                weakest = std::min(weakest, fluxB);
            if (first == dies(1))
                continue;
            double low = 0, high = 1;
            for (int k = 0; k < 30; ++k)
                (dies(0.5 * (low + high)) == first ? low : high) = 0.5 * (low + high);
            weakest = std::min(weakest, flux(high));
        }
        return std::isfinite(weakest) ? weakest : kNoDanger;
    };
    d.some = limit(Danger::kFew), d.most = limit(Danger::kHalf);
    return d;
}

Danger flash(double energyJ)
{
    return turned([energyJ](double jm2) { return killedByFlash(jm2, energyJ) / kInTheLight; }, 1e3, 1e9, "Burns, for people outdoors or at a window");
}
} // namespace

Harm Danger::of(double value) const
{
    const auto past = [this, value](double limit) { return limit == limit && (below ? value <= limit : value >= limit); };
    return past(most) ? Harm::Most : past(some) ? Harm::Some : Harm::None;
}

Harm worst(const Dangers &dangers, double value)
{
    return std::max(dangers[0].of(value), dangers[1].of(value));
}

Dangers dangers(Layer layer)
{
    const auto roofs = [](double density) {
        return turned([density](double metres) { return killedByRoofs(metres * density); }, 1e-4, 1e3, "Roofs fall in under the weight");
    };
    switch (layer)
    {
    case Layer::Wind: return {turned(killedByWind, 1, 1000, "Houses fall in, and things fly about")};
    case Layer::Debris: return {roofs(kLooseDebris)};
    case Layer::Ash: return {roofs(AshFall::kDensity)};
    case Layer::Radiation: return {turned(killedByDose, 0.1, 100, "Without treatment, within weeks")};
    case Layer::Fallout: return {turned(killedByDose, 0.1, 100, "For people who stay outdoors, without treatment")};
    case Layer::Warming: return {limits(kAsWarmAsSkinC - kUsualAirC, kThreeHoursC - kUsualAirC, false, "If the air was at 15 °C before, and stays this hot for hours")};
    case Layer::Celsius:
        return {limits(kAsWarmAsSkinC, kNoSweatHelpsC, false, "Without a cool place to go to"), limits(kWinterClothesC, kColdestTownC, true, "Once the heating fails")};
    case Layer::Breath: return {limits(kFaintPa, kDeathZonePa, true, "For people who are not used to thin air")};
    case Layer::Flood:
    case Layer::Tsunami: {
        // The map of a tsunami shows how high the sea stands out there, so its limits are for Sea::shores().
        Danger d = turned([](double metres) { return drowned(metres).unwarned; }, 0.1, 100,
                          layer == Layer::Flood ? "For people who do not get away, where it stands this deep on land" : "For people who stay by the shore. Waves grow as they run ashore. The map marks these coasts in red");
        d.some = kSweptAwayM;
        return {d};
    }
    default: return {};
    }
}

Dangers dangers(Layer layer, const Simulation &impact, const Air *air)
{
    switch (layer)
    {
    // The wind of a blast goes with its pressure, and it is the wind that brings houses down.
    case Layer::Pressure:
        return {turned([](double pa) { return 1 - (1 - killedByPressure(pa)) * (1 - killedByWind(blastWind(pa))); }, 100, 1e8, "Houses fall in, and things fly about")};
    case Layer::Flash: return {flash(impact.summary().surfaceEnergyJ)};
    case Layer::SkyHeat: {
        std::vector<std::pair<double, double>> places;
        for (double metres = 1e4; metres < 2e7; metres *= 1.1)
            if (air)
            {
                const Outlook o = air->outlookAt(metres, kAcross);
                places.emplace_back(o.groundFluxWm2.value, o.groundHeatJm2);
            }
            else
            {
                const Effects e = impact.effectsAt(metres);
                places.emplace_back(e.skyFluxWm2, e.skyHeatJm2);
            }
        return {underTheSky(places)};
    }
    case Layer::Debris:
        return air ? Dangers{turned([](double metres) { return killedByRoofs(metres * kRockDensity); }, 1e-4, 1e3, dangers(layer)[0].how)} : dangers(layer);
    case Layer::Shaking: {
        // The curve goes by magnitude, and the map by intensity.
        const auto intensity = [&impact](double share) {
            const double magnitude = least(killedByShaking, share, 1, 20);
            double in = 1, out = 2e7;
            if (!(impact.effectsAt(in).effectiveMagnitude >= magnitude) || impact.effectsAt(out).effectiveMagnitude >= magnitude)
                return kNoDanger;
            for (int i = 0; i < 40; ++i)
            {
                const double middle = std::sqrt(in * out);
                (impact.effectsAt(middle).effectiveMagnitude >= magnitude ? in : out) = middle;
            }
            return impact.effectsAt(in).shakingIntensity;
        };
        Danger d;
        d.some = intensity(Danger::kFew), d.most = intensity(Danger::kHalf), d.how = "Houses fall in";
        return {d};
    }
    default: return dangers(layer);
    }
}

Dangers dangers(Layer layer, const Strike &strike)
{
    switch (layer)
    {
    case Layer::Pressure: return {turned(killedByBlast, 100, 1e7, "Houses fall in, and things fly about")};
    case Layer::Wind: return {}; // counted with the pressure
    case Layer::Flash: {
        // Everybody in sight with second-degree burns is counted as killed. What that takes grows a little with the yield.
        double sum = 0;
        for (std::size_t i = 0; i < strike.bursts().size(); ++i)
            sum += std::log(strike.weapon(i).heatOfBurn(NuclearBurn::Second));
        Danger d;
        d.most = strike.bursts().empty() ? kNoDanger : std::exp(sum / static_cast<double>(strike.bursts().size()));
        d.how = "Burns, for people outdoors who get no treatment";
        return {d};
    }
    default: return dangers(layer);
    }
}

Dangers dangers(Layer layer, const Quake &quake, const Countries &countries)
{
    if (layer != Layer::Shaking)
        return dangers(layer);
    // The country it strikes, or the nearest one if that is at sea.
    const Countries::Country *there = countries.at(quake.latitudeDeg(), quake.longitudeDeg());
    for (double away = 0.25; !there && away < 12; away += 0.25)
        for (int way = 0; way < 24 && !there; ++way)
        {
            const double turn = way * 0.2617993878, wide = std::max(0.05, std::cos(quake.latitudeDeg() * 0.01745329252));
            there = countries.at(std::clamp(quake.latitudeDeg() + away * std::cos(turn), -89.9, 89.9), std::remainder(quake.longitudeDeg() + away * std::sin(turn) / wide, 360.0));
        }
    if (!there)
        return {};
    // No map goes further than 10, as Quake::intensity() does not either.
    Danger d = turned([there](double intensity) { return there->killed(intensity); }, 5, 10, "In the usual houses of the country that it strikes");
    return {d};
}
} // namespace impact
