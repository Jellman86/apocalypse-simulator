// Who is killed or hurt where, and when. The chances are those of Deaths.h. This puts them on a map together with the people who live
// there, and adds them up by time and by country. Docs/PEOPLE.md has the reasons and the limits.
#pragma once

#include "ImpactCore/Aftermath.h"
#include "ImpactCore/Air.h"
#include "ImpactCore/Comet.h"
#include "ImpactCore/Deaths.h"
#include "ImpactCore/People.h"
#include "ImpactCore/Quake.h"
#include "ImpactCore/Simulation.h"
#include "ImpactCore/Strike.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace impact
{
// Of the people who live at one place.
struct Lot
{
    float killed = 0.F;  // the share of them
    float hurt = 0.F;    // the share that is hurt and lives. Only a nuclear blast has numbers for it
    float seconds = 0.F; // when it happens, after the start: once half of those who are killed there have been
};
using Lots = std::function<Lot(double latitudeDeg, double longitudeDeg)>;

// Of one event. Each is a table that is quick to look up, and takes up to a second to make. Seconds are on the clock of the event.
IMPACTCORE_API Lots lotsOf(const Simulation &impact, double latitudeDeg, double longitudeDeg, double headingDeg);
IMPACTCORE_API Lots lotsOf(const Simulation &impact, const Air &air, const std::vector<RiskRing> &risks, double latitudeDeg, double longitudeDeg);
IMPACTCORE_API Lots lotsOf(const Volcano &volcano);
IMPACTCORE_API Lots lotsOf(const Comet &comet); // seconds after the piece that hits the chosen place
IMPACTCORE_API Lots lotsOf(const Quake &quake, const Countries &countries); // keep both for as long as this is in use

// Many places at once, for bursts all over the world.
IMPACTCORE_API std::vector<Lot> lotsAt(const Strike &strike, const std::vector<Position> &places);

// The same square of the globe as strikeMap() has.
IMPACTCORE_API std::vector<Lot> lotMap(const Lots &lots, double latitudeDeg, double longitudeDeg, double halfWidthM, int size);
IMPACTCORE_API std::vector<Lot> lotMap(const Strike &strike, double latitudeDeg, double longitudeDeg, double halfWidthM, int size);
// How many people live in each of its cells. Those of a cell of the data that lies in several of them are shared out between those.
IMPACTCORE_API std::vector<float> peopleMap(const People &people, double latitudeDeg, double longitudeDeg, double halfWidthM, int size);
// The ground that one of those cells covers, m2. It gets less towards the far side of the world.
IMPACTCORE_API double cellAreaM2(double halfWidthM, int size, int column, int row);

// How many have been killed and hurt by any time, and in which countries.
class IMPACTCORE_API Course
{
  public:
    struct Land
    {
        const Countries::Country *country = nullptr; // null where there is none, such as on a small island
        double people = 0.0;                         // of those within reach
        double killed = 0.0, hurt = 0.0;
        Position middle; // where the most of them are killed
        double there = 0.0;
    };
    double killed() const { return m_killed.empty() ? 0.0 : m_killed.back(); }
    double hurt() const { return m_hurt.empty() ? 0.0 : m_hurt.back(); }
    double killedBy(double seconds) const { return by(m_killed, seconds); }
    double hurtBy(double seconds) const { return by(m_hurt, seconds); }
    double endsSeconds() const; // when the last thousandth of them is left
    const std::vector<Land> &lands() const { return m_lands; } // the most killed first

    // Everybody within reach of the place. Countries may be null.
    static Course of(const Lots &lots, const People &people, const Countries *countries, double latitudeDeg, double longitudeDeg, double reachM);
    static Course of(const Strike &strike, const People &people, const Countries *countries);

  private:
    struct Folk
    {
        Position place;
        double people;
    };
    void add(const std::vector<Folk> &folk, const std::vector<Lot> &lots, const Countries *countries);
    double by(const std::vector<double> &sums, double seconds) const;
    std::vector<double> m_killed, m_hurt; // until the end of each step of time
    std::vector<Land> m_lands;
};
} // namespace impact
