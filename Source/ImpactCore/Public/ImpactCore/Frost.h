// The temperature of the whole Earth when its sunlight changes for good: closer to the Sun, farther away, or with no Sun at all.
// A map of heat, with seas that freeze. Not weather. Docs/ORBITS.md has the sources, the checks and the limits.
#pragma once

#include "ImpactCore/Ash.h"
#include "ImpactCore/Climate.h"
#include "ImpactCore/Orbits.h"

#include <array>
#include <vector>

namespace impact
{
class IMPACTCORE_API Frost
{
  public:
    // It starts on this day of the year with today's temperatures and ice.
    Frost(const Relief &relief, const Weather &weather, double dayOfYear);
    // One step on under up to two lamps, the Sun and another star.
    void step(double days, const Lamp &sun, const Lamp &star = {0.0, 0.0});

    double day() const { return m_day; }             // of the year at the start, counted on
    double world() const;                            // the average near the ground. Degrees Celsius
    double frozenSea() const;                        // the share of the sea with ice on it
    double celsius(double latitudeDeg, double longitudeDeg) const;
    double iceM(double latitudeDeg, double longitudeDeg) const; // on the sea there, zero over land
    const std::vector<double> &map() const { return m_warmth; } // kelvin, Climate::kCells of them
    const std::vector<double> &ice() const { return m_ice; }    // metres
    const std::vector<double> &sea() const { return m_sea; }    // the share of each cell

    // How much of today's winds and currents is left, 1 = all.
    double winds() const { return m_winds; }
    // Today's temperature of a cell on a day of the year. Degrees Celsius
    double today(std::size_t cell, double dayOfYear) const { return of(m_usual, cell, dayOfYear) - 273.15; }
    static std::size_t cellOf(double latitudeDeg, double longitudeDeg);

    // Heat that leaves to space, and the share of sunlight that is sent back.
    static double lost(double kelvin);
    static double sentBack(double kelvin);
    // The average sunlight of a day at the top of the air. W/m2
    static double daily(double latitudeDeg, const Lamp &lamp);

  private:
    using Year = std::vector<std::array<double, 12>>; // for each cell, the middle of each month
    static double of(const Year &year, std::size_t cell, double day);
    void flow(const std::vector<double> &warmth, std::vector<double> &gain) const; // the heat that winds and currents bring. W/m2
    double m_day = 0.0, m_winds = 1.0;
    std::vector<double> m_sea, m_depth;           // the share of the cell, and how deep it is on average
    std::vector<double> m_warmth, m_deep, m_ice;  // near the ground, of the deep sea, metres
    std::vector<double> m_coldest;                // month of today's year
    Year m_usual, m_missing;                      // today's temperature, and the heat that this sum lacks to get it
};
} // namespace impact
