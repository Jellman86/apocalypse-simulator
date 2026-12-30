// The air blast of an asteroid that bursts in the air, simulated in three dimensions: its energy goes into the air
// along the path it really flies, and the shock spreads, reaches the ground and bounces off. Whatever shape the damage
// has comes out of that. See Docs/PHYSICS.md.
#pragma once

#include "ImpactCore/Simulation.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <thread>

namespace impact
{
// What the blast did on the ground. Distances are from the middle of the strongest part, and bearings in radians from
// the way the asteroid travels. Both sides of its path are the same.
class IMPACTCORE_API BlastMap
{
  public:
    struct Reading
    {
        float overpressurePa = 0.0F, windMps = 0.0F;
        float arrivalSeconds = 0.0F; // after the asteroid passes the height it bursts at
    };
    // Readings on a square grid, row by row: columns run along the path, rows outwards from it. A cell that recorded
    // nothing has no overpressure. X is measured from where the path would meet the ground, positive beyond it. Nothing
    // is known further than `reachM` from `middleM`, a rough middle.
    BlastMap(const std::vector<Reading> &cells, int columns, int rows, double cellM, double firstM, double middleM, double reachM);

    Reading at(double distanceM, double bearing) const;
    // The furthest place that way with at least this much; 0 if there is none.
    double reach(double pressurePa, double bearing) const;
    // Of a circle that covers as much ground as the area with at least this much.
    double reach(double pressurePa) const;
    double overpressure(double distanceM) const; // the same the other way round
    double arrival(double distanceM) const;      // averaged over all directions
    double windArea(double windMps) const;       // m2 of ground with at least this much

    double cellM() const { return m_cellM; }
    double reachM() const { return m_reachM; }   // further out, waves are taken to die down as weak shocks do
    double shortM() const { return m_shortM; }   // how far the middle is short of where the path would meet the ground

  private:
    friend struct BakeCodec;
    BlastMap() = default;
    static constexpr int kBearings = 61;
    static constexpr int kRings = 240;
    static double ring(double distanceM); // number of the ring there, with a fraction
    static double distance(double ring);
    double m_cellM = 0.0, m_reachM = 0.0, m_shortM = 0.0;
    std::vector<Reading> m_table;                   // bearing by bearing, from ahead to behind
    std::vector<float> m_strongest, m_first;        // on average, by ring
};

struct BlastSettings
{
    double detail = 1.0; // how fine; the work grows with the fourth power
    int threads = 0;     // 0 = all but two
};

struct BlastProgress
{
    double share = 0.0; // of the work, about
    bool finished = false;
    double cellM = 0.0; // of the simulation under way
    std::size_t cells = 0, bytes = 0;
    double energyMt = 0.0;  // that went into the air
    double workSeconds = 0.0;
};

// Runs on a thread of its own: first a rough simulation, then a finer one.
class IMPACTCORE_API BlastRun
{
  public:
    static bool suits(const Simulation &impact); // it bursts in the air, and the way in is modelled

    explicit BlastRun(const Scenario &scenario, const BlastSettings &settings = {});
    ~BlastRun(); // stops the work and waits for the current step to end
    BlastRun(const BlastRun &) = delete;
    BlastRun &operator=(const BlastRun &) = delete;

    void cancel() { m_cancel = true; }
    void wait(); // until it has finished
    BlastProgress progress() const;
    std::shared_ptr<const BlastMap> map() const; // the best so far; null until the first is there

  private:
    struct Path;
    void work();
    std::shared_ptr<const BlastMap> simulate(const Path &path, double cellM, double reachM, double from, double to);

    Scenario m_scenario;
    BlastSettings m_settings;
    mutable std::mutex m_lock; // guards the next two
    BlastProgress m_progress;
    std::shared_ptr<const BlastMap> m_map;
    std::atomic<bool> m_cancel{false};
    std::thread m_thread;
};
} // namespace impact
