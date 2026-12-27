// Fluid simulation of a large impact: smoothed particle hydrodynamics (SPH) with a Tillotson equation of
// state for rock and gravity towards Earth's centre. Unlike Simulation, nothing here is told how big the
// crater is or where the debris goes. Those come out of the motion.
//
// With strength switched on, rock also resists being sheared: like a pile of broken stone, the more the harder it is
// squeezed, and less as it heats up. The shaking that the shock leaves behind lets it flow for a while, which is what
// turns a deep bowl into a wide, shallow crater. See Docs/FLUID.md for assumptions and limits.
#pragma once

#include "ImpactCore/Air.h"

#include <cstdint>
#include <memory>

namespace impact
{
struct Tillotson
{
    double density0, a, b, A, B, energy0, energyIncipient, energyComplete, alpha, beta;
    double heatCapacity; // J/kg/K, not part of the equation itself
    double pressure(double density, double energy) const;
    double soundSpeed(double density, double energy) const; // at constant entropy
};

enum class Rock : std::uint8_t
{
    Crust,
    Mantle,
    Asteroid,
};

// The middle of the asteroid as it touches the ground. If nothing were in the way it would pass through ground zero at
// the scenario's speed and angle. A crater opens one to two diameters beyond the first contact, so one that comes in
// so flat that it touches down more than two diameters short is moved on until it is two, still at the same angle to
// the ground. In the simulation, craters of stony asteroids of 30 to 500 km then open within a diameter of ground zero.
struct Approach
{
    double seconds; // until its middle would be level with the ground
    double x, z;    // as in FluidParticle
    double vx, vz;
};
IMPACTCORE_API Approach approach(const Scenario &scenario, double heightM); // of its middle above the ground
// The way it came, back along its orbit from any point to a height above the ground, or to the top of its orbit if that
// is lower. Farthest first, ending with the point given. Here the seconds are a clock: earlier points have smaller ones.
IMPACTCORE_API std::vector<Approach> pathBefore(const Approach &at, double heightM);
IMPACTCORE_API double contactHeight(const Scenario &scenario, double spacingM); // at first contact in Fluid

struct FluidSettings
{
    double cellsAcross = 8; // particles across the asteroid's diameter
    double halfWidth = 7;   // of the simulated patch of ground, in asteroid diameters
    double depth = 5;       // likewise
    int threads = 0;        // 0 = all but two cores
    bool strength = true;   // of broken rock
    bool asteroid = true;   // off = undisturbed ground, to check that it stays still
};

struct FluidParticle
{
    // Metres, with ground zero at the origin, z up and the asteroid arriving from -x.
    float x = 0, y = 0, z = 0;
    float vx = 0, vy = 0, vz = 0;
    float density = 0;      // kg/m3
    float energy = 0;       // internal, J/kg
    float mass = 0;         // kg
    float pressure = 0;     // Pa
    float peakPressure = 0; // Pa
    float temperatureK = 0;
    float boiledK = 0;   // heat that went into turning rock to vapour, as the temperature it would have added
    float molten = 0, vapour = 0; // shares of its mass
    float shear[5] = {};  // stress that changes its shape, Pa: xx, yy, xy, xz, yz. zz makes the first two sum to zero.
    float shaking = 0;    // left behind by the shock, m/s
    std::uint32_t id = 0; // stays the same for the whole run
    Rock rock = Rock::Crust;
    bool fixed = false; // outer shell that holds the patch in place
};

struct FluidTotals
{
    double kineticJ = 0.0, internalJ = 0.0, potentialJ = 0.0;
    double removedJ = 0.0; // absorbed at the edges or landed outside the patch
    double massKg = 0.0;
    double momentumX = 0.0;
    double sum() const { return kineticJ + internalJ + potentialJ + removedJ; }
};

class IMPACTCORE_API Fluid
{
  public:
    Fluid(const Scenario &scenario, const FluidSettings &settings);
    // Any set of particles, without gravity or edges. Used to check the solver against exact solutions.
    Fluid(std::vector<FluidParticle> particles, double spacingM, double density, int threads, bool strength = false, double friction = 0.8, bool gravity = false);
    ~Fluid();
    Fluid(const Fluid &) = delete;
    Fluid &operator=(const Fluid &) = delete;

    double step(); // advances by one stable step and returns its length in seconds
    double time() const; // since the asteroid touched the ground
    double spacing() const; // between particles, metres
    double patchRadius() const; // along the ground, metres
    std::size_t size() const;
    std::vector<FluidParticle> particles() const;
    FluidTotals totals() const;

    double cavityDiameter() const; // at the original ground level
    // Everything that has landed outside the patch, and with airborne set, everything that will, from orbits.
    std::vector<Landing> landings(bool airborne) const;
    // Where each particle now in flight will come down, inside the patch or not, with its id. The simulation follows
    // rock that falls within the patch to the ground. This is for the sky it lights up on the way. Leaves out rock
    // that is high up but still part of a wave, which is where it fills more than half of the space.
    std::vector<std::pair<std::uint32_t, Landing>> falling() const;
    // Where the sheet of flying rock cuts through the lower atmosphere, averaged over all directions.
    std::vector<Piston> pistons() const;
    double escapedKg() const; // on its way out, faster than escape velocity

  private:
    struct State;
    std::unique_ptr<State> m;
};

IMPACTCORE_API Tillotson rockModel(Rock rock, double density);
} // namespace impact
