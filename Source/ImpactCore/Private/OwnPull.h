// Sea water that has moved attracts the rest of the sea, and presses the rock down: Farrell and Clark 1976. Worked out in
// waves on a globe, on a grid of equal steps in latitude and longitude about any axis.
#pragma once

#include <cstddef>
#include <vector>

namespace impact
{
class OwnPull
{
  public:
    // `degrees` is how many waves go round the globe at most. A rigid globe does not give way.
    OwnPull(int columns, int rows, int degrees, bool rigid = false);

    // From the depth of water that has come or gone in each cell, row by row from the south pole of the grid: how far the
    // surface at rest lies above where it was, seen from the ground.
    void rise(const std::vector<double> &waterM, std::vector<double> &riseM, int threads) const;

  private:
    std::size_t term(int n, int m) const { return static_cast<std::size_t>(n * (n + 1) / 2 + m); }
    int m_columns, m_rows, m_degrees;
    std::vector<double> m_legendre; // normalized so that the average of their squares over the globe is 1
    std::vector<double> m_turns;    // cosine and sine
    std::vector<double> m_share;    // of the globe in each cell of a row
    std::vector<double> m_factor;   // by the number of waves
};
} // namespace impact
