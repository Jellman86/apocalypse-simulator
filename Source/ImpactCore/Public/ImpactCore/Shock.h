// Shock waves in air: compressible flow in three dimensions over flat ground, through an atmosphere that thins with
// height. BlastRun.h uses it for asteroids that burst in the air. On its own it can be compared with known explosions.
// See Shock.cpp for the method and its sources.
#pragma once

#include "ImpactCore/Simulation.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace impact
{
// Air at rest, before anything happens to it.
class IMPACTCORE_API StillAir
{
  public:
    static constexpr double kHeatRatio = 1.4;

    static StillAir standard(); // US Standard Atmosphere, 1976
    static StillAir even(double pressurePa, double densityKgM3); // the same everywhere, without weight

    double pressure(double heightM) const;
    double density(double heightM) const;
    double gravity() const
    {
        return m_gravity;
    }

  private:
    double m_gravity = 0.0, m_evenPa = 0.0, m_evenKgM3 = 0.0;
    std::vector<double> m_pressure; // every 10 m; empty if it is the same everywhere
};

// Listens to the pressure at one place. A simulation spreads the front of a shock over a few cells, which cuts off its
// peak, but it does get two things right even when cells are coarse: the push as a whole, and how long after its middle
// the pressure is back to normal. Those two settle the peak and the length of the real wave.
class IMPACTCORE_API PressureGauge
{
  public:
    void record(double nowSeconds, double stepSeconds, float overpressurePa);

    // Of the strongest wave that has gone by.
    float peakPa() const { return m_peakPa; }
    float simulatedPa() const { return m_rawPa; } // the peak as the cells had it
    float arrivalSeconds() const { return m_arrival; }
    bool quiet() const { return m_done && m_last <= 0; } // a wave has gone by, and none is passing now

  private:
    void finish(double end);
    float m_impulse = 0.0F, m_moment = 0.0F, m_begun = 0.0F, m_last = 0.0F, m_raw = 0.0F; // of the push under way
    float m_peakPa = 0.0F, m_rawPa = 0.0F, m_arrival = 0.0F;
    bool m_done = false;
};

class IMPACTCORE_API Shock
{
  public:
    static constexpr int kTile = 16; // cells along each side of a tile, which are worked on together

    // A box of air from the ground up. X runs along it from 0, and only one half of it is worked out: whatever happens
    // is mirrored in the plane Y = 0. The other sides are open. Sizes are in tiles.
    Shock(int tilesX, int tilesY, int tilesZ, double cellM, const StillAir &air, int threads = 0);
    ~Shock();
    Shock(const Shock &) = delete;
    Shock &operator=(const Shock &) = delete;

    // Heat, and a push along X and Z, for a ball of air in the middle plane whose width at half its height is about 2.4
    // times `spreadM`. That is never less than a cell. These are the totals: half goes to each side of the mirror.
    void add(double xM, double zM, double spreadM, double energyJ, double pushX = 0.0, double pushZ = 0.0);
    // Takes one stable step, no longer than asked for, and returns its length.
    double step(double longestSeconds);
    // Gas so hot that sound outruns this is made denser from now on, at the same pressure. That lets steps be longer
    // without sending out waves. Only for hot gas that the blast wave has long left behind.
    void thicken(double soundMps);

    double seconds() const
    {
        return m_seconds;
    }
    double cellM() const
    {
        return m_cellM;
    }
    int columns() const // cells along X
    {
        return m_tiles[0] * kTile;
    }
    int rows() const // along Y, from the mirror outwards
    {
        return m_tiles[1] * kTile;
    }
    int layers() const // upwards
    {
        return m_tiles[2] * kTile;
    }

    struct Cell
    {
        float overpressurePa = 0.0F, densityKgM3 = 0.0F;
        float x = 0.0F, y = 0.0F, z = 0.0F; // velocity, m/s
    };
    Cell cell(int i, int j, int k) const;
    bool still(int i, int j, int k) const; // nothing has reached this cell's tile yet

    double energyJ() const; // above that of still air, on both sides of the mirror
    std::size_t bytes() const;

  private:
    struct Tile;
    struct Work;
    enum Quantity
    {
        kDensity,
        kAlong,
        kAcross,
        kUp,
        kEnergy,
        kQuantities
    };
    Tile *tile(int a, int b, int c) const;
    Tile &wake(int a, int b, int c);
    void spread();
    void sweep(int way, float dt);
    template <int Way> float advance(Work &w, int a, int b, int c, float dt);

    int m_tiles[3];
    double m_cellM, m_seconds = 0.0;
    float m_gravity;
    int m_threads;
    long m_steps = 0;
    int m_now = 0;          // which of a tile's two copies is current
    float m_fastest = 0.0F; // signal in the last step
    float m_hottest = 0.0F; // 1 / speed of sound squared, for thicken()
    // Of the air at rest, for each layer and for the surfaces between them.
    std::vector<float> m_pressure, m_density, m_pressureBetween, m_densityBetween;
    std::vector<float> m_tileStillSound, m_tileStillSound2;
    std::vector<std::unique_ptr<Tile>> m_air;
    std::vector<int> m_awake;
};
} // namespace impact
