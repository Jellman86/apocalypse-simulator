// A star passes through the solar system: what happens to the Earth and how warm it gets, everywhere and for years.
// Docs/ORBITS.md has the sources, the checks and the limits.
#pragma once

#include "ImpactCore/Orbits.h"
#include "ImpactCore/WarmYears.h"

#include <atomic>
#include <string>
#include <vector>

namespace impact
{
IMPACTCORE_API std::string validate(const PassingStar &star); // empty when it is valid

struct ImaginedPass
{
    const char *id, *name, *about;
    PassingStar star;
};
IMPACTCORE_API const std::vector<ImaginedPass> &imaginedPasses();

class IMPACTCORE_API StarPass : public WarmYears
{
  public:
    static constexpr double kAfterYears = 60; // for how long after the star is closest
    // Takes about a second. `progress` goes from 0 to 1, and it gives up early when `stop` is set.
    StarPass(const PassingStar &star, const Relief &relief, const Weather &weather, std::atomic<float> *progress = nullptr, const std::atomic<bool> *stop = nullptr);

    // All days count from the start.
    struct Moment
    {
        Lamp sun, star;                      // what reaches the Earth, as shares of today's sunlight
        double sunAu = 1.0, starAu = 0.0, moonKm = 0.0; // how far away they are
        double world = 0.0, frozenSea = 0.0; // degrees Celsius, share of the sea
        double tide = 0.0;                   // the pull of the star on the sea, against the Moon today
        Fate fate = Fate::WithTheSun;
    };
    Moment at(double days) const; // in between, those of the moment before and after are mixed
    const Passage &passage() const { return m_passage; }
    double goneDays() const override { return m_passage.hit() == Orb::Earth ? WarmYears::goneDays() : m_passage.hitDays(); }

    // Whom it is with in the end, since when, and how it goes around that one.
    Fate fate() const { return m_moments.back().fate; }
    static double yearsBetween(const PassingStar &star); // until one like it comes this close or closer
    double leftDays() const { return m_left; } // when it leaves the Sun for good. Less than zero if it stays
    const OrbitShape &orbit() const { return m_orbit; }
    bool keepsMoon() const { return m_moon; }

  private:
    friend struct BakeCodec;
    explicit StarPass(const Weather &weather) : WarmYears(weather) {}
    Passage m_passage;
    std::vector<Moment> m_moments;
    OrbitShape m_orbit;
    double m_left = -1;
    bool m_moon = true;
};
} // namespace impact
