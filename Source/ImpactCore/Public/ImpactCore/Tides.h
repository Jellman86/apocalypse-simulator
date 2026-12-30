// The Moon comes closer, and the sea follows it. Works on its own threads and can be read while it does.
// Docs/MOON.md has the equations, their sources and the limits.
#pragma once

#include "ImpactCore/People.h"
#include "ImpactCore/Relief.h"
#include "ImpactCore/Simulation.h"

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace impact
{
// Where the Moon goes. It comes nearer by the same share every hour, stays on a circle from then on, and always runs round
// the Earth as fast as a moon at its distance does. Its path lies in that of the Sun.
struct IMPACTCORE_API NearMoon
{
    static constexpr double kTodayM = 384.4e6;   // between the middles of the Earth and the Moon
    static constexpr double kNearestM = 20e6;    // any closer, and the Earth pulls it apart: apartM()
    static constexpr double kRadiusM = 1737.4e3;

    double distanceM = 60e6; // in the end
    double comesDays = 3;
    double days = 12;        // altogether
    double startsDay = 166;  // of the year, at noon in Greenwich, when the Moon is full
    double tiltDeg = 23.44;  // of its path against the equator
    bool sun = true;         // the Sun pulls too

    double distance(double seconds) const;
    double turned(double seconds) const; // radians that it has run along its path
    static double monthS(double distanceM);  // once round, against the stars
    static double apartM();                  // where a loose heap of its density falls apart: Roche's limit

    struct Overhead // the place from which something stands in the zenith
    {
        double latitudeDeg = 0, longitudeDeg = 0;
    };
    Overhead moon(double seconds) const;
    Overhead sunAt(double seconds) const;
    // Between two times that it stands in the south at the same place, once it has come. Negative if it runs round faster
    // than the Earth turns, so that it rises in the west. Endless where it hangs still.
    double passesS() const;
    static double widthDeg(double distanceM, double latitudeDeg = 0); // in the sky, from right below it
    double lit(double seconds) const;      // share of its face, seen from the Earth
    double phaseRad(double seconds) const; // between the Sun and the Earth, seen from the Moon: 0 when it is full
    static double dims(double phaseRad);   // how much light it sends us, against the full Moon at the same distance
    double hides(double latitudeDeg, double longitudeDeg, double seconds) const; // share of the Sun's disc, seen from there. 0 at night
    static double brighter(double distanceM) { return (kTodayM / distanceM) * (kTodayM / distanceM); } // than today, at the same phase
    // How far the sea would rise below it and fall at the sides, if it covered the globe and had time to follow.
    struct Pull
    {
        double highM = 0, lowM = 0;
    };
    static Pull pull(double distanceM);
    // The rock follows the pull at once. How far the ground goes up and down.
    static double rockM(double distanceM);
};
IMPACTCORE_API std::string validate(const NearMoon &moon); // empty if all is well
// What a clear sky lets through to level ground, of the light of the Sun or the Moon above the air, with it so high above the horizon.
// Below it that is twilight.
IMPACTCORE_API double clearAir(double highDeg);

struct ImaginedMoon
{
    const char *id, *name, *about;
    NearMoon moon;
};
IMPACTCORE_API const std::vector<ImaginedMoon> &imaginedMoons();

struct TideSettings
{
    int columns = 576; // round the globe: cells of 70 km
    int threads = 0;   // 0 to choose
};

class IMPACTCORE_API Tides
{
  public:
    Tides(std::shared_ptr<const Relief> relief, const NearMoon &moon, const TideSettings &settings = {});
    ~Tides(); // stops the work and waits for the current step to end
    Tides(const Tides &) = delete;
    Tides &operator=(const Tides &) = delete;

    struct Progress
    {
        double seconds = 0, until = 0; // worked out so far
        bool finished = false;
        bool cut = false; // finished before its time, because somebody asked for that
        double workSeconds = 0;
    };
    Progress progress() const;
    void finish() { m_finish = true; } // after the current step, with what is known by then
    const NearMoon &moon() const { return m_moon; }

    // At one place. Later times than have been worked out give the latest.
    struct Here
    {
        double groundM = 0; // above the sea of today
        bool wet = false;   // there is water in reach
        double seaM = 0;    // how high the sea stands above its level of today, there or on the nearest shore
        double waterM = 0;  // deep, over the ground of this place
        double eastMps = 0, northMps = 0;
    };
    Here at(double latitudeDeg, double longitudeDeg, double seconds) const;

    // Everything that has happened at a place so far. Negative for never.
    struct Story
    {
        double comesS = -1;                   // when water first stands a metre deep on land
        double deepestM = 0, deepestS = -1;
        int floods = 0;                       // how often it has come
        double under = 0;                     // share of the time since the Moon has come that it is under water
        double highestM = 0, lowestM = 0;     // that the sea has reached, against today
        double fastestMps = 0;
    };
    Story story(double latitudeDeg, double longitudeDeg) const;

    // For a map: rows from the south pole, columns from 180 degrees west. How high the water stands over the sea level of
    // today, and -1e6 where there is none.
    void waters(double seconds, int columns, int rows, std::vector<float> &surfaceM) const;

    struct Whole
    {
        double landWet = 0;  // share of today's land under more than a metre of water
        double movingJ = 0;
    };
    Whole whole(double seconds) const;

    // The worst so far, all over the world.
    class IMPACTCORE_API Extremes
    {
      public:
        double highestM(double latitudeDeg, double longitudeDeg) const; // against the sea of today, -1e6 if no water ever came
        double deepestM(double latitudeDeg, double longitudeDeg, double groundM) const { return std::max(0.0, highestM(latitudeDeg, longitudeDeg) - groundM); }
        double lowestM(double latitudeDeg, double longitudeDeg) const;  // at sea; that of its floor where it has fallen dry
        double landWet = 0; // share of today's land that has been under a metre of water at some time, in cells of the grid only
        // On average since the Moon has come. It pulls at the water that it has piled up, which takes this much out of the turning of
        // the Earth, or adds to it if below zero, and gives this much to the Moon on its path. The sea rubs the difference into heat.
        double spinWatts = 0, moonWatts = 0;
        double rounds = 0; // how often the Moon has passed over each place in that time
        double watts() const { return spinWatts - moonWatts; }

      private:
        friend class Tides;
        friend class BakeStore;
        std::shared_ptr<const struct TideChart> m_chart;
        std::vector<float> m_highest, m_lowest, m_fastest;
    };
    std::shared_ptr<const Extremes> extremes() const; // null before the first
    struct Toll
    {
        double flooded = 0;  // people who live where the water has stood two metres deep or more
        double wet = 0;      // or a metre
        double land = 0;     // share of today's land that has been under a metre of water, down to the cells of the relief
    };
    static Toll toll(const Extremes &extremes, const Relief &relief, const People &people, const std::atomic<bool> *stop = nullptr);
    // What that does to the day and to the Moon's path, with the Earth and the Moon as they are otherwise.
    struct Braking
    {
        double dayLongerS = 0; // after a year
        double moonAwayM = 0;  // after a year. Below zero it comes closer
        double seaWarmerC = 0; // after a year, if none of that heat got away
        // Water that stands still pulls at the Moon as well, one way or the other, as the continents lie. It comes to nothing over a
        // whole round, so a part of one says nothing about a year. A Moon that takes years for a round stays where it stands.
        bool known = true, stays = false;
    };
    static Braking braking(const Extremes &extremes, double distanceM, double share = 1); // or a share of that work

    // The rise and fall with a period of its own at a place, from the last whole periods of the run.
    struct Wave
    {
        double metres = 0;   // from the middle to the top
        double lagRad = 0;   // behind cos(2 pi seconds / period)
    };
    Wave wave(double latitudeDeg, double longitudeDeg, double periodS, int periods) const;

  private:
    friend class BakeStore;
    Tides() = default;
    struct Snapshot;
    void work();
    struct Pair
    {
        std::shared_ptr<const Snapshot> before, after;
        double part = 0;
    };
    Pair around(double seconds) const;

    std::shared_ptr<const Relief> m_relief;
    NearMoon m_moon;
    TideSettings m_settings;

    mutable std::mutex m_lock; // guards the rest
    std::shared_ptr<const TideChart> m_chart;
    std::vector<std::shared_ptr<const Snapshot>> m_snapshots;
    std::shared_ptr<const Extremes> m_extremes;
    Progress m_progress;

    std::atomic<bool> m_cancel{false}, m_finish{false};
    std::thread m_thread;
};
} // namespace impact
