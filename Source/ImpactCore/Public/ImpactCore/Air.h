// The atmosphere during a large impact: the air blast around the globe, and the sky glowing as debris falls
// back in. The air is thinner than one particle of the rock simulation in Fluid.h, so it is a separate layer
// that the rock drives. Nothing here acts back on the rock. See Air.cpp for the equations and their sources.
#pragma once

#include "ImpactCore/Simulation.h"
#include "ImpactCore/Work.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace impact
{
// A lump of rock arriving at the top of the atmosphere outside the simulated patch.
struct Landing
{
    double seconds;
    double distanceM;  // along the ground from ground zero
    double bearingRad; // from +x towards +y
    double massKg;
    double energyJ; // kinetic, relative to the ground
    std::uint32_t id = 0; // of the lump, where it comes from the fluid simulation
};

// Debris that comes down evenly all the way around ground zero, between two distances and two moments.
struct RingFall
{
    double nearM, farM;
    double firstSeconds, lastSeconds;
    double massKg;
    double energyJ; // kinetic, relative to the ground
};

// The outer edge of the rising sheet of rock where it cuts through the lower atmosphere. It pushes the air
// ahead of it like a piston.
struct Piston
{
    double seconds;
    double radiusM;
    double speedMps;
};

struct AirSettings
{
    double patchRadiusM = 0.0; // the rock simulation covers this much, so there is no fallout to report inside it
    int rings = 1000;          // of air between the piston and the antipode
    int skyDistances = 60;
    double finestM = 0.0; // if set, the sky's distances grow from this by equal factors, instead of being evenly spaced
    int skyBearings = 48;
    int skySteps = 480;  // in time, short at first and longer later
    int neighbours = 16; // each lump is spread as far as this many others; more is smoother but blurrier
    // Rock comes back as droplets this wide. Finer ones hide more of the glow from the ground. 0.25 mm is the size
    // found worldwide after Chicxulub (Goldin & Melosh 2009); larger impacts may well make larger droplets.
    double dropletM = 250e-6;
};

// Mean temperature of undisturbed air, averaged by weight from the ground up. It follows from the 8 km scale height.
inline constexpr double kCalmAirK = kGravity * 8000.0 / 287.05; // 273 K

// One ring of air, averaged from the ground to the top of the atmosphere.
struct AirRing
{
    double distanceM = 0.0;
    double overpressurePa = 0.0; // at the ground, once the air has settled vertically (about a minute)
    double windMps = 0.0;        // outwards
    double temperatureK = 0.0;
    double groundFluxWm2 = 0.0; // heat radiation from the air itself, on top of what the debris overhead gives
};

// The debris layer overhead and what reaches the ground beneath it.
struct Sky
{
    double temperatureK = 0.0;  // of a black body as bright as the layer; the undisturbed air where nothing fell
    double groundFluxWm2 = 0.0; // heat radiation arriving at the ground
    double groundHeatJm2 = 0.0; // the same, added up since the impact
    double rockKgM2 = 0.0;      // fallen so far
};

// Averages over the planet, leaving out the ground swept by the piston and the rock simulation's patch.
struct World
{
    double seconds = 0.0;
    double airK = 0.0;          // mean temperature of the air, by weight
    double hottestAirK = 0.0;
    double windMps = 0.0;       // the strongest anywhere, outwards or back
    double windDistanceM = 0.0; // where that is
    double groundFluxWm2 = 0.0; // from the debris overhead and the hot air
    double groundHeatJm2 = 0.0;
    double rockKgM2 = 0.0;
};

// The worst that happens at one place, and when.
struct Outlook
{
    struct Peak
    {
        double value = 0.0, seconds = 0.0;
    };
    Peak overpressurePa, windMps, airK, groundFluxWm2;
    double blastSeconds = 0.0; // when the pressure first changes by a kilopascal; 0 if it never does
    double groundHeatJm2 = 0.0;
    double rockKgM2 = 0.0;
    double buriedSeconds = 0.0; // when the flying rock reaches it; 0 if it never does
};

// Where the energy went by the end of the run, joules.
struct AirBudget
{
    double landedJ = 0.0;   // kinetic energy of the debris that arrived, equal to the sum of the next six
    double buriedJ = 0.0;   // carried through the air into the ground, because the air could not stop the rock
    double spaceJ = 0.0;    // radiated upwards
    double groundJ = 0.0;   // radiated onto the ground
    double airJ = 0.0;      // warmed the lower atmosphere
    double debrisJ = 0.0;   // still in the hot debris overhead
    double laterJ = 0.0;    // due to arrive after the end of the run
    double pistonJ = 0.0;   // work done on the air by the piston
    double windHeatJ = 0.0; // debris heat given to the rings: airJ, less what fell behind the piston or on thin air
    double airGlowJ = 0.0;  // radiated by the air itself, half of it upwards and half downwards
    double airStartJ = 0.0; // energy of the air outside the piston
    double airEndJ = 0.0;   // airStartJ + pistonJ + windHeatJ - airGlowJ
    double airStartKg = 0.0;
    double airEndKg = 0.0;
};

// Rebuild it when the rock simulation has moved on: a whole run takes a fraction of a second. Once built it is
// never modified, so any number of threads can read it.
class IMPACTCORE_API Air
{
  public:
    Air(const std::vector<Landing> &landings, const std::vector<Piston> &pistons, double untilSeconds,
        const AirSettings &settings = {});
    // The same in every direction, so `skyBearings` does not matter.
    Air(const std::vector<RingFall> &falls, double untilSeconds, const AirSettings &settings = {}, Work *work = nullptr); // tells how far it has got, from 0 to 1

    double until() const
    {
        return m_until;
    }

    // The rings from the piston to the antipode. Empty outside the run.
    std::vector<AirRing> rings(double seconds) const;
    // Nothing behind the piston or outside the run.
    std::optional<AirRing> airAt(double distanceM, double seconds) const;
    // Nothing inside the rock simulation's patch or outside the run.
    std::optional<Sky> skyAt(double distanceM, double bearingRad, double seconds) const;

    std::optional<World> worldAt(double seconds) const;
    Outlook outlookAt(double distanceM, double bearingRad) const;

    const AirBudget &budget() const
    {
        return m_budget;
    }

  private:
    struct Fall // on one square metre of ground during one step of the sky
    {
        double kg = 0.0, joules = 0.0;
    };
    void prepare();
    std::vector<Fall> spread(std::vector<Landing> landings);
    std::vector<Fall> spread(const std::vector<RingFall> &rings);
    void fallBack(const std::vector<Fall> &falls);
    void blow(const std::vector<Piston> &pistons, Work *work = nullptr);
    void average();
    double skyTime(double step) const; // when a step of the sky begins
    double skyStep(double seconds) const;
    double skyPlace(double distanceM) const; // the number of the distance it falls on, with a fraction
    double skyArea(int distance) const;      // m2 of ground, all the way around

    struct Snapshot
    {
        double seconds, wallM;
    };
    struct Ring
    {
        float overpressurePa, windMps, temperatureK;
    };
    struct SkyCell
    {
        float temperatureK, groundFluxWm2, groundHeatJm2, rockKgM2;
    };
    struct Moment // between two snapshots
    {
        size_t snapshot;
        double share, wallM;
    };
    Moment moment(double seconds) const;
    AirRing blend(double distanceM, const Moment &m) const;

    double m_until;
    AirSettings m_settings;
    AirBudget m_budget;
    std::vector<Snapshot> m_snapshots;
    std::vector<Ring> m_rings;        // snapshot by snapshot
    std::vector<double> m_skyEdge;    // where one distance of the sky ends and the next begins
    std::vector<SkyCell> m_sky;       // [distance][bearing][time]
    std::vector<World> m_world;       // one for each step of the sky
    std::vector<double> m_airHeating; // W/m2 averaged around each circle, [time][distance]
    int m_firstDistance = 0;          // the nearest one outside the patch
};

// The gas solver on its own, so that the tests can compare it with exact solutions.
class IMPACTCORE_API GasRings
{
  public:
    struct Gas
    {
        double density, speed, pressure;
    };
    // Equal cells between a wall that can move and one that cannot. Radius zero means flat: a plain tube.
    GasRings(double wallM, double endM, int cells, double gamma, double planetRadiusM);

    void set(int cell, const Gas &gas);
    Gas gas(int cell) const;
    double centre(int cell) const;
    double areaOf(int cell) const { return m_area[static_cast<size_t>(cell)]; }
    double wall() const
    {
        return m_wall;
    }

    // Takes one stable step, no longer than asked for, and returns its length. Heating is in W/m2 per cell.
    double step(double longestSeconds, double wallSpeed, const std::vector<double> &heating = {});

    double mass() const;
    double energy() const;
    double wallWork() const
    {
        return m_wallWork;
    }
    double heatAdded() const
    {
        return m_heatAdded;
    }

  private:
    struct State
    {
        double mass, momentum, energy; // per square metre
    };
    struct Edges
    {
        Gas left, right;
        double pressure; // in the middle of the cell, half way through the step
    };
    double face(double wallM, int index) const;
    double length(double atM) const;
    double area(double fromM, double toM) const;
    void measure();
    Gas toGas(const State &s) const;
    State toState(const Gas &g) const;
    State flux(const Gas &left, const Gas &right, double faceSpeed) const;
    double wallPressure(const Gas &g, double closingSpeed) const;

    double m_wall, m_end, m_gamma, m_invGm1, m_radius;
    double m_wallWork = 0.0, m_heatAdded = 0.0;
    int m_active = 0;
    bool m_activeDirty = true;
    std::vector<State> m_cells;
    std::vector<Gas> m_gas;
    std::vector<Edges> m_edges;
    std::vector<double> m_area, m_invArea, m_spread; // of each ring, and how fast it widens outwards: cot(angle) / radius
    std::vector<double> m_length;                    // of each face, for a wall at rest
};
} // namespace impact
