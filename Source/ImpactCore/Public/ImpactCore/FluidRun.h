// Runs the fluid simulation on its own threads and records it, so that a viewer can ask what any moment looked
// like while later ones are still being worked out.
#pragma once

#include "ImpactCore/Deaths.h"
#include "ImpactCore/Fluid.h"
#include "ImpactCore/Zones.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <thread>

namespace impact
{
// A closed skin around the rock wherever it is dense enough to be one body, without the sides and bottom of the
// simulated patch. Every array has one entry per vertex; triangles index into them.
struct FluidMesh
{
    struct Vertex
    {
        float x, y, z;
        float nx, ny, nz;
        float fromX, fromY;    // where this rock lay before the impact, as a direction from Earth's centre
        float depth;           // how deep it lay then, in particle spacings; about 0.6 at an undisturbed surface
        float temperatureK;    // of the surface as seen from outside
        float shockPa;         // pressure above the weight of the rock overhead
    };
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> triangles;

    // Spray: rock too thinly spread to have a surface. Each is a cloud of fragments, not one boulder.
    struct Lump
    {
        float x, y, z;
        float vx, vy, vz;
        float radiusM; // of a ball with the same volume
        float spreadM; // half the gap to its neighbours: how far its fragments have spread by now
        float temperatureK; // inside, for cloudSkinTemperature()
        std::uint32_t id;   // stays the same through the run
    };
    std::vector<Lump> lumps;
};

struct FluidProgress
{
    double seconds = 0.0; // simulated so far
    double until = 0.0;   // where the rock simulation will stop
    bool finished = false;
    bool cut = false; // finished before its time, because somebody asked for that
    std::size_t particles = 0;
    double spacingM = 0.0;
    double patchRadiusM = 0.0;
    double energyDrift = 0.0; // unexplained change in total energy, as a share of the impact energy
    double cavityDiameterM = 0.0;    // now
    double widestCavityM = 0.0;      // during the opening phase
    double rimDiameterM = 0.0;       // of the finished crater, from crest to crest. 0 until then, or if there is no one crest
    double fallingKg = 0.0;  // debris that has come down or will come down outside the patch
    double escapedKg = 0.0;  // rock leaving Earth for good
    double peakPressurePa = 0.0;
    double meltedKg = 0.0;    // now, on top of any melt that was there before
    double vaporisedKg = 0.0; // most at any one time
    double workSeconds = 0.0; // real time spent
};

struct FluidLook
{
    double detail = 0.8;  // size of a mesh cell in particles
    bool cutaway = false; // take away the ground on the +y side, to see into the rock behind it
};

class IMPACTCORE_API FluidRun
{
  public:
    // Large enough to come through the air, and through cold crust, as if they were hardly there.
    static constexpr double kSmallestM = 10000.0;
    static bool suits(const Scenario &scenario); // big enough, on land or shallow water
    // A patch of ground wide enough for the finished crater, at a detail of so many particles across the asteroid.
    static FluidSettings settings(const Scenario &scenario, double cellsAcross);

    FluidRun(const Scenario &scenario, const FluidSettings &settings);
    ~FluidRun(); // stops the work and waits for the current step to end
    FluidRun(const FluidRun &) = delete;
    FluidRun &operator=(const FluidRun &) = delete;

    void cancel() { m_cancel = true; }
    void finish() { m_finish = true; } // after the current step, with what is known by then
    FluidProgress progress() const;
    // The air above the rock, rebuilt a few times as the run goes on. Null until the first time.
    std::shared_ptr<const Air> air() const;
    std::vector<Zone> zones() const; // for the same air
    std::vector<RiskRing> risks() const; // and how deadly it is, by distance

    // The rock at any time already simulated; later times give the latest one. Once the run has finished, spray
    // keeps following its orbit after the end. Negative times show the ground before the asteroid arrives. Takes
    // tens of milliseconds, so call it from a worker thread. Returns the time shown.
    double mesh(double seconds, FluidMesh &out, int threads, const FluidLook &look = {}) const;

  private:
    friend class BakeStore;
    FluidRun() = default;
    struct Snapshot;
    void work();
    double rimDiameter() const;
    void record(const Fluid &sim);

    Scenario m_scenario;
    FluidSettings m_settings;
    double m_until = 0.0, m_impactJ = 0.0;
    double m_opening = 0.0; // the crater has opened by then, and starts to fall back in
    std::vector<FluidParticle> m_start; // by id
    std::vector<float> m_melted, m_boiled; // shares by id, as last seen; only the worker uses these

    mutable std::mutex m_lock; // guards the rest
    std::vector<std::shared_ptr<const Snapshot>> m_snapshots;
    std::shared_ptr<const Air> m_air;
    std::vector<Landing> m_landings;
    std::vector<Piston> m_pistons;
    double m_widest = 0.0;
    std::vector<Zone> m_zones;
    std::vector<RiskRing> m_risks;
    FluidProgress m_progress;

    std::atomic<bool> m_cancel{false}, m_finish{false};
    std::thread m_thread;
};
} // namespace impact
