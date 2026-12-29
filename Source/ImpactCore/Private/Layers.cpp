// Where the words come from:
// [WMO] World Meteorological Organization, Manual on Codes, Beaufort scale of wind force
// [EF]  US National Weather Service, Enhanced Fujita scale, with gusts of 3 seconds
// Everything else is worded by the models that the numbers come from.
#include "ImpactCore/Layers.h"

#include "Parallel.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <numeric>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

namespace impact
{
namespace
{
constexpr double kLayerPi = 3.14159265358979323846, kLayerRad = kLayerPi / 180, kLayerFarM = kLayerPi * kEarthRadiusM;
constexpr double kLayerMonthS = 365.25 / 12 * 86400;
constexpr double kDebrisKgM3 = 2700.0; // of the fluid simulation's rock

struct Word
{
    double least;
    const char *text;
};

template <std::size_t N> const char *word(const Word (&words)[N], double value) // strongest first
{
    for (const Word &w : words)
        if (value >= w.least)
            return w.text;
    return "";
}

constexpr Word kWindWords[] = {
    {89, "Sweeps well-built houses away"},           // [EF] 5
    {74, "Flattens well-built houses"},                // [EF] 4
    {60, "Tears the upper floors off houses"},       // [EF] 3
    {49, "Tears roofs off, snaps large trees"},      // [EF] 2
    {35, "Blows trees down"},                        // half of them at 35 to 55 m/s: NASA/TM-220174, as for Tunguska
    {24.5, "Uproots trees, damages houses"},         // [WMO] 10
    {17.2, "Breaks twigs off, hard to walk against"}, // [WMO] 8
    {10.8, "Moves large branches"},                  // [WMO] 6
    {5.5, "Moves small branches"},                   // [WMO] 4
    {0, "A light breeze"},
};
// Roofs from the shares in Deaths.cpp, which reach half of their most at about 0.3 m.
constexpr Word kDebrisWords[] = {
    {3, "Buries houses"},
    {0.3, "Brings many roofs down"},
    {0.1, "Brings weak roofs down"},
    {0.01, "Covers everything, like ash from a volcano"},
    {0.001, "A thin layer"},
    {0, "A film of dust"},
};

// U.S. Geological Survey, https://volcanoes.usgs.gov/volcanic_ash/: roads_highways.html, agriculture.html, buildings.html
constexpr Word kAshWords[] = {
    {0.3, "Most roofs fall in"},
    {0.1, "Weak roofs fall in, and no road can be used"},
    {0.05, "Roads cannot be used when it is wet"},
    {0.001, "Hides the markings on roads, and makes them slippery"},
    {0, "A film of dust"},
};

// Averages of day and night. The hottest month ever measured had 42.5 degrees, in Death Valley in July 2024
// (https://www.nps.gov/deva/learn/news/hottest-month-in-death-valley-history.htm). At Vostok, the coldest place with people, an August usually
// has -68.0 (Turner et al. 2009, https://doi.org/10.1029/2009JD012104).
constexpr Word kWarmthWords[] = {
    {42.5, "Hotter than any month ever measured"},
    {33, "As hot as the Sahara in summer"},
    {0, ""},
    {-18, "Water freezes"},
    {-38, "Colder than a freezer"},
    {-50, "As cold as the coldest towns on Earth in winter"},
    {-68, "As cold as the Antarctic in winter"},
    {-1e9, "Colder than the Antarctic in winter"},
};

// Pascals. La Rinconada in Peru lies 5,100 m up. On top of Mount Everest 33.7 kPa were measured (West et al. 1983, Journal of Applied
// Physiology 55, 678, https://doi.org/10.1152/jappl.1983.55.3.678).
constexpr Word kThinWords[] = {
    {104e3, "Thicker than usual at sea level"},
    {80e3, ""}, // up to 2,000 m
    {1000 * StillEarth::highestTownKPa, "As thin as air high in the mountains"},
    {33.7e3, "Thinner than in the highest town on Earth"},
    {0, "Thinner than on top of Mount Everest"},
};

Reading glow(double fluxWm2)
{
    const std::optional<double> burn = secondsToBurn(fluxWm2);
    if (!burn || *burn > 3600)
        return {fluxWm2, fluxWm2 <= kSunshineWm2 ? "No hotter than strong sunshine" : "Hotter than strong sunshine, but bare skin can stand it"};
    if (*burn >= 90)
        return {fluxWm2, "Blisters bare skin in {0} minutes", *burn / 60};
    return *burn < 1.5 ? Reading{fluxWm2, "Blisters bare skin at once"} : Reading{fluxWm2, "Blisters bare skin in {0} seconds", *burn};
}

Reading pressure(double pa) { return {pa, blastDamage(pa)}; }
Reading wind(double mps) { return {mps, word(kWindWords, mps)}; }
Reading debris(double metres) { return {metres, word(kDebrisWords, metres)}; }
} // namespace

const LayerScale &scale(Layer layer, bool giant, bool slow)
{
    static const LayerScale drifting{"arrival", {600, 1800, 3600, 2 * 3600.0, 6 * 3600.0, 12 * 3600.0, 24 * 3600.0, 48 * 3600.0}, true};
    if (slow && layer == Layer::Arrival)
        return drifting;
    static const LayerScale pressure{"pressure", {2000, 7000, 20000, 70000, 200000, 700000, 2e6, 7e6}};
    static const LayerScale wind{"wind", {50 / 3.6, 150 / 3.6, 400 / 3.6, 700 / 3.6, 1500 / 3.6, 2500 / 3.6, 4000 / 3.6, 7000 / 3.6}};
    static const LayerScale warming{"warming", {5, 20, 50, 100, 200, 500, 1000, 2000}};
    static const LayerScale skyHeat{"skyheat", {1000, 5000, 2e4, 5e4, 1e5, 2e5, 5e5, 1e6}};
    static const LayerScale cooling{"cooling", {1, 2, 4, 7, 11, 16, 22, 30}};
    if (giant)
        switch (layer)
        {
        case Layer::Pressure: return pressure;
        case Layer::Wind: return wind;
        case Layer::Warming: return warming;
        case Layer::SkyHeat: return skyHeat;
        case Layer::Cooling: return cooling;
        default: break;
        }
    static const LayerScale scales[kLayers] = {
        {"pressure", {200, 700, 2000, 7000, 20000, 70000, 200000, 700000}},
        {"wind", {20 / 3.6, 50 / 3.6, 100 / 3.6, 150 / 3.6, 250 / 3.6, 400 / 3.6, 700 / 3.6, 1500 / 3.6}}, // round in km/h
        {"warming", {1, 2, 5, 10, 20, 50, 100, 200}},
        {"flash", {5e4, 1e5, 2e5, 5e5, 1e6, 2e6, 5e6, 1e7}},
        {"skyheat", {500, 1000, 2000, 5000, 1e4, 2e4, 5e4, 1e5}},
        {"shaking", {2, 3, 4, 5, 6, 7, 9, 11}},
        {"debris", {0.0001, 0.001, 0.01, 0.1, 1, 10, 100, 1000}},
        {"tsunami", {0.1, 0.3, 1, 3, 10, 30, 100, 300}},
        {"radiation", {0.1, 0.25, 1, 2, 6, 10, 50, 200}},
        {"fallout", {0.1, 0.25, 1, 2, 6, 10, 50, 200}},
        {"death", {0.001, 0.01, 0.05, 0.1, 0.25, 0.5, 0.75, 0.95}},
        {"arrival", {2, 10, 60, 300, 1200, 3600, 4 * 3600.0, 12 * 3600.0}, true},
        {"moved", {0.01, 0.03, 0.1, 0.3, 1, 3, 10, 30}},
        {"ozone", {0.02, 0.05, 0.1, 0.2, 0.3, 0.4, 0.6, 0.8}},
        {"sunburn", {3, 6, 8, 11, 15, 20, 30, 50}}, // up to 11 the bounds of the World Health Organization, where "extreme" begins
        {"ash", {0.0001, 0.001, 0.003, 0.01, 0.03, 0.1, 0.3, 1}},
        {"cooling", {0.1, 0.2, 0.5, 1, 2, 4, 8, 16}},
        {"lights", {1, 3, 10, 20, 30, 45, 60, 85}},
        {"radio", {3, 5, 8, 12, 16, 20, 25, 30}}, // the short waves go from 3 to 30 MHz
        {"power", {0.1, 0.2, 0.5, 1, 2, 4, 8, 16}},
        {"celsius", {-80, -40, -20, 0, 10, 20, 30, 50}, true, true},
        {"change", {-60, -30, -10, -3, 3, 10, 30, 60}, true, true},
        {"height", {-4000, -2000, -500, 0, 500, 1500, 3000, 5000}, true, true},
        {"breath", {30e3, 40e3, 50e3, 60e3, 70e3, 80e3, 90e3, 100e3}, true, true},
        {"level", {-1000, -100, -10, 0, 10, 100, 1000}, true, true},
        {"flood", {1, 3, 10, 30, 100, 300, 1000}},
    };
    return scales[static_cast<int>(layer)];
}

double LayerScale::place(double value) const
{
    if (even ? std::isnan(value) : !(value > 0))
        return -1;
    // Beyond either end the steps go on as they are there.
    const std::size_t n = stops.size(), after = static_cast<std::size_t>(std::upper_bound(stops.begin(), stops.end(), value) - stops.begin());
    const std::size_t i = std::clamp<std::size_t>(after, 1, n - 1) - 1;
    const double at = static_cast<double>(i) + (even ? (value - stops[i]) / (stops[i + 1] - stops[i]) : std::log(value / stops[i]) / std::log(stops[i + 1] / stops[i]));
    return std::clamp(at / static_cast<double>(n), whole ? 0.0 : -1.0, 1.0);
}

double LayerScale::value(double place) const
{
    if (place <= -1)
        return 0;
    const std::size_t n = stops.size();
    const double at = place * static_cast<double>(n);
    const std::size_t i = static_cast<std::size_t>(std::clamp(at, 0.0, static_cast<double>(n) - 2));
    const double part = at - static_cast<double>(i);
    return even ? stops[i] + (stops[i + 1] - stops[i]) * part : stops[i] * std::pow(stops[i + 1] / stops[i], part);
}

std::optional<Reading> read(Layer layer, const Simulation &impact, double distanceM, double bearing)
{
    if (!happens(layer, impact))
        return std::nullopt;
    if (layer == Layer::Death)
        return Reading{riskAt(impact, distanceM, bearing).all()};
    const Effects e = impact.effectsAt(distanceM, bearing);
    switch (layer)
    {
    case Layer::Pressure: return pressure(e.overpressurePa);
    case Layer::Wind: return wind(e.windMps);
    case Layer::Warming: return Reading{e.airWarmingK};
    case Layer::Flash: return Reading{e.thermalExposureJm2.best, e.thermalDamage};
    case Layer::SkyHeat: return glow(e.skyFluxWm2);
    case Layer::Shaking: return Reading{e.shakingIntensity, e.shaking};
    case Layer::Debris: return debris(e.ejectaThicknessM);
    case Layer::Arrival: return e.overpressurePa >= kWindowBreakPa ? std::optional(Reading{e.blastArrivalSeconds}) : std::nullopt;
    default: return std::nullopt;
    }
}

std::optional<Reading> read(Layer layer, const Simulation &impact, const Air &air, const std::vector<RiskRing> &risks, double distanceM, double bearing)
{
    if (layer == Layer::Shaking)
        return read(layer, impact, distanceM, bearing);
    if (layer == Layer::Death)
    {
        if (risks.empty())
            return std::nullopt;
        // Closer in than the first distance everything is over anyway.
        const auto after = std::upper_bound(risks.begin(), risks.end(), distanceM, [](double d, const RiskRing &r) { return d < r.distanceM; });
        if (after == risks.begin() || after == risks.end())
            return Reading{(after == risks.begin() ? risks.front() : risks.back()).dies};
        const RiskRing &a = *(after - 1), &b = *after;
        const double share = std::log(distanceM / a.distanceM) / std::log(b.distanceM / a.distanceM);
        return Reading{std::lerp(a.dies, b.dies, share)};
    }
    if (layer == Layer::Flash || layer == Layer::Tsunami || layer == Layer::Radiation || layer == Layer::Fallout)
        return std::nullopt;
    return read(layer, air.outlookAt(std::clamp(distanceM, 1.0, kLayerFarM * (1 - 1e-9)), bearing));
}

std::optional<Reading> read(Layer layer, const Comet &comet, double latitudeDeg, double longitudeDeg)
{
    if (layer == Layer::Arrival)
        return std::nullopt; // each has a time of its own
    std::optional<Reading> out;
    double lives = 1, lying = 0;
    for (std::size_t i = 0; i < comet.pieces().size(); ++i)
    {
        const CometPiece &p = comet.pieces()[i];
        const Bearing way = bearingTo(p.latitudeDeg, p.longitudeDeg, latitudeDeg, longitudeDeg);
        std::optional<Reading> one = read(layer, comet.hit(i), way.distanceM, (way.degrees - p.headingDeg) * kLayerRad);
        if (!one)
            continue;
        lives *= 1 - std::clamp(one->value, 0.0, 1.0), lying += one->value;
        if (!out || one->value > out->value)
            out = one;
    }
    if (out && layer == Layer::Death)
        out->value = 1 - lives;
    return out && layer == Layer::Debris ? debris(lying) : out;
}

std::optional<Reading> read(Layer layer, const Outlook &o)
{
    if (o.airK.value == 0)
        return std::nullopt; // under the flying rock from the beginning
    switch (layer)
    {
    case Layer::Pressure: return pressure(o.overpressurePa.value);
    case Layer::Wind: return wind(o.windMps.value);
    case Layer::Warming: return Reading{std::max(0.0, o.airK.value - kCalmAirK)};
    case Layer::SkyHeat: return glow(o.groundFluxWm2.value);
    case Layer::Debris: return debris(o.rockKgM2 / kDebrisKgM3);
    case Layer::Arrival: return o.blastSeconds > 0 ? std::optional(Reading{o.blastSeconds}) : std::nullopt;
    default: return std::nullopt;
    }
}

std::optional<Reading> readNow(Layer layer, const Air &air, double distanceM, double bearing, double seconds)
{
    const double d = std::clamp(distanceM, 1.0, kLayerFarM * (1 - 1e-9)), t = std::clamp(seconds, 0.0, air.until() - 1e-3);
    const std::optional<AirRing> ring = air.airAt(d, t);
    if (!ring)
        return std::nullopt;
    switch (layer)
    {
    case Layer::Pressure: return pressure(std::max(0.0, ring->overpressurePa));
    case Layer::Wind: return wind(std::abs(ring->windMps));
    case Layer::Warming: return Reading{std::max(0.0, ring->temperatureK - kCalmAirK)};
    case Layer::SkyHeat: {
        const std::optional<Sky> sky = air.skyAt(d, bearing, t);
        const double flux = ring->groundFluxWm2 + (sky ? sky->groundFluxWm2 : 0);
        return glow(flux);
    }
    case Layer::Debris: {
        const std::optional<Sky> sky = air.skyAt(d, bearing, t);
        return sky ? std::optional(debris(sky->rockKgM2 / kDebrisKgM3)) : std::nullopt;
    }
    default: return std::nullopt;
    }
}

std::optional<Reading> read(Layer layer, const StrikeHere &here)
{
    switch (layer)
    {
    case Layer::Pressure: return pressure(here.blast.overpressurePa);
    case Layer::Wind: return wind(here.blast.windMps);
    case Layer::Flash: return Reading{here.heat.exposureJm2, toString(here.heat.burn)};
    case Layer::Radiation: return Reading{here.promptGy.best, radiationEffect(here.promptGy.best)};
    case Layer::Fallout: {
        const double dose = here.falloutGy(0, kPlumeSeconds);
        return Reading{dose, radiationEffect(dose)};
    }
    case Layer::Death: return Reading{here.risk().all()};
    case Layer::Arrival: return here.firstBlastSeconds >= 0 ? std::optional(Reading{here.firstBlastSeconds}) : std::nullopt;
    default: return std::nullopt;
    }
}

std::optional<Reading> read(Layer layer, const Quake &quake, const QuakeHere &here, const Countries::Country *country)
{
    switch (layer)
    {
    case Layer::Shaking: return Reading{here.intensity.best, shakingText(here.intensity.best)};
    case Layer::Arrival: return here.intensity.best >= 2.5 ? std::optional(Reading{here.strongSeconds}) : std::nullopt; // felt indoors
    case Layer::Death: return country ? std::optional(Reading{quake.killed(*country, here.faultM)}) : std::nullopt;
    case Layer::Moved: return Reading{std::hypot(here.moved.eastM, here.moved.northM, here.moved.upM)};
    default: return std::nullopt;
    }
}

bool happens(Layer layer, const Quake &quake)
{
    return !quake.patches().empty() && (layer == Layer::Shaking || layer == Layer::Arrival || layer == Layer::Death || layer == Layer::Moved);
}

bool happens(Layer layer, const Simulation &impact)
{
    const Summary &s = impact.summary();
    switch (layer)
    {
    case Layer::Warming:
    case Layer::SkyHeat: return impact.sky() != nullptr;
    case Layer::Flash: return s.fireballRadiusM > 0;
    case Layer::Shaking: return s.hasSeismic;
    case Layer::Debris: return s.outcome == Outcome::Crater;
    case Layer::Tsunami:
    case Layer::Radiation:
    case Layer::Fallout: return false;
    default: return true;
    }
}

bool happens(Layer layer, const Comet &comet)
{
    if (layer == Layer::Arrival)
        return false;
    for (std::size_t i = 0; i < comet.pieces().size(); ++i)
        if (happens(layer, comet.hit(i)))
            return true;
    return false;
}

bool happens(Layer layer, const Strike &strike)
{
    switch (layer)
    {
    case Layer::Fallout:
        for (std::size_t i = 0; i < strike.bursts().size(); ++i)
            if (strike.weapon(i).falloutAt(0, 0))
                return true;
        return false;
    case Layer::Pressure:
    case Layer::Wind:
    case Layer::Flash:
    case Layer::Radiation:
    case Layer::Death:
    case Layer::Arrival: return true;
    default: return false;
    }
}

namespace
{
// Something about one weapon by distance, quick to look up from the square of the straight line through the Earth. The
// table goes by the bits of that number, which grow almost as its logarithm.
class ByDistance
{
  public:
    static constexpr int kShift = 18; // 32 entries for every doubling
    ByDistance(double least, const std::function<double(double distanceM)> &of)
    {
        for (int k = 0; k < kCount; ++k)
        {
            m_values.push_back(static_cast<float>(of(along(square(k)))));
            if (m_values.back() >= least)
                m_reachM = along(square(std::min(k + 1, kCount - 1)));
        }
    }
    // Nothing worth counting beyond this.
    double reachM() const { return m_reachM; }
    void cut(double metres) { m_reachM = metres; }
    float at(float chord2) const
    {
        const std::uint32_t bits = std::bit_cast<std::uint32_t>(std::max(chord2, kFirst)) - std::bit_cast<std::uint32_t>(kFirst);
        const std::size_t k = std::min<std::size_t>(bits >> kShift, kCount - 2);
        const float share = static_cast<float>(bits & ((1U << kShift) - 1)) / static_cast<float>(1U << kShift);
        return m_values[k] + share * (m_values[k + 1] - m_values[k]);
    }

