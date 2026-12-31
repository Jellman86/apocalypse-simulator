// What an impact does to the oceans: tsunamis from the crater and from the air blast, over the real sea floor of the
// whole globe. Runs on its own thread and can be read while it works. See Docs/SEA.md for the method and its limits.
#pragma once

#include "ImpactCore/Air.h"
#include "ImpactCore/Relief.h"
#include "ImpactCore/ShallowWater.h"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace impact
{
// What disturbs the sea. Distances are metres along the ground from ground zero, bearings radians clockwise from north,
// and times seconds since the impact. Leave out whatever does not apply. Times never go back. Each new one is asked for by
// a single thread first, and then by several at once.
struct IMPACTCORE_API SeaSource
{
    // A hole in the water, a parabola in section, that opens to this radius and depth and is then left to fall in. The
    // water from it lands around it.
    double cavityRadiusM = 0.0, cavityDepthM = 0.0, openingSeconds = 0.0;
    // Of the widest hole in water or rock. If the grid is too coarse for it, the grid ignores the cavity, ground and
    // debris, and the wave from a cavity is estimated instead. Zero if there is nothing narrow about the source.
    double craterRadiusM = 0.0;

    // How far the ground has risen since before the impact.
    std::function<double(double distanceM, double bearingRad, double seconds)> ground;
    double groundReachM = 0.0, groundSeconds = 0.0; // it moves within this distance and until this time

    // Debris landing: kilograms per square metre in all, their speed outwards on arrival, and when the first and the last
    // of it comes down. It lands evenly in between.
    struct Fallen
    {
        double kgM2 = 0.0, outwardMps = 0.0, firstSeconds = 0.0, lastSeconds = 0.0;
    };
    std::function<Fallen(double distanceM, double bearingRad)> debris;
    double debrisReachM = 0.0, debrisSeconds = 0.0;

    // Air pressure above normal, Pa.
    std::function<double(double distanceM, double seconds)> pressure;
    double pressureSeconds = 0.0;

    // Everything above from the scaling laws, for the scenario's depth of water. The blast comes from `air` if there is
    // one, and otherwise from an explosion with the energy of the impact.
    static SeaSource fromLaws(const Simulation &impact, std::shared_ptr<const Air> air = nullptr);
};

struct SeaSettings
{
    double hours = 24.0;
    int columns = 1152;             // around the globe, so cells are 35 km across; there are half as many rows
    double snapshotSeconds = 180.0; // between moments kept, at half the detail of the grid
    // A crater must be this many cells across its radius to be simulated. See Docs/SEA.md.
    double cellsPerRadius = 2.0;
    // As many columns as the source needs. Craters eight cells of 70 km across their radius take the coarser grid: finer
    // cells change little there, and with water moving at more than a kilometre a second they would take many minutes.
    static int columnsFor(const SeaSource &source)
    {
        return source.craterRadiusM > 8 * 70e3 ? 576 : 1152;
    }
};

// How the wave from the crater was worked out.
enum class CraterWave
{
    None,      // no water where it landed
    Simulated, // wide enough for the grid
    Estimated, // too narrow for the grid: a published law for how such waves die down, and travel times over the real
               // sea
};

struct SeaProgress
{
    double seconds = 0.0; // simulated so far
    double until = 0.0;
    bool finished = false;
    CraterWave craterWave = CraterWave::None;
    double cellM = 0.0;
    double waterM3 = 0.0;      // in the sea to begin with
    double waterErrorM3 = 0.0; // unexplained change since then
    double energyJ = 0.0;      // of the waves, now
    double greatestEnergyJ = 0.0;
    double workSeconds = 0.0; // real time spent
    std::size_t bytes = 0;    // held by the recording
};

// What happens at one place. If it is inland, the sea is that of the nearest coast.
struct SeaAt
{
    static constexpr double kHighM = 0.5; // enough to sweep people off their feet, as in dangers(Layer::Flood)
    Place place;
    double coastKm = 0.0; // to the nearest sea; 0 at sea
    double coastLatitudeDeg = 0.0, coastLongitudeDeg = 0.0;
    double seaDepthM = 0.0;                           // where the next four apply
    double arrivalSeconds = -1.0, peakSeconds = -1.0; // negative if no wave has come yet
    double highSeconds = -1.0; // when it first gets high enough there to stand kHighM above normal on the shore; negative if it has not yet
    Range peakM;           // of the sea there; the three are the same if the wave was simulated
    Range shoreM;          // estimated height once it has run into shallow water
    double inlandKm = 0.0; // how far the best estimate would run across flat ground
    double floodM = 0.0;   // deepest water over this place in the simulation; 0 if it stayed dry
};

class IMPACTCORE_API Sea
{
  public:
    Sea(const Scenario &scenario, double latitudeDeg, double longitudeDeg, std::shared_ptr<const Relief> relief,
        const SeaSource &source, const SeaSettings &settings = {});
    ~Sea(); // stops the work and waits for the current step to end
    Sea(const Sea &) = delete;
    Sea &operator=(const Sea &) = delete;

    void cancel()
    {
        m_cancel = true;
    }
    SeaProgress progress() const;

    // Height of the sea above its normal level, or depth of water over ground that is normally dry. Later times than
    // have been simulated give the latest.
    double heightAt(double latitudeDeg, double longitudeDeg, double seconds) const;
    // The same for a whole map at once: rows from the south pole, columns from 180 degrees west. Takes some tens of
    // milliseconds, so call it from a worker thread. The estimated wave from the crater can be left out, to be drawn
    // from crest() instead.
    void heights(double seconds, int columns, int rows, std::vector<float> &out, bool withCrest = true) const;
    // The estimated wave from the crater, which can be narrower than a cell of the grid. Once it has come it lasts for
    // one period: the sea rises by sin(2 pi t / period) times this height. Empty if the wave was not estimated.
    struct Crest
    {
        std::vector<float> seconds, metres; // when it comes, or -1 where it never does, and its height
        double periodSeconds = 0;
    };
    Crest crest(int columns, int rows) const;
    // Highest so far, and when the first real wave came (see ShallowWater::arrival). Negative where none has yet.
    void peaks(int columns, int rows, std::vector<float> &peakM, std::vector<float> &arrivalSeconds) const;
    // How high those peaks get on the shore, for the cells of sea that lie beside land. Negative everywhere else.
    std::vector<float> shores(int columns, int rows, const std::vector<float> &peakM) const;
    SeaAt at(double latitudeDeg, double longitudeDeg) const;

    // Shared globe grids are kept for reuse up to this memory budget (0 keeps a grid only while a Sea uses it).
    static void setChartCacheBytes(std::size_t bytes);
    static void clearChartCache();

  private:
    friend struct BakeCodec;
    friend class BakeStore;
    friend IMPACTCORE_API bool bakeSeaChart(const class BakeStore &, int, const std::shared_ptr<const Relief> &, int);
    Sea() = default;
    struct Chart;  // the grid laid over the globe
    struct ChartCache;
    static ChartCache &chartCache();
    static std::shared_ptr<const Chart> chartFor(int columns, const std::shared_ptr<const Relief> &relief);
    struct Raster; // where the points of a map lie on it
    struct Snapshot;
    struct Extremes;
    struct Estimate; // of a wave too short for the grid
    struct Source;   // the cells near ground zero, and what has happened to them so far
    void work();
    std::shared_ptr<const Raster> raster(int columns, int rows) const;

    Scenario m_scenario;
    double m_latitudeDeg, m_longitudeDeg;
    std::shared_ptr<const Relief> m_relief;
    SeaSource m_source;
    SeaSettings m_settings;

    mutable std::mutex m_lock;            // guards the rest
    std::shared_ptr<const Chart> m_chart; // these are null until worked out
    std::shared_ptr<const Estimate> m_estimate;
    std::shared_ptr<const Extremes> m_extremes;
    std::vector<std::shared_ptr<const Snapshot>> m_snapshots;
    mutable std::shared_ptr<const Raster> m_raster; // the last one asked for
    SeaProgress m_progress;

    std::atomic<bool> m_cancel{false};
    std::thread m_thread;
};
} // namespace impact
