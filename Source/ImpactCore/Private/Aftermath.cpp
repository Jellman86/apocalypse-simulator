// [FAO] Global Agro-Ecological Zones v4, FAO & IIASA: plants grow in the time of the year that is warmer than 5 degrees.
#include "ImpactCore/Aftermath.h"
#include "ImpactCore/Deaths.h"

#include <algorithm>
#include <cmath>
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

VolcanoHere volcanoAt(const Eruption &eruption, const AshFall &ash, const Weather &weather, double ventLatitude, double ventLongitude,
    double latitudeDeg, double longitudeDeg)
{
    VolcanoHere here;
    here.distanceM = apartM(ventLatitude, ventLongitude, latitudeDeg, longitudeDeg);
    const Range flows = eruption.flowsM2();
    here.flows = here.distanceM < circleM(flows.best), here.maybeFlows = here.distanceM < circleM(flows.high);
    here.ashKgM2 = ash.kgPerM2(latitudeDeg, longitudeDeg);
    here.begins = ash.secondsAt(latitudeDeg, longitudeDeg, 0.02), here.half = ash.secondsAt(latitudeDeg, longitudeDeg, 0.5), here.ends = ash.secondsAt(latitudeDeg, longitudeDeg, 0.98);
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

VolcanoToll volcanoToll(const Eruption &eruption, const AshFall &ash, const People &people, double ventLatitude, double ventLongitude, const std::atomic<bool> *stop)
{
    VolcanoToll out;
    const Range flows = eruption.flowsM2();
    const double least = circleM(flows.low), usual = circleM(flows.best), most = circleM(flows.high);
    people.visit(ventLatitude, ventLongitude, std::max(ash.furthestM(kCentimetre), most), [&](double latitude, double longitude, double distance, double living) {
        if (stop && *stop)
            return;
        const Range kg = ash.kgPerM2(latitude, longitude);
        out.killed.low += living * (distance < least ? 1 : killedByRoofs(kg.low));
        out.killed.high += living * (distance < most ? 1 : killedByRoofs(kg.high));
        if (distance < usual)
            out.inFlows += living;
        else
            out.underRoofs += living * killedByRoofs(kg.best);
        out.ashPeople += kg.best >= kCentimetre ? living : 0;
    });
    out.flowsPeople = out.inFlows, out.killed.best = out.inFlows + out.underRoofs;
    return out;
}
} // namespace impact