  private:
    static constexpr float kFirst = 256.0F; // 16 m
    static constexpr int kCount = 40 << (23 - kShift);
    static float square(int k) { return std::bit_cast<float>(std::bit_cast<std::uint32_t>(kFirst) + (static_cast<std::uint32_t>(k) << kShift)); }
    static double along(float chord2) { return 2 * kEarthRadiusM * std::asin(std::min(1.0, std::sqrt(static_cast<double>(chord2)) / (2 * kEarthRadiusM))); }
    std::vector<float> m_values;
    double m_reachM = 0;
};

// The dose from fallout downwind of one weapon. Across the wind it is a bell curve, so its height and width are enough.
struct ByWind
{
    static constexpr int kCount = 4096;
    double firstM = 0.0, stepM = 0.0, widestM = 0.0;
    std::vector<float> dose, across; // Gy, and 1 / (2 width^2)

    ByWind(const Nuclear &bomb, double seconds, double least)
    {
        const double reach = bomb.falloutReach(least / 5).value_or(0.0); // the dose of a day is at most five times the rate at one hour
        if (reach <= 0 || seconds <= 0)
            return;
        firstM = -0.15 * reach - 2e4;
        stepM = (reach - firstM) / (kCount - 1);
        for (int k = 0; k < kCount; ++k)
        {
            const double x = firstM + k * stepM, y = 1000;
            const double middle = bomb.falloutAt(x, 0)->doseGy(0, seconds), aside = bomb.falloutAt(x, y)->doseGy(0, seconds);
            const double narrow = middle > 0 && aside > 0 ? std::max(std::log(middle / aside) / (y * y), 1e-14) : 1;
            dose.push_back(static_cast<float>(middle));
            across.push_back(static_cast<float>(narrow));
            if (middle > least)
                widestM = std::max(widestM, std::sqrt(std::log(middle / least) / narrow));
        }
    }
    float at(double downwindM, double crosswindM) const
    {
        const double place = (downwindM - firstM) / stepM;
        if (!(place >= 0 && place < kCount - 1))
            return 0;
        const std::size_t k = static_cast<std::size_t>(place);
        const float share = static_cast<float>(place - static_cast<double>(k)), y2 = static_cast<float>(crosswindM * crosswindM);
        const auto one = [&](std::size_t i) { return dose[i] * std::exp(-across[i] * y2); };
        return one(k) + share * (one(k + 1) - one(k));
    }
};

struct Direction
{
    double x, y, z;
};
Direction outward(double latitudeDeg, double longitudeDeg)
{
    const double lat = latitudeDeg * kLayerRad, lon = longitudeDeg * kLayerRad;
    return {std::cos(lat) * std::cos(lon), std::cos(lat) * std::sin(lon), std::sin(lat)};
}
double dot(const Direction &a, const Direction &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// The chance of dying goes in jumps. A cell on the edge of a zone gets the average over so many points along each of its sides, or the edge
// would be a staircase. It is the average along the scale of colours. That is a logarithmic one, so with the average of the chances themselves
// a cell that only touches a deadly zone would have nearly all of its colour. No danger counts as one stop below the first.
constexpr int kEdgePoints = 4;
double deadPlace(double chance)
{
    static const LayerScale &colours = scale(Layer::Death);
    return std::max(colours.place(chance), -1.0 / static_cast<double>(colours.stops.size()));
}
float fromPlaces(double sum) { return static_cast<float>(scale(Layer::Death).value(sum / (kEdgePoints * kEdgePoints))); }
// The cells on an edge: the scale changes by half the way from one stop to the next between them and one of those around them.
std::vector<int> edgesOf(const std::vector<float> &map, int size)
{
    std::vector<int> out;
    for (int j = 1; j < size - 1; ++j)
        for (int i = 1; i < size - 1; ++i)
        {
            const int here = j * size + i;
            float most = 0, least = 1;
            for (int k = 0; k < 9; ++k)
            {
                const float there = map[static_cast<std::size_t>(here + (k / 3 - 1) * size + k % 3 - 1)];
                most = std::max(most, there), least = std::min(least, there);
            }
            if (most > 1.1F * least && deadPlace(most) - deadPlace(least) > 0.06)
                out.push_back(here);
        }
    return out;
}
// Where point number `k` of a cell is, counted in cells.
std::pair<double, double> edgePoint(int cell, int size, int k)
{
    return {cell % size + (k % kEdgePoints + 0.5) / kEdgePoints - 0.5, cell / size + (k / kEdgePoints + 0.5) / kEdgePoints - 0.5};
}

// The square of the map, and which of its cells lie within some distance of a place.
struct Sheet
{
    double halfM;
    int size;
    Direction up, east, north;
    std::vector<float> x, y, z; // of each cell, metres from Earth's centre
    std::size_t count() const { return x.size(); }

    Sheet(double latitudeDeg, double longitudeDeg, double half, int n) : halfM(half), size(n), up(outward(latitudeDeg, longitudeDeg))
    {
        const double lat = latitudeDeg * kLayerRad, lon = longitudeDeg * kLayerRad;
        east = {-std::sin(lon), std::cos(lon), 0};
        north = {-std::sin(lat) * std::cos(lon), -std::sin(lat) * std::sin(lon), std::cos(lat)};
        const std::size_t cells = static_cast<std::size_t>(n) * static_cast<std::size_t>(n);
        x.resize(cells), y.resize(cells), z.resize(cells);
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n; ++i)
            {
                const std::size_t cell = static_cast<std::size_t>(j) * static_cast<std::size_t>(n) + static_cast<std::size_t>(i);
                const Direction p = at(i, j);
                x[cell] = static_cast<float>(p.x), y[cell] = static_cast<float>(p.y), z[cell] = static_cast<float>(p.z);
            }
    }
    double across(double i) const { return halfM * (2 * (i + 0.5) / size - 1); }
    Direction at(double i, double j) const // metres from Earth's centre
    {
        const double a = across(i), b = across(j), away = std::hypot(a, b), angle = std::min(away / kEarthRadiusM, kLayerPi);
        const double part = away > 0 ? std::sin(angle) / away : 0, over = std::cos(angle);
        const auto of = [&](double Direction::*axis) { return kEarthRadiusM * (over * up.*axis + part * (a * east.*axis + b * north.*axis)); };
        return {of(&Direction::x), of(&Direction::y), of(&Direction::z)};
    }

    template <typename Visit> void within(const Direction &place, double reachM, const Visit &visit) const
    {
        const double angle = std::acos(std::clamp(dot(place, up), -1.0, 1.0)), away = angle * kEarthRadiusM;
        if (away - reachM > 1.5 * halfM)
            return;
        // The map stretches what is far from its middle sideways.
        const double furthest = std::min((away + reachM) / kEarthRadiusM, kLayerPi), stretch = furthest / std::max(std::sin(furthest), 1e-3 * furthest + 1e-12) + 0.01;
        int west = 0, right = size - 1, south = 0, top = size - 1;
        if (furthest < 2.5)
        {
            const double s = std::sin(angle), scale = s > 1e-12 ? away / s : kEarthRadiusM;
            const double cx = scale * dot(place, east), cy = scale * dot(place, north), wide = reachM * stretch;
            const auto cell = [&](double metres) { return static_cast<int>(std::floor((metres / halfM + 1) * size / 2)); };
            west = std::max(0, cell(cx - wide)), right = std::min(size - 1, cell(cx + wide) + 1);
            south = std::max(0, cell(cy - wide)), top = std::min(size - 1, cell(cy + wide) + 1);
        }
        const float px = static_cast<float>(kEarthRadiusM * place.x), py = static_cast<float>(kEarthRadiusM * place.y), pz = static_cast<float>(kEarthRadiusM * place.z);
        const double chord = 2 * kEarthRadiusM * std::sin(std::min(reachM / kEarthRadiusM, kLayerPi) / 2);
        const float most = static_cast<float>(chord * chord);
        for (int j = south; j <= top; ++j)
            for (int i = west; i <= right; ++i)
            {
                const std::size_t c = static_cast<std::size_t>(j) * static_cast<std::size_t>(size) + static_cast<std::size_t>(i);
                const float dx = x[c] - px, dy = y[c] - py, dz = z[c] - pz, chord2 = dx * dx + dy * dy + dz * dz;
                if (chord2 <= most)
                    visit(c, chord2, dx, dy, dz);
            }
    }
};

// A few places on it that are looked at more closely.
struct Spots
{
    std::vector<float> x, y, z;
    std::size_t count() const { return x.size(); }

