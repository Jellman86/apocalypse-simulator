// Builds Content/Data/Baked/ for all ready-made events so the app opens them without a wait.
// Usage: bake [--out DIR] [--platform desktop|ios|both] [--only LIST] [--ids LIST] [--threads N] [--level N]
//             [--stamp] [--check] [--list] [--no-prune]
#include "ImpactCore/Bake.h"
#include "ImpactCore/Blast.h"
#include "ImpactCore/Cloud.h"
#include "ImpactCore/Comet.h"
#include "ImpactCore/FluidRun.h"
#include "ImpactCore/Nuclear.h"
#include "ImpactCore/People.h"
#include "ImpactCore/Quake.h"
#include "ImpactCore/Relief.h"
#include "ImpactCore/Sea.h"
#include "ImpactCore/Simulation.h"
#include "ImpactCore/StarPass.h"
#include "ImpactCore/StillEarth.h"
#include "ImpactCore/Strike.h"
#include "ImpactCore/SuddenStop.h"
#include "ImpactCore/SunYears.h"
#include "ImpactCore/Tides.h"
#include "ImpactCore/Veil.h"
#include "ImpactCore/Winter.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

namespace fs = std::filesystem;
using namespace impact;

namespace
{
constexpr int kStillSteps = 32; // matches FImpactStill::FKnown::Steps
constexpr double kFluidDetail = 7.0;

double depthOn(const Relief &floor, double lat, double lon)
{
    const Place here = floor.at(lat, lon);
    return here.ocean ? std::clamp(std::round(-here.heightM / 10.0) * 10.0, 10.0, 11000.0) : 0.0;
}

bool canRaiseSea(const Simulation &sim)
{
    const Summary &s = sim.summary();
    return !seaBoilsAway(s.entryEnergyJ) &&
           ((s.outcome == Outcome::Crater && sim.scenario().waterDepthM > 0) || s.entryEnergyMt > 1e4);
}

double turningAt(int step)
{
    return std::sqrt(std::max(0.0, 1.0 - static_cast<double>(step) / kStillSteps));
}

std::string readTextFile(const fs::path &p)
{
    std::ifstream in(p, std::ios::binary);
    if (!in)
        return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::string trim(std::string s)
{
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ' || s.back() == '\t'))
        s.pop_back();
    std::size_t i = 0;
    while (i < s.size() && (s[i] == '\n' || s[i] == '\r' || s[i] == ' ' || s[i] == '\t'))
        ++i;
    return s.substr(i);
}

std::set<std::string> splitCsv(const std::string &s)
{
    std::set<std::string> out;
    std::size_t start = 0;
    while (start <= s.size())
    {
        const std::size_t comma = s.find(',', start);
        const std::string part = s.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
        if (!part.empty())
            out.insert(part);
        if (comma == std::string::npos)
            break;
        start = comma + 1;
    }
    return out;
}

struct Job
{
    std::string kind;
    std::string label;
    BakeKey key;
    std::function<bool()> run;
};

struct Options
{
    std::string repo = ".";
    std::string outDir = "Content/Data/Baked";
    std::string platform = "desktop"; // desktop | ios | both
    std::string only = "all";
    std::string ids;
    int threads = 0;
    int level = 10;
    bool printStamp = false;
    bool checkOnly = false;
    bool listOnly = false;
    bool noPrune = false;
};

bool wantKind(const std::set<std::string> &only, const std::string &kind)
{
    if (only.count("all") != 0)
        return true;
    if (only.count(kind) != 0)
        return true;
    const bool isFast = kind == "winter" || kind == "chart" || kind == "still" || kind == "blast" ||
                        kind == "cloud" || kind == "pass" || kind == "sun" || kind == "comet" || kind == "dark";
    if (isFast && only.count("fast") != 0)
        return true;
    if (!isFast && only.count("heavy") != 0)
        return true;
    return false;
}

bool wantId(const std::set<std::string> &ids, const std::string &label)
{
    if (ids.empty())
        return true;
    for (const std::string &id : ids)
        if (label == id || label.find(id) != std::string::npos)
            return true;
    return false;
}

std::uint64_t fileBytes(const fs::path &p)
{
    std::error_code ec;
    const auto sz = fs::file_size(p, ec);
    return ec ? 0 : static_cast<std::uint64_t>(sz);
}

void removeBakeFiles(const fs::path &dir)
{
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
    {
        if (!it->is_regular_file(ec))
            continue;
        const fs::path p = it->path();
        if (p.extension() == ".bake" || p.extension() == ".tmp" || p.filename() == "stamp.txt" ||
            p.filename() == ".building")
            fs::remove(p, ec);
    }
}
} // namespace

int main(int argc, char **argv)
{
    Options opt;
    const int hw = static_cast<int>(std::thread::hardware_concurrency());
    opt.threads = std::clamp(hw > 1 ? hw - 1 : 1, 1, 5);

    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        auto need = [&](std::string &dst) -> bool {
            if (i + 1 >= argc)
            {
                std::fprintf(stderr, "Missing value for %s\n", arg.c_str());
                return false;
            }
            dst = argv[++i];
            return true;
        };
        if (arg == "--repo")
        {
            if (!need(opt.repo))
                return 2;
        }
        else if (arg == "--out")
        {
            if (!need(opt.outDir))
                return 2;
        }
        else if (arg == "--platform")
        {
            if (!need(opt.platform))
                return 2;
            if (opt.platform != "desktop" && opt.platform != "ios" && opt.platform != "both")
            {
                std::fprintf(stderr, "Unknown platform '%s' (want desktop, ios or both)\n", opt.platform.c_str());
                return 2;
            }
        }
        else if (arg == "--only")
        {
            if (!need(opt.only))
                return 2;
        }
        else if (arg == "--ids")
        {
            if (!need(opt.ids))
                return 2;
        }
        else if (arg == "--threads")
        {
            std::string v;
            if (!need(v))
                return 2;
            opt.threads = std::clamp(std::atoi(v.c_str()), 1, 64);
        }
        else if (arg == "--level")
        {
            std::string v;
            if (!need(v))
                return 2;
            opt.level = std::clamp(std::atoi(v.c_str()), 1, 19);
        }
        else if (arg == "--stamp")
            opt.printStamp = true;
        else if (arg == "--check")
            opt.checkOnly = true;
        else if (arg == "--list")
            opt.listOnly = true;
        else if (arg == "--no-prune")
            opt.noPrune = true;
        else if (arg == "--help" || arg == "-h")
        {
            std::printf("Usage: bake [--repo DIR] [--out DIR] [--platform desktop|ios|both] [--only LIST]\n"
                        "            [--ids LIST] [--threads N] [--level N] [--stamp] [--check] [--list] [--no-prune]\n");
            return 0;
        }
        else
        {
            std::fprintf(stderr, "Unknown argument: %s\n", arg.c_str());
            return 2;
        }
    }

