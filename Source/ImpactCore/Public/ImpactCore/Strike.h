// Any number of nuclear explosions at different places and times, and what they do together.
//
// Blast and heat at a place come from whichever burst is worst there. Prompt radiation and fallout add up. Docs/STRIKE.md
// has the reasons, the sources and the limits.
#pragma once

#include "ImpactCore/Nuclear.h"
#include "ImpactCore/People.h"
#include "ImpactCore/Zones.h"

#include <memory>
#include <string>
#include <vector>

namespace impact
{
struct Burst
{
    double latitudeDeg = 0.0;
    double longitudeDeg = 0.0;
    NuclearScenario weapon;
    double seconds = 0.0; // after the start
    std::string place;
};

// Great circles on a sphere of kEarthRadiusM.
struct Bearing
{
    double distanceM = 0.0, degrees = 0.0; // clockwise from north
};
IMPACTCORE_API Bearing bearingTo(double fromLatitudeDeg, double fromLongitudeDeg, double toLatitudeDeg, double toLongitudeDeg);
struct Position
{
    double latitudeDeg = 0.0, longitudeDeg = 0.0;
};
IMPACTCORE_API Position positionAt(double latitudeDeg, double longitudeDeg, double distanceM, double bearingDeg);

// The same weapon many times over, in a honeycomb that grows outwards from the first.
IMPACTCORE_API std::vector<Burst> spread(const Burst &middle, int count, double spacingM);
// Between neighbours whose circles of 5 psi just touch, as in the US Congress study of 1979.
IMPACTCORE_API double touchingSpacing(const NuclearScenario &weapon);

struct Offset
{
    double downwindM = 0.0, crosswindM = 0.0; // to the right of the wind
};

// The dose from fallout over the first 24 hours in the open is above a level inside this outline.
struct Plume
{
    const char *name = "";
    double doseGy = 0.0;
    double reachM = 0.0;              // furthest from ground zero
    double areaM2 = 0.0;
    std::vector<Offset> outline;
    bool main = false;
};
IMPACTCORE_API std::vector<Plume> plumes(const Nuclear &bomb);
inline constexpr double kPlumeSeconds = 86400.0;

struct StrikeHere
{
    // The worst blast and heat, and which burst each comes from. Below zero = none.
    int blastFrom = -1, heatFrom = -1;
    NuclearBlast blast;
    NuclearHeat heat;
    double blastSeconds = 0.0, heatSeconds = 0.0; // after the start
    double blastDistanceM = 0.0, heatDistanceM = 0.0;
    Range promptGy;               // from all of them
    int nearest = -1;
    double nearestM = 0.0;

    struct Fallout
    {
        FalloutPoint point;
        double seconds = 0.0; // of its burst
    };
    std::vector<Fallout> fallout;       // of every burst that reaches here
    double falloutSeconds = 0.0;        // the first to arrive, after the start
    IMPACTCORE_API double falloutGyH(double seconds) const;
    IMPACTCORE_API double falloutGy(double fromSeconds, double toSeconds, double protectionFactor = 1) const;
};

struct Toll
{
    double exposed = 0.0; // people where windows break or worse, 1 psi
    double killed = 0.0;
    double injured = 0.0;
};

class IMPACTCORE_API Strike
{
public:
    Strike() = default;
    explicit Strike(std::vector<Burst> bursts); // every weapon must pass validate()

    const std::vector<Burst> &bursts() const { return m_bursts; }
    const Nuclear &weapon(std::size_t burst) const { return *m_weapons[burst]; }
    double yieldMt() const;
    double lastSeconds() const; // when the last one goes off
    StrikeHere at(double latitudeDeg, double longitudeDeg) const;

    // Dead and injured from the blast alone, by the shares in the US Congress study of 1979. Where circles overlap the
    // strongest blast counts, so nobody is counted twice. Takes milliseconds for one burst, and up to a second for a
    // thousand.
    Toll toll(const People &people) const;

private:
    std::vector<Burst> m_bursts;
    std::vector<std::shared_ptr<const Nuclear>> m_weapons; // equal weapons share one
    std::vector<double> m_fallOutReachM;                   // beyond this it is too weak to matter
};

// How far each effect of one weapon reaches. Fallout is left to plumes(), because it is no ring.
IMPACTCORE_API std::vector<Zone> zones(const Nuclear &bomb);

// An attack that was planned, practised or imagined on paper, from Content/Data/Wars.tsv. Docs/SCENARIOS.md has the
// sources. What the source leaves open is filled in here, and said so in assumed.
struct War
{
    std::string id, name, about, source, link, documented, assumed;
    int year = 0;
    std::vector<Burst> bursts;
};
IMPACTCORE_API std::vector<War> readWars(const std::string &text);
} // namespace impact