    Spots(const Sheet &sheet, const std::vector<int> &cells)
    {
        for (const int cell : cells)
            for (int k = 0; k < kEdgePoints * kEdgePoints; ++k)
            {
                const auto [i, j] = edgePoint(cell, sheet.size, k);
                const Direction p = sheet.at(i, j);
                x.push_back(static_cast<float>(p.x)), y.push_back(static_cast<float>(p.y)), z.push_back(static_cast<float>(p.z));
            }
    }

    template <typename Visit> void within(const Direction &place, double reachM, const Visit &visit) const
    {
        const float px = static_cast<float>(kEarthRadiusM * place.x), py = static_cast<float>(kEarthRadiusM * place.y), pz = static_cast<float>(kEarthRadiusM * place.z);
        const double chord = 2 * kEarthRadiusM * std::sin(std::min(reachM / kEarthRadiusM, kLayerPi) / 2);
        const float most = static_cast<float>(chord * chord);
        for (std::size_t c = 0; c < x.size(); ++c)
        {
            const float dx = x[c] - px, dy = y[c] - py, dz = z[c] - pz, chord2 = dx * dx + dy * dy + dz * dz;
            if (chord2 <= most)
                visit(c, chord2, dx, dy, dz);
        }
    }
};

enum class Join
{
    Most,
    Sum,
    First, // of a wave that can break windows, counted from the start
};
template <typename Places> void lay(std::vector<float> &out, const Strike &strike, const Places &sheet, Join join, double least, const std::function<double(const Nuclear &, double)> &of)
{
    std::map<const Nuclear *, std::unique_ptr<ByDistance>> known;
    for (std::size_t i = 0; i < strike.bursts().size(); ++i)
    {
        const Burst &b = strike.bursts()[i];
        std::unique_ptr<ByDistance> &table = known[&strike.weapon(i)];
        if (!table)
        {
            table = std::make_unique<ByDistance>(least, [&](double d) { return of(strike.weapon(i), d); });
            if (join == Join::First)
                table->cut(strike.weapon(i).radiusOfOverpressure(kWindowBreakPa));
        }
        const float later = join == Join::First ? static_cast<float>(b.seconds) : 0;
        sheet.within(outward(b.latitudeDeg, b.longitudeDeg), table->reachM(), [&](std::size_t cell, float chord2, float, float, float) {
            const float value = table->at(chord2) + later;
            float &there = out[cell];
            there = join == Join::Sum ? there + value : join == Join::Most ? std::max(there, value) : there == 0 ? value : std::min(there, value);
        });
    }
}

void layFallout(std::vector<float> &out, const Strike &strike, const Sheet &sheet, double least)
{
    std::map<std::pair<const Nuclear *, double>, std::unique_ptr<ByWind>> known;
    for (std::size_t i = 0; i < strike.bursts().size(); ++i)
    {
        const Burst &b = strike.bursts()[i];
        if (!strike.weapon(i).falloutAt(0, 0))
            continue;
        std::unique_ptr<ByWind> &table = known[{&strike.weapon(i), b.seconds}];
        if (!table)
            table = std::make_unique<ByWind>(strike.weapon(i), kPlumeSeconds - b.seconds, least);
        if (table->dose.empty())
            continue;
        const Direction place = outward(b.latitudeDeg, b.longitudeDeg);
        const double lon = b.longitudeDeg * kLayerRad, turn = b.weapon.windToDeg * kLayerRad;
        const Direction east{-std::sin(lon), std::cos(lon), 0}, north{-place.z * std::cos(lon), -place.z * std::sin(lon), std::hypot(place.x, place.y)};
        const double reach = std::hypot(table->firstM + table->stepM * ByWind::kCount, table->widestM);
        sheet.within(place, reach, [&](std::size_t cell, float chord2, float dx, float dy, float dz) {
            const double e = dx * east.x + dy * east.y, n = dx * north.x + dy * north.y + dz * north.z, flat = std::hypot(e, n);
            const double distance = 2 * kEarthRadiusM * std::asin(std::min(1.0, std::sqrt(static_cast<double>(chord2)) / (2 * kEarthRadiusM)));
            const double part = flat > 0 ? distance / flat : 0;
            out[cell] += table->at(part * (e * std::sin(turn) + n * std::cos(turn)), part * (e * std::cos(turn) - n * std::sin(turn)));
        });
    }
}
} // namespace

bool happens(Layer layer, const Volcano &volcano)
{
    return layer == Layer::Ash || layer == Layer::Arrival || layer == Layer::Death || (layer == Layer::Cooling && volcano.eruption.coldestWorld().best >= 0.03);
}

std::optional<Reading> read(Layer layer, const Volcano &volcano, double latitudeDeg, double longitudeDeg, std::optional<double> seconds)
{
    if (!happens(layer, volcano))
        return std::nullopt;
    if (layer == Layer::Cooling)
    {
        double most = 0;
        if (seconds)
            most = volcano.eruption.colder(latitudeDeg, longitudeDeg, *seconds).best;
        else for (double t = kLayerMonthS / 2; t < 4 * 12 * kLayerMonthS; t += kLayerMonthS) // the droplets are gone by then
            most = std::max(most, volcano.eruption.colder(latitudeDeg, longitudeDeg, t).best);
        return Reading{most};
    }
    // Ash that is spread more thinly than one grain on a fingernail counts as none: a hundredth of a millimetre.
    const double metres = (seconds ? volcano.ash.kgPerM2(latitudeDeg, longitudeDeg, *seconds) : volcano.ash.kgPerM2(latitudeDeg, longitudeDeg)).best / AshFall::kDensity;
    if (layer == Layer::Arrival)
        return metres >= 1e-4 ? std::optional(Reading{volcano.ash.secondsAt(latitudeDeg, longitudeDeg, 0.02)}) : std::nullopt;
    const bool flows = volcano.distanceM(latitudeDeg, longitudeDeg) < volcano.flowsM();
    if (layer == Layer::Death)
        return Reading{flows ? 1.0 : killedByRoofs(metres * AshFall::kDensity)};
    return flows ? Reading{metres, "Under glowing ash flows"} : Reading{metres, word(kAshWords, metres)};
}

bool happens(Layer layer, const Star &star) { return (layer == Layer::Ozone || layer == Layer::Sunburn) && star.worstOfWorld() >= 0.001; }

std::optional<Reading> read(Layer layer, const Star &star, double latitudeDeg, double longitudeDeg, std::optional<double> seconds)
{
    if (!happens(layer, star))
        return std::nullopt;
    if (layer == Layer::Ozone)
        return Reading{seconds ? star.lost(latitudeDeg, *seconds) : star.lostAtWorst(latitudeDeg)};
    const double index = seconds ? star.sun(latitudeDeg, longitudeDeg, *seconds).index : star.worstIndex(latitudeDeg, longitudeDeg);
    return index < 0.5 ? Reading{index, "Too little sun to burn"} : burnSeconds(index) < 119.5 ? Reading{index, "Fair skin burns within two minutes"} : Reading{index, "Fair skin burns in {0} minutes", burnSeconds(index) / 60};
}

std::vector<float> starMap(const Star &star, Layer layer, int columns, int rows, std::optional<double> seconds)
{
    std::vector<float> out(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows), 0.F);
    parallel(std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 2, 1, 6), rows, [&](int from, int to) {
        for (int row = from; row < to; ++row)
            for (int column = 0; column < columns; ++column)
            {
                // Only the strength of the sun changes from west to east.
                float &here = out[static_cast<std::size_t>(row) * static_cast<std::size_t>(columns) + static_cast<std::size_t>(column)];
                if (layer == Layer::Ozone && column > 0)
                    here = (&here)[-1];
                else if (const std::optional<Reading> r = read(layer, star, (row + 0.5) / rows * 180 - 90, (column + 0.5) / columns * 360 - 180, seconds))
                    here = static_cast<float>(r->value);
            }
    }, 1);
    return out;
}

