#pragma once

#include "ImpactCore/Simulation.h"

namespace impact
{
// Logarithmically spaced distances, both ends included.
IMPACTCORE_API std::vector<double> logDistances(double fromM, double toM, int count);

IMPACTCORE_API std::string toJson(const Simulation &simulation, const std::vector<double> &distancesM);
IMPACTCORE_API std::string effectsCsv(const Simulation &simulation, const std::vector<double> &distancesM);
IMPACTCORE_API std::string entryCsv(const Simulation &simulation);
} // namespace impact
