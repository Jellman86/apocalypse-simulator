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
    struct Vec
    {
        float x = 0, y = 0, z = 0;
    };
    struct Edge
    {
        int left = 0, right = 0, beforeLeft = 0, afterRight = 0;
        Vec out, along; // across the edge from left to right, and along it
        float longM = 0;
    };
    struct Flow // through an edge
    {
        float amount = 0;
        Vec push;                          // of the momentum that crosses it
        float onLeft = 0, onRight = 0;     // push of the slope and the pressure, across the edge
    };
    template <Kind K> void flows(const std::vector<float> &deep, const std::vector<Vec> &moving, int threads);
    void prepare(const std::vector<float> &deep, const std::vector<Vec> &moving, int threads);
    void rub(float dt, int threads);
    double longest() const;

    Kind m_kind;
    int m_along;
    double m_seconds = 0, m_turn = 0, m_rubbedJ = 0;
    std::vector<Vec> m_centre;             // unit vectors: x to 0 N 0 E, y to 0 N 90 E, z to the north pole
    std::vector<float> m_area;
    std::vector<std::array<int, 4>> m_next, m_sides; // cells beside each one, and its edges: west, east, south, north on its face
    std::vector<Edge> m_edges;
    std::vector<float> m_ground, m_deep, m_rough;
    std::vector<Vec> m_moving, m_slide;    // amount times speed; speed
    std::vector<float> m_level, m_deepThen; // at hand while a step is worked out
    std::vector<Vec> m_speed, m_movingThen;
    std::vector<Flow> m_flow;
};
} // namespace impact