bool happens(Layer layer, const SolarStorm &storm)
{
    return layer == Layer::Lights || (layer == Layer::Radio && storm.radioMHz(0, 0, 0) + storm.radioMHz(0, 180, 0) + storm.radioMHz(0, 90, 0) + storm.radioMHz(0, -90, 0) > 0) || (layer == Layer::Power && storm.strongestNt().best < -30);
}

std::optional<Reading> read(Layer layer, const SolarStorm &storm, double latitudeDeg, double longitudeDeg, std::optional<double> seconds)
{
    if (!happens(layer, storm))
        return std::nullopt;
    if (layer == Layer::Power)
        return Reading{storm.voltsPerKm(latitudeDeg, longitudeDeg).best};
    if (layer == Layer::Radio)
    {
        const double mhz = storm.radioMHz(latitudeDeg, longitudeDeg, seconds.value_or(0));
        return Reading{mhz, mhz >= 10 ? "Ships and aircraft far from land lose their radio" : mhz >= 3 ? "Long-distance radio fades" : ""};
    }
    const double degrees = seconds && !storm.darkEnough(latitudeDeg, longitudeDeg, *seconds) ? 0 : storm.lightsDeg(latitudeDeg, longitudeDeg, seconds ? storm.strengthNt(*seconds) : storm.strongestNt().best);
    return Reading{std::max(0.0, degrees), degrees >= 89 ? "Overhead" : degrees >= 30 ? "High in the sky" : degrees >= 10 ? "Low in the sky" : degrees > 0 ? "Just above the horizon" : ""};
}