    const std::string stamp = bakeStamp(opt.repo);
    if (stamp.empty())
    {
        std::fprintf(stderr, "Could not compute bake stamp under '%s'\n", opt.repo.c_str());
        return 1;
    }
    if (opt.printStamp)
    {
        std::printf("%s\n", stamp.c_str());
        return 0;
    }

    const fs::path dataDir = fs::path(opt.repo) / "Content" / "Data";
    const auto reliefOpt = Relief::load((dataDir / "Relief.bin").string());
    const auto peopleOpt = People::load((dataDir / "People.bin").string());
    const auto weatherOpt = Weather::load((dataDir / "Weather.bin").string());
    const auto faultsOpt = Faults::load((dataDir / "Faults.bin").string());
    const std::string warsRaw = readTextFile(dataDir / "Wars.tsv");
    if (!reliefOpt || !peopleOpt || !weatherOpt || !faultsOpt || warsRaw.empty())
    {
        std::fprintf(stderr, "Missing solver data files in %s\n", dataDir.string().c_str());
        return 1;
    }
    const auto relief = std::make_shared<const Relief>(std::move(*reliefOpt));
    const People &people = *peopleOpt;
    const Weather &weather = *weatherOpt;
    const Faults &faults = *faultsOpt;
    const std::vector<War> wars = readWars(warsRaw);

