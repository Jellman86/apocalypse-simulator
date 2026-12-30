// What an asteroid leaves hanging in the air for years: soot from the fires, sulphuric acid and fine rock. How it clumps together
// and sinks, and how much sunlight still gets through. One column of air stands for the whole world. Docs/DARK.md has the sources,
// the checks and the limits.
#pragma once

#include "ImpactCore/Comet.h"
#include "ImpactCore/Relief.h"
#include "ImpactCore/Simulation.h"
#include "ImpactCore/WarmYears.h"
#include "ImpactCore/Winter.h"
#include "ImpactCore/Work.h"

#include <functional>
#include <memory>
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
// From all pieces of a comet together. Land burns down once, however many of them set fire to it.
IMPACTCORE_API VeilLoads veilOf(const Comet &comet, const Relief &relief);

class IMPACTCORE_API Veil
{
  public:
    static constexpr double kStepDays = 2;
    // `work` counts from 0 to 1, or to the share that this has of a longer job.
    Veil(const VeilLoad &load, double years, Work *work = nullptr, double ofAll = 1);

    // The share of the usual sunlight that gets to the ground, on average over the day side of the Earth.
    double light(double days) const { return at(m_light, days); }
    Shade shade(double days) const { return {light(days), at(m_gives, days), at(m_keeps, days)}; }
    double sootKg(double days) const { return at(m_soot, days); }
    double restKg(double days) const { return at(m_rest, days); } // acid with its water, and dust

    static double at(const std::vector<float> &line, double days);

  private:
    friend struct BakeCodec;
    friend class DarkYears;
    Veil() = default;
    std::vector<float> m_light, m_gives, m_keeps, m_soot, m_rest; // step by step, from the first moment
};

// The temperature everywhere on Earth under it.
class IMPACTCORE_API DarkYears : public WarmYears
{
  public:
    static constexpr double kYears = 25;
    static constexpr double kTooDark = 0.01; // the share of the usual light below which hardly any plant can live. [T16]
    // It starts on this day of the year. `work` counts from 0 to 1.
    DarkYears(const VeilLoad &load, const Relief &relief, const Weather &weather, double dayOfYear, Work *work = nullptr);

    double light(double days) const { return m_veil.light(days); }
    const Veil &veil() const { return m_veil; }
    // How much colder than usual at this time of the year. Degrees, less than zero where it is warmer
    double colder(double latitudeDeg, double longitudeDeg, double days) const { return usual(latitudeDeg, longitudeDeg, days) - celsius(latitudeDeg, longitudeDeg, days); }
    double colderWorld(double days) const;
    double coldest(double latitudeDeg, double longitudeDeg) const; // of all months
    double coldestWorld() const { return m_coldest; }              // of all years, each on average
    double coldestDays() const { return m_coldestDays; }           // the middle of that year
    double darkDays() const;                                       // for so long it is too dark for plants
    // Of the first twelve months: how many are warm and light enough for crops, above 5 degrees on average, and how many usually are.
    Winter::Growing growing(double latitudeDeg, double longitudeDeg, int year = 0) const;
    int worstYear(double latitudeDeg, double longitudeDeg) const; // the one with the fewest such months, from 0. The first of them

  private:
    friend struct BakeCodec;
    explicit DarkYears(const Weather &weather) : WarmYears(weather) {}
    Veil m_veil;
    double m_coldest = 0.0, m_coldestDays = 0.0;
    std::vector<float> m_colder; // the world, every kStepDays
};

// The same years for the least, the best and the most that could be up there.
struct DarkSpread
{
    VeilLoads loads;
    std::shared_ptr<const DarkYears> least, best, most; // null when next to nothing gets up there
    IMPACTCORE_API Range over(const std::function<double(const DarkYears &)> &of) const; // more does not always mean colder, so by size
    bool matters() const { return most && most->coldestWorld() >= 0.1; }
};
// Whether the energy could turn more sea water into steam than there is air. None of this holds then: it asks how much a dimmer Sun cools
// the air of today.
IMPACTCORE_API bool steamsUp(double energyJ);
// Whether it is enough to boil away all the water there is, so that there is no sea left for waves to cross.
IMPACTCORE_API bool seaBoilsAway(double energyJ);
// `work` counts from 0 to 1. Nothing at all where it steams up.
IMPACTCORE_API DarkSpread darkYearsOf(const Simulation &impact, const Relief &relief, const Weather &weather, double latitudeDeg, double longitudeDeg, Work *work = nullptr);
// The same for all pieces of a comet, which come within days of each other, a moment to an average over months. Better after workOutSky().
IMPACTCORE_API DarkSpread darkYearsOf(const Comet &comet, const Relief &relief, const Weather &weather, Work *work = nullptr);
} // namespace impact
