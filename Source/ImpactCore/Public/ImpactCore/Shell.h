// A thin layer of water or air that moves over the whole globe at any speed, over real mountains and sea floors.
// The sea of a tsunami has a model of its own, ShallowWater, which keeps small waves better. This one is for when all of
// the sea and the air rush about. See Shell.cpp for the method and its sources.
#pragma once

#include "ImpactCore/Simulation.h"

#include <array>
#include <cstddef>
#include <vector>

namespace impact
{
class IMPACTCORE_API Shell
{
  public:
    // Water is counted in metres of depth. Air is counted in kilograms above a square metre, at one temperature all over:
    // its pressure falls with height by a factor of e every kAirM.
    enum class Kind
    {
        Water,
        Air
    };
    static constexpr double kAirM = 8434.5; // R T / g for dry air at 15 degrees
    static constexpr double kGround = 9.80665;

    // The globe as the six sides of a cube blown up to a ball, with so many cells along each side.
    Shell(Kind kind, int along);

    int cells() const { return static_cast<int>(m_area.size()); }
    double areaM2(int cell) const { return static_cast<double>(m_area[static_cast<std::size_t>(cell)]); }
    double latitude(int cell) const;
    double longitude(int cell) const;
    int cellAt(double latitudeDeg, double longitudeDeg) const;
    // The three cells between which a place lies, and their shares.
    struct Between
    {
        std::array<int, 3> cell{};
        std::array<float, 3> share{};
    };
    Between between(double latitudeDeg, double longitudeDeg) const;

    // How high the ground below lies above the level that the layer seeks, and how much of the layer lies on it.
    void lay(int cell, double groundM, double amount);
    void raise(int cell, double groundM); // the ground, later on. The layer goes up with it
    void push(int cell, double eastMps, double northMps); // sets its speed against the ground
    void turn(double radiansPerSecond) { m_turn = radiansPerSecond; } // how fast the ground turns
    // Water: Manning's roughness, in s/m^(1/3). Air: the share of its speed squared that rubs on the ground.
    void roughen(int cell, double roughness) { m_rough[static_cast<std::size_t>(cell)] = static_cast<float>(roughness); }
    void slide(int cell, double eastMps, double northMps); // how fast whatever lies below moves itself
    void slideFrom(const Shell &other, double leastAmount, int threads = 1); // matches another layer on the same grid directly in 3D

    // Takes one step, no longer than asked for, and returns its length.
    double step(double longestSeconds, int threads = 1);
    double seconds() const { return m_seconds; }

    double amount(int cell) const { return static_cast<double>(m_deep[static_cast<std::size_t>(cell)]); }
    double groundM(int cell) const { return static_cast<double>(m_ground[static_cast<std::size_t>(cell)]); }
    double eastMps(int cell) const;
    double northMps(int cell) const;
    double speedMps(int cell) const;

    double total() const;     // cubic metres, or kilograms
    double movingJ() const;   // energy of its motion
    double liftedJ() const;   // energy of its height. Only the differences mean something
    double rubbedJ() const { return m_rubbedJ; } // taken from it by friction so far
    static constexpr double kSeaWater = 1025;

  private:
    struct Edge
    {
        int left = 0, right = 0, beforeLeft = 0, afterRight = 0;
    };
    struct Span
    {
        std::size_t edgeStart = 0, cellStart = 0, length = 0, stride = 0;
    };
    template <Kind K> void flows(const std::vector<float> &deep, int threads);
    double prepare(const std::vector<float> &deep, const std::vector<float> &mx, const std::vector<float> &my, const std::vector<float> &mz, bool wantLongest, int threads);
    void rub(float dt, int threads);

    Kind m_kind;
    int m_along;
    double m_seconds = 0, m_turn = 0, m_rubbedJ = 0;
    std::vector<float> m_cx, m_cy, m_cz;             // unit vectors: x to 0 N 0 E, y to 0 N 90 E, z to the north pole
    std::vector<float> m_area, m_invArea;
    std::vector<std::array<int, 4>> m_next, m_sides; // cells beside each one, and its edges: west, east, south, north on its face
    std::vector<std::uint8_t> m_sideMine;            // bit k set if this cell is the left side of m_sides[c][k]
    std::vector<Span> m_spans;                       // contiguous interior east and north edge runs
    std::size_t m_seamStart = 0;                     // first boundary/seam edge in m_edges
    std::size_t m_eastRowEdges = 0, m_northBase = 0; // layout of interior edge runs for direct cell indexing
    std::vector<Edge> m_edges;
    std::vector<float> m_eOutX, m_eOutY, m_eOutZ, m_eAlongX, m_eAlongY, m_eAlongZ, m_eLongM;
    std::vector<float> m_ground, m_deep, m_rough;
    std::vector<float> m_mx, m_my, m_mz, m_sx, m_sy, m_sz; // amount times speed; speed of ground/sea below
    std::vector<float> m_level, m_deepThen;                // at hand while a step is worked out
    std::vector<float> m_vx, m_vy, m_vz, m_mxThen, m_myThen, m_mzThen;
    std::vector<float> m_fAmount, m_fLeftX, m_fLeftY, m_fLeftZ, m_fRightX, m_fRightY, m_fRightZ;
};
} // namespace impact
