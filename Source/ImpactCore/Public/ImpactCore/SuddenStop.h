// The ground stops turning, or turns more slowly, from one moment to the next. The sea and the air run on.
// Works on its own threads and can be read while it does. Docs/STILL.md has the equations, their sources and the limits.
#pragma once

#include "ImpactCore/People.h"
#include "ImpactCore/Relief.h"
#include "ImpactCore/Shell.h"
#include "ImpactCore/Simulation.h"
#include "ImpactCore/StillEarth.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace impact
{
struct StopSettings
{
    double hours = 120;
    int along = 80;  // cells along each side of the cube that the globe is cut into: about 125 km each
    int threads = 0; // 0 to choose
};

class IMPACTCORE_API SuddenStop
{
  public:
    // `turning` is the share of today's speed that is left.
    SuddenStop(std::shared_ptr<const Relief> relief, std::shared_ptr<const StillEarth> still, double turning, const StopSettings &settings = {});
    ~SuddenStop(); // stops the work and waits for the current step to end
    SuddenStop(const SuddenStop &) = delete;
    SuddenStop &operator=(const SuddenStop &) = delete;

    struct Progress
    {
        double seconds = 0, until = 0; // worked out so far
        bool finished = false;
        bool cut = false; // finished before its time, because somebody asked for that
        double workSeconds = 0;
    };
    Progress progress() const;
    void finish() { m_finish = true; } // after the current step, with what is known by then

    // At one place. Later times than have been worked out give the latest.
    struct Here
    {
        double groundM = 0; // above the sea of today
        double waterM = 0;  // deep, over the ground of this place and not the average around it
        double waterEastMps = 0, waterNorthMps = 0;
        double windEastMps = 0, windNorthMps = 0; // of the air as a whole
        double nearGround = 1;                  // the share of that at 10 m above the ground
    };
    Here at(double latitudeDeg, double longitudeDeg, double seconds) const;

    // Everything that has happened at a place so far. Negative for never.
    struct Story
    {
        double comesS = -1;                      // when water stands a metre deep on land
        double deepestM = 0, deepestS = -1;
        double leavesS = -1;                     // for good, as far as is known
        double strongestMps = 0, strongestS = -1; // wind at 10 m
        double calmS = -1;                       // the last time that this wind was as strong as a hurricane's
    };
    Story story(double latitudeDeg, double longitudeDeg) const;

    // What the wind has taken off the ground, as if that were dry and open, evenly mixed into the lowest air. No more once
    // the sea has come, at `comesS` as in Story.
    struct Dust
    {
        double perM = 0;  // light lost in a metre of it
        double highM = 0; // that it reaches
        double depth() const { return perM * highM; }
        double seesM() const { return 3.912 / perM; } // the farthest thing that stands out against it: Koschmieder's law
    };
    Dust dust(double latitudeDeg, double longitudeDeg, double seconds, double comesS) const;

    // For a map: rows from the south pole, columns from 180 degrees west. How high the water stands over the sea level of
    // today, which is less than the ground where there is none, and the speed of the wind.
    void waters(double seconds, int columns, int rows, std::vector<float> &surfaceM) const;
    void winds(double seconds, int columns, int rows, std::vector<float> &eastMps, std::vector<float> &northMps) const;

    struct Whole
    {
        double landWet = 0;       // share of today's land under more than a metre of water
        double seaMovingJ = 0, airMovingJ = 0;
        double seaWarmerC = 0;    // from what it has lost in motion and height, if all of that heat stayed in it
        double airWarmerC = 0;
        double airAheadRad = 0;   // how far the air as a whole has run round the axis of the Earth, ahead of the ground
    };
    Whole whole(double seconds) const;

    // The worst so far, all over the world.
    class IMPACTCORE_API Extremes
    {
      public:
        double deepestM(double latitudeDeg, double longitudeDeg, double groundM) const; // over ground of that height
        double strongestMps(double latitudeDeg, double longitudeDeg) const;             // 10 m above it
      private:
        friend class SuddenStop;
        friend class BakeStore;
        std::shared_ptr<const Shell> m_grid;
        std::vector<float> m_highest, m_strongest;
    };
    std::shared_ptr<const Extremes> extremes() const; // null before the first
    // People who live where the water has stood two metres deep or more, and others whose wind was stronger than in any
    // tornado that has been measured.
    struct Toll
    {
        double thrown = 0; // see kThrownMps
        double flooded = 0, blown = 0;
    };
    static Toll toll(const Extremes &extremes, const Relief &relief, const People &people, double turning, const std::atomic<bool> *stop = nullptr);
    // Whatever is not part of the rock goes on at the speed that the ground has lost. From this speed on nobody can expect
    // to live when something stops them: it is that of a fall from 46 metres. Our own limit.
    static constexpr double kThrownMps = 30;
    // The strongest shaking of earthquakes, intensity X and more, moves the ground at 1.16 m/s: Wald et al. (1999).
    static constexpr double kRuinMps = 1.16;
    static constexpr double kStrongestTornadoMps = 135; // Bridge Creek 1999, 60 m above the ground: Wurman et al. 2007

    static double groundSpeedMps(double latitudeDeg, double turning); // that is lost at once, eastwards
    static constexpr double kHurricaneMps = 33;

  private:
    friend class BakeStore;
    SuddenStop() = default;
    struct Net;      // where the points of a map lie on the grid
    struct Snapshot; // of all cells
    void work();
    std::shared_ptr<const Net> net(int columns, int rows) const;
    // Two snapshots and how far the time lies between them. Empty before the first.
    struct Pair
    {
        std::shared_ptr<const Snapshot> before, after;
        double part = 0;
    };
    Pair around(double seconds) const;

    std::shared_ptr<const Relief> m_relief;
    std::shared_ptr<const StillEarth> m_still;
    double m_turning;
    StopSettings m_settings;

    mutable std::mutex m_lock; // guards the rest
    std::shared_ptr<const Net> m_cells; // the grid itself
    std::vector<std::shared_ptr<const Snapshot>> m_snapshots;
    std::shared_ptr<const Extremes> m_extremes;
    mutable std::shared_ptr<const Net> m_net;
    Progress m_progress;

    std::atomic<bool> m_cancel{false}, m_finish{false};
    std::thread m_thread;
};
} // namespace impact
