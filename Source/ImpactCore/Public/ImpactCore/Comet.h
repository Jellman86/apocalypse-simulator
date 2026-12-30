// A comet that has come apart and hits in pieces, one after the other, as Shoemaker-Levy 9 did on Jupiter in 1994.
// Docs/COMET.md has the sources, the checks and what is left out.
#pragma once

#include "ImpactCore/People.h"
#include "ImpactCore/Simulation.h"
#include "ImpactCore/Strike.h"
#include "ImpactCore/Work.h"
#include "ImpactCore/Zones.h"

#include <functional>
#include <memory>
#include <vector>

namespace impact
{
struct CometScenario
{
    Scenario piece; // the one that hits the chosen place. The others are like it, but for their angle and the water they find
    double latitudeDeg = 0.0, longitudeDeg = 0.0, headingDeg = 90.0; // where that is, and which way it flies
    int pieces = 20;
    // Either the comet already goes round the Earth and its pieces come back one by one, for days, or it comes straight from its way
    // round the Sun, and then the Earth moves out of the way of the string within minutes.
    bool circling = true;
    double seconds = 5.5 * 86400; // from the first to the last, if it goes round the Earth

    bool operator==(const CometScenario &) const = default;
};
IMPACTCORE_API std::string validate(const CometScenario &scenario);

struct CometPiece
{
    double seconds = 0.0; // after the one that hits the chosen place
    double latitudeDeg = 0.0, longitudeDeg = 0.0, headingDeg = 90.0;
    double angleDeg = 45.0;
};
// To begin with. None of them is on its way.
struct ImaginedComet
{
    const char *id, *name;
    CometScenario scenario;
};
IMPACTCORE_API const std::vector<ImaginedComet> &imaginedComets();

// The one that hits the chosen place, and the others in the order in which they follow.
IMPACTCORE_API std::vector<CometPiece> cometPieces(const CometScenario &scenario);

// How a string gets its length. The side of a comet that is closer to a planet as it breaks up ends up on a shorter way round than
// the other side, by the difference in height alone, and comes back sooner.
struct Breakup
{
    double planetM3S2 = 3.986004e14; // its mass times the constant of gravity
    double closestM = 0.0;           // from its centre
    double roundSeconds = 0.0;       // how long the comet takes to go round
    double cometM = 0.0;             // how wide it was

    IMPACTCORE_API double halfWayM() const; // half of the longest line across its orbit
    IMPACTCORE_API double stringSeconds() const; // from the first piece to the last when they are back
    // The orbit that makes a string this long.
    IMPACTCORE_API static Breakup toLast(double seconds, double cometM, double closestM);
};

// The same comet as one ball, before it broke up.
IMPACTCORE_API double wholeCometM(const CometScenario &scenario);

// All pieces and what each of them does.
class IMPACTCORE_API Comet
{
  public:
    using Depth = std::function<double(double latitudeDeg, double longitudeDeg)>; // of the sea, 0 on land
    Comet(const CometScenario &scenario, const Depth &depth);

    const CometScenario &scenario() const { return m_scenario; }
    const std::vector<CometPiece> &pieces() const { return m_pieces; }
    const Simulation &hit(std::size_t piece) const { return *m_hits[piece]; }
    double energyJ() const; // of all of them together
    bool reaches(const std::vector<double> &radiiM, double latitudeDeg, double longitudeDeg) const; // whether a place is inside a ring

    // What one place gets, from whichever piece does the most of it, and when, in seconds after the chosen one.
    struct Blow
    {
        int piece = -1; // none
        double much = 0.0, seconds = 0.0;
    };
    // The chance that one effect of any of them kills somebody here, and when the piece comes that does the most of it.
    struct Peril
    {
        double chance = 0.0, seconds = 0.0;
    };
    struct Here
    {
        Blow pressure, wind, heat, shaking, debris; // Pa, m/s, J/m2, intensity and m
        double closestM = 0.0;
        double killed = 0.0; // the chance of dying of any of them, from 0 to 1
        double indoors = 0.0, outdoors = 0.0; // the same away from all light and heat, and in the open
        Peril buried, blast, flash, sky, shook, roofs; // the blast with its wind, and flash and sky as for everybody, indoors or out
        int worst = 0;       // the piece that is the most dangerous here, or the loudest if none is
        int heard = 0;       // how many of them one hears
    };
    Here at(double latitudeDeg, double longitudeDeg) const;

    // The debris that falls back all over the world and heats the sky. Without this the rest goes by the rough formula. Takes a second or
    // two for each piece that comes down in a way of its own, and no time for pieces too small to throw anything that far.
    void workOutSky(Work *work = nullptr);

    // People killed on the first day. Where pieces reach the same people nobody dies twice. Takes a second or more.
    struct Toll
    {
        double killed = 0.0;       // by all of them
        std::vector<double> alone; // by each piece, had it been the only one
    };

    // How far each effect reaches around every piece, drawn as one outline.
    struct Ring
    {
        Zone zone; // as zones() has it, with the furthest of any
        std::vector<Line> edge;
        std::vector<double> radiiM; // around each piece
        double people = 0.0, killed = 0.0; // inside, by any piece
    };
    struct Reach
    {
        std::vector<Ring> rings;
        Toll toll;
    };
    Reach reach(const People *people, Work *work = nullptr) const; // nobody is counted without them, and then it takes no time

  private:
    friend struct BakeCodec;
    std::vector<Ring> rings(std::vector<std::vector<double>> &radii) const;

    CometScenario m_scenario;
    std::vector<CometPiece> m_pieces;
    std::vector<std::shared_ptr<Simulation>> m_hits;
};
} // namespace impact
