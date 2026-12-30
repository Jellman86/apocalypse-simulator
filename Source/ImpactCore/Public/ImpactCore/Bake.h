// Pre-baked and cached simulation results. Standard C++20 only (no Unreal headers, no exceptions).
// Files are little-endian, versioned, checksummed and treated as untrusted on read.
#pragma once

#include "ImpactCore/Blast.h"
#include "ImpactCore/Cloud.h"
#include "ImpactCore/Comet.h"
#include "ImpactCore/FluidRun.h"
#include "ImpactCore/Orbits.h"
#include "ImpactCore/People.h"
#include "ImpactCore/Quake.h"
#include "ImpactCore/Relief.h"
#include "ImpactCore/Sea.h"
#include "ImpactCore/Simulation.h"
#include "ImpactCore/StarPass.h"
#include "ImpactCore/StillEarth.h"
#include "ImpactCore/SuddenStop.h"
#include "ImpactCore/SunYears.h"
#include "ImpactCore/Tides.h"
#include "ImpactCore/Veil.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace impact
{
inline constexpr std::size_t kBakeDesktopCapBytes = 300ull * 1024 * 1024;
inline constexpr std::size_t kBakeMobileCapBytes = 100ull * 1024 * 1024;

// Snaps relative humidity the same way the front end and the baker do.
IMPACTCORE_API double snapDamp(double damp);

enum class BakeKind : std::uint16_t
{
    Blast = 1,
    Cloud = 2,
    StillEarth = 3,
    StarPass = 4,
    SunYears = 5,
    DarkYears = 6,
    Comet = 7,
    WinterPeople = 8,
    SeaChart = 9,
    Fluid = 10,
    Sea = 11,
    SuddenStop = 12,
    Tides = 13,
};

struct IMPACTCORE_API BakeKey
{
    BakeKind kind = BakeKind::Blast;
    std::uint16_t formatVersion = 1;
    std::array<std::uint8_t, 16> hash{};

    std::string hex() const;
    std::string filename() const;
    bool operator==(const BakeKey &) const = default;
};

struct BakedStillEarth
{
    std::shared_ptr<const StillEarth> earth;
    std::vector<StillEarth::Whole> worlds;
    std::vector<StillEarth::Lives> lives;
};

struct BakedComet
{
    std::shared_ptr<Comet> comet;
    Comet::Reach reach;
};

struct BakedSuddenStop
{
    std::shared_ptr<SuddenStop> stop;
    std::optional<SuddenStop::Toll> toll;
};

struct BakedTides
{
    std::shared_ptr<Tides> tides;
    std::optional<Tides::Toll> toll;
};

// Freshness stamp over Source/ImpactCore (Public and Private) and the Content/Data files solvers read,
// with text line endings normalised so Windows and Unix checkouts give the same stamp.
IMPACTCORE_API std::string bakeStamp(const std::string &repoRoot);
// Reads stamp.txt from a baked folder (trimmed), or empty if missing or invalid.
IMPACTCORE_API std::string readBakeStamp(const std::string &bakedDir);
IMPACTCORE_API bool writeBakeStamp(const std::string &bakedDir, const std::string &stamp);

// Store backed by a read-only shipped folder and an optional bounded LRU writable cache folder.
class IMPACTCORE_API BakeStore
{
  public:
    // Sets the read-only shipped folder and writable cache root. When cacheRoot and stamp are
    // non-empty, writable files live in <cacheRoot>/v-<stamp> and old v-* folders are deleted.
    void configure(const std::string &readOnlyDir, const std::string &cacheRootDir, const std::string &stamp,
                   std::size_t cacheCapBytes = kBakeDesktopCapBytes);
    // For the baker CLI: reads and writes directly in outDir with no size cap.
    void configureTool(const std::string &outDir);

    std::string readOnlyDir() const;
    std::string cacheDir() const;
    std::string stamp() const;

    bool has(const BakeKey &key) const;
    bool hasInReadOnly(const BakeKey &key) const;
    bool loadRaw(const BakeKey &key, std::size_t maxRawBytes, std::vector<std::uint8_t> &out) const;
    bool saveRaw(const BakeKey &key, const void *data, std::size_t bytes, int level = 15) const;

    static BakeKey blastKey(const Scenario &scenario, double detail = 1.0);
    static BakeKey cloudKey(const CloudCause &cause, int columns);
    static BakeKey stillKey(const Relief &relief, int steps, const StillEarth::Rock &rock = {});
    static BakeKey starPassKey(const PassingStar &star);
    static BakeKey sunYearsKey(const SunChange &change);
    static BakeKey darkRockKey(const Scenario &scenario, double latitudeDeg, double longitudeDeg);
    static BakeKey darkCometKey(const CometScenario &scenario);
    static BakeKey cometKey(const CometScenario &scenario);
    static BakeKey winterPeopleKey(const People &people);
    static BakeKey seaChartKey(int columns, const Relief &relief);
    static BakeKey fluidKey(const Scenario &scenario, double cellsAcross);
    static BakeKey seaRockKey(const Scenario &scenario, double latitudeDeg, double longitudeDeg, int columns,
                              double fluidCellsAcross = 0.0, double hours = 24.0);
    static BakeKey seaQuakeKey(const QuakeScenario &scenario, double latitudeDeg, double longitudeDeg,
                               bool onKnownPlate, int columns, double hours = 24.0);
    static BakeKey suddenStopKey(const Relief &relief, double turning, const StopSettings &settings = {});
    static BakeKey tidesKey(const Relief &relief, const NearMoon &moon, const TideSettings &settings = {});

    std::shared_ptr<const BlastMap> loadBlast(const Scenario &scenario, double detail = 1.0) const;
    bool saveBlast(const Scenario &scenario, const BlastMap &map, double detail = 1.0, int level = 15) const;

    std::shared_ptr<const CloudFilm> loadCloud(const CloudCause &cause, int columns) const;
    bool saveCloud(const CloudCause &cause, int columns, const CloudFilm &film, int level = 10, int bitsMatter = 8,
                   int bitsMotion = 9) const;

    std::optional<BakedStillEarth> loadStillEarth(const Relief &relief, int steps,
                                                  const StillEarth::Rock &rock = {}) const;
    bool saveStillEarth(const Relief &relief, const BakedStillEarth &baked, int steps,
                        const StillEarth::Rock &rock = {}, int level = 15) const;

    std::shared_ptr<const StarPass> loadStarPass(const PassingStar &star, const Weather &weather) const;
    bool saveStarPass(const StarPass &pass, int level = 15) const;

    std::shared_ptr<const SunYears> loadSunYears(const SunChange &change, const Weather &weather) const;
    bool saveSunYears(const SunYears &years, int level = 15) const;

    std::optional<DarkSpread> loadDarkRock(const Scenario &scenario, double latitudeDeg, double longitudeDeg,
                                           const Weather &weather) const;
    bool saveDarkRock(const Scenario &scenario, double latitudeDeg, double longitudeDeg, const DarkSpread &spread,
                      int level = 15) const;

    std::optional<DarkSpread> loadDarkComet(const CometScenario &scenario, const Weather &weather) const;
    bool saveDarkComet(const CometScenario &scenario, const DarkSpread &spread, int level = 15) const;

    std::optional<BakedComet> loadComet(const CometScenario &scenario, const Comet::Depth &depth) const;
    bool saveComet(const BakedComet &baked, int level = 15) const;

    std::optional<std::vector<float>> loadWinterPeople(const People &people) const;
    bool saveWinterPeople(const People &people, const std::vector<float> &grid, int level = 15) const;

    std::shared_ptr<FluidRun> loadFluid(const Scenario &scenario, double cellsAcross) const;
    bool saveFluid(const FluidRun &run, int level = 15, int maxSnapshots = 52) const;

    std::shared_ptr<Sea> loadSea(const BakeKey &key, const Scenario &scenario, double latitudeDeg, double longitudeDeg,
                                 const std::shared_ptr<const Relief> &relief, const SeaSettings &settings) const;
    bool saveSea(const BakeKey &key, const Sea &sea, int level = 15, bool thin = true) const;

    std::optional<BakedSuddenStop> loadSuddenStop(const std::shared_ptr<const Relief> &relief,
                                                  const std::shared_ptr<const StillEarth> &still, double turning,
                                                  const StopSettings &settings = {}) const;
    bool saveSuddenStop(const Relief &relief, const SuddenStop &stop, const std::optional<SuddenStop::Toll> &toll,
                        int level = 15) const;

    std::optional<BakedTides> loadTides(const std::shared_ptr<const Relief> &relief, const NearMoon &moon,
                                        const TideSettings &settings = {}) const;
    bool saveTides(const Relief &relief, const Tides &tides, const std::optional<Tides::Toll> &toll,
                   int level = 15) const;

    static BakeStore &global();

  private:
    bool readFile(const std::string &path, const BakeKey &key, std::size_t maxRawBytes,
                  std::vector<std::uint8_t> &out) const;
    bool writeFile(const std::string &dir, const BakeKey &key, const void *data, std::size_t bytes, int level,
                   bool enforceCap) const;
    void evictLocked(const std::string &dir, const std::string &keepFile) const;

    mutable std::mutex m_lock;
    std::string m_readOnlyDir;
    std::string m_cacheDir;
    std::string m_stamp;
    std::size_t m_cacheCapBytes = kBakeDesktopCapBytes;
    bool m_toolMode = false;
};

// Serializes or loads a Sea::Chart directly into/from a BakeStore (defined in Sea.cpp).
IMPACTCORE_API bool bakeSeaChart(const BakeStore &store, int columns, const std::shared_ptr<const Relief> &relief,
                                 int level = 15);
} // namespace impact