    const bool wantDesktop = opt.platform == "desktop" || opt.platform == "both";
    const bool wantIos = opt.platform == "ios" || opt.platform == "both";
    const std::set<std::string> onlySet = splitCsv(opt.only);
    const std::set<std::string> idSet = splitCsv(opt.ids);
    const bool fullRun = onlySet.count("all") != 0 && idSet.empty();

    BakeStore store;
    store.configureTool(opt.outDir);

    std::vector<Job> jobs;
    std::unordered_set<std::string> seenKeys;
    const auto addJob = [&](std::string kind, std::string label, const BakeKey &key, std::function<bool()> fn) {
        const std::string fname = key.filename();
        if (!seenKeys.insert(fname).second)
            return;
        jobs.push_back({std::move(kind), std::move(label), key, std::move(fn)});
    };

    const auto depthFn = [relief](double lat, double lon) { return depthOn(*relief, lat, lon); };

    // 1. Winter::peopleOf
    addJob("winter", "peopleOf", BakeStore::winterPeopleKey(people), [&] {
        const std::vector<float> grid = Winter::peopleOf(people);
        return store.saveWinterPeople(people, grid, opt.level);
    });

    // 2. Sea::Chart (per platform)
    {
        std::vector<int> cols = {576, 1152};
        if (wantDesktop)
            cols.push_back(2304);
        for (int c : cols)
            addJob("chart", "chart-" + std::to_string(c), BakeStore::seaChartKey(c, *relief), [&, c] {
                return bakeSeaChart(store, c, relief, opt.level);
            });
    }

    // 3. StillEarth + 33 steps (shared across slow, still, sudden)
    std::shared_ptr<const StillEarth> cachedStill;
    addJob("still", "still-earth", BakeStore::stillKey(*relief, kStillSteps), [&] {
        BakedStillEarth baked;
        baked.earth = StillEarth::make(*relief);
        if (!baked.earth)
            return false;
        baked.worlds.resize(kStillSteps + 1);
        std::vector<double> turnings(kStillSteps + 1);
        for (int s = 0; s <= kStillSteps; ++s)
        {
            turnings[static_cast<std::size_t>(s)] = turningAt(s);
            baked.worlds[static_cast<std::size_t>(s)] = baked.earth->world(turnings[static_cast<std::size_t>(s)]);
        }
        baked.lives = baked.earth->lives(people, turnings);
        cachedStill = baked.earth;
        return store.saveStillEarth(*relief, baked, kStillSteps, {}, opt.level);
    });

    // 4. BlastMap (airburst rocks + comet airburst pieces)
    for (const Preset &p : presets())
    {
        const Simulation sim(p.scenario);
        if (!BlastRun::suits(sim))
            continue;
        addJob("blast", p.id, BakeStore::blastKey(p.scenario, 1.0), [&, sc = p.scenario] {
            BlastRun run(sc, {1.0, opt.threads});
            run.wait();
            const auto map = run.map();
            return map && store.saveBlast(sc, *map, 1.0, opt.level);
        });
    }
    for (const ImaginedComet &ic : imaginedComets())
    {
        CometScenario cs = ic.scenario;
        cs.piece.waterDepthM = depthOn(*relief, cs.latitudeDeg, cs.longitudeDeg);
        const std::vector<CometPiece> pieces = cometPieces(cs);
        for (std::size_t idx = 0; idx < pieces.size(); ++idx)
        {
            Scenario sc = cs.piece;
            if (idx > 0)
            {
                sc.angleDeg = std::clamp(pieces[idx].angleDeg, 5.0, 90.0);
                sc.waterDepthM = depthOn(*relief, pieces[idx].latitudeDeg, pieces[idx].longitudeDeg);
            }
            const Simulation sim(sc);
            if (!BlastRun::suits(sim))
                continue;
            addJob("blast", std::string(ic.id) + "-p" + std::to_string(idx), BakeStore::blastKey(sc, 1.0), [&, sc] {
                BlastRun run(sc, {1.0, opt.threads});
                run.wait();
                const auto map = run.map();
                return map && store.saveBlast(sc, *map, 1.0, opt.level);
            });
        }
    }

