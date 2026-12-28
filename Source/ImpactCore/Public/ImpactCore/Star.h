// Exploding stars: how much radiation reaches the Earth, how much of the ozone layer it destroys, and how fast skin burns in
// the sun afterwards. Docs/STARS.md has the sources, the checks and the limits.
#pragma once

#include "ImpactCore/Simulation.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace impact
{
inline constexpr double kLightYearM = 9.4607e15;
inline constexpr double kYearS = 365.25 * 86400, kMonthS = kYearS / 12;

enum class StarKind
{
    Burst,           // a gamma-ray burst that points at us
    Supernova,       // a massive star that explodes, of the commonest kind
    BrightSupernova, // one that runs into gas around it and shines in X-rays
    Flare,           // of a neutron star with a very strong magnetic field
};
IMPACTCORE_API const char *toString(StarKind kind);

struct StarScenario
{
    StarKind kind = StarKind::Burst;
    double distanceLy = 0.0;
    double raysJ = 0.0;   // gamma rays or X-rays, as if they went out evenly all around
    double seconds = 0.0; // that they last
    int day = 80;         // of the year, when they arrive
};
IMPACTCORE_API StarScenario typicalStar(StarKind kind);
IMPACTCORE_API std::string validate(const StarScenario &scenario); // empty when it is valid
// The nearest and furthest that make sense for each kind, light years.
struct Reach
{
    double nearLy = 0.0, farLy = 0.0;
};
IMPACTCORE_API Reach reachOf(StarKind kind);

// Real ones, and some that are talked about. A year of 0 means that it has not happened.
struct FamousStar
{
    const char *id, *name;
    int year = 0;
    double latitudeDeg = 0.0, longitudeDeg = 0.0; // where it stood overhead
    StarScenario scenario;
};
IMPACTCORE_API const std::vector<FamousStar> &famousStars();

// How much of the ozone goes, by latitude and month, for a burst of 100 kJ/m2. From Content/Data/Ozone.bin. [T05] Fig. 6
class IMPACTCORE_API Ozone
{
  public:
    static std::optional<Ozone> read(const void *data, std::size_t bytes); // nothing if the data is damaged
    static std::optional<Ozone> load(const std::string &path);
    // Share lost, 0 to 1. The first latitude is where the star stands overhead, the season runs from 0 to 4 beginning on
    // 20 March, and the months are counted from the burst.
    double lost(double underDeg, double season, double latitudeDeg, double months) const;

  private:
    std::vector<std::uint8_t> m_half; // half percents, by latitude of the burst, season, latitude and month
};

// The ozone layer as it usually is, in Dobson units (hundredths of a millimetre). [VH]
IMPACTCORE_API double usualOzone(double latitudeDeg, double longitudeDeg, double day);
// The sine of how high the sun stands at noon. Negative when it stays down.
IMPACTCORE_API double noonSun(double latitudeDeg, double day);
// The UV index at noon under a clear sky at sea level. [M07]
IMPACTCORE_API double uvIndex(double sineOfSun, double ozone);
// Until fair skin that never sees the sun turns red, seconds. Infinite without sun.
IMPACTCORE_API double burnSeconds(double uvIndex);

struct Sunburn
{
    double seconds = 0.0; // after the rays arrive
    double lost = 0.0;    // share of the ozone
    double usualIndex = 0.0, index = 0.0; // at noon on that day, without the star and with it
};
struct StarHere
{
    double height = 0.0;    // of the star when its rays arrive, as a sine. Negative: it is below the horizon
    double raysJm2 = 0.0;   // on each level square metre at the top of the air
    Range flashJm2;         // ultraviolet light from the air above, as it stops the rays
    Sunburn worst;          // the day with the strongest sun
    double mostLost = 0.0, mostLostSeconds = 0.0;
    double daysOver = 0.0;  // with a UV index of more than 11, "extreme", in the first ten years
    double usualDaysOver = 0.0;
};

class IMPACTCORE_API Star
{
  public:
    Star() = default;
    // Where on Earth it stands overhead when its rays arrive. The scenario must pass validate().
    Star(const StarScenario &scenario, double latitudeDeg, double longitudeDeg, const Ozone *ozone);
    const StarScenario &scenario() const { return m_scenario; }
    double latitudeDeg() const { return m_latitude; }
    double longitudeDeg() const { return m_longitude; }
    double raysJm2() const { return m_rays; } // where it is overhead
    double lost(double latitudeDeg, double seconds) const; // share of the ozone there
    double lostAtWorst(double latitudeDeg) const;
    double worldLost(double seconds) const;
    double worstOfWorld() const { return m_worstOfWorld; }
    double worstAnywhere() const { return m_worstAnywhere; }
    double recoveredSeconds() const { return m_recovered; } // until the world has all but a hundredth of it back
    Sunburn sun(double latitudeDeg, double longitudeDeg, double seconds) const;
    StarHere at(double latitudeDeg, double longitudeDeg) const;
    double worstIndex(double latitudeDeg, double longitudeDeg) const; // the UV index of the worst day in the first ten years
    double heightOf(double latitudeDeg, double longitudeDeg) const;   // of the star when its rays arrive, as a sine
    bool everRises(double latitudeDeg) const;                         // above the horizon there, as the Earth turns
    // At its brightest, and how many full moons that is. Nothing for those whose light nobody can foretell.
    std::optional<double> magnitude() const;
    std::optional<double> fullMoons() const;
    double yearsBetween() const; // one this near or nearer, on average. 0 = nobody can say

  private:
    StarScenario m_scenario;
    double m_latitude = 0, m_longitude = 0, m_rays = 0;
    double m_power = 0; // of what is left of the ozone at 100 kJ/m2
    double m_worstOfWorld = 0, m_worstAnywhere = 0, m_recovered = 0;
    std::vector<float> m_lost; // by latitude and month
};
} // namespace impact
