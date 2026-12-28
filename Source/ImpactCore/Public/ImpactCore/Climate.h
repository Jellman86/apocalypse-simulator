// How the air near the ground cools or warms for years after less or more sunlight arrives. It is a map of heat that flows
// between land, sea and deep sea, without weather. Docs/VOLCANOES.md has the sources, the checks and the limits.
#pragma once

#include "ImpactCore/Relief.h"

#include <array>
#include <vector>

namespace impact
{
class IMPACTCORE_API Climate
{
  public:
    static constexpr int kColumns = 72; // 5 degrees, from the south pole and 180 west
    static constexpr int kRows = 36;
    static constexpr int kCells = kColumns * kRows;
    using ByLatitude = std::array<double, kRows>;

    // The share of each cell that is land.
    static std::vector<float> landOf(const Relief &relief);
    static double latitudeOf(int row)
    {
        return -87.5 + 5 * row;
    }
    // The average over the globe of something that only depends on latitude.
    static double mean(const ByLatitude &values);
    // Sunlight at the top of the air, averaged over day and night. W/m2
    static double sunlight(double latitudeDeg, double dayOfYear);

    // Starts with nothing changed.
    Climate(const std::vector<float> &land, double stepSeconds);
    // One step on, with this much more heat arriving than usual. W/m2, less than zero for a cooling.
    void step(const ByLatitude &extraHeat);
    // How much warmer it is than usual, for each cell, and for the whole world or its land.
    const std::vector<double> &change() const
    {
        return m_air;
    }
    double world() const;
    double overLand() const;

  private:
    // One line of cells that pass heat to each other: a x[i-1] + b x[i] + c x[i+1] = d, solved ahead as far as possible.
    struct Line
    {
        std::vector<double> before, gain, after; // the coefficients, and 1 / (what is left of b)
        std::vector<double> round;               // the correction for a line that closes on itself
        double end = 0.0, closing = 0.0;
        bool ring = false;
        void prepare(std::vector<double> below, std::vector<double> middle, std::vector<double> above, bool closed);
        void solve(double *x, int stride, std::vector<double> &work) const;
    };
    double m_step = 0.0;
    std::vector<float> m_land;
    std::vector<double> m_air, m_deep, m_holds, m_sinks; // temperature changes, then heat held per step and passed to the deep sea
    std::vector<Line> m_along, m_across;
    std::vector<double> m_work;
};
} // namespace impact