    // 5. CloudFilm: all ready-made rocks, fixed-place bombs, comet pieces, and war-plan bursts.
    const auto addCloud = [&](std::string label, CloudCause cause) {
        const int cols = cause.energyJ > 0 ? 128 : 192;
        addJob("cloud", std::move(label), BakeStore::cloudKey(cause, cols), [&, cause, cols] {
            CloudRun run(cause, cols, opt.threads);
            run.wait();
            const auto film = run.film();
            return film && store.saveCloud(cause, cols, *film, std::max(opt.level, 16), 8, 9);
        });
    };
    for (const Preset &p : presets())
    {
        if (FluidRun::suits(p.scenario))
            continue;
        const Simulation sim(p.scenario);
        if (auto c = CloudCause::fromImpact(sim))
        {
            c->damp = snapDamp(dampAt(p.latitudeDeg, p.longitudeDeg));
            addCloud(p.id, *c);
        }
    }
    for (const NuclearPreset &p : nuclearPresets())
    {
        if (!p.latitudeDeg || !p.longitudeDeg)
            continue;
        CloudCause c = CloudCause::fromNuclear(Nuclear(p.scenario));
        c.damp = snapDamp(dampAt(*p.latitudeDeg, *p.longitudeDeg));
        c.water = depthOn(*relief, *p.latitudeDeg, *p.longitudeDeg) > 0;
        addCloud(p.id, c);
    }
    for (const ImaginedComet &ic : imaginedComets())
    {
        CometScenario cs = ic.scenario;
        cs.piece.waterDepthM = depthOn(*relief, cs.latitudeDeg, cs.longitudeDeg);
        const std::vector<CometPiece> pieces = cometPieces(cs);
        for (std::size_t idx = 0; idx < pieces.size(); ++idx)
        {
            Scenario sc = cs.piece;
            if (idx > 0)
            {
                sc.angleDeg = std::clamp(pieces[idx].angleDeg, 5.0, 90.0);
                sc.waterDepthM = depthOn(*relief, pieces[idx].latitudeDeg, pieces[idx].longitudeDeg);
            }
            const Simulation sim(sc);
            if (auto c = CloudCause::fromImpact(sim))
            {
                c->damp = snapDamp(dampAt(pieces[idx].latitudeDeg, pieces[idx].longitudeDeg));
                addCloud(std::string(ic.id) + "-p" + std::to_string(idx), *c);
            }
        }
    }
    for (const War &war : wars)
    {
        for (const Burst &b : war.bursts)
        {
            const CloudCause c = CloudCause::fromNuclear(Nuclear(b.weapon));
            addCloud(war.id + "-" + std::to_string(static_cast<int>(std::round(b.weapon.yieldKt))) + "kt", c);
        }
    }

    // 6. StarPass (all 6 imagined passes)
    for (const ImaginedPass &p : imaginedPasses())
        addJob("pass", p.id, BakeStore::starPassKey(p.star), [&, star = p.star] {
            const StarPass sp(star, *relief, weather);
            return store.saveStarPass(sp, opt.level);
        });

    // 7. SunYears (all 3 imagined suns)
    for (const ImaginedSun &p : imaginedSuns())
        addJob("sun", p.id, BakeStore::sunYearsKey(p.change), [&, ch = p.change] {
            const SunYears sy(ch, *relief, weather);
            return store.saveSunYears(sy, opt.level);
        });

    // 8. Comet (levy, swarm)
    for (const ImaginedComet &ic : imaginedComets())
    {
        CometScenario cs = ic.scenario;
        cs.piece.waterDepthM = depthOn(*relief, cs.latitudeDeg, cs.longitudeDeg);
        addJob("comet", ic.id, BakeStore::cometKey(cs), [&, cs] {
            BakedComet baked;
            baked.comet = std::make_shared<Comet>(cs, depthFn);
            baked.comet->workOutSky();
            baked.reach = baked.comet->reach(&people);
            return store.saveComet(baked, opt.level);
        });
    }

