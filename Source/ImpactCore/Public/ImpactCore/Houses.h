// How many of the ordinary houses and trees around a place are still standing. Docs/DEATHS.md has the sources.
#pragma once

#include "ImpactCore/Air.h"

namespace impact
{
// The share of ordinary houses that a blast knocks down.
IMPACTCORE_API double housesDown(double overpressurePa);
// The same for bigger buildings of brick or concrete.
IMPACTCORE_API double strongHousesDown(double overpressurePa);
// The share of windows that it breaks.
IMPACTCORE_API double windowsBroken(double overpressurePa);
// The share of trees that a wind blows over.
IMPACTCORE_API double treesDown(double windMps);
// The share of roofs that fall in under ash or rock of this weight.
IMPACTCORE_API double roofsDown(double kgPerM2);
// The share of houses that shaking brings down, from the share of the people who are killed by it.
IMPACTCORE_API double housesShakenDown(double shareKilled);
} // namespace impact
