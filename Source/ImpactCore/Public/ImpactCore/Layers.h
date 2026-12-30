// What a map can be coloured by: one quantity at every place, the scale to read it on, and what the number means to
// somebody who is there.
#pragma once

#include "ImpactCore/Aftermath.h"
#include "ImpactCore/Air.h"
#include "ImpactCore/Comet.h"
#include "ImpactCore/Deaths.h"
#include "ImpactCore/Quake.h"
#include "ImpactCore/SolarStorm.h"
#include "ImpactCore/Star.h"
#include "ImpactCore/StarPass.h"
#include "ImpactCore/StillEarth.h"
#include "ImpactCore/SuddenStop.h"
#include "ImpactCore/Strike.h"
#include "ImpactCore/Tides.h"

#include <optional>
#include <string>
#include <vector>

namespace impact
{
enum class Layer
{
    Pressure,  // most air pressure above normal, Pa
    Wind,      // strongest, m/s
    Warming,   // of the air, at most, K
    Flash,     // heat from the fireball, J/m2
    SkyHeat,   // most heat radiation from falling debris and hot air, W/m2
    Shaking,   // Modified Mercalli intensity
    Debris,    // m of it on the ground
    Tsunami,   // highest sea above its normal level, m
    Radiation, // of the first minute, Gy
    Fallout,   // dose outdoors over the first 24 hours, Gy
    Death,     // chance of being killed on the first day
    Arrival,   // of the blast, or of the strong shaking of an earthquake, seconds after it begins
    Moved,     // how far the ground shifts for good, m
    Ozone,     // share of the ozone layer that is gone
    Sunburn,   // UV index at noon under a clear sky
    Ash,       // m of it on the ground
    Cooling,   // of the air, degrees, in the coldest month after an eruption
    Lights,    // how high in the sky the northern or southern lights reach, degrees
    Radio,     // up to here, radio by way of the sky is gone, MHz
    Power,     // the pull of a magnetic storm on long power lines, V/km
    Celsius,   // of the air, the average of day and night, degrees
    Change,    // of that against what is usual for the time of the year, degrees
    Height,    // of the ground above the sea, and below zero under it, m
    Breath,    // air pressure at the ground, or at the sea above it, Pa
    Level,     // of the sea, against today's, at sea and where it has run over land, m
    Flood,     // the deepest that water has stood on land so far, m
    People,    // who live there, for each square kilometre. See Course.h
};
inline constexpr int kLayers = 27;

// A map has a colour for each stop and changes evenly from one to the next, on a logarithmic scale between them, or on an even one.
struct LayerScale
{
    const char *id;
    std::vector<double> stops; // rising
    bool whole = false;        // the colour of the first stop also stands for less than that
    bool even = false;         // not logarithmic between the stops, for what can be below zero
    // 0 at the first stop, i / stops.size() at stop number i, and 1 far beyond the last. Below 0 there is nothing to show,
    // and no value at all gives -1.
    IMPACTCORE_API double place(double value) const;
    IMPACTCORE_API double value(double place) const; // the other way round
};
// A giant, one that has to be simulated as a fluid, is off the end of the usual scale nearly everywhere.
// Giant is for winds, pressures and temperatures beyond those of today's weather, and slow for ash, which goes with the wind.
IMPACTCORE_API const LayerScale &scale(Layer layer, bool giant = false, bool slow = false);

struct Reading
{
    double value = 0.0;
    const char *meaning = ""; // in a few words, without a full stop. Empty if the number says it all
    double amount = 0.0;      // stands for {0} in the words
};
// Empty where the model has nothing to say. Bearings are in radians from the way the asteroid travels. Tsunamis are not
// among these: see Sea.
IMPACTCORE_API std::optional<Reading> read(Layer layer, const Simulation &impact, double distanceM, double bearing);
// From the simulated rock and air. The chance of dying comes from risks().
IMPACTCORE_API std::optional<Reading> read(Layer layer, const Simulation &impact, const Air &air, const std::vector<RiskRing> &risks, double distanceM, double bearing);
// From whichever piece of a comet does the most there. All debris that lands adds up, and arrival is that of the first blast, after the
// piece that hits the chosen place.
IMPACTCORE_API std::optional<Reading> read(Layer layer, const Comet &comet, double latitudeDeg, double longitudeDeg);
// The same for a place whose worst is already known. Only pressure, wind, warming, heat from the sky, debris and arrival.
IMPACTCORE_API std::optional<Reading> read(Layer layer, const Outlook &day);
// At one moment instead of the worst of the day: warming, wind, pressure and heat from the sky.
IMPACTCORE_API std::optional<Reading> readNow(Layer layer, const Air &air, double distanceM, double bearing, double seconds);
// The chance of dying is for a night with everybody at home.
IMPACTCORE_API std::optional<Reading> read(Layer layer, const StrikeHere &here);
// Of an earthquake, where somebody in this country is. Null at sea.
IMPACTCORE_API std::optional<Reading> read(Layer layer, const Quake &quake, const QuakeHere &here, const Countries::Country *country);
// Of an exploding star, on the worst day or, if a time is given, on that day.
IMPACTCORE_API std::optional<Reading> read(Layer layer, const Star &star, double latitudeDeg, double longitudeDeg, std::optional<double> seconds = std::nullopt);
// Of a storm from the Sun, at its worst or at that time. At its worst, the lights are those of a dark sky.
IMPACTCORE_API std::optional<Reading> read(Layer layer, const SolarStorm &storm, double latitudeDeg, double longitudeDeg, std::optional<double> seconds = std::nullopt);
// Of an eruption, in the end or at its worst, or, if a time is given, by then or then. Arrival is that of the ash.
IMPACTCORE_API std::optional<Reading> read(Layer layer, const Volcano &volcano, double latitudeDeg, double longitudeDeg, std::optional<double> seconds = std::nullopt);

// So many days after the start, while a star passes or the Sun changes.
IMPACTCORE_API std::optional<Reading> read(Layer layer, const WarmYears &years, double latitudeDeg, double longitudeDeg, double days);
// While the Earth turns at this share of today's speed.
IMPACTCORE_API std::optional<Reading> read(Layer layer, const StillEarth &earth, double latitudeDeg, double longitudeDeg, double turning);
// Of a sudden stop: the strongest wind so far, or how deep the water stands at a moment, below zero, over ground of that height.
IMPACTCORE_API std::optional<Reading> read(Layer layer, const SuddenStop &stop, double latitudeDeg, double longitudeDeg, double seconds);
// Height at this moment, and Tsunami for how deep the water has stood on land at most.
IMPACTCORE_API std::optional<Reading> read(Layer layer, const Tides &tides, double latitudeDeg, double longitudeDeg, double seconds);

// Whether there is anything of the kind anywhere.
IMPACTCORE_API bool happens(Layer layer, const Simulation &impact);
IMPACTCORE_API bool happens(Layer layer, const Strike &strike);
IMPACTCORE_API bool happens(Layer layer, const Comet &comet);
IMPACTCORE_API bool happens(Layer layer, const Quake &quake);
IMPACTCORE_API bool happens(Layer layer, const Star &star);
IMPACTCORE_API bool happens(Layer layer, const SolarStorm &storm);
IMPACTCORE_API bool happens(Layer layer, const Volcano &volcano);

// The values for a whole attack on a square of the globe: `size` by `size` cells, rows from south to north, in which
// distances and directions from the middle are true. No value is NaN. Takes from milliseconds to a second, so keep it off
// the thread that draws.
IMPACTCORE_API std::vector<float> strikeMap(const Strike &strike, Layer layer, double latitudeDeg, double longitudeDeg, double halfWidthM, int size);
// The same for all pieces of a comet.
IMPACTCORE_API std::vector<float> cometMap(const Comet &comet, Layer layer, double latitudeDeg, double longitudeDeg, double halfWidthM, int size);
// The same for an earthquake. Where there is nothing to show it is 0.
IMPACTCORE_API std::vector<float> quakeMap(const Quake &quake, const Countries &countries, Layer layer, double latitudeDeg, double longitudeDeg, double halfWidthM, int size);
// The whole world after an exploding star: columns from 180 degrees west, rows from south to north.
IMPACTCORE_API std::vector<float> starMap(const Star &star, Layer layer, int columns, int rows, std::optional<double> seconds = std::nullopt);
// And in a storm from the Sun.
IMPACTCORE_API std::vector<float> solarMap(const SolarStorm &storm, Layer layer, int columns, int rows, std::optional<double> seconds = std::nullopt);
} // namespace impact