    // 9. DarkYears (large rock presets that do not steam up the oceans + both comets)
    for (const Preset &p : presets())
    {
        const Simulation sim(p.scenario);
        if (steamsUp(sim.summary().entryEnergyJ) || sim.summary().entryEnergyMt < 1e3)
            continue;
        addJob("dark", p.id, BakeStore::darkRockKey(p.scenario, p.latitudeDeg, p.longitudeDeg), [&, p] {
            const Simulation s(p.scenario);
            const DarkSpread spread = darkYearsOf(s, *relief, weather, p.latitudeDeg, p.longitudeDeg);
            return store.saveDarkRock(p.scenario, p.latitudeDeg, p.longitudeDeg, spread, opt.level);
        });
    }
    for (const ImaginedComet &ic : imaginedComets())
    {
        CometScenario cs = ic.scenario;
        cs.piece.waterDepthM = depthOn(*relief, cs.latitudeDeg, cs.longitudeDeg);
        addJob("dark", std::string("comet-") + ic.id, BakeStore::darkCometKey(cs), [&, cs] {
            std::shared_ptr<Comet> comet;
            if (auto loaded = store.loadComet(cs, depthFn))
                comet = loaded->comet;
            else
                comet = std::make_shared<Comet>(cs, depthFn);
            const DarkSpread spread = darkYearsOf(*comet, *relief, weather);
            return store.saveDarkComet(cs, spread, opt.level);
        });
    }

    // 10. FluidRun (chicxulub, giant at cellsAcross = 7)
    for (const Preset &p : presets())
    {
        if (!FluidRun::suits(p.scenario))
            continue;
        addJob("fluid", p.id, BakeStore::fluidKey(p.scenario, kFluidDetail), [&, sc = p.scenario] {
            FluidSettings fs = FluidRun::settings(sc, kFluidDetail);
            fs.threads = opt.threads;
            FluidRun run(sc, fs);
            while (!run.progress().finished)
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            return store.saveFluid(run, opt.level, 52);
        });
    }

    // 11. Sea tsunamis (per-platform quake columns + rock tsunamis)
    for (const FamousQuake &fq : famousQuakes())
    {
        const Quake q(fq.scenario, fq.latitudeDeg, fq.longitudeDeg, &faults);
        if (q.seaFloorM(*relief) < 0.1)
            continue;
        std::vector<int> cols;
        if (wantDesktop)
            cols.push_back(2304);
        if (wantIos)
            cols.push_back(1152);
        for (int c : cols)
        {
            const SeaSettings cfg{.columns = c};
            const BakeKey key = BakeStore::seaQuakeKey(fq.scenario, fq.latitudeDeg, fq.longitudeDeg,
                                                       q.onKnownPlate(), c, cfg.hours);
            addJob("sea", std::string(fq.id) + "-" + std::to_string(c), key, [&, fq, cfg, key] {
                const Quake qk(fq.scenario, fq.latitudeDeg, fq.longitudeDeg, &faults);
                Sea sea(Scenario(), fq.latitudeDeg, fq.longitudeDeg, relief, qk.sea(), cfg);
                while (!sea.progress().finished)
                    std::this_thread::sleep_for(std::chrono::milliseconds(30));
                return store.saveSea(key, sea, opt.level, true);
            });
        }
    }
    for (const Preset &p : presets())
    {
        const Simulation sim(p.scenario);
        if (!canRaiseSea(sim))
            continue;
        const bool usesFluid = FluidRun::suits(p.scenario);
        const SeaSettings cfg{.columns = SeaSettings::columnsFor(SeaSource::fromLaws(sim))};
        const BakeKey key = BakeStore::seaRockKey(p.scenario, p.latitudeDeg, p.longitudeDeg, cfg.columns,
                                                  usesFluid ? kFluidDetail : 0.0, cfg.hours);
        addJob("sea", std::string(p.id) + "-" + std::to_string(cfg.columns), key, [&, p, usesFluid, key] {
            std::shared_ptr<const Air> air;
            if (usesFluid)
            {
                auto fl = store.loadFluid(p.scenario, kFluidDetail);
                if (!fl)
                {
                    std::fprintf(stderr, "Fluid bake required before sea for %s\n", p.id);
                    return false;
                }
                air = fl->air();
            }
            const Simulation s(p.scenario);
            const SeaSource src = SeaSource::fromLaws(s, air);
            const SeaSettings useCfg{.columns = SeaSettings::columnsFor(src)};
            Sea sea(p.scenario, p.latitudeDeg, p.longitudeDeg, relief, src, useCfg);
            while (!sea.progress().finished)
                std::this_thread::sleep_for(std::chrono::milliseconds(30));
            return store.saveSea(key, sea, opt.level, true);
        });
    }

