// Any number of nuclear explosions at different places and times, and what they do together.
//
// Blast and heat at a place come from whichever burst is worst there. Prompt radiation and fallout add up. Docs/STRIKE.md
// has the reasons, the sources and the limits.
#pragma once

#include "ImpactCore/Deaths.h"
#include "ImpactCore/Nuclear.h"
#include "ImpactCore/People.h"
#include "ImpactCore/Work.h"
#include "ImpactCore/Zones.h"

#include <functional>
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

using Line = std::vector<Position>; // closed when it ends where it began
// The outside of all circles around these places together. A radius of 0 leaves one out.
IMPACTCORE_API std::vector<Line> outline(const std::vector<Position> &middles, const std::vector<double> &radiiM);

struct StrikeHere
{
    // The worst blast and heat, and which burst each comes from. Below zero = none.
    int blastFrom = -1, heatFrom = -1;
    NuclearBlast blast;
    NuclearHeat heat;
    double blastSeconds = 0.0, heatSeconds = 0.0; // after the start
    double firstBlastSeconds = -1.0;              // of any that can break windows, which need not be the worst; negative if none does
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
    // Of being killed here, without fallout. Exposed is the share of people in sight of the fireball, as in BombRisk.
    IMPACTCORE_API Risk risk(double exposed = BombRisk::kNight) const;
};

// Everywhere at least one burst does this. Names, limits and times are those of zones(); the radius is the furthest of any.
struct StrikeRing
{
    Zone zone;
    std::vector<Line> edge; // the outside of all circles together
    double people = 0.0;    // inside
    double killed = 0.0, killedByDay = 0.0; // of those, as in Toll
    double share = 0.0, shareByDay = 0.0;   // killed of everybody inside, 0 to 1. By area where nobody lives.
};

// Where the fallout of all bursts together adds up to this dose for someone outdoors over the first 24 hours.
struct StrikeFallout
{
    const char *name = "";
    double doseGy = 0.0;
    double reachM = 0.0; // furthest from the burst it comes from, for one burst alone
    bool main = false;
    std::vector<Line> edge;
    double people = 0.0;
};

struct Toll
{
    double exposed = 0.0;     // people where windows break or worse, 1 psi
    double killed = 0.0;      // at night, with everybody at home
    double killedByDay = 0.0; // on a sunny afternoon, with a quarter of them in sight of the fireball
    double injured = 0.0;     // by the blast, of those who are left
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

    // Dead and injured from blast, burns and the radiation of the first minute, by BombRisk. Where circles overlap the
    // worst of each counts, so nobody is counted twice. Takes milliseconds for one burst, and up to a second for a
    // thousand.
    Toll toll(const People &people) const;

    // For drawing all of it on a map, with the people inside when they are given. Milliseconds for one burst and seconds
    // for a thousand, so keep it off the thread that draws.
    struct Reach
    {
        std::vector<StrikeRing> rings;
        std::vector<StrikeFallout> fallout;
        Toll toll;
    };
    // Takes seconds for hundreds of bursts, and tells how far it has got, from 0 to 1.
    Reach reach(const People *people, Work *work = nullptr) const;

private:
    using Radii = std::vector<double>; // one for each burst
    Radii radii(const std::function<double(const Nuclear &)> &of) const;
    std::vector<Line> edge(const Radii &radii) const;
    std::vector<StrikeFallout> fallout(const People *people, Work *work) const;
    // How many people are in at least one circle, for each set of radii, and what the blast does to them.
    struct Count
    {
        std::vector<double> inside, killed, killedByDay;
        Toll toll;
    };
    Count count(const People &people, const std::vector<Radii> &rings, Work *work) const;

    std::vector<Burst> m_bursts;
    std::vector<std::shared_ptr<const Nuclear>> m_weapons; // equal weapons share one
    std::vector<double> m_fallOutReachM;                   // beyond this it is too weak to matter
};

// How far each effect of one weapon reaches. Fallout is left to plumes(), because it is no ring. With all of them come those
// that reach nowhere or no further than something worse, always the same ones in the same order.
IMPACTCORE_API std::vector<Zone> zones(const Nuclear &bomb, bool all = false);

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
