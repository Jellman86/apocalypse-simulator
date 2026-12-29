// Where the ash of a volcano comes down: carried up in a column, pushed out in all directions by its own weight as a flat
// cloud, blown along by the winds and sinking all the while. Docs/VOLCANOES.md has the sources, the checks and the limits.
#pragma once

#include "ImpactCore/Volcano.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace impact
{
// The usual weather of each month. From Content/Data/Weather.bin.
class IMPACTCORE_API Weather
{
  public:
    static std::optional<Weather> read(const void *data, std::size_t bytes); // nothing if the data is damaged
    static std::optional<Weather> load(const std::string &path);

    struct Wind
    {
        double east = 0.0, north = 0.0; // m/s
    };
    // `month` is from 0, and its middle is at 0.5.
    Wind wind(double month, double latitudeDeg, double longitudeDeg, double heightM) const;
    Wind scatter(double month, double latitudeDeg, double heightM) const; // how far single days are from that, as a root mean square
    double lastsHours() const { return m_hours; }                         // how long they stay so
    double celsius(double month, double latitudeDeg, double longitudeDeg) const; // of the air near the ground

  private:
    int m_levels = 0;
    double m_hours = 0.0;
    std::vector<double> m_heights;
    std::vector<std::int16_t> m_warmth;
    std::vector<std::int8_t> m_east, m_north, m_eastScatter, m_northScatter;
};

// How fast a grain falls. `shape` is the thickness of the grain against its length, 1 for a ball. [WH]
IMPACTCORE_API double fallSpeed(double diameterM, double densityKgM3, double shape, double heightM);

// The flat cloud at the top of the column.
struct IMPACTCORE_API Umbrella
{
    double m3PerSecond = 0.0; // of air and ash that arrive in it
    double seconds = 0.0;     // that the eruption goes on
    double turning = 0.0;     // of the Earth under it, 1/s, which stops it in the end
    double heightM = 0.0;     // of its middle
    Umbrella(const Eruption &eruption, double latitudeDeg);
    double volumeM3(double at) const;
    double radiusM(double at) const;
    double thicknessM(double at) const;
};

// The share of daylight that gets through a cloud of ash this deep optically. It bounces about between the grains, gets as deep as
// Bohren (1987), American Journal of Physics 55, 524, works out for clouds, and is swallowed a little at every bounce. How much of it
// is not, `white`, is for dust as Art/materials.py has it: 0.97 of red, 0.94 of green and 0.88 of blue light.
IMPACTCORE_API double lightThrough(double depth, double white = 0.94);

class IMPACTCORE_API AshFall
{
  public:
    static constexpr int kRings = 72;
    static constexpr int kWays = 72;
    static constexpr int kMoments = 28;
    static constexpr double kNearestM = 2000; // of ash that has just fallen, kg/m3
    static constexpr double kDensity = 1000;

    // Follows this many grains from the volcano to the ground. With `day` 0 every grain meets weather of its own, which gives the
    // average over the many kinds of weather that a month can have. With any other number all share the weather of one day that
    // could be, and the ash comes down in a narrower strip. `stop` ends it early.
    AshFall(const Eruption &eruption, double latitudeDeg, double longitudeDeg, const Weather &weather, int day = 0, int grains = 160000, int threads = 0,
        std::atomic<float> *progress = nullptr, const std::atomic<bool> *stop = nullptr);

    // Ash on the ground at last, or after some time. The range is that of two sets of measurements, which differ on how fast
    // clumps of ash fall. kg/m2
    Range kgPerM2(double latitudeDeg, double longitudeDeg) const { return kgPerM2(latitudeDeg, longitudeDeg, 1e12); }
    Range kgPerM2(double latitudeDeg, double longitudeDeg, double seconds) const;
    // When this share of it has come down.
    double secondsAt(double latitudeDeg, double longitudeDeg, double share) const;
    double furthestM(double kgPerM2) const; // the furthest place with at least as much as this
    double areaM2(double kgPerM2) const; // with at least as much as this
    double landedShare() const { return m_landed; }

    // The ash that is still in the air, seen from above: how deep it is optically, which is 1 where it stops 63% of the light.
    // By ring around the volcano and by way from the north clockwise, kWays numbers for each of the kRings.
    static constexpr int kPictures = 44;
    void veil(double seconds, std::vector<float> &depth) const;
    static double ringM(int ring); // the middle of it, from the volcano
    static double ringAt(double metres); // the other way round, with parts of a ring
    // The same cut open: how much light a metre of the way stops, by ring and by height, averaged over all ways. kLevels numbers
    // for each ring, from the ground to the top of the column.
    static constexpr int kLevels = 48;
    void side(double seconds, std::vector<float> &perMetre) const;
    // How light it is on the ground, as a share of a bright day: what gets through the ash overhead, and what comes from the
    // open sky beyond its edge.
    struct Daylight
    {
        double through = 1.0, aside = 0.0;
        double horizon = 1.0; // how bright that sky still looks from here, as a share of its usual brightness
        double all() const { return through + aside < 1 ? through + aside : 1; }
    };
    Daylight daylight(double latitudeDeg, double longitudeDeg, double seconds) const;
    // From when until when it is darker on the ground than this share of a bright day. Both are 0 if it never is.
    std::pair<double, double> darkness(double latitudeDeg, double longitudeDeg, double share) const;
    double shadeM2Kg() const { return m_shade; } // of a kilogram of ash as it leaves the volcano
    static double momentAt(int i); // seconds. Ash is counted up to each of these

  private:
    double m_latitude = 0.0, m_longitude = 0.0, m_landed = 0.0;
    // Ash that is down by each moment: by kind of clump, moment, ring and way.
    std::array<std::vector<float>, 2> m_down;
    std::vector<float> m_aloft, m_side; // by picture, ring and way, and by picture, ring and level
    double m_shade = 0.0;
    double m_last = 0.0;        // seconds, of the last picture
    double m_flatM = 0.0, m_topM = 0.0; // heights of the flat cloud and of the top of the column
    struct Spot
    {
        double ring = 0.0, way = 0.0;
    };
    Spot spotOf(double latitudeDeg, double longitudeDeg) const;
    std::vector<Spot> spotsAround(double latitudeDeg, double longitudeDeg) const;
    Daylight daylightAt(const std::vector<Spot> &spots, double seconds) const;
    double read(int kind, int moment, const Spot &spot) const;
};
} // namespace impact
