#pragma once

#include "ImpactCore/Simulation.h"

#include <vector>

namespace impact
{
// The hole that an impact opens in deep water, and the waves it leaves when it falls in. A round hole in level water is
// a sum of circular waves, each of which moves at its own speed, so any moment can be worked out without the ones before
// it: Ward & Asphaug (2000), Icarus 145, 64-78. That ignores how steep waves break, so close to the hole they come out
// too high. Sea.h follows them across the oceans. See Docs/SEA.md.
class IMPACTCORE_API Splash
{
  public:
    Splash() = default; // no hole
    Splash(double widthM, double waterM);

    explicit operator bool() const { return m_radiusM > 0; }
    double radiusM() const { return m_radiusM; } // when it is widest
    double openingSeconds() const { return m_openingSeconds; }
    double calmSeconds() const { return m_calmSeconds; } // by then the waves have left
    // How far the waves can be followed.
    double reachM() const { return kReach * m_radiusM; }
    // Height of the surface above its usual level at each distance. Never below the sea floor.
    std::vector<double> profile(const std::vector<double> &distancesM, double seconds) const;

  private:
    static constexpr double kReach = 24; // radii of the hole
    double opening(double distanceM, double growth) const;

    double m_radiusM = 0.0, m_waterM = 0.0, m_openingSeconds = 0.0, m_calmSeconds = 0.0;
    double m_lip = 1.0; // so that the water around the hole is what is missing from it
    double m_step = 0.0;
    std::vector<double> m_amplitude; // of each wavenumber
};

// Bessel function J0, from a table. Good to 0.0002 up to 259.
IMPACTCORE_API double bessel0(double x);
} // namespace impact
