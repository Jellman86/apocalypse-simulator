// Looking up what one weapon does at many places. For Layers.cpp and Lots.cpp.
#pragma once

#include "ImpactCore/Simulation.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace impact
{
inline constexpr double kLayerPi = 3.14159265358979323846, kLayerRad = kLayerPi / 180, kLayerFarM = kLayerPi * kEarthRadiusM;

struct Direction
{
    double x, y, z;
};
inline Direction outward(double latitudeDeg, double longitudeDeg)
{
    const double lat = latitudeDeg * kLayerRad, lon = longitudeDeg * kLayerRad;
    return {std::cos(lat) * std::cos(lon), std::cos(lat) * std::sin(lon), std::sin(lat)};
}
inline double dot(const Direction &a, const Direction &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// Something about one weapon by distance, quick to look up from the square of the straight line through the Earth. The
// table goes by the bits of that number, which grow almost as its logarithm.
class ByDistance
{
  public:
    static constexpr int kShift = 18; // 32 entries for every doubling
    ByDistance(double least, const std::function<double(double distanceM)> &of)
    {
        for (int k = 0; k < kCount; ++k)
        {
            m_values.push_back(static_cast<float>(of(along(square(k)))));
            if (m_values.back() >= least)
                m_reachM = along(square(std::min(k + 1, kCount - 1)));
        }
    }
    // Nothing worth counting beyond this.
    double reachM() const { return m_reachM; }
    void cut(double metres) { m_reachM = metres; }
    float at(float chord2) const
    {
        const std::uint32_t bits = std::bit_cast<std::uint32_t>(std::max(chord2, kFirst)) - std::bit_cast<std::uint32_t>(kFirst);
        const std::size_t k = std::min<std::size_t>(bits >> kShift, kCount - 2);
        const float share = static_cast<float>(bits & ((1U << kShift) - 1)) / static_cast<float>(1U << kShift);
        return m_values[k] + share * (m_values[k + 1] - m_values[k]);
    }

  private:
    static constexpr float kFirst = 256.0F; // 16 m
    static constexpr int kCount = 40 << (23 - kShift);
    static float square(int k) { return std::bit_cast<float>(std::bit_cast<std::uint32_t>(kFirst) + (static_cast<std::uint32_t>(k) << kShift)); }
    static double along(float chord2) { return 2 * kEarthRadiusM * std::asin(std::min(1.0, std::sqrt(static_cast<double>(chord2)) / (2 * kEarthRadiusM))); }
    std::vector<float> m_values;
    double m_reachM = 0;
};
} // namespace impact
