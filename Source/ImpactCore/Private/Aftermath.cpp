// [FAO] Global Agro-Ecological Zones v4, FAO & IIASA: plants grow in the time of the year that is warmer than 5 degrees.
#include "ImpactCore/Aftermath.h"
#include "ImpactCore/Deaths.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <tuple>
#include <utility>
#include <vector>

namespace impact
{
namespace
{
constexpr double kAfterPi = 3.14159265358979323846, kAfterRad = kAfterPi / 180, kAfterMonthS = 365.25 / 12 * 86400;
constexpr double kGrowing = 5; // [FAO]
constexpr double kCentimetre = 0.01 * AshFall::kDensity;

double apartM(double latitude1, double longitude1, double latitude2, double longitude2)
{
    const double a = latitude1 * kAfterRad, b = latitude2 * kAfterRad, up = std::sin((b - a) / 2), side = std::sin((longitude2 - longitude1) * kAfterRad / 2);
    return 2 * kEarthRadiusM * std::asin(std::sqrt(std::min(1.0, up * up + std::cos(a) * std::cos(b) * side * side)));
}
// As wide as a circle on the globe with this area.
double circleM(double m2) { return kEarthRadiusM * std::acos(1 - std::min(1.0, m2 / (2 * kAfterPi * kEarthRadiusM * kEarthRadiusM))); }
} // namespace

double Volcano::flowsM() const { return circleM(eruption.flowsM2().best); }
double Volcano::distanceM(double latitude, double longitude) const { return apartM(latitudeDeg, longitudeDeg, latitude, longitude); }
double Volcano::harmlessSeconds() const
{
    double last = 0;
    for (double t = 0; t < Eruption::kYears * 365.25 * 86400; t += kAfterMonthS)
        if (eruption.colderWorld(t).best > 0.1 * eruption.coldestWorld().best)
            last = t + kAfterMonthS;
    return last;
}

namespace
{
// Civil twilight ends at 3.4 lux, when it is too dark to read outdoors, and a bright day has 100,000.
constexpr double kDusk = 3.4 / 100000;
}

VolcanoHere volcanoAt(const Eruption &eruption, const AshFall &ash, const Weather &weather, double ventLatitude, double ventLongitude,
    double latitudeDeg, double longitudeDeg)
{
    VolcanoHere here;
    here.distanceM = apartM(ventLatitude, ventLongitude, latitudeDeg, longitudeDeg);
    const Range flows = eruption.flowsM2();
    here.flows = here.distanceM < circleM(flows.best), here.maybeFlows = here.distanceM < circleM(flows.high);
    here.ashKgM2 = ash.kgPerM2(latitudeDeg, longitudeDeg);
    here.begins = ash.secondsAt(latitudeDeg, longitudeDeg, 0.02), here.half = ash.secondsAt(latitudeDeg, longitudeDeg, 0.5), here.ends = ash.secondsAt(latitudeDeg, longitudeDeg, 0.98);
    std::tie(here.darkFrom, here.darkUntil) = ash.darkness(latitudeDeg, longitudeDeg, kDusk);
    here.killed = {here.distanceM < circleM(flows.low) ? 1 : killedByRoofs(here.ashKgM2.low), here.flows ? 1 : killedByRoofs(here.ashKgM2.best), here.maybeFlows ? 1 : killedByRoofs(here.ashKgM2.high)};

    const int months = static_cast<int>(Eruption::kYears * 12);
    std::vector<double> change(static_cast<std::size_t>(months));
    for (int m = 0; m < months; ++m)
    {
        const Range now = eruption.colder(latitudeDeg, longitudeDeg, (m + 0.5) * kAfterMonthS);
        change[static_cast<std::size_t>(m)] = now.best;
        if (now.best > here.colder.best)
            here.colder = now, here.coldestSeconds = (m + 0.5) * kAfterMonthS;
    }
    // The twelve months that are the coldest together.
    double most = -1;
    int first = 0;
    for (int m = 0; m + 12 <= months; ++m)
    {
        double sum = 0;
        for (int k = 0; k < 12; ++k)
            sum += change[static_cast<std::size_t>(m + k)];
        if (sum > most)
            most = sum, first = m;
    }
    for (int k = first; k < first + 12; ++k)
    {
        const double usual = weather.celsius((eruption.scenario().month + k) % 12 + 0.5, latitudeDeg, longitudeDeg);
        here.usualMonths += usual > kGrowing, here.months += usual - change[static_cast<std::size_t>(k)] > kGrowing;
    }
    return here;
}

namespace
{
struct AshLevel
{
    const char *name, *limit;
    double kgM2;
    bool main;
};
constexpr const char *kFlows = "Glowing ash flows";
// U.S. Geological Survey, https://volcanoes.usgs.gov/volcanic_ash/buildings.html and roads_highways.html
constexpr AshLevel kAshLevels[] = {
    {"Most roofs fall in", "30 cm of ash", 300, true},
    {"Weak roofs fall in", "10 cm of ash", 100, true},
    {"Ash covers everything", "1 cm of ash", 10, true},
    {"Ash hides road markings", "1 mm of ash", 1, false},
};
} // namespace

std::vector<StrikeRing> volcanoRings(const Volcano &volcano)
{
    std::vector<StrikeRing> out;
    constexpr int kWays = 144;
    const double lat = volcano.latitudeDeg * kAfterRad, lon = volcano.longitudeDeg * kAfterRad;
    const auto place = [&](double metres, double bearing) {
        const double far = metres / kEarthRadiusM, up = std::asin(std::clamp(std::sin(lat) * std::cos(far) + std::cos(lat) * std::sin(far) * std::cos(bearing), -1.0, 1.0));
        const double side = lon + std::atan2(std::sin(bearing) * std::sin(far) * std::cos(lat), std::cos(far) - std::sin(lat) * std::sin(up));
        return Position{up / kAfterRad, std::remainder(side / kAfterRad, 360.0)};
    };
    const auto around = [&](auto &&reach) {
        Line line;
        for (int i = 0; i <= kWays; ++i)
            line.push_back(place(reach(2 * kAfterPi * (i % kWays) / kWays), 2 * kAfterPi * (i % kWays) / kWays));
        return line;
    };
    if (const double wide = volcano.flowsM(); wide > 0)
    {
        StrikeRing ring;
        ring.zone = {ZoneKind::Ground, kFlows, "as much ground as real ones cover", wide, volcano.eruption.scenario().hours * 3600, true};
        ring.edge.push_back(around([&](double) { return wide; }));
        out.push_back(std::move(ring));
    }
    for (const AshLevel &level : kAshLevels)
    {
        const double furthest = volcano.ash.furthestM(level.kgM2);
        if (furthest <= 0)
            continue;
        // In each direction the furthest place that has as much.
        const Line line = around([&](double bearing) {
            const auto enough = [&](double metres) {
                const Position p = place(metres, bearing);
                return volcano.ash.kgPerM2(p.latitudeDeg, p.longitudeDeg).best >= level.kgM2;
            };
            constexpr int kSteps = 60;
            double far = furthest;
            for (int i = 0; i < kSteps && !enough(far); ++i)
                far *= 0.93;
            if (far < furthest && enough(far))
                for (double low = far, high = far / 0.93; high - low > 0.01 * low;)
                    (enough((low + high) / 2) ? low : high) = (low + high) / 2, far = low;
            return enough(far) ? far : 0.0;
        });
        StrikeRing ring;
        ring.zone = {ZoneKind::Debris, level.name, level.limit, circleM(volcano.ash.areaM2(level.kgM2)), 0, level.main};
        for (const Position &p : line)
            ring.zone.seconds = std::max(ring.zone.seconds, volcano.ash.secondsAt(p.latitudeDeg, p.longitudeDeg, 0.95));
        ring.edge.push_back(line);
        out.push_back(std::move(ring));
    }
    return out;
}

VolcanoToll volcanoToll(const Eruption &eruption, const AshFall &ash, const People &people, double ventLatitude, double ventLongitude, const std::atomic<bool> *stop,
    std::vector<StrikeRing> *rings)
{
    VolcanoToll out;
    std::vector<double> limits; // of the rings, in kg/m2, or 0 for the flows
    if (rings)
        for (const StrikeRing &ring : *rings)
        {
            limits.push_back(0);
            for (const AshLevel &level : kAshLevels)
                if (ring.zone.name == level.name)
                    limits.back() = level.kgM2;
        }
    const Range flows = eruption.flowsM2();
    const double least = circleM(flows.low), usual = circleM(flows.best), most = circleM(flows.high);
    struct Load
    {
        Range kg, killed;
    };
    const auto loadAt = [&ash](double latitude, double longitude) {
        const Range kg = ash.kgPerM2(latitude, longitude);
        return Load{kg, {killedByRoofs(kg.low), killedByRoofs(kg.best), killedByRoofs(kg.high)}};
    };
    // Far away the ash hardly changes from one kilometre to the next, so all people within a twentieth of a degree share one value.
    constexpr double kNear = 300e3, kBlocks = 20;
    constexpr std::size_t kKept = 1 << 14;
    std::vector<std::pair<std::int64_t, Load>> kept(kKept, {-1, {}});
    people.visit(ventLatitude, ventLongitude, std::max(ash.furthestM(rings ? 1 : kCentimetre), most), [&](double latitude, double longitude, double distance, double living) {
        if (stop && *stop)
            return;
        Load load;
        if (distance < kNear)
            load = loadAt(latitude, longitude);
        else
        {
            const auto row = static_cast<std::int64_t>((latitude + 90) * kBlocks), column = static_cast<std::int64_t>((longitude + 180) * kBlocks), key = row * 10000 + column;
            auto &known = kept[static_cast<std::size_t>((row % 128) * 128 + column % 128)];
            if (known.first != key)
                known = {key, loadAt((static_cast<double>(row) + 0.5) / kBlocks - 90, (static_cast<double>(column) + 0.5) / kBlocks - 180)};
            load = known.second;
        }
        const Range &kg = load.kg;
        out.killed.low += living * (distance < least ? 1 : load.killed.low);
        out.killed.high += living * (distance < most ? 1 : load.killed.high);
        if (distance < usual)
            out.inFlows += living;
        else
            out.underRoofs += living * load.killed.best;
        out.ashPeople += kg.best >= kCentimetre ? living : 0;
        for (std::size_t i = 0; i < limits.size(); ++i)
            if (limits[i] > 0 ? kg.best >= limits[i] : distance < usual)
                (*rings)[i].people += living, (*rings)[i].killed += living * (distance < usual ? 1 : load.killed.best);
    });
    if (rings)
        for (StrikeRing &ring : *rings)
        {
            ring.killedByDay = ring.killed;
            ring.share = ring.shareByDay = ring.people > 0 ? ring.killed / ring.people : ring.zone.kind == ZoneKind::Ground ? 1 : 0;
        }
    out.flowsPeople = out.inFlows, out.killed.best = out.inFlows + out.underRoofs;
    return out;
}
} // namespace impact
