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
// Something high up that covers the whole Earth.
struct Shade
{
    double through = 1.0; // the share of the sunlight that comes out below
    double gives = 0.0;   // the share of the sunlight that it takes in and sends down as heat
    double keeps = 0.0;   // the share of the Earth's own heat that it sends back
};

class IMPACTCORE_API Frost
{
  public:
    // It starts on this day of the year with today's temperatures and ice.
    Frost(const Relief &relief, const Weather &weather, double dayOfYear);
    // One step on under up to two lamps, the Sun and another star.
    void step(double days, const Lamp &sun, const Lamp &star = {0.0, 0.0}, const Shade &shade = {1.0, 0.0, 0.0});

    double day() const { return m_day; }             // of the year at the start, counted on
    double world() const;                            // the average near the ground. Degrees Celsius
    double frozenSea() const;                        // the share of the sea with ice on it
    double celsius(double latitudeDeg, double longitudeDeg) const;
    double iceM(double latitudeDeg, double longitudeDeg) const; // on the sea there, zero over land
    const std::vector<double> &map() const { return m_now.warmth; } // kelvin, Climate::kCells of them
    const std::vector<double> &ice() const { return m_now.ice; }    // metres
    const std::vector<double> &sea() const { return m_sea; }    // the share of each cell

    // How much of today's winds and currents is left, 1 = all.
    double winds() const { return m_winds; }
    // Today's temperature of a cell on a day of the year. Degrees Celsius
    double today(std::size_t cell, double dayOfYear) const { return of(m_usual[cell], whenIs(dayOfYear)) - 273.15; }
    static Lamp todaysSun(double dayOfYear);
    static std::size_t cellOf(double latitudeDeg, double longitudeDeg);

    // Heat that leaves to space, and the share of sunlight that is sent back.
    static double lost(double kelvin);
    static double sentBack(double kelvin);
    // The average sunlight of a day at the top of the air. W/m2
    static double daily(double latitudeDeg, const Lamp &lamp);

  private:
    using Months = std::array<double, 12>; // their middles
    struct When // between the middles of two months
    {
        std::size_t before = 0, after = 0;
        double part = 0.0;
    };
    static When whenIs(double day);
    static double of(const Months &year, const When &when);
    void setDay(double day);
    struct State
    {
        std::vector<double> warmth, deep, ice; // near the ground and of the deep sea in kelvin, metres
    };
    void settle(State &state, double seconds) const;
    double todayAt(std::size_t cell) const; // kelvin, on this day
    double m_day = 0.0, m_winds = 1.0;
    std::vector<double> m_sea, m_depth; // the share of the cell, and how deep it is on average
    std::vector<double> m_coldest;      // month of today's year
    std::vector<double> m_normal;       // today's temperature on this day
    std::vector<Months> m_usual;        // and in each month
    State m_now, m_today;               // under these lamps, and as if nothing had changed
};
} // namespace impact