std::optional<Reading> read(Layer layer, const WarmYears &years, double latitudeDeg, double longitudeDeg, double days)
{
    if (days >= years.goneDays())
        return std::nullopt;
    const double now = years.celsius(latitudeDeg, longitudeDeg, days);
    if (layer == Layer::Celsius)
        return Reading{now, word(kWarmthWords, now)};
    if (layer == Layer::Change)
        return Reading{now - years.usual(latitudeDeg, longitudeDeg, days)};
    return std::nullopt;
}

std::optional<Reading> read(Layer layer, const SuddenStop &stop, double latitudeDeg, double longitudeDeg, double seconds)
{
    if (layer == Layer::Height)
    {
        const SuddenStop::Here here = stop.at(latitudeDeg, longitudeDeg, seconds);
        return Reading{here.waterM > 1 ? -here.waterM : here.groundM, ""};
    }
    const auto worst = stop.extremes();
    if (layer == Layer::Wind && worst)
        return wind(worst->strongestMps(latitudeDeg, longitudeDeg));
    return std::nullopt;
}

std::optional<Reading> read(Layer layer, const Tides &tides, double latitudeDeg, double longitudeDeg, double seconds)
{
    const Tides::Here here = tides.at(latitudeDeg, longitudeDeg, seconds);
    if (layer == Layer::Height)
        return Reading{here.waterM > 1 ? -here.waterM : here.groundM, ""};
    if (layer == Layer::Level) // no water, no level
        return here.waterM > (here.groundM < 0 ? 0 : 0.5) ? std::optional(Reading{here.groundM + here.waterM, ""}) : std::nullopt;
    const auto worst = tides.extremes();
    if (layer != Layer::Flood || !worst || here.groundM < 0)
        return std::nullopt;
    const double deep = worst->deepestM(latitudeDeg, longitudeDeg, here.groundM);
    return deep < 0.1 ? std::nullopt : std::optional(Reading{deep, deep < 0.5 ? "Up to the knees" : deep < 2 ? "Deep enough to drown in" : deep < 8 ? "Up to the upper floors of houses" : "Over the roofs of most houses"});
}