    // 12. SuddenStop + Toll (per-platform along = 80 desktop, 56 ios)
    for (const ImaginedStop &is : imaginedStops())
    {
        if (!is.slowing.sudden)
            continue;
        std::vector<int> alongs;
        if (wantDesktop)
            alongs.push_back(80);
        if (wantIos)
            alongs.push_back(56);
        for (int a : alongs)
        {
            StopSettings cfg;
            cfg.along = a;
            cfg.threads = opt.threads;
            addJob("stop", std::string(is.id) + "-" + std::to_string(a),
                   BakeStore::suddenStopKey(*relief, is.slowing.turning, cfg), [&, is, cfg] {
                       std::shared_ptr<const StillEarth> earth = cachedStill;
                       if (!earth)
                       {
                           if (auto loaded = store.loadStillEarth(*relief, kStillSteps))
                               earth = loaded->earth;
                           else
                               earth = StillEarth::make(*relief);
                           cachedStill = earth;
                       }
                       if (!earth)
                           return false;
                       SuddenStop run(relief, earth, is.slowing.turning, cfg);
                       while (!run.progress().finished)
                           std::this_thread::sleep_for(std::chrono::milliseconds(30));
                       const auto ext = run.extremes();
                       if (!ext)
                           return false;
                       const SuddenStop::Toll toll = SuddenStop::toll(*ext, *relief, people, is.slowing.turning);
                       return store.saveSuddenStop(*relief, run, toll, opt.level);
                   });
        }
    }

    // 13. Tides + Toll (quarter, hangs, near, cols=576)
    for (const ImaginedMoon &im : imaginedMoons())
    {
        NearMoon m = im.moon;
        m.days = m.comesDays + 9.0; // matches FImpactMoon::Lasting
        TideSettings cfg;
        cfg.threads = opt.threads;
        addJob("tides", im.id, BakeStore::tidesKey(*relief, m, cfg), [&, m, cfg] {
            Tides run(relief, m, cfg);
            while (!run.progress().finished)
                std::this_thread::sleep_for(std::chrono::milliseconds(30));
            const auto ext = run.extremes();
            if (!ext)
                return false;
            const Tides::Toll toll = Tides::toll(*ext, *relief, people);
            return store.saveTides(*relief, run, toll, opt.level);
        });
    }

    // Filter selected jobs.
    std::vector<const Job *> selected;
    for (const Job &j : jobs)
        if (wantKind(onlySet, j.kind) && wantId(idSet, j.label))
            selected.push_back(&j);

    if (opt.listOnly)
    {
        std::map<std::string, int> byKind;
        for (const Job *j : selected)
            ++byKind[j->kind];
        std::printf("Stamp: %s\nPlatform: %s\nSelected jobs: %zu\n", stamp.c_str(), opt.platform.c_str(), selected.size());
        for (const auto &[k, cnt] : byKind)
            std::printf("  %-8s %d\n", k.c_str(), cnt);
        for (const Job *j : selected)
            std::printf("  [%s] %-24s %s\n", j->kind.c_str(), j->label.c_str(), j->key.filename().c_str());
        return 0;
    }

