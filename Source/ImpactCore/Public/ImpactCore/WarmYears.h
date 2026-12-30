// How warm it is everywhere on Earth through the years after its sunlight has changed, noted while Frost works it out.
#pragma once

#include "ImpactCore/Frost.h"

#include <array>
#include <cstdint>
#include <limits>
#include <vector>

namespace impact
{
class IMPACTCORE_API WarmYears
{
  public:
    static constexpr double kStepDays = 5; // how closely it is worth looking at

    // All days count from the start.
    virtual ~WarmYears() = default;
    double lastDays() const { return m_whole.back().days; }
    virtual double goneDays() const { return std::numeric_limits<double>::infinity(); } // when there is no Earth any more

    double world(double days) const;     // the average near the ground. Degrees Celsius
    double frozenSea(double days) const; // the share of the sea with ice on it

    // Near the ground, the average of day and night. Degrees Celsius
    double celsius(double latitudeDeg, double longitudeDeg, double days) const;
    double usual(double latitudeDeg, double longitudeDeg, double days) const; // had nothing changed
    double usualWorld() const { return m_usualWorld; }                        // the average of today's whole year
    double usualWarmest() const { return m_usualWarmest; }                    // its warmest and coldest months. The world is warmer in July
    double usualColdest() const { return m_usualColdest; }
    double iceM(double latitudeDeg, double longitudeDeg, double days) const;  // on the sea there
    // The first day on which it is colder, or hotter, than this. Less than zero for never.
    double firstDay(double latitudeDeg, double longitudeDeg, double limit, bool colder) const;

  protected:
    explicit WarmYears(const Weather &weather) : m_weather(&weather) {}
    void begin(const Frost &frost, double dayOfYear); // before the first step
    void note(const Frost &frost, double days, bool map); // at the start and then as often as is worth it, with a map now and then

  private:
    friend struct BakeCodec;
    struct Around;
    struct Whole
    {
        double days, world, frozenSea;
    };
    struct Map
    {
        double days = 0;
        std::vector<std::int16_t> warmth; // kelvin x 50
        std::vector<std::uint8_t> ice;    // the root of the metres, x 10
        float fades = 1;
    };
    const Weather *m_weather;
    std::vector<Whole> m_whole;
    std::vector<Map> m_maps;
    std::vector<std::array<float, 12>> m_usual; // of each cell and month today
    double m_usualWorld = 0.0, m_usualWarmest = 0.0, m_usualColdest = 0.0, m_startOfYear = 0;
};
} // namespace impact
