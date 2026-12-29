// What an eruption does to the people of one place and of the world: glowing flows, ash on the roof, and cold years.
// Docs/VOLCANOES.md has the sources, the checks and the limits.
#pragma once

#include "ImpactCore/Ash.h"
#include "ImpactCore/People.h"
#include "ImpactCore/Strike.h"

#include <atomic>

namespace impact
{
// Civil twilight ends at 3.4 lux, when it is too dark to read outdoors, and a bright day has 100,000.
inline constexpr double kDusk = 3.4 / 100000;

// An eruption, the ash that falls from it, and where that is.
struct IMPACTCORE_API Volcano
{
    double latitudeDeg = 0.0, longitudeDeg = 0.0;
    Eruption eruption;
    AshFall ash;
    // Takes about half a second on all processors. `land` is from Climate::landOf.
    Volcano(const VolcanoScenario &scenario, double latitude, double longitude, const Weather &weather, const std::vector<float> &land,
        std::atomic<float> *progress = nullptr, const std::atomic<bool> *stop = nullptr)
        : latitudeDeg(latitude), longitudeDeg(longitude), eruption(scenario, latitude, land), ash(eruption, latitude, longitude, weather, 0, 160000, 0, progress, stop)
    {
    }
    double flowsM() const; // as wide as a circle of the same area as the ground under the flows
    double distanceM(double latitude, double longitude) const;
    // When the cold is lost in the ordinary ups and downs of the weather. Around the trend of the 21 years about it, the average
    // of the world for one year scatters by 0.10 degrees: NASA GISTEMP v4, 1880 to 2025, https://data.giss.nasa.gov/gistemp/.
    double harmlessSeconds() const;
    static constexpr double kOrdinaryK = 0.2; // twice that
};

struct VolcanoHere
{
    double distanceM = 0.0;
    bool flows = false, maybeFlows = false; // inside the ground they bury, and inside three times as much
    Range ashKgM2;
    double begins = 0.0, half = 0.0, ends = 0.0; // of the ash, seconds. When 2, 50 and 98 percent are down
    double darkFrom = 0.0, darkUntil = 0.0;      // seconds. While less light gets through the ash than there is once dusk has ended
    Range killed;                                // the share of the people there
    Range colder;                                // at the worst time, degrees
    double coldestSeconds = 0.0;
    int usualMonths = 0, months = 0; // of a year that are warm enough for plants to grow, as usual and in the coldest year
};
IMPACTCORE_API VolcanoHere volcanoAt(const Eruption &eruption, const AshFall &ash, const Weather &weather, double ventLatitude, double ventLongitude,
    double latitudeDeg, double longitudeDeg);

// How many die on the first days, of those who live there today and do not leave.
struct VolcanoToll
{
    Range killed;
    double inFlows = 0.0, underRoofs = 0.0; // of the best estimate
    double flowsPeople = 0.0;               // living where the flows run
    double ashPeople = 0.0;                 // with at least 10 kg/m2 of ash, a centimetre
};
IMPACTCORE_API VolcanoToll volcanoToll(const Eruption &eruption, const AshFall &ash, const People &people, double ventLatitude, double ventLongitude,
    const std::atomic<bool> *stop = nullptr, std::vector<StrikeRing> *rings = nullptr); // also counts the people in each of these
// The ground under the flows, as a circle, and the lines around everywhere with so much ash. Nobody is counted yet.
IMPACTCORE_API std::vector<StrikeRing> volcanoRings(const Volcano &volcano);
} // namespace impact
