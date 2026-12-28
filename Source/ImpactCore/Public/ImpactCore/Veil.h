// What an asteroid leaves hanging in the air for years: soot from the fires, sulphuric acid and fine rock. How it clumps together
// and sinks, and how much sunlight still gets through. One column of air stands for the whole world. Docs/DARK.md has the sources,
// the checks and the limits.
#pragma once

#include "ImpactCore/Relief.h"
#include "ImpactCore/Simulation.h"
#include "ImpactCore/WarmYears.h"
#include "ImpactCore/Work.h"

#include <vector>

namespace impact
{
struct VeilLoad // what gets above the weather. kg
{
    double soot = 0.0;    // small enough to stay there
    double sulphur = 0.0; // as sulphur dioxide, which turns into acid little by little
    double rock = 0.0;    // splinters of less than a thousandth of a millimetre
    double vapour = 0.0;  // rock vapour that has condensed to far smaller grains
};

// Nobody knows how much of it there is within a factor of ten. Best is the middle of the least and the most, by factors.
struct VeilLoads
{
    VeilLoad least, best, most;
    double burntM2 = 0.0; // land on which everything catches fire
};
// With the sky worked out first, if the asteroid is large enough for it: see Simulation::use().
IMPACTCORE_API VeilLoads veilOf(const Simulation &impact, const Relief &relief, double latitudeDeg, double longitudeDeg);

class IMPACTCORE_API Veil
{
  public:
    static constexpr double kStepDays = 2;
    // `work` counts from 0 to 1.
    Veil(const VeilLoad &load, double years, Work *work = nullptr);

    // The share of the usual sunlight that gets to the ground, on average over the day side of the Earth.
    double light(double days) const { return at(m_light, days); }
    Shade shade(double days) const { return {light(days), at(m_gives, days), at(m_keeps, days)}; }
    double sootKg(double days) const { return at(m_soot, days); }
    double restKg(double days) const { return at(m_rest, days); } // acid with its water, and dust

  private:
    static double at(const std::vector<float> &line, double days);
    std::vector<float> m_light, m_gives, m_keeps, m_soot, m_rest; // step by step, from the first moment
};

// The temperature everywhere on Earth under it.
class IMPACTCORE_API DarkYears : public WarmYears
{
  public:
    static constexpr double kYears = 25;
    // It starts on this day of the year. `work` counts from 0 to 1.
    DarkYears(const VeilLoad &load, const Relief &relief, const Weather &weather, double dayOfYear, Work *work = nullptr);

    double light(double days) const { return m_veil.light(days); }
    const Veil &veil() const { return m_veil; }
    double coldest() const { return m_coldest; }         // how much colder than usual the world is at its worst, averaged over a year
    double coldestDays() const { return m_coldestDays; } // the middle of that year
    double darkDays() const;                             // for so long there is too little light for plants to live on. 1% of the usual

  private:
    Veil m_veil;
    double m_coldest = 0.0, m_coldestDays = 0.0;
};
} // namespace impact
