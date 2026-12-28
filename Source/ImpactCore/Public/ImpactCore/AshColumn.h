// The column above a volcano while it erupts: a jet of hot ash that draws in air, warms it, and is carried up by it for as
// long as the mixture is lighter than the air around. Docs/VOLCANOES.md has the sources, the checks and the limits.
#pragma once

#include "ImpactCore/Ash.h"
#include "ImpactCore/Cloud.h"

namespace impact
{
struct IMPACTCORE_API AshColumn
{
    static constexpr double kMagmaK = 1100; // usual for the magmas of great eruptions; the water is a share of the weight
    static constexpr double kWater = 0.04;

    struct Slice
    {
        double heightM = 0.0, radiusM = 0.0, upMps = 0.0, kelvin = 0.0;
        double kgM3 = 0.0;       // of everything
        double ash = 0.0, water = 0.0; // shares of that
    };
    std::vector<Slice> slices; // from the ground to the top
    double levelM = 0.0;       // from here up it is heavier than the air around, and only its speed carries it on
    double topM = 0.0;
    // The jet from the vent is too heavy to rise. It falls back, runs along the ground, and what lifts off the hot flows is the
    // column that goes up.
    bool falls = false;

    // With so much ash a second. `flowsM` is the radius of the ground under the flows, needed only for a column that falls.
    AshColumn(double ashKgPerSecond, double flowsM);
    explicit AshColumn(const Eruption &eruption);

    Slice at(double heightM) const;
    // How long the first ash takes up to this height. The front of a cloud that has only just started climbs more slowly than
    // the column behind it.
    double secondsTo(double heightM) const;

  private:
    bool rise(Slice foot);
    std::vector<double> m_seconds;
};

// The eruption as a row of pictures: the column by the numbers above, and the flat cloud and what sinks from it by the grains
// that AshFall followed. It is the same on all sides, so the wind is left out. AshFall::veil has the wind.
IMPACTCORE_API CloudFilm filmOf(const Eruption &eruption, const AshFall &ash, double latitudeDeg);
} // namespace impact
