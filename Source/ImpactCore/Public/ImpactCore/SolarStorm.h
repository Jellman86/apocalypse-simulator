// Storms from the Sun: the flare that silences radios on the day side, the cloud of gas that follows, how hard it shakes the
// Earth's magnetic field, how far the northern and southern lights reach, and the pull on long power lines.
#pragma once

#include "ImpactCore/Simulation.h"

#include <string>
#include <vector>

namespace impact
{
struct SolarScenario
{
    double flareX = 15.0;    // class of the flare: 1 is X1, 0.1 is M1
    double cloudKmS = 2000;  // speed of the cloud as it leaves the Sun
    double southNt = 50.0;   // the strongest its magnetic field gets when it reaches us, pointing south. Less than zero: north
    double shield = 1.0;     // strength of the Earth's own field, against today
    int day = 80;            // of the year, when the flare is seen
    double hour = 12.0;      // UTC
};
IMPACTCORE_API std::string validate(const SolarScenario &scenario); // empty when it is valid

struct FamousSolarStorm
{
    const char *id, *name;
    int year = 0;
    SolarScenario scenario;
    double measuredNt = 0.0; // how strong the storm was, as the Dst index. 0 = not known, or it missed us
};
IMPACTCORE_API const std::vector<FamousSolarStorm> &famousSolarStorms();

// Degrees north of the magnetic equator, for a simple bar magnet at the middle of the Earth. [IGRF] for 2025
IMPACTCORE_API double magneticLatitude(double latitudeDeg, double longitudeDeg);
// How high the sun stands, as a sine. The day may have a fraction, and counts from 1 at the start of the year in UTC.
IMPACTCORE_API double sunHeight(double latitudeDeg, double longitudeDeg, double day);

inline constexpr double kDarkSunHeight = -0.1045; // the sine of six degrees below the horizon. From there on it is dark enough for the lights

struct SolarHere
{
    double magneticDeg = 0.0;
    double radioMHz = 0.0;     // up to here, radio by way of the sky is gone when the flare is at its brightest
    double radioSeconds = 0.0; // until that is back to what a small flare does
    double lightsDeg = -90.0;  // how high in the sky the lights reach at the height of the storm, if it is dark. 90 = overhead
    double lightsSeconds = 0.0; // for how long they are above the horizon and it is dark
    double seenFrom = 0.0, seenBest = 0.0, seenUntil = 0.0; // the first, the best and the last such moment. 0 = none
    double seenDeg = 0.0;      // how high they reach at the best of them
    Range voltsPerKm;          // the pull on power lines, for average ground
};

class IMPACTCORE_API SolarStorm
{
  public:
    SolarStorm() = default;
    explicit SolarStorm(const SolarScenario &scenario); // must pass validate()
    const SolarScenario &scenario() const { return m_scenario; }

    // The flare. Seconds count from its peak as it is seen on Earth.
    double fluxWm2(double seconds) const;     // of X-rays, 0.1 to 0.8 nm
    double radioSeconds() const;              // until it has died down to class M1
    double radioMHz(double latitudeDeg, double longitudeDeg, double seconds) const;

    // The cloud.
    double arrivalSeconds() const { return m_arrival; }
    double arrivalKmS() const { return m_speed; }
    double passingSeconds() const { return m_passing; }
    double endSeconds() const { return m_arrival + m_passing + 4 * 86400; } // by then it has died down

    // The storm, as the Dst index: how much weaker the field at the equator gets, nanotesla. Never above zero here.
    double strengthNt(double seconds) const;
    double strongestSeconds() const { return m_worstAt; }
    Range strongestNt() const { return m_worst; } // least, best and most. All below zero

    // The lights. Degrees of magnetic latitude, north and south alike.
    double lightsEdge(double strengthNt) const; // of the ground right below, where they are overhead
    // How high in the sky they reach, degrees. 90 where they are overhead, below 0 where they are behind the horizon.
    double lightsDeg(double latitudeDeg, double longitudeDeg, double strengthNt) const;
    bool darkEnough(double latitudeDeg, double longitudeDeg, double seconds) const;

    // Of one this strong or stronger. Zero for one too weak to count. A line through two counts, so take it as a rough guide.
    double yearsBetween() const;

    Range voltsPerKm(double latitudeDeg, double longitudeDeg) const; // at the height of the storm
    SolarHere at(double latitudeDeg, double longitudeDeg) const;
    double dayOf(double seconds) const { return m_scenario.day + m_scenario.hour / 24 + seconds / 86400; }

  private:
    SolarScenario m_scenario;
    double m_arrival = 0, m_speed = 0, m_passing = 0, m_worstAt = 0;
    Range m_worst;
    std::vector<double> m_dst; // from the arrival on, by kStormStepS
};
} // namespace impact
