// An Earth that turns more and more slowly, until it stands still: where the sea goes, and the air with it.
// Docs/STILL.md has the equations, their sources, the checks and what is left out.
#pragma once

#include "ImpactCore/Relief.h"
#include "ImpactCore/Simulation.h"
#include "ImpactCore/Work.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace impact
{
class People;

// How the Earth slows down: as evenly as if somebody kept the same brake on all the time, or all at once.
struct Slowing
{
    double turning = 0;  // the share of today's speed that is left in the end
    double years = 10;   // until then
    bool sudden = false; // it takes no time, and the sea and the air run on: SuddenStop.h
    IMPACTCORE_API double at(double seconds) const;             // how fast it turns then, as a share of today's speed
    IMPACTCORE_API double secondsAt(double turningThen) const; // when it turns like that. Less than zero for never
    IMPACTCORE_API double turned(double seconds) const;         // how many times it has gone round by then
};
IMPACTCORE_API std::string validate(const Slowing &slowing); // empty when it is valid
struct ImaginedStop
{
    const char *id, *name, *about;
    Slowing slowing;
};
IMPACTCORE_API const std::vector<ImaginedStop> &imaginedStops();

class IMPACTCORE_API StillEarth
{
  public:
    static constexpr double spinFactor = 1 + 0.29525 - 0.6078; // 1 + k - h, IERS Conventions 2010
    struct Rock // how the solid Earth gives way. Anything but the usual one is for the tests.
    {
        double spin = spinFactor; // share of the change in level that is left over. 1 is a rigid Earth
        bool pulls = true;        // whether the moved water attracts more water
        bool rigid = false;       // whether the ground stays where it is under the moved water
    };
    // Takes about a second of processor time. Nothing if it was told to stop.
    static std::shared_ptr<const StillEarth> make(const Relief &relief, Work *work = nullptr);
    static std::shared_ptr<const StillEarth> make(const Relief &relief, Work *work, const Rock &rock);

    // How fast it turns, as a share of today's speed: 1 now, and 0 when it stands still. For a day from noon to noon of so many
    // hours. From a year up there is no such day, because the way round the Sun adds one, and it gives 0.
    static double turning(double dayHours);
    // The other way round. Below zero the Sun rises in the west: when the Earth stands still, once a year.
    static double dayHours(double turning);

    // How far the sea stands above its level of today, seen from the ground, also where there is no sea.
    double seaRiseM(double latitudeDeg, double longitudeDeg, double turning) const;

    struct Spot
    {
        double groundM = 0;    // above the sea of today
        double aboveSeaM = 0;  // above the new one, and negative under water
        bool water = false;    // sea there now
        double airKPa = 0;     // at the ground, or at the sea above it
        double heavier = 0;    // how much more a body weighs than today, as a share
    };
    // A town by the sea can lie in a cell of 18 km that is mostly water. With `lived` it stands on low land all the same.
    Spot at(double latitudeDeg, double longitudeDeg, double turning, bool lived = false) const;

    // How fast the Earth still turns when the sea comes to a place on land, or leaves the sea floor there. Nothing if neither happens.
    std::optional<double> changesAt(double latitudeDeg, double longitudeDeg, bool lived = false) const;

    struct Whole
    {
        double landShare = 0;     // of the surface
        double floodedKm2 = 0, driedKm2 = 0;
        double highestRiseM = 0, deepestFallM = 0;
        double airAtSeaKPa = 0;   // the same all over the new sea
    };
    Whole world(double turning) const;
    // People who live now where the sea will be, and those whose air gets thinner than in the highest town there is.
    struct Lives
    {
        double drowned = 0, noAir = 0;
    };
    Lives lives(const People &people, double turning) const;
    // The same for many speeds in one pass over the people. Empty if told to stop.
    std::vector<Lives> lives(const People &people, const std::vector<double> &turnings, Work *work = nullptr) const;

    // Cells of the relief, for drawing. When the sea comes or goes: 1 less the square of how fast the Earth turns then, or 2 for never.
    int columns() const { return m_columns; }
    int rows() const { return m_rows; }
    float changes(int column, int row) const { return m_changes[index(column, row)]; }

    // The coefficients that say how the solid Earth gives way, for the tests.
    static double loadFactor(int degree); // 1 + k' - h'
    static constexpr double highestTownKPa = 54.0; // La Rinconada in Peru, 5,100 m up

  private:
    friend struct BakeCodec;
    StillEarth() = default;
    double riseOn(const std::vector<float> &grid, double latitudeDeg, double longitudeDeg) const;
    double riseAt(double latitudeDeg, double longitudeDeg, double lost) const;
    double airAt(double lost) const;
    std::size_t index(int column, int row) const { return static_cast<std::size_t>(row) * static_cast<std::size_t>(m_columns) + static_cast<std::size_t>(column); }
    void flood();
    float changesIn(std::size_t cell, double latitudeDeg, double longitudeDeg, bool lived) const;
    static constexpr double kShoreM = 5; // how high a town stands in a cell that is mostly sea

    static constexpr int kSteps = 8;
    static constexpr int kWide = 360;
    static constexpr int kHigh = 180;
    int m_columns = 0, m_rows = 0;
    std::vector<Place> m_ground;
    std::vector<float> m_rise[kSteps + 1]; // on a grid of one degree
    std::vector<float> m_changes;          // for each cell of the relief
    double m_air[kSteps + 1] = {};         // at sea level
};
} // namespace impact
