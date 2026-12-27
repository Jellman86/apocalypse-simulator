#pragma once

#include "ImpactCore/FluidRun.h"

namespace impact
{
// Logarithmically spaced distances, both ends included.
IMPACTCORE_API std::vector<double> logDistances(double fromM, double toM, int count);

// Where on Earth it happens. Only a label for the reader: no result depends on it.
struct Place
{
    double latitudeDeg = 0.0;
    double longitudeDeg = 0.0;
    double headingDeg = 0.0; // compass direction the asteroid travels
};
IMPACTCORE_API std::string toJson(const Simulation &simulation, const std::vector<double> &distancesM, const Place *place = nullptr);
IMPACTCORE_API std::string effectsCsv(const Simulation &simulation, const std::vector<double> &distancesM);
IMPACTCORE_API std::string entryCsv(const Simulation &simulation);

// Results of the fluid simulation, with its resolution and error so that they can be judged.
IMPACTCORE_API std::string fluidJson(const Scenario &scenario, const FluidSettings &settings, const FluidProgress &progress, const Air *air);
// The air and sky every ten minutes at the given distances, straight ahead of the asteroid's path (bearing 0),
// to its side (90) and behind (180).
IMPACTCORE_API std::string airCsv(const Air &air, const std::vector<double> &distancesM);
} // namespace impact
