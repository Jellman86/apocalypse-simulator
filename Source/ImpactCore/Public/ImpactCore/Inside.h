// What can be measured inside a simulated cloud, the scales to read it on, and the values at one point. Docs/NUCLEAR.md says where they come from.
#pragma once

#include "ImpactCore/Cloud.h"
#include "ImpactCore/Layers.h"

#include <array>
#include <optional>

namespace impact
{
enum class Inside
{
    Heat,  // of the air, degrees Celsius
    Rise,  // upwards, and below zero downwards, m/s
    Swirl, // speed of the eddies that are smaller than the cells of the simulation, m/s
    Dust,  // kg/m3
    Drops, // of water, kg/m3
    Brown, // nitrogen dioxide, kg/m3
};
inline constexpr int kInsides = 6;

IMPACTCORE_API const LayerScale &scale(Inside what);

struct CloudSample
{
    double celsius = 0.0, outMps = 0.0, upMps = 0.0, swirlMps = 0.0, dustKgM3 = 0.0, dropsKgM3 = 0.0, brownKgM3 = 0.0;
    IMPACTCORE_API double of(Inside what) const;
};
// So far from the axis and so high up. Empty outside of the picture.
IMPACTCORE_API std::optional<CloudSample> sampleCloud(const CloudFilm &film, double seconds, double distanceM, double heightM);

// Whether anything of the kind reaches the first stop of its scale at any time, in the order of the list above.
IMPACTCORE_API std::array<bool, kInsides> foundIn(const CloudFilm &film);
// Whether the air is still followed. Once a cloud has bounced, only how it spreads is.
IMPACTCORE_API bool isFlowing(const CloudFilm &film, double seconds);
} // namespace impact
