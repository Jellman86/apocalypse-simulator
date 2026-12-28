// A volcanic eruption: how high the ash rises, the haze that spreads around the world, and how much colder it gets.
// Docs/VOLCANOES.md has the sources, the checks and the limits.
#pragma once

#include "ImpactCore/Climate.h"
#include "ImpactCore/Simulation.h"

#include <array>
#include <string>
#include <vector>

namespace impact
{
struct VolcanoScenario
{
    double magmaKm3 = 0.0;   // in all, as solid rock without bubbles
    double hours = 0.0;      // that it goes on
    double sulphurMt = 0.0;  // sulphur dioxide that gets into the stratosphere, millions of tonnes
    int month = 0;           // that it begins in, from 0
    double ashShare = 0.5;   // of the magma that rises as ash. The rest runs over the ground as glowing flows
};
IMPACTCORE_API std::string validate(const VolcanoScenario &scenario); // empty when it is valid
IMPACTCORE_API double usualSulphurMt(double magmaKm3);

// Real ones. The years before our era are negative.
struct FamousEruption
{
    const char *id, *name, *about;
    int year = 0; // 0 when it has not happened
    double latitudeDeg = 0.0, longitudeDeg = 0.0;
    VolcanoScenario scenario;
};
IMPACTCORE_API const std::vector<FamousEruption> &famousEruptions();

// Sulphur dioxide turns into droplets of acid that drift from the tropics towards the poles and rain out. [EVA]
class IMPACTCORE_API Haze
{
  public:
    static constexpr double kStepDays = 5;
    Haze(double sulphurMt, double latitudeDeg, int month, double years);
    int steps() const
    {
        return static_cast<int>(m_boxes.size());
    }
    // Millions of tonnes of sulphur in droplets, over the whole world.
    double sulphurAt(int step) const;
    // The same per area, as a multiple of the average that this amount would have if it were spread evenly.
    double shareAt(int step, double latitudeDeg) const;

  private:
    std::vector<std::array<double, 3>> m_boxes; // tropics, north, south
};

class IMPACTCORE_API Eruption
{
  public:
    static constexpr double kYears = 15;
    Eruption(const VolcanoScenario &scenario, double latitudeDeg, const std::vector<float> &land);

    const VolcanoScenario &scenario() const { return m_scenario; }
    double ashKg() const;
    // One this big or bigger, on average, somewhere on Earth. 0 = more often than anyone could count. Nobody can say for
    // eruptions of more rock than kCountedKm3, only that they are rarer.
    static constexpr double kCountedKm3 = 400;
    double yearsBetween() const;
    double kgPerSecond() const;
    double columnM() const; // the top of the ash
    // The ground that the glowing flows bury, and how far the longest gets. By 41 real ones, which scatter by three times
    // for the area and by six tenths for the reach. Zero if there are none. [FD]
    Range flowsM2() const;
    Range flowsReachM() const;

    // Heat from the sun that is lost at the worst time, as an average of the whole world. W/m2
    const Range &darkening() const { return m_dark; }
    // How much colder it is than usual, degrees. The range spans two families of climate models that disagree about how
    // large the droplets grow.
    Range colder(double latitudeDeg, double longitudeDeg, double seconds) const;
    Range colderWorld(double seconds) const;
    Range coldestWorld() const { return m_coldest; }
    double coldestSeconds() const { return m_when; }
    double overLand(double seconds) const;
    // How deep the haze of droplets is optically, seen from above. A depth of 1 costs 20 W/m2: IPCC (2021), Working Group I,
    // Sect. 7.3.4.6, where single studies have 17 to 25.
    double hazeDepth(double latitudeDeg, double seconds) const;

  private:
    VolcanoScenario m_scenario;
    Range m_dark, m_coldest;
    double m_when = 0, m_thickest = 0;
    Haze m_haze;
    // For a darkening of 1 W/m2 at its worst: the model is linear, so the rest is a matter of size.
    std::vector<float> m_change; // by month and cell
    std::vector<double> m_world, m_landMean;
    double unit(const std::vector<double> &series, double seconds) const;
};
} // namespace impact
