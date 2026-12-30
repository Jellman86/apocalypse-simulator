// A star, a dark planet or a black hole passes through the solar system, and everything pulls on everything else.
// Newton's gravity and nothing more. Docs/ORBITS.md has the sources, the checks and the limits.
#pragma once

#include "ImpactCore/Simulation.h"

#include <array>
#include <vector>

namespace impact
{
struct Space
{
    double x = 0.0, y = 0.0, z = 0.0; // of the ecliptic of the year 2000: x to the point of spring, z to the north. au, or au a day
};
inline Space operator+(const Space &a, const Space &b)
{
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline Space operator-(const Space &a, const Space &b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline Space operator*(const Space &a, double by)
{
    return {a.x * by, a.y * by, a.z * by};
}
inline double dot(const Space &a, const Space &b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
IMPACTCORE_API double length(const Space &a);

inline constexpr double kAuM = 149597870700.0, kDayS = 86400.0;
inline constexpr double kSunPull = 1.32712440041279419e20 * kDayS * kDayS / (kAuM * kAuM * kAuM); // G times the mass of the Sun (DE440). au3 a day2

enum class Orb
{
    Sun,
    Mercury,
    Venus,
    Earth,
    Mars,
    Jupiter,
    Saturn,
    Uranus,
    Neptune,
    Moon,
    Visitor
};
inline constexpr int kOrbs = 11;

struct OrbFacts
{
    const char *name;
    double massSuns, radiusKm;
};
IMPACTCORE_API const OrbFacts &factsOf(Orb world);

struct Bodies
{
    std::array<Space, kOrbs> at, moves;
    std::array<double, kOrbs> pull{}; // G times mass, zero for one that is not there
};

// Where the planets and the Moon are, in days since noon on 1 January 2000. The middle of all mass is at rest at the origin.
IMPACTCORE_API Bodies solarSystem(double day);

struct PassingStar
{
    double massSuns = 1.0;
    double speedKmS = 30.0;  // far from the Sun
    double closestAu = 1.0;  // to the Sun, after the Sun has bent its path
    double fromLongitudeDeg = 0.0, fromLatitudeDeg = 0.0; // the direction it comes from, in the ecliptic
    double turnDeg = 0.0;    // on which side of the Sun it passes: 0 = towards the north, 90 = ahead in longitude
    double day = 18262.0;    // when it is closest, in days since noon on 1 January 2000
    bool shines = true;
};

// A grown star of this mass: how bright and how large it is, and how hot on its surface. No light below 0.08 suns, where no star can burn.
struct StarFacts
{
    double light = 1.0, radiusSuns = 1.0, kelvin = 5772.0; // light as a share of the Sun's
};
IMPACTCORE_API StarFacts starOf(const PassingStar &star);

// How the orbit of one body around another looks. Closed when `oval` is under 1.
struct OrbitShape
{
    double halfAxisAu = 0.0, oval = 0.0, closestAu = 0.0, farthestAu = 0.0, years = 0.0;
    bool closed = false;
};
IMPACTCORE_API OrbitShape orbitOf(const Bodies &bodies, Orb world, Orb around);

// Moves everything by one step of its own choice, at most `most` days, and returns how long it was. The error of a step stays under
// `error` as a share of the distances and speeds.
class IMPACTCORE_API Gravity
{
  public:
    explicit Gravity(double error = 1e-11)
        : m_error(error)
    {
    }
    double step(Bodies &bodies, double most);

  private:
    double m_error, m_next = 0.5;
};
IMPACTCORE_API double energy(const Bodies &bodies);

// What reaches the Earth from the Sun or from the visitor, as a share of the sunlight at 1 au, and how far north of the equator it stands.
struct Lamp
{
    double share = 1.0;
    double northDeg = 0.0;
};
IMPACTCORE_API Lamp lampOf(const Bodies &bodies, Orb world, double light);
// How bright that looks, in magnitudes: the Sun is -26.7, a full Moon -12.7, the brightest star -1.5.
IMPACTCORE_API double magnitudeOf(double share);
// How strongly something pulls at the seas of the Earth, against the Moon as it is now.
IMPACTCORE_API double tideOf(const Bodies &bodies, Orb world);

enum class Fate
{
    WithTheSun,
    WithTheStar,
    Alone,
    Burnt // it fell into the Sun, the visitor or a planet
};

// The whole passage. Works on as far as it is asked to.
class IMPACTCORE_API Passage
{
  public:
    explicit Passage(const PassingStar &star);
    // Works out everything up to this many days after the start.
    void reach(double days);
    double reached() const
    {
        return m_days.back();
    }
    // Everything at one moment, in days after the start, which must have been reached.
    Bodies at(double days) const;
    // The first moment, how long until the star is closest, and until it is as far away again.
    double startDay() const
    {
        return m_startDay;
    }
    double closestDays() const
    {
        return m_closest;
    }
    double overDays() const
    {
        return 2 * m_closest;
    }
    // Which one the Earth hit, and when. Orb::Earth for none.
    Orb hit() const
    {
        return m_hit;
    }
    double hitDays() const
    {
        return m_hitDays;
    }
    // With whom the Earth is at a moment.
    Fate fate(double days) const;
    const PassingStar &star() const
    {
        return m_star;
    }

  private:
    friend struct BakeCodec;
    friend class StarPass;
    Passage() = default;
    struct Moment
    {
        std::array<Space, kOrbs> at, moves;
    };
    PassingStar m_star;
    double m_startDay = 0.0, m_closest = 0.0;
    std::array<double, kOrbs> m_pull{};
    std::vector<double> m_days;
    std::vector<Moment> m_moments;
    Gravity m_gravity;
    Orb m_hit = Orb::Earth;
    double m_hitDays = 0.0;
};

// The same star from every direction and at every time of the year: in how many of the cases does what happen to the Earth?
struct PassageOdds
{
    int cases = 0;
    double away = 0.0, taken = 0.0, burnt = 0.0; // alone, with the star, fell into something
    double oval = 0.0;                           // the middle one of those that stay with the Sun
};
IMPACTCORE_API PassageOdds oddsOf(const PassingStar &star, int cases, unsigned seed = 1);
} // namespace impact
