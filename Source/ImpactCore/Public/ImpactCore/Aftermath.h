// What an eruption does to the people of one place and of the world: glowing flows, ash on the roof, and cold years.
// Docs/VOLCANOES.md has the sources, the checks and the limits.
#pragma once

#include "ImpactCore/Ash.h"
#include "ImpactCore/People.h"

#include <atomic>

namespace impact
{
struct VolcanoHere
{
    double distanceM = 0.0;
    bool flows = false, maybeFlows = false; // inside the ground they bury, and inside three times as much
    Range ashKgM2;
    double begins = 0.0, half = 0.0, ends = 0.0; // of the ash, seconds. When 2, 50 and 98 percent are down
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
    const std::atomic<bool> *stop = nullptr);
} // namespace impact
