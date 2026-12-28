// A star passes through the solar system: what happens to the Earth and how warm it gets, everywhere and for years.
// Docs/ORBITS.md has the sources, the checks and the limits.
#pragma once

#include "ImpactCore/Frost.h"
#include "ImpactCore/Orbits.h"

#include <atomic>
#include <cstdint>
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

class IMPACTCORE_API StarPass
{
  public:
    static constexpr double kStepDays = 5; // how closely it is noted, and for how long after the star is closest
    static constexpr double kAfterYears = 60;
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
    double lastDays() const { return kStepDays * static_cast<double>(m_moments.size() - 1); }

    // Whom it is with in the end, since when, and how it goes around that one.
    Fate fate() const { return m_moments.back().fate; }
    static double yearsBetween(const PassingStar &star); // until one like it comes this close or closer
    double leftDays() const { return m_left; } // when it leaves the Sun for good. Less than zero if it stays
    const OrbitShape &orbit() const { return m_orbit; }
    bool keepsMoon() const { return m_moon; }

    // Near the ground, the average of day and night.
    double celsius(double latitudeDeg, double longitudeDeg, double days) const;
    double usual(double latitudeDeg, double longitudeDeg, double days) const; // without the star
    double usualWorld() const { return m_usualWorld; }                        // the average of today's whole year
    double iceM(double latitudeDeg, double longitudeDeg, double days) const;  // on the sea there
    // The first day on which it is colder, or hotter, than this. Less than zero for never.
    double firstDay(double latitudeDeg, double longitudeDeg, double limit, bool colder) const;

  private:
    struct Around;
    static constexpr int kEvery = 6; // moments between two maps
    struct Map
    {
        std::vector<std::int16_t> warmth; // kelvin x 50
        std::vector<std::uint8_t> ice;    // the root of the metres, x 10
        float fades = 1;
    };
    Passage m_passage;
    const Weather *m_weather;
    std::vector<Moment> m_moments;
    std::vector<Map> m_maps;
    std::vector<std::array<float, 12>> m_usual; // of each cell and month today
    double m_usualWorld = 0.0;
    OrbitShape m_orbit;
    double m_left = -1, m_startOfYear = 0;
    bool m_moon = true;
};
} // namespace impact
