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
    static constexpr int kSteps = 160;
    double m_nearestM, m_cavityM; // radius of the hole it leaves from
    std::shared_ptr<const Air> m_air;
    std::vector<Outlook> m_table; // from the nearest to the far side of the world, by equal factors
};
} // namespace impact