    if (opt.checkOnly)
    {
        const std::string haveStamp = readBakeStamp(opt.outDir);
        if (haveStamp != stamp)
        {
            std::printf("stale stamp: have='%s' want='%s'\n", haveStamp.c_str(), stamp.c_str());
            return 1;
        }
        int missing = 0;
        for (const Job *j : selected)
            if (!store.hasInReadOnly(j->key))
                ++missing;
        if (missing > 0)
        {
            std::printf("missing %d of %zu baked files\n", missing, selected.size());
            return 1;
        }
        std::printf("fresh (%zu files, stamp %s)\n", selected.size(), stamp.c_str());
        return 0;
    }

    // Ensure output directory exists and clear stale files if stamp changed.
    std::error_code ec;
    fs::create_directories(opt.outDir, ec);
    const fs::path outPath(opt.outDir);
    const std::string curStamp = readBakeStamp(opt.outDir);
    const std::string wipStamp = trim(readTextFile(outPath / ".building"));
    if (curStamp != stamp && wipStamp != stamp)
    {
        std::printf("Stamp changed (%s -> %s); clearing stale files in %s\n",
                    curStamp.empty() ? "none" : curStamp.c_str(), stamp.c_str(), opt.outDir.c_str());
        removeBakeFiles(outPath);
        std::ofstream wip(outPath / ".building", std::ios::binary | std::ios::trunc);
        wip << stamp << "\n";
    }

    // Prune files not wanted for this platform on full runs (e.g. switching desktop <-> ios).
    if (fullRun && !opt.noPrune)
    {
        std::unordered_set<std::string> wantedFiles;
        for (const Job *j : selected)
            wantedFiles.insert(j->key.filename());
        for (fs::directory_iterator it(outPath, ec), end; !ec && it != end; it.increment(ec))
        {
            if (!it->is_regular_file(ec))
                continue;
            const fs::path p = it->path();
            if (p.extension() == ".bake" && wantedFiles.count(p.filename().string()) == 0)
                fs::remove(p, ec);
        }
    }

    const auto totalStart = std::chrono::steady_clock::now();
    int baked = 0, skipped = 0, failed = 0;
    std::map<std::string, std::uint64_t> bytesByKind;
    std::map<std::string, double> secsByKind;

    for (std::size_t idx = 0; idx < selected.size(); ++idx)
    {
        const Job &j = *selected[idx];
        const fs::path target = outPath / j.key.filename();
        if (store.hasInReadOnly(j.key))
        {
            ++skipped;
            bytesByKind[j.kind] += fileBytes(target);
            continue;
        }
        const auto t0 = std::chrono::steady_clock::now();
        std::printf("[%zu/%zu] %-7s %-24s ... ", idx + 1, selected.size(), j.kind.c_str(), j.label.c_str());
        std::fflush(stdout);
        const bool ok = j.run();
        const double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        const std::uint64_t sz = fileBytes(target);
        if (ok)
        {
            ++baked;
            bytesByKind[j.kind] += sz;
            secsByKind[j.kind] += dt;
            std::printf("ok  %6.2f s  %7.2f MB\n", dt, static_cast<double>(sz) / (1024.0 * 1024.0));
        }
        else
        {
            ++failed;
            std::printf("FAILED (%.2f s)\n", dt);
        }
    }

    if (failed == 0 && fullRun)
    {
        if (!writeBakeStamp(opt.outDir, stamp))
        {
            std::fprintf(stderr, "Failed to write stamp.txt\n");
            return 1;
        }
        fs::remove(outPath / ".building", ec);
    }

    const double totalSec = std::chrono::duration<double>(std::chrono::steady_clock::now() - totalStart).count();
    std::uint64_t totalBytes = 0;
    std::printf("\nSummary (%s, stamp %s):\n", opt.platform.c_str(), stamp.c_str());
    for (const auto &[k, b] : bytesByKind)
    {
        totalBytes += b;
        std::printf("  %-8s %7.2f MB  (%6.1f s)\n", k.c_str(), static_cast<double>(b) / (1024.0 * 1024.0), secsByKind[k]);
    }
    std::printf("  TOTAL    %7.2f MB  (%6.1f s; %d baked, %d skipped, %d failed)\n",
                static_cast<double>(totalBytes) / (1024.0 * 1024.0), totalSec, baked, skipped, failed);
    return failed == 0 ? 0 : 1;
}
