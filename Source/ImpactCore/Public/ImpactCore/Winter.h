// After a nuclear war: the smoke of burning cities, and the cold and dark years under it. Docs/WINTER.md has the sources, the
// checks, and those who doubt all of it.
#pragma once

#include "ImpactCore/Ash.h"
#include "ImpactCore/Climate.h"
#include "ImpactCore/People.h"
#include "ImpactCore/Strike.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace impact
{
// Millions of tonnes of soot, by the people who live where it burns. Best is the sum of [T07], and the range that of the fuel
// for each person. It counts what is left after the rain that the fires make, and takes all of that to rise high.
struct Soot
{
    Range mt;
    double burntM2 = 0.0; // circles that overlap count once
    double people = 0.0;  // who live there
};
// How far a city burns: as far as the heat was at the edge of the burnt ground in Hiroshima.
IMPACTCORE_API double burntRadiusM(const Nuclear &bomb);
IMPACTCORE_API Soot sootOf(const Strike &strike, const People &people);

// What a large climate model finds for six amounts of soot, as averages over all farmland and over the sea, month by month.
// From Content/Data/Smoke.bin. [X22] Fig. 1
class IMPACTCORE_API SmokeRuns
{
  public:
    static std::optional<SmokeRuns> read(const void *data, std::size_t bytes); // nothing if the data is damaged
    static std::optional<SmokeRuns> load(const std::string &path);

    enum Line
    {
        FarmDegrees, // changes, less than zero for colder and darker
        SeaDegrees,
        FarmLight, // W/m2
        SeaLight,
        kLines,
    };
    static constexpr double kMostMt = 150; // more than this was not run
    static constexpr int kMonths = 180;    // from January of the year of the war
    static constexpr double kWarDay = 135; // of that year, 15 May. All of the runs begin there
    // Months count from January. Straight lines between the runs, and no soot changes nothing.
    double at(Line line, double sootMt, double month) const;
    // The usual sunlight on farmland or at sea, W/m2.
    double usualLight(bool sea) const
    {
        return m_usual[sea];
    }

  private:
    std::vector<float> m_soot, m_values; // by line, amount and month
    std::array<double, 2> m_usual{};
};

class IMPACTCORE_API Winter
{
  public:
    static constexpr double kYears = 14.5;
    // The share of land in each cell is that of Climate::landOf, and the people in each stand for its farmland.
    Winter(const SmokeRuns &runs, double sootMt, const std::vector<float> &land, const std::vector<float> &people);
    static std::vector<float> peopleOf(const People &people); // by cell of the climate map. Takes a second

    double sootMt() const { return m_soot; }
    bool beyond() const { return m_soot > SmokeRuns::kMostMt; } // then it is worked out for the most that was run
    // How much colder it is than usual, degrees. Less than zero where it is warmer.
    double colder(double latitudeDeg, double longitudeDeg, double seconds) const;
    double coldest(double latitudeDeg, double longitudeDeg) const; // of all months
    double colderWorld(double seconds) const;
    double colderFarms(double seconds) const;
    double colderSea(double seconds) const;
    // Of the twelve months from next January: how many are warm enough for crops, above 5 degrees on average, and how many
    // usually are.
    struct Growing
    {
        int months = 0, usual = 0;
        // The averages of the warmest and the coldest of those twelve, and what they usually are. Degrees Celsius
        double warmest = -1e9, coldest = 1e9, usualWarmest = -1e9, usualColdest = 1e9;
        void add(double celsius, double usualCelsius)
        {
            warmest = std::max(warmest, celsius), coldest = std::min(coldest, celsius);
            usualWarmest = std::max(usualWarmest, usualCelsius), usualColdest = std::min(usualColdest, usualCelsius);
        }
    };
    Growing growing(const Weather &weather, double latitudeDeg, double longitudeDeg) const;
    double coldestWorld() const { return m_coldest; }
    double coldestSeconds() const { return m_when; }
    // The share of the sunlight that no longer gets through, 0 to 1.
    double darker(double seconds) const;
    // The share of all people alive for whom there is no food at the end of the second year, if countries stop trading and
    // the rest eat no more than they need. [X22] Table 1
    double hungry() const;

  private:
    double m_soot = 0.0, m_coldest = 0.0, m_when = 0.0;
    std::vector<float> m_change; // by month and cell
    std::vector<float> m_worst;  // of all months, by cell
    static double over(const float *cells, double latitudeDeg, double longitudeDeg); // smoothly between their middles
    std::vector<double> m_world, m_farms, m_sea, m_dark;
};
} // namespace impact