std::optional<Reading> read(Layer layer, const StillEarth &earth, double latitudeDeg, double longitudeDeg, double turning)
{
    const StillEarth::Spot now = earth.at(latitudeDeg, longitudeDeg, turning);
    if (layer == Layer::Height)
        return Reading{now.aboveSeaM, now.water ? "Under the sea" : earth.at(latitudeDeg, longitudeDeg, 1).water ? "Used to be sea" : ""};
    if (layer == Layer::Breath)
        return Reading{1000 * now.airKPa, word(kThinWords, 1000 * now.airKPa)};
    return std::nullopt;
}

std::vector<float> solarMap(const SolarStorm &storm, Layer layer, int columns, int rows, std::optional<double> seconds)
{
    std::vector<float> out;
    out.reserve(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows));
    for (int row = 0; row < rows; ++row)
        for (int column = 0; column < columns; ++column)
        {
            const std::optional<Reading> r = read(layer, storm, (row + 0.5) / rows * 180 - 90, (column + 0.5) / columns * 360 - 180, seconds);
            double value = r ? r->value : 0;
            // They fade in over the last of the dusk, about two degrees of the Earth's turning. Otherwise the edge of the night
            // would be made of steps, as large as the pieces of this map.
            if (layer == Layer::Lights && seconds && value > 0)
                value *= std::clamp((kDarkSunHeight - sunHeight((row + 0.5) / rows * 180 - 90, (column + 0.5) / columns * 360 - 180, storm.dayOf(*seconds))) / 0.035, 0.0, 1.0);
            out.push_back(static_cast<float>(value));
        }
    return out;
}

