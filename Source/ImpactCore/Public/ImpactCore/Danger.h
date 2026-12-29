// From which value on a quantity kills, so that a map, a chart and a table can say so in the same way. It asks the same
// curves as the chance of dying does, so that the two never contradict each other. Docs/DEATHS.md has the sources.
#pragma once

#include "ImpactCore/Layers.h"

#include <array>
#include <limits>

namespace impact
{
enum class Harm
{
    None,
    Some, // people start to die: one in a thousand of those whom it reaches
    Most, // half of them or more
};

struct Danger
{
    static constexpr double kFew = 0.001, kHalf = 0.5; // the shares behind the two words

    double some = std::numeric_limits<double>::quiet_NaN(); // no number where the source gives none
    double most = std::numeric_limits<double>::quiet_NaN();
    bool below = false;   // it is too little of it that kills
    const char *how = ""; // what they die of, or whom it is about. A sentence

    bool known() const { return some == some || most == most; }
    IMPACTCORE_API Harm of(double value) const;
};
// The second is for what kills at both ends, as heat and frost do.
using Dangers = std::array<Danger, 2>;
IMPACTCORE_API Harm worst(const Dangers &dangers, double value);

// Whatever the event.
IMPACTCORE_API Dangers dangers(Layer layer);
// For a flash and a heat that last as long as these do. Air is for impacts that are simulated as a fluid.
IMPACTCORE_API Dangers dangers(Layer layer, const Simulation &impact, const Air *air = nullptr);
IMPACTCORE_API Dangers dangers(Layer layer, const Strike &strike);
// In the houses of the country where it shakes.
IMPACTCORE_API Dangers dangers(Layer layer, const Quake &quake, const Countries &countries);
} // namespace impact
