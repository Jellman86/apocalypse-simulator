// The sky after a large impact, for asteroids too small for the fluid simulation. The rock thrown out of the crater
// follows the scaling laws, falls back into the atmosphere all around the world, glows and warms the air below it.
#pragma once

#include "ImpactCore/Air.h"
#include "ImpactCore/Simulation.h"
#include "ImpactCore/Work.h"

#include <memory>
#include <vector>

namespace impact
{
// Debris by where it lands, from close to the crater to the far side of the world. Empty when the atmosphere stops it
// before it gets anywhere, which is so below 200 Mt.
IMPACTCORE_API std::vector<RingFall> ringFalls(const Simulation &impact);

// Takes a fraction of a second to work out, and never changes after that.
// What the falling debris looks like from the ground. A sky that sends down so much heat would hardly glow if it were one hot sheet. But the
// heat comes from grains that are far apart and much hotter than that, which makes a lot more light. `aloft` is what hangs in the air already.
// It has cooled, and stops the light.
struct DebrisGlow
{
    double candelaM2 = 0.0; // of the sky, all over
    double kelvin = 0.0;    // of the grains
};
IMPACTCORE_API DebrisGlow debrisGlow(double groundFluxWm2, double aloftKgM2, double distanceM);
IMPACTCORE_API double throughDebris(double aloftKgM2, double diameterM = 250e-6); // the share of daylight that gets through it
IMPACTCORE_API double enteringGrainK(double speedMps);    // the hottest that a grain of 0.25 mm gets as it enters the air at 45 degrees
IMPACTCORE_API double glowLuminance(double temperatureK);
// How bright the heat of a surface at this temperature looks, against as much of it from the Sun. Below some 2000 K next to nothing of it is light.
IMPACTCORE_API double seenOfHeat(double temperatureK); // of a black body, cd/m2
IMPACTCORE_API double debrisFallSeconds(double diameterM); // from 70 km up, where it has lost its speed, to the ground

class IMPACTCORE_API Reentry
{
  public:
    static constexpr double kDay = 86400.0;

    static bool suits(const Simulation &impact); // it throws rock out through the atmosphere
    explicit Reentry(const Simulation &impact, double untilSeconds = kDay, Work *work = nullptr);

    const std::shared_ptr<const Air> &air() const { return m_air; }
    // The worst of the day at this distance. Its pressure and wind are those of the warmed air alone, without the blast.
    Outlook at(double distanceM) const;
    double flightSeconds(double distanceM) const; // of the debris that lands there, on average

  private:
    friend struct BakeCodec;
    Reentry() = default;
    static constexpr int kSteps = 160;
    double m_nearestM = 0.0, m_cavityM = 0.0; // radius of the hole it leaves from
    std::shared_ptr<const Air> m_air;
    std::vector<Outlook> m_table; // from the nearest to the far side of the world, by equal factors
};
} // namespace impact