std::vector<float> quakeMap(const Quake &quake, const Countries &countries, Layer layer, double latitudeDeg, double longitudeDeg, double halfWidthM, int size)
{
    // On a coarser grid of points first, because each has to look at every piece of the fault.
    const int points = std::clamp(size / 3, 2, 200);
    std::vector<float> rough(static_cast<std::size_t>(points) * static_cast<std::size_t>(points), 0.F);
    std::vector<float> out(static_cast<std::size_t>(size) * static_cast<std::size_t>(size), 0.F);
    if (!happens(layer, quake))
        return out;
    const auto place = [&](double x, double y) { return positionAt(latitudeDeg, longitudeDeg, std::min(std::hypot(x, y), kLayerFarM), std::atan2(x, y) / kLayerRad); };
    const int crew = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 2, 1, 6);
    const bool dead = layer == Layer::Death;
    parallel(crew, points, [&](int from, int to) {
        for (int j = from; j < to; ++j)
            for (int i = 0; i < points; ++i)
            {
                const Position p = place((2.0 * i / (points - 1) - 1) * halfWidthM, (2.0 * j / (points - 1) - 1) * halfWidthM);
                QuakeHere here = quake.shaking(p.latitudeDeg, p.longitudeDeg);
                if (layer == Layer::Moved)
                    here.moved = quake.moved(p.latitudeDeg, p.longitudeDeg);
                const std::optional<Reading> value = dead ? std::optional(Reading{here.faultM}) : read(layer, quake, here, nullptr);
                rough[static_cast<std::size_t>(j) * static_cast<std::size_t>(points) + static_cast<std::size_t>(i)] = value ? static_cast<float>(value->value) : 0.F;
            }
    }, 4);
    // The chance of dying jumps at borders, so there only the distance is smoothed.
    std::map<const Countries::Country *, std::vector<float>> chances;
    constexpr int kSteps = 200;
    const auto chance = [&](const Countries::Country *country, double metres) {
        std::vector<float> &table = chances[country];
        if (table.empty())
            for (int i = 0; i <= kSteps; ++i)
                table.push_back(static_cast<float>(quake.killed(*country, 1000 * std::expm1(i * 0.04))));
        const double at = std::min(std::log1p(metres / 1000) / 0.04, kSteps - 1.0);
        const auto i = static_cast<std::size_t>(at);
        return table[i] + static_cast<float>(at - static_cast<double>(i)) * (table[i + 1] - table[i]);
    };
    for (int j = 0; j < size; ++j)
        for (int i = 0; i < size; ++i)
        {
            const double x = (i + 0.5) / size * (points - 1), y = (j + 0.5) / size * (points - 1);
            const int a = std::min(static_cast<int>(x), points - 2), b = std::min(static_cast<int>(y), points - 2);
            const auto at = [&](int c, int r) { return static_cast<double>(rough[static_cast<std::size_t>(r) * static_cast<std::size_t>(points) + static_cast<std::size_t>(c)]); };
            const double u = x - a, v = y - b;
            double value = (at(a, b) * (1 - u) + at(a + 1, b) * u) * (1 - v) + (at(a, b + 1) * (1 - u) + at(a + 1, b + 1) * u) * v;
            if (!dead && std::min({at(a, b), at(a + 1, b), at(a, b + 1), at(a + 1, b + 1)}) <= 0)
                value = at(u < 0.5 ? a : a + 1, v < 0.5 ? b : b + 1); // where it ends
            if (dead)
            {
                const Position p = place((2 * (i + 0.5) / size - 1) * halfWidthM, (2 * (j + 0.5) / size - 1) * halfWidthM);
                const Countries::Country *country = value < 1e6 ? countries.at(p.latitudeDeg, p.longitudeDeg) : nullptr;
                value = country ? chance(country, value) : 0;
            }
            out[static_cast<std::size_t>(j) * static_cast<std::size_t>(size) + static_cast<std::size_t>(i)] = static_cast<float>(value);
        }
    return out;
}

