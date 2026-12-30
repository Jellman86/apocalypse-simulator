// The shape of the ground around one place: its height in squares of several sizes, finer towards the middle, as maps of the whole world
// have it. For the pictures only. The models work with level ground.
#pragma once

#include "ImpactCore/Simulation.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace impact
{
class IMPACTCORE_API Terrain
{
  public:
    static constexpr int kSize = 1024; // points along each side

    // Row by row from the north, and from the west in each of them, at the middle of each cell. Metres above the sea. Distances are those on a plane
    // that touches the Earth at the place, seen from straight above. Blurred on its way in, because radar pictures of level ground are rough.
    struct Square
    {
        double halfM = 0.0;
        std::vector<float> heights;
    };
    // From the largest to the smallest.
    explicit Terrain(std::vector<Square> squares);

    double heightM(double eastM, double northM) const; // above the sea, and 0 beyond the largest square
    // Against ground that lies so high, which is where the scene has its zero. Far away the zero is the sea again.
    double groundM(double eastM, double northM, double zeroM) const;
    double groundM(double eastM, double northM) const { return groundM(eastM, northM, m_placeM); }
    double reachM() const { return m_squares.empty() ? 0.0 : m_squares.front().halfM; }
    double placeM() const { return m_placeM; }

    // For the light on the ground, for each point of a square: how much it rises towards the east and the north, as a slope from -2 to 2 that is
    // squeezed so that gentle ones are finer, and the share of the sky that is open, each as 0 to 255. Then 255.
    std::vector<std::uint8_t> shading(std::size_t square) const;
    // How much of the Sun is to be seen from each point of a square, 0 to 255, past the hills around. Towards the Sun, seen from the place.
    // Once `stop` is set the rest is of no use.
    std::vector<std::uint8_t> sunlit(std::size_t square, double toEast, double toNorth, double toUp, const std::atomic<bool> *stop = nullptr) const;
    std::size_t squares() const { return m_squares.size(); }
    double halfM(std::size_t square) const { return m_squares[square].halfM; }

    static double squeezed(double slope);  // to 0..1, with level ground at 128/255
    static double unsqueezed(double byte); // back again

  private:
    double sample(const Square &from, double eastM, double northM) const;
    std::vector<Square> m_squares;
    double m_placeM = 0.0, m_highestM = -1e9;
};
} // namespace impact
