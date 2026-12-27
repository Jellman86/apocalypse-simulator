#include "ImpactCore/Splash.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace impact
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kGrowth = 0.36; // the hole opens like a crater in rock, radius ~ time^0.36
constexpr int kWaves = 240;
constexpr double kShortest = 24; // largest wavenumber, over the radius of the hole

double smooth(double x)
{
    x = std::clamp(x, 0.0, 1.0);
    return x * x * (3 - 2 * x);
}

// Without friction, in water of one depth.
double frequency(double wavenumber, double waterM) { return std::sqrt(kGravity * wavenumber * std::tanh(wavenumber * waterM)); }
} // namespace

double bessel0(double x)
{
    constexpr int perUnit = 32;
    constexpr int units = 260;
    static const std::vector<double> table = [] {
        std::vector<double> t(units * perUnit + 2);
        for (std::size_t i = 0; i < t.size(); ++i)
        {
            // J0(x) = mean of cos(x sin a). The midpoint rule converges very fast for periodic integrands.
            const double at = static_cast<double>(i) / perUnit;
            constexpr int n = 160;
            double sum = 0;
            for (int j = 0; j < n; ++j)
                sum += std::cos(at * std::sin(kPi * (j + 0.5) / n));
            t[i] = sum / n;
        }
        return t;
    }();
    if (x >= units - 1) // Hankel's expansion, to its second term
        return std::sqrt(2 / (kPi * x)) * (std::cos(x - kPi / 4) + std::sin(x - kPi / 4) / (8 * x));
    const double place = x * perUnit;
    const auto i = static_cast<std::size_t>(place);
    return table[i] + (place - static_cast<double>(i)) * (table[i + 1] - table[i]);
}

Splash::Splash(double widthM, double waterM)
{
    if (!(widthM > 0) || !(waterM > 0))
        return;
    m_radiusM = widthM / 2;
    m_waterM = waterM;
    // Like one in rock, it takes as long to open as something takes to fall that far.
    m_openingSeconds = std::sqrt(2 * widthM / (2 * std::sqrt(2.0)) / kGravity);
    // Waves a little shorter than the hole is wide travel this long to where the picture of them ends.
    m_calmSeconds = m_openingSeconds + 2 * kReach * std::sqrt(5 * m_radiusM / kGravity);

    constexpr int samples = 1600;
    const double dr = kReach * m_radiusM / samples;
    // The lip also makes the hole a little smaller, so it takes a few rounds to find.
    for (int round = 0; round < 8; ++round)
    {
        double missing = 0;
        double around = opening(kReach * m_radiusM, 1) * std::pow(kReach * m_radiusM, 2); // beyond the last sample
        for (int j = 0; j < samples; ++j)
        {
            const double r = (j + 0.5) * dr, h = opening(r, 1);
            (h < 0 ? missing : around) += std::abs(h) * r * dr;
        }
        m_lip *= missing / around;
    }

    m_step = kShortest / m_radiusM / kWaves;
    m_amplitude.assign(kWaves, 0.0);
    for (int j = 0; j < samples; ++j)
    {
        const double r = (j + 0.5) * dr;
        const double weight = opening(r, 1) * r * dr;
        for (int i = 0; i < kWaves; ++i)
            m_amplitude[static_cast<std::size_t>(i)] += weight * bessel0((i + 0.5) * m_step * r);
    }
}

// A bowl with the proportions of any fresh crater, and the water from it around it: Eqs. 25 and 47 of Collins, Melosh &
// Marcus (2005). In a shallower sea it reaches the floor.
double Splash::opening(double r, double growth) const
{
    const double width = 2 * m_radiusM * growth;
    if (r >= width / 2)
        return m_lip * std::pow(width, 4) / (112 * std::pow(r, 3));
    const double depth = width / (2 * std::sqrt(2.0)), x = 2 * r / width;
    return std::max(-m_waterM, -depth + (m_lip * width / 14 + depth) * x * x);
}

std::vector<double> Splash::profile(const std::vector<double> &distancesM, double seconds) const
{
    std::vector<double> out(distancesM.size(), 0.0);
    if (seconds <= 0 || !*this || seconds >= m_calmSeconds)
        return out;
    const double since = seconds - m_openingSeconds;
    const double growth = std::pow(std::min(1.0, seconds / m_openingSeconds), kGrowth);
    const double left = 1 - smooth(2 * since / (m_calmSeconds - m_openingSeconds) - 1);
    // The sum of waves cannot draw the sharp lip, so it takes over from the bowl while that has hardly moved.
    const double takeover = since <= 0 ? 0 : smooth(since * frequency(2.4 / m_radiusM, m_waterM) / 0.5);
    std::vector<double> wave;
    if (since > 0)
        for (std::size_t i = 0; i < m_amplitude.size(); ++i)
        {
            const double k = (static_cast<double>(i) + 0.5) * m_step;
            wave.push_back(m_amplitude[i] * std::cos(frequency(k, m_waterM) * since) * k * m_step);
        }
    for (std::size_t n = 0; n < out.size(); ++n)
    {
        const double r = std::max(0.0, distancesM[n]), edge = 1 - smooth((r / m_radiusM / kReach - 0.8) / 0.2);
        if (edge <= 0)
            continue;
        const double bowl = opening(r, growth);
        double height = bowl;
        if (takeover > 0)
        {
            double sum = 0;
            for (std::size_t i = 0; i < wave.size(); ++i)
                sum += wave[i] * bessel0((static_cast<double>(i) + 0.5) * m_step * r);
            height += (sum - bowl) * takeover;
        }
        out[n] = std::max(-m_waterM, height * edge * left);
    }
    return out;
}
} // namespace impact