std::vector<float> cometMap(const Comet &comet, Layer layer, double latitudeDeg, double longitudeDeg, double halfWidthM, int size)
{
    std::vector<float> out(static_cast<std::size_t>(size) * static_cast<std::size_t>(size), 0.F);
    if (!happens(layer, comet))
        return out;
    const auto reading = [&](double i, double j) {
        const double x = (2 * (i + 0.5) / size - 1) * halfWidthM, y = (2 * (j + 0.5) / size - 1) * halfWidthM;
        const Position p = positionAt(latitudeDeg, longitudeDeg, std::min(std::hypot(x, y), kLayerFarM), std::atan2(x, y) / kLayerRad);
        return read(layer, comet, p.latitudeDeg, p.longitudeDeg);
    };
    const int crew = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 2, 1, 6);
    parallel(crew, size, [&](int from, int to) {
        for (int j = from; j < to; ++j)
            for (int i = 0; i < size; ++i)
            {
                const std::optional<Reading> value = reading(i, j);
                out[static_cast<std::size_t>(j) * static_cast<std::size_t>(size) + static_cast<std::size_t>(i)] = value ? static_cast<float>(value->value) : 0.F;
            }
    }, 4);
    if (layer == Layer::Death)
    {
        const std::vector<int> edges = edgesOf(out, size);
        parallel(crew, static_cast<int>(edges.size()), [&](int from, int to) {
            for (int e = from; e < to; ++e)
            {
                double sum = 0;
                for (int k = 0; k < kEdgePoints * kEdgePoints; ++k)
                {
                    const auto [i, j] = edgePoint(edges[static_cast<std::size_t>(e)], size, k);
                    sum += deadPlace(reading(i, j).value_or(Reading{}).value);
                }
                out[static_cast<std::size_t>(edges[static_cast<std::size_t>(e)])] = fromPlaces(sum);
            }
        }, 64);
    }
    return out;
}

std::vector<float> strikeMap(const Strike &strike, Layer layer, double latitudeDeg, double longitudeDeg, double halfWidthM, int size)
{
    std::vector<float> out(static_cast<std::size_t>(size) * static_cast<std::size_t>(size), 0.F);
    if (!happens(layer, strike))
        return out;
    const Sheet sheet(latitudeDeg, longitudeDeg, halfWidthM, size);
    // Down to where a map no longer shows it. Below that sums can still matter a little.
    const double least = scale(layer).stops.front() * (layer == Layer::Radiation || layer == Layer::Fallout ? 0.05 : 0.5);
    const auto over = [](const Nuclear &n, double d) { const auto e = n.effectsAt(d); return e.blast ? e.blast->overpressurePa : 0; };
    const auto dose = [](const Nuclear &n, double d) { const auto e = n.effectsAt(d); return e.dose ? e.dose->totalGy.best : 0; };
    switch (layer)
    {
    case Layer::Pressure: lay(out, strike, sheet, Join::Most, least, over); break;
    case Layer::Wind: lay(out, strike, sheet, Join::Most, least, [](const Nuclear &n, double d) { const auto e = n.effectsAt(d); return e.blast ? e.blast->windMps : 0; }); break;
    case Layer::Flash: lay(out, strike, sheet, Join::Most, least, [](const Nuclear &n, double d) { return n.effectsAt(d).heat.exposureJm2; }); break;
    case Layer::Radiation: lay(out, strike, sheet, Join::Sum, least, dose); break;
    case Layer::Fallout: layFallout(out, strike, sheet, least); break;
    case Layer::Arrival:
        lay(out, strike, sheet, Join::First, 1e-6, [](const Nuclear &n, double d) { const auto e = n.effectsAt(d); return e.blast ? std::max(e.blast->arrivalSeconds, 1e-3) : 0; });
        break;
    case Layer::Death: {
        const auto dead = [&](const auto &places) {
            std::vector<float> all(places.count(), 0.F), gray = all, burnt = all;
            lay(all, strike, places, Join::Most, 0.5 * kWindowBreakPa, over);
            lay(gray, strike, places, Join::Sum, 0.1, dose);
            lay(burnt, strike, places, Join::Most, 0.5, [](const Nuclear &n, double d) { return n.effectsAt(d).heat.exposureJm2 / n.heatOfBurn(NuclearBurn::Second); });
            for (std::size_t c = 0; c < all.size(); ++c)
            {
                Risk risk;
                risk.pressure = killedByBlast(static_cast<double>(all[c]));
                risk.heat = burnt[c] >= 1 ? BombRisk::kNight : 0;
                risk.radiation = gray[c] > 0 ? killedByDose(static_cast<double>(gray[c])) : 0;
                all[c] = static_cast<float>(risk.all());
            }
            return all;
        };
        out = dead(sheet);
        const std::vector<int> edges = edgesOf(out, size);
        const std::vector<float> closer = dead(Spots(sheet, edges));
        constexpr std::size_t kEach = static_cast<std::size_t>(kEdgePoints) * kEdgePoints;
        for (std::size_t e = 0; e < edges.size(); ++e)
            out[static_cast<std::size_t>(edges[e])] = fromPlaces(std::accumulate(&closer[e * kEach], &closer[e * kEach] + kEach, 0.0, [](double sum, float chance) { return sum + deadPlace(chance); }));
        break;
    }
    default: break;
    }
    return out;
}
} // namespace impact
