// How far each kind of harm reaches: rings around ground zero, for drawing on a map.
#pragma once

#include "ImpactCore/Air.h"
#include "ImpactCore/Simulation.h"

#include <functional>

namespace impact
{
enum class ZoneKind
{
    Ground, // crater, fireball, flying rock
    Blast,
    Heat,
    Shaking,
    Debris,
    Radiation,
    Fallout,
};
inline constexpr int kZoneKinds = 7;
IMPACTCORE_API const char *toString(ZoneKind kind);

// Everywhere closer than the radius it is at least as bad as the name says.
struct Zone
{
    ZoneKind kind = ZoneKind::Ground;
    const char *name = "";
    const char *limit = ""; // what the name stands for in numbers
    double radiusM = 0.0;   // along the ground; half of Earth's circumference if it happens everywhere
    double seconds = 0.0;   // when it reaches that far
    bool main = false;      // worth showing first
};

// From the scaling laws. Worst first within each kind, leaving out those that reach nowhere or no further than
// something worse.
IMPACTCORE_API std::vector<Zone> zones(const Simulation &impact);
// How far one of these goes in one direction, in radians from the way the asteroid travels. Blast is stronger in some than
// in others, and its radius above is that of a circle with as much ground inside.
IMPACTCORE_API double edge(const Simulation &impact, const Zone &zone, double bearing);
// From the simulated rock and air. Shaking still comes from the scaling laws. Takes some milliseconds.
IMPACTCORE_API std::vector<Zone> zones(const Simulation &impact, const Air &air, double craterM);

// The furthest distance at which something that fades with distance is still at least this much, or 0.
IMPACTCORE_API double reach(const std::function<double(double distanceM)> &amount, double least);
} // namespace impact
