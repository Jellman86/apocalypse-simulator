#include "ImpactCore/Houses.h"

#include "ImpactCore/Simulation.h"

#include <algorithm>
#include <cmath>

namespace impact
{
namespace
{
// The share of things that give way at less than this, where 5% do at `few` and 95% at `most`. Spread evenly on a scale of ratios.
double fallen(double load, double few, double most)
{
    if (load <= 0)
        return 0;
    const double middle = std::sqrt(few * most), width = std::log(most / few) / (2 * 1.6449);
    return 0.5 * std::erfc(-std::log(load / middle) / width / std::sqrt(2.0));
}
} // namespace

// In the tests in Nevada wooden houses of two floors were badly damaged but still standing after 1.7 psi, and destroyed after 5 psi:
// Byrnes (1953), WT-792, https://www.osti.gov/biblio/4647726, and Glasstone & Dolan (1977), Chapter V. That the first is 5% and the last 95% is our own reading.
double housesDown(double overpressurePa) { return fallen(overpressurePa, 1.7 * 6894.76, 5 * 6894.76); }

// The rings on the map: from where brick buildings of several floors collapse (42.6 kPa, Collins, Melosh & Marcus 2005, Table 4) to where
// concrete ones do (20 psi). The two shares are again our own reading.
double strongHousesDown(double overpressurePa) { return fallen(overpressurePa, 42600, 20 * 6894.76); }

// The two rings on the map again: some at 0.7 kPa, most at 6.9 kPa. Glasstone & Dolan (1977), Table 5.145, give 3.5 to 7 kPa for those of
// houses.
double windowsBroken(double overpressurePa) { return fallen(overpressurePa, kWindowBreakPa, 6900); }

// Collins, Melosh & Marcus (2005), Table 4, after Glasstone & Dolan: 30% of the trees are down at 40 m/s, and 90% at 62 m/s.
double treesDown(double windMps)
{
    constexpr double z30 = -0.5244, z90 = 1.2816;
    const double width = std::log(62.0 / 40.0) / (z90 - z30), middle = 40 * std::exp(-z30 * width);
    return windMps <= 0 ? 0 : 0.5 * std::erfc(-std::log(windMps / middle) / width / std::sqrt(2.0));
}

// Rumpf et al. (2017), Eq. 34, without the 7.8% of the people who are killed when all roofs fall in. See killedByRoofs().
double roofsDown(double kgPerM2)
{
    const double kPa = kgPerM2 * 9.80665 / 1000;
    return kPa <= 0 ? 0 : std::pow(1 + std::exp(-1.37 * (kPa - 3.14)), -4.6);
}

// So & Pomonis (2012), Proc. 15th World Conf. Earthquake Eng., paper 1164: 9 to 12% of the people in a brick house with wooden floors
// are killed when it falls, and from 2 to 60% in other kinds.
double housesShakenDown(double shareKilled) { return std::clamp(shareKilled / 0.10, 0.0, 1.0); }
} // namespace impact
