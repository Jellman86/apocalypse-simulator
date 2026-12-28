#pragma once

#include "ImpactCore/FluidRun.h"
#include "ImpactCore/Quake.h"
#include "ImpactCore/Aftermath.h"
#include "ImpactCore/SolarStorm.h"
#include "ImpactCore/Star.h"
#include "ImpactCore/StarPass.h"
#include "ImpactCore/SunYears.h"
#include "ImpactCore/StillEarth.h"
#include "ImpactCore/SuddenStop.h"
#include "ImpactCore/Tides.h"
#include "ImpactCore/Comet.h"
#include "ImpactCore/Sea.h"
#include "ImpactCore/Strike.h"
#include "ImpactCore/Veil.h"
#include "ImpactCore/Winter.h"

namespace impact
{
// Logarithmically spaced distances, both ends included.
IMPACTCORE_API std::vector<double> logDistances(double fromM, double toM, int count);

// Where on Earth it happens. Only a label for the reader: no result depends on it.
struct Site
{
    double latitudeDeg = 0.0;
    double longitudeDeg = 0.0;
    double headingDeg = 0.0; // compass direction the asteroid travels
    // Where the distances are measured to, in radians from that direction. Without it the blast is the average.
    Simulation::Bearing bearing = {};
};
IMPACTCORE_API std::string toJson(const Simulation &simulation, const std::vector<double> &distancesM, const Site *site = nullptr);
IMPACTCORE_API std::string effectsCsv(const Simulation &simulation, const std::vector<double> &distancesM);
IMPACTCORE_API std::string entryCsv(const Simulation &simulation);

// Of a nuclear attack: what goes off, how far it reaches together, and what happens at one place.
IMPACTCORE_API std::string toJson(const Strike &strike, const Strike::Reach &reach, double latitudeDeg, double longitudeDeg);
IMPACTCORE_API std::string burstsCsv(const Strike &strike);
IMPACTCORE_API std::string effectsCsv(const Nuclear &bomb, const std::vector<double> &distancesM);

// Of an earthquake: how much breaks, how far the shaking reaches, and what it is like at one place.
IMPACTCORE_API std::string toJson(const Quake &quake, const Quake::Reach &reach, const Countries *countries, double latitudeDeg, double longitudeDeg);
IMPACTCORE_API std::string shakingCsv(const Quake &quake, const std::vector<double> &distancesM);
IMPACTCORE_API std::string patchesCsv(const Quake &quake);
// Of an exploding star, with the ozone layer and the sun month by month.
IMPACTCORE_API std::string toJson(const Star &star, double latitudeDeg, double longitudeDeg);
IMPACTCORE_API std::string monthsCsv(const Star &star, double latitudeDeg, double longitudeDeg);
// Of a storm from the Sun, and hour by hour from the flare on.
IMPACTCORE_API std::string toJson(const SolarStorm &storm, double latitudeDeg, double longitudeDeg);
IMPACTCORE_API std::string hoursCsv(const SolarStorm &storm, double latitudeDeg, double longitudeDeg);
// While a star passes: how it ends for the Earth, and month by month the light and the temperature here.
IMPACTCORE_API std::string toJson(const StarPass &pass, double latitudeDeg, double longitudeDeg);
IMPACTCORE_API std::string monthsCsv(const StarPass &pass, double latitudeDeg, double longitudeDeg);
// After the Sun has changed: the warmth of the world and of this place, and month by month.
IMPACTCORE_API std::string toJson(const SunYears &years, double latitudeDeg, double longitudeDeg);
IMPACTCORE_API std::string monthsCsv(const SunYears &years, double latitudeDeg, double longitudeDeg);
// Of an Earth that slows down. The people only if they have been counted.
IMPACTCORE_API std::string toJson(const StillEarth &earth, const Slowing &slowing, const People *people, double latitudeDeg, double longitudeDeg);
IMPACTCORE_API std::string yearsCsv(const StillEarth &earth, const Slowing &slowing, double latitudeDeg, double longitudeDeg);
// Of the first days after a sudden stop. The toll may be null.
IMPACTCORE_API std::string toJson(const SuddenStop &stop, const SuddenStop::Toll *toll, double turning, double latitudeDeg, double longitudeDeg);
IMPACTCORE_API std::string hoursCsv(const SuddenStop &stop, double latitudeDeg, double longitudeDeg);
// Of a Moon that has come closer. The toll may be null.
IMPACTCORE_API std::string toJson(const Tides &tides, const Tides::Toll *toll, double latitudeDeg, double longitudeDeg);
IMPACTCORE_API std::string hoursCsv(const Tides &tides, double latitudeDeg, double longitudeDeg);
// Of an eruption, for somebody at this place. The toll may be null.
IMPACTCORE_API std::string toJson(const Volcano &volcano, const Weather &weather, const VolcanoToll *toll, double latitudeDeg, double longitudeDeg);
IMPACTCORE_API std::string monthsCsv(const Volcano &volcano, const Weather &weather, double latitudeDeg, double longitudeDeg);
IMPACTCORE_API std::string monthsCsv(const Winter &winter, double latitudeDeg, double longitudeDeg);
IMPACTCORE_API std::string monthsCsv(const DarkSpread &years, double latitudeDeg, double longitudeDeg); // when it matters

// Results of the fluid simulation, with its resolution and error so that they can be judged.
IMPACTCORE_API std::string fluidJson(const Scenario &scenario, const FluidSettings &settings, const FluidProgress &progress, const Air *air);
// The air and sky every ten minutes at the given distances, straight ahead of the asteroid's path (bearing 0),
// to its side (90) and behind (180).
IMPACTCORE_API std::string airCsv(const Air &air, const std::vector<double> &distancesM);
// Averages for the whole planet, every five minutes.
IMPACTCORE_API std::string worldCsv(const Air &air);
// One place, every five minutes. The bearing is measured from the asteroid's direction of travel, towards +y.
IMPACTCORE_API std::string placeCsv(const Air &air, double distanceM, double bearingRad);

// Tsunamis at the coast nearest to each of these places.
struct SeaPlace
{
    std::string name;
    double latitudeDeg = 0.0, longitudeDeg = 0.0;
    SeaAt sea;
};
IMPACTCORE_API std::string seaCsv(const std::vector<SeaPlace> &places);
// The pieces of a comet, one a line, and the people that each would have killed had it been the only one.
IMPACTCORE_API std::string piecesCsv(const Comet &comet, const Comet::Toll &toll);
} // namespace impact
