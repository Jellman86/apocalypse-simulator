// Water flowing over uneven ground, on the globe or on a flat patch: the shallow-water equations. Sea.h uses it for
// tsunamis. On its own it can be compared with exact solutions. See ShallowWater.cpp for the method and its sources.
#pragma once

#include "ImpactCore/Simulation.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace impact
{
struct WaterGrid
{
    int columns = 0, rows = 0;
    bool round = false;          // the last column meets the first
    double rowM = 0.0;           // from one row to the next
    std::vector<double> middleM; // width of a cell in the middle of each row
    std::vector<double> edgeM;   // and along its lower edge; one more than there are rows

    static WaterGrid flat(int columns, int rows, double cellM);
    // Rows and columns of latitude and longitude about any axis.
    static WaterGrid globe(int columns, int rows);
};

struct WaterEnergy
{
    double kineticJ = 0.0, potentialJ = 0.0; // potential energy above that of still water
    double sum() const
    {
        return kineticJ + potentialJ;
    }
};

class IMPACTCORE_API ShallowWater
{
  public:
    static constexpr double kDensity = 1025.0; // kg/m3, sea water

    // Height of the ground and depth of still water in every cell, row by row. Depths must not be negative. Measure
    // heights from the still surface, or rounding will hide waves of a few millimetres. Manning is the roughness of the
    // bottom in s/m^(1/3); zero turns friction off.
    ShallowWater(WaterGrid grid, const std::vector<float> &groundM, const std::vector<float> &depthM,
                 double manning = 0.025);

    void setThreads(int threads) // 0 to choose; the result is the same with any number
    {
        m_threads = threads;
    }

    // Twice the planet's rate of turning times the sine of latitude, for each cell, 1/s.
    void setSpin(const std::vector<float> &perSecond);

    // The share of its speed that the water in each cell loses in a second to waves inside the sea. None unless set.
    void setLoss(const std::vector<float> &perSecond);

    // Takes one stable step, no longer than asked for, and returns its length. Going back and forth between long and
    // short steps makes the shortest waves grow, so do not cut steps to meet a timetable.
    double step(double longestSeconds);
    double seconds() const
    {
        return m_seconds;
    }

    int columns() const
    {
        return m_grid.columns;
    }
    int rows() const
    {
        return m_grid.rows;
    }
    const WaterGrid &grid() const
    {
        return m_grid;
    }
    double area(int row) const
    {
        return m_area[static_cast<std::size_t>(row)];
    }

    double depth(int column, int row) const;   // of water, metres
    double surface(int column, int row) const; // height of the water, or of dry ground
    double change(int column, int row) const;  // in the depth of water since the start
    double eastMps(int column, int row) const; // speed towards higher columns
    double northMps(int column, int row) const;
    // Greatest rise so far and when it came. Arrival is when the water first moved by a centimetre. If it later moves
    // ten times further than in the half hour after that, the arrival is put back, so that a ripple does not count as
    // the start of a great wave. Negative until then.
    double peak(int column, int row) const
    {
        return m_peak[at(column, row)];
    }
    double peakSeconds(int column, int row) const
    {
        return m_peakTime[at(column, row)];
    }
    double arrival(int column, int row) const
    {
        return std::max(m_arrival[at(column, row)], -1.F);
    }

    // Things that disturb the water, for use between steps.
    void addWater(int column, int row, double metres); // or take away, down to dry ground
    void moveGround(int column, int row, double metres);
    void push(int column, int row, double eastMps, double northMps);
    void hold(int column, int row);                                         // brings the water in a cell to rest
    void setPressure(int column, int row, const float *pascals, int count); // along a row

    double volume() const; // m3
    WaterEnergy energy() const;

  private:
    using Floats = std::vector<float>;
    static constexpr int kTile = 32; // cells handled together
    static constexpr int kPad = 2;   // spare cells around the edge

    std::size_t at(int column, int row) const
    {
        return static_cast<std::size_t>(row + kPad) * m_stride + static_cast<std::size_t>(column + kPad);
    }
    std::size_t tile(int across, int row) const
    {
        return static_cast<std::size_t>(row * m_across + across);
    }
    bool awake(int across, int row) const;
    double wake(double longestSeconds);
    void sweep(int first, int last, float dt);
    void join(int row, float dt);
    void accelerate(int row, bool west, float dt);
    template <bool Lively> void accelerate(int row, int fromTile, int toTile, bool west, float dt);
    void rub(Floats &speeds, Floats &flows, int row, int from, int to, float dt);
    void fade(Floats &speeds, Floats &flows, int row, int from, int to, bool west, float dt);
    void hem(int row, float dt);
    void gather(Floats &values, Floats *flows, int row, int west, int south);
    void limit(int row, float dt);
    void settle(int row, float dt);
    void wrap(Floats &values, int row) const;

    WaterGrid m_grid;
    std::size_t m_stride = 0;
    int m_across = 0; // tiles in a row
    int m_awake = 0;  // tiles that the disturbance has reached
    int m_threads = 0;
    double m_seconds = 0.0, m_drag = 0.0;
    std::vector<double> m_area, m_invMiddleM, m_waveScale, m_waveScale1;
    std::vector<int> m_together; // cells that move as one, row by row
    Floats m_rest;               // depth of still water
    Floats m_datum;              // height of the surface when the depth is m_rest: 0 at sea, the ground on dry land
    Floats m_change;             // depth less m_rest
    Floats m_spin, m_pressure, m_loss;
    // On the west and south faces of each cell: speed, and water passing per metre of face. Two of each, because a
    // step needs the old ones until it is done.
    Floats m_u, m_v, m_qu, m_qv, m_nextU, m_nextV, m_nextQu, m_nextQv;
    Floats m_peak, m_peakTime, m_arrival, m_arrivalSize;
    struct Tile
    {
        float moved, fastest, eastward, deepest; // the greatest of each: speeds either way, and along the row alone
        bool awake, lively, shallow;
    };
    std::vector<Tile> m_tiles;
};
} // namespace impact
