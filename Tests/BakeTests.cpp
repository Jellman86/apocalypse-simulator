// Tests for BakeStore, codecs, untrusted input handling, LRU eviction, concurrent processes and freshness stamps.
#include "ImpactCore/Bake.h"
#include "ImpactCore/Nuclear.h"
#include "ImpactCore/Winter.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace impact;
namespace fs = std::filesystem;

static int checks = 0, failures = 0;

static void truth(const char *what, bool ok)
{
    ++checks;
    if (!ok)
    {
        ++failures;
        std::printf("FAIL %s\n", what);
    }
}

static void near(const char *what, double got, double want, double relTol, double absTol = 1e-12)
{
    ++checks;
    const double err = std::abs(got - want);
    const double lim = std::max(absTol, std::abs(want) * relTol);
    if (!(err <= lim))
    {
        ++failures;
        std::printf("FAIL %s: got %.9g, want %.9g (err %.3g > lim %.3g)\n", what, got, want, err, lim);
    }
}

static int runWorker(const std::string &dir, int workerId, int iters)
{
    BakeStore store;
    store.configure("", dir, "0123456789abcdef0123456789abcdef", 64 * 1024 * 1024);
    for (int i = 0; i < iters; ++i)
    {
        BakeKey k;
        k.kind = BakeKind::WinterPeople;
        k.formatVersion = 1;
        k.hash[0] = static_cast<std::uint8_t>(i % 5);
        std::vector<std::uint8_t> payload(4096);
        const std::uint8_t tag = static_cast<std::uint8_t>((i * 17 + workerId) & 0xff);
        for (std::size_t j = 0; j < payload.size(); ++j)
            payload[j] = static_cast<std::uint8_t>((j * 31 + tag) & 0xff);
        // Windows refuses a file for the moment in which the other process puts a new one in its place. The app then works the
        // result out again, which does no harm. Half of one and half of the other would.
        const auto soon = [](const auto &done) {
            for (int attempt = 0; attempt < 50; ++attempt, std::this_thread::sleep_for(std::chrono::milliseconds(10)))
                if (done())
                    return true;
            return false;
        };
        if (!soon([&] { return store.saveRaw(k, payload.data(), payload.size(), 3); }))
            return 2;
        std::vector<std::uint8_t> got;
        if (!soon([&] { return store.loadRaw(k, 1024 * 1024, got); }) || got.size() != payload.size())
            return 3;
        // Verify internal consistency (all bytes came from one writer's atomic version, never torn).
        const std::uint8_t gotTag = got[0];
        for (std::size_t j = 0; j < got.size(); ++j)
            if (got[j] != static_cast<std::uint8_t>((j * 31 + gotTag) & 0xff))
                return 4;
    }
    return 0;
}

static void testStamp(const fs::path &root)
{
    const fs::path unixDir = root / "stamp_unix";
    const fs::path winDir = root / "stamp_win";
    std::error_code ec;
    fs::create_directories(unixDir / "Source/ImpactCore/Public/ImpactCore", ec);
    fs::create_directories(unixDir / "Source/ImpactCore/Private", ec);
    fs::create_directories(unixDir / "Content/Data", ec);
    fs::create_directories(winDir / "Source/ImpactCore/Public/ImpactCore", ec);
    fs::create_directories(winDir / "Source/ImpactCore/Private", ec);
    fs::create_directories(winDir / "Content/Data", ec);

    const auto writeStr = [](const fs::path &p, const std::string &s) {
        std::ofstream out(p, std::ios::binary | std::ios::trunc);
        out.write(s.data(), static_cast<std::streamsize>(s.size()));
    };
    const std::string headerUnix = "#pragma once\nint x = 1;\n";
    const std::string headerWin = "#pragma once\r\nint x = 1;\r\n";
    const std::string srcUnix = "#include \"a.h\"\nint f() { return x; }\n";
    const std::string srcWin = "#include \"a.h\"\r\nint f() { return x; }\r\n";
    const std::string incUnix = "abc\ndef\n";
    const std::string incWin = "abc\r\ndef\r\n";
    const std::string tsvUnix = "a\tb\n1\t2\n";
    const std::string tsvWin = "a\tb\r\n1\t2\r\n";
    const std::string binData("RLF1\r\n\x00\x01\x02\r\n", 11);

    writeStr(unixDir / "Source/ImpactCore/Public/ImpactCore/a.h", headerUnix);
    writeStr(unixDir / "Source/ImpactCore/Private/b.cpp", srcUnix);
    writeStr(unixDir / "Source/ImpactCore/Private/Damp.inc", incUnix);
    writeStr(unixDir / "Content/Data/Wars.tsv", tsvUnix);
    writeStr(unixDir / "Content/Data/Relief.bin", binData);

    writeStr(winDir / "Source/ImpactCore/Public/ImpactCore/a.h", headerWin);
    writeStr(winDir / "Source/ImpactCore/Private/b.cpp", srcWin);
    writeStr(winDir / "Source/ImpactCore/Private/Damp.inc", incWin);
    writeStr(winDir / "Content/Data/Wars.tsv", tsvWin);
    writeStr(winDir / "Content/Data/Relief.bin", binData);

    const std::string su = bakeStamp(unixDir.string());
    const std::string sw = bakeStamp(winDir.string());
    truth("stamp is 32 hex chars", su.size() == 32);
    truth("stamp is independent of CRLF vs LF", su == sw);

    // Mutating a single source byte must change the stamp.
    writeStr(winDir / "Source/ImpactCore/Private/b.cpp", "#include \"a.h\"\r\nint f() { return 2; }\r\n");
    truth("stamp changes when source changes", bakeStamp(winDir.string()) != su);

    // Restore source, mutate binary file.
    writeStr(winDir / "Source/ImpactCore/Private/b.cpp", srcWin);
    truth("stamp restored", bakeStamp(winDir.string()) == su);
    std::string binMut = binData;
    binMut[7] ^= 0x01;
    writeStr(winDir / "Content/Data/Relief.bin", binMut);
    truth("stamp changes when data changes", bakeStamp(winDir.string()) != su);

    // stamp.txt write / read / reject damaged
    const fs::path bakedDir = root / "stamp_io";
    truth("writeBakeStamp succeeds", writeBakeStamp(bakedDir.string(), su));
    truth("readBakeStamp round-trips", readBakeStamp(bakedDir.string()) == su);
    writeStr(bakedDir / "stamp.txt", "not-a-valid-stamp\n");
    truth("readBakeStamp rejects invalid stamp", readBakeStamp(bakedDir.string()).empty());

    // Live repository stamp must be non-empty.
    const std::string repoStamp = bakeStamp(".");
    truth("repo bakeStamp succeeds", repoStamp.size() == 32);
}

static void testDamagedAndUntrusted(const fs::path &root)
{
    const fs::path dir = root / "damaged";
    BakeStore store;
    store.configureTool(dir.string());

    BakeKey key;
    key.kind = BakeKind::WinterPeople;
    key.formatVersion = 1;
    key.hash = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    std::vector<std::uint8_t> good(2048);
    for (std::size_t i = 0; i < good.size(); ++i)
        good[i] = static_cast<std::uint8_t>((i * 7 + 13) & 0xff);
    truth("saveRaw succeeds", store.saveRaw(key, good.data(), good.size(), 3));

    const fs::path file = dir / key.filename();
    std::vector<std::uint8_t> bytes;
    {
        std::ifstream in(file, std::ios::binary);
        bytes.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }
    truth("saved file has header + payload", bytes.size() > 64);

    // Truncated at many lengths
    bool truncAllMissed = true;
    std::vector<std::size_t> cuts = {0, 1, 3, 4, 15, 31, 47, 63, 64, 65, 70, bytes.size() / 2, bytes.size() - 1};
    for (std::size_t len : cuts)
    {
        if (len >= bytes.size())
            continue;
        {
            std::ofstream out(file, std::ios::binary | std::ios::trunc);
            if (len > 0)
                out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(len));
        }
        std::vector<std::uint8_t> out;
        if (store.loadRaw(key, 1024 * 1024, out))
            truncAllMissed = false;
    }
    truth("truncated files at many lengths all miss", truncAllMissed);

    // Flipped bytes at header fields and payload positions
    bool flipAllMissed = true;
    std::vector<std::size_t> flips = {0, 4, 6, 8, 10, 12, 16, 31, 32, 40, 48, 63, 64, bytes.size() / 2, bytes.size() - 1};
    for (std::size_t pos : flips)
    {
        if (pos >= bytes.size())
            continue;
        std::vector<std::uint8_t> mut = bytes;
        mut[pos] ^= 0x55;
        {
            std::ofstream out(file, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char *>(mut.data()), static_cast<std::streamsize>(mut.size()));
        }
        std::vector<std::uint8_t> out;
        if (store.loadRaw(key, 1024 * 1024, out))
            flipAllMissed = false;
    }
    truth("flipped bytes in header and payload all miss", flipAllMissed);

    // Extra trailing bytes rejected
    {
        std::vector<std::uint8_t> extra = bytes;
        extra.push_back(0x42);
        {
            std::ofstream f(file, std::ios::binary | std::ios::trunc);
            f.write(reinterpret_cast<const char *>(extra.data()), static_cast<std::streamsize>(extra.size()));
        }
        std::vector<std::uint8_t> out;
        truth("trailing garbage rejected", !store.loadRaw(key, 1024 * 1024, out));
    }

    // Wrong format version / wrong key rejected
    {
        {
            std::ofstream f(file, std::ios::binary | std::ios::trunc);
            f.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        }
        BakeKey wrongVer = key;
        wrongVer.formatVersion = 2;
        std::vector<std::uint8_t> out;
        truth("wrong version misses", !store.loadRaw(wrongVer, 1024 * 1024, out));
        truth("maxRawBytes cap rejects oversize", !store.loadRaw(key, 100, out));
    }

    // Foreign file rejected
    {
        {
            std::ofstream f(file, std::ios::binary | std::ios::trunc);
            const char foreign[] = "<html>not a bake file at all</html>";
            f.write(foreign, sizeof foreign);
        }
        std::vector<std::uint8_t> out;
        truth("foreign file misses", !store.loadRaw(key, 1024 * 1024, out));
    }

    // Valid container carrying huge bogus element counts inside typed payloads must miss without crashing or OOM!
    {
        const std::uint8_t hugeCounts[64] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
                                             0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
        Scenario sc{60, 3000, 20000, 35, 2500, 0, 0};
        truth("forge huge Blast payload", store.saveRaw(BakeStore::blastKey(sc), hugeCounts, sizeof hugeCounts, 1));
        truth("huge Blast payload misses safely", store.loadBlast(sc) == nullptr);

        CloudCause cc;
        cc.energyJ = 1e14;
        truth("forge huge Cloud payload", store.saveRaw(BakeStore::cloudKey(cc, 128), hugeCounts, sizeof hugeCounts, 1));
        truth("huge Cloud payload misses safely", store.loadCloud(cc, 128) == nullptr);

        const auto weather = Weather::load("Content/Data/Weather.bin");
        const auto relief = Relief::load("Content/Data/Relief.bin");
        const auto people = People::load("Content/Data/People.bin");
        if (weather && relief && people)
        {
            const PassingStar ps = imaginedPasses().front().star;
            truth("forge huge StarPass payload", store.saveRaw(BakeStore::starPassKey(ps), hugeCounts, sizeof hugeCounts, 1));
            truth("huge StarPass payload misses safely", store.loadStarPass(ps, *weather) == nullptr);

            const SunChange scSun = imaginedSuns().front().change;
            truth("forge huge SunYears payload", store.saveRaw(BakeStore::sunYearsKey(scSun), hugeCounts, sizeof hugeCounts, 1));
            truth("huge SunYears payload misses safely", store.loadSunYears(scSun, *weather) == nullptr);

            truth("forge huge StillEarth payload", store.saveRaw(BakeStore::stillKey(*relief, 32), hugeCounts, sizeof hugeCounts, 1));
            truth("huge StillEarth payload misses safely", !store.loadStillEarth(*relief, 32).has_value());

            truth("forge huge WinterPeople payload", store.saveRaw(BakeStore::winterPeopleKey(*people), hugeCounts, sizeof hugeCounts, 1));
            truth("huge WinterPeople payload misses safely", !store.loadWinterPeople(*people).has_value());

            const auto reliefSh = std::make_shared<const Relief>(*relief);
            Scenario giantSc{500000, 2700, 20000, 45, 2750, 0, 0};
            truth("forge huge Fluid payload", store.saveRaw(BakeStore::fluidKey(giantSc, 3), hugeCounts, sizeof hugeCounts, 1));
            truth("huge Fluid payload misses safely", store.loadFluid(giantSc, 3) == nullptr);

            const BakeKey seaBad = BakeStore::seaRockKey(giantSc, 0, 0, 384);
            truth("forge huge Sea payload", store.saveRaw(seaBad, hugeCounts, sizeof hugeCounts, 1));
            truth("huge Sea payload misses safely", store.loadSea(seaBad, giantSc, 0, 0, reliefSh, {.columns = 384}) == nullptr);

            const StopSettings ssBad{.hours = 4, .along = 20};
            truth("forge huge SuddenStop payload", store.saveRaw(BakeStore::suddenStopKey(*relief, 0, ssBad), hugeCounts, sizeof hugeCounts, 1));
            truth("huge SuddenStop payload misses safely", !store.loadSuddenStop(reliefSh, nullptr, 0, ssBad).has_value());

            const NearMoon mBad = imaginedMoons().front().moon;
            const TideSettings tsBad{.columns = 192};
            truth("forge huge Tides payload", store.saveRaw(BakeStore::tidesKey(*relief, mBad, tsBad), hugeCounts, sizeof hugeCounts, 1));
            truth("huge Tides payload misses safely", !store.loadTides(reliefSh, mBad, tsBad).has_value());
        }
    }
}

static void testEvictionAndFolders(const fs::path &root)
{
    const fs::path roDir = root / "ro";
    const fs::path cacheRoot = root / "cache_root";
    const std::string oldStamp = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    const std::string newStamp = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
    std::error_code ec;
    fs::create_directories(cacheRoot / ("v-" + oldStamp), ec);
    fs::create_directories(cacheRoot / "keep_other", ec);
    {
        std::ofstream(cacheRoot / ("v-" + oldStamp) / "stale.bake") << "old";
    }

    // Read-only beats cache
    BakeStore roWriter;
    roWriter.configureTool(roDir.string());
    BakeKey sharedKey;
    sharedKey.kind = BakeKind::WinterPeople;
    sharedKey.formatVersion = 1;
    sharedKey.hash[0] = 99;
    const std::vector<std::uint8_t> roVal = {1, 2, 3, 4};
    truth("write to read-only dir", roWriter.saveRaw(sharedKey, roVal.data(), roVal.size(), 1));

    // Configure with cap allowing ~2 entries of ~4 KB incompressible data
    BakeStore store;
    store.configure(roDir.string(), cacheRoot.string(), newStamp, 10000);
    truth("old stamp folder deleted", !fs::exists(cacheRoot / ("v-" + oldStamp), ec));
    truth("non-v sibling folder kept", fs::exists(cacheRoot / "keep_other", ec));

    // Write different payload to cache under sharedKey -> readOnly must win
    const std::vector<std::uint8_t> rwVal = {9, 8, 7, 6};
    truth("write to cache dir", store.saveRaw(sharedKey, rwVal.data(), rwVal.size(), 1));
    std::vector<std::uint8_t> got;
    truth("read-only takes precedence over cache", store.loadRaw(sharedKey, 1024, got) && got == roVal);

    // LRU eviction: create 4 incompressible ~3.5 KB items with cap 10 KB (fits 2, not 3)
    const auto makeIncompressible = [](std::uint32_t seed, std::size_t n) {
        std::vector<std::uint8_t> out(n);
        std::uint32_t x = seed;
        for (std::size_t i = 0; i < n; ++i)
        {
            x ^= x << 13;
            x ^= x >> 17;
            x ^= x << 5;
            out[i] = static_cast<std::uint8_t>(x & 0xff);
        }
        return out;
    };
    const auto keyOf = [](std::uint8_t id) {
        BakeKey k;
        k.kind = BakeKind::Blast;
        k.formatVersion = 1;
        k.hash[0] = id;
        return k;
    };

    const fs::path lruRoot = root / "lru_root";
    BakeStore lru;
    lru.configure("", lruRoot.string(), newStamp, 8500); // fits 2 × ~3600 B, not 3 × ~3600 B
    const auto a = makeIncompressible(101, 3600);
    const auto b = makeIncompressible(202, 3600);
    const auto c = makeIncompressible(303, 3600);

    truth("save A", lru.saveRaw(keyOf(1), a.data(), a.size(), 1));
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    truth("save B", lru.saveRaw(keyOf(2), b.data(), b.size(), 1));
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    // Touch A by reading it, so B is now the oldest used!
    truth("read A touches LRU", lru.loadRaw(keyOf(1), 8192, got) && got == a);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    // Save C -> B must be evicted, A and C must remain!
    truth("save C triggers eviction", lru.saveRaw(keyOf(3), c.data(), c.size(), 1));
    truth("A survived LRU eviction", lru.loadRaw(keyOf(1), 8192, got) && got == a);
    truth("B was evicted first", !lru.loadRaw(keyOf(2), 8192, got));
    truth("C is present", lru.loadRaw(keyOf(3), 8192, got) && got == c);

    // Interrupted write (.tmp file left behind) does not affect store or masquerade as a hit.
    const fs::path strayTmp = fs::path(lru.cacheDir()) / (keyOf(4).filename() + ".99999.1.tmp");
    {
        std::ofstream(strayTmp, std::ios::binary) << "partial write";
    }
    truth("interrupted .tmp file is a miss", !lru.loadRaw(keyOf(4), 8192, got));
    truth("one just written stays", lru.saveRaw(keyOf(5), a.data(), 100, 1) && fs::exists(strayTmp, ec));
    fs::last_write_time(strayTmp, fs::file_time_type::clock::now() - std::chrono::hours(2), ec);
    truth("an old one is cleared away", lru.saveRaw(keyOf(6), b.data(), 100, 1) && !fs::exists(strayTmp, ec));
}

// Folder names come as UTF-8, also on Windows, where a user name with an accent is part of the path.
static void testForeignLetters(const fs::path &root)
{
    const std::u8string name = u8"J\u00fcrgen \u0141ukasz \u5c71\u7530";
    const fs::path home = root / fs::path(name);
    const auto utf8 = [](const fs::path &path) {
        const std::u8string text = path.u8string();
        return std::string(text.begin(), text.end());
    };
    const std::string stamp = "cccccccccccccccccccccccccccccccc";
    BakeKey key;
    key.kind = BakeKind::Blast;
    key.formatVersion = 1;
    key.hash[0] = 7;
    const std::vector<std::uint8_t> value = {5, 6, 7};
    std::vector<std::uint8_t> got;

    BakeStore store;
    store.configure("", utf8(home / "cache"), stamp, 10000);
    truth("saved below a name with foreign letters", store.saveRaw(key, value.data(), value.size(), 1));
    truth("in the folder that was meant", fs::is_regular_file(home / "cache" / ("v-" + stamp) / key.filename()));
    truth("and found again", store.loadRaw(key, 1024, got) && got == value);
    truth("the folder is told as UTF-8", store.cacheDir() == utf8(home / "cache" / ("v-" + stamp)));

    BakeStore shipped;
    shipped.configure(utf8(home / "cache" / ("v-" + stamp)), "", stamp, 0);
    got.clear();
    truth("ready-made results found there too", shipped.loadRaw(key, 1024, got) && got == value && shipped.has(key));
    truth("stamp written and read there", writeBakeStamp(utf8(home / "stamp"), stamp) && readBakeStamp(utf8(home / "stamp")) == stamp);
}

// What was worked out on another computer differs in the last digits, and still has to be found.
static void testKeysForgiveRounding()
{
    Scenario stone;
    stone.diameterM = 61.7;
    stone.densityKgM3 = 3012.3;
    stone.speedMps = 15123.4;
    const BakeKey key = BakeStore::blastKey(stone);
    Scenario other = stone;
    other.diameterM = std::nextafter(std::nextafter(stone.diameterM, 1e9), 1e9);
    other.speedMps = stone.speedMps * (1 - 3e-16);
    truth("the last digit does not matter", BakeStore::blastKey(other) == key);
    other = stone;
    other.diameterM *= 1 + 1e-7;
    truth("a real difference does", !(BakeStore::blastKey(other) == key));
}

static void testTwoProcesses(const char *selfExe, const fs::path &root)
{
    const fs::path dir = root / "concurrent";
    std::error_code ec;
    fs::create_directories(dir, ec);
    int rc0 = -1, rc1 = -1;
    const auto launch = [&](int id, int &rc) {
        std::string cmd = "\"" + std::string(selfExe) + "\" --worker \"" + dir.string() + "\" " +
                          std::to_string(id) + " 30";
#ifdef _WIN32
        cmd = "\"" + cmd + "\"";
#endif
        rc = std::system(cmd.c_str());
    };
    std::thread t0(launch, 0, std::ref(rc0));
    std::thread t1(launch, 1, std::ref(rc1));
    t0.join();
    t1.join();
    truth("two processes writing concurrently both succeed", rc0 == 0 && rc1 == 0);

    // No stray .tmp files left behind
    int tmpCount = 0;
    const fs::path vdir = dir / "v-0123456789abcdef0123456789abcdef";
    for (fs::directory_iterator it(vdir, ec), end; !ec && it != end; it.increment(ec))
        if (it->path().extension() == ".tmp")
            ++tmpCount;
    truth("no leftover .tmp files after concurrent writes", tmpCount == 0);
}

static void testRoundTrips(const fs::path &root)
{
    const auto reliefPtr = Relief::load("Content/Data/Relief.bin");
    const auto peoplePtr = People::load("Content/Data/People.bin");
    const auto weatherPtr = Weather::load("Content/Data/Weather.bin");
    if (!reliefPtr || !peoplePtr || !weatherPtr)
    {
        truth("load Content/Data files", false);
        return;
    }
    const auto relief = std::make_shared<const Relief>(std::move(*reliefPtr));
    const People &people = *peoplePtr;
    const Weather &weather = *weatherPtr;

    const fs::path dir = root / "roundtrip";
    BakeStore store;
    store.configureTool(dir.string());

    // 1. BlastMap (rough detail = 0.4 for fast test runtime)
    {
        Scenario tung;
        for (const Preset &p : presets())
            if (std::strcmp(p.id, "tunguska") == 0)
                tung = p.scenario;
        BlastRun run(tung, {0.4, 4});
        run.wait();
        const auto orig = run.map();
        truth("BlastRun produced map", orig != nullptr);
        truth("saveBlast", store.saveBlast(tung, *orig, 0.4, 5));
        const auto loaded = store.loadBlast(tung, 0.4);
        truth("loadBlast", loaded != nullptr);
        if (orig && loaded)
        {
            near("blast cellM", loaded->cellM(), orig->cellM(), 0);
            near("blast reachM", loaded->reachM(), orig->reachM(), 0);
            near("blast shortM", loaded->shortM(), orig->shortM(), 0);
            near("blast overpressure 5 km", loaded->overpressure(5000), orig->overpressure(5000), 1e-6);
            near("blast reach 20 kPa", loaded->reach(20000), orig->reach(20000), 1e-6);
            near("blast windArea 35 m/s", loaded->windArea(35), orig->windArea(35), 1e-6);
            const auto a = orig->at(8000, 1.2), b = loaded->at(8000, 1.2);
            near("blast at() P", b.overpressurePa, a.overpressurePa, 1e-6);
            near("blast at() wind", b.windMps, a.windMps, 1e-6);
            near("blast at() arr", b.arrivalSeconds, a.arrivalSeconds, 1e-6);
        }
    }

    // 2. CloudFilm (64 cols for fast test runtime; check all 7 channels & shadeAt)
    {
        NuclearScenario ns;
        ns.yieldKt = 300;
        ns.burstHeightM = std::round(furthestReachBurstHeight(300));
        CloudCause cause = CloudCause::fromNuclear(Nuclear(ns));
        cause.damp = snapDamp(0.80);
        CloudRun run(cause, 64, 4);
        run.wait();
        const auto orig = run.film();
        truth("CloudRun produced film", orig != nullptr);
        truth("saveCloud", store.saveCloud(cause, 64, *orig, 5, 8, 9));
        const auto loaded = store.loadCloud(cause, 64);
        truth("loadCloud", loaded != nullptr);
        if (orig && loaded)
        {
            truth("cloud frame count", loaded->frames.size() == orig->frames.size());
            near("cloud power", loaded->power, orig->power, 0);
            near("cloud last topM exact", loaded->frames.back().cloudTopM, orig->frames.back().cloudTopM, 0);
            near("cloud last radiusM exact", loaded->frames.back().cloudRadiusM, orig->frames.back().cloudRadiusM, 0);
            near("cloud shadeAt", loaded->shadeAt(120, 2000, 45, 0).all(), orig->shadeAt(120, 2000, 45, 0).all(), 0.005);

            constexpr std::size_t slice = static_cast<std::size_t>(CloudFilm::kColumns) * static_cast<std::size_t>(CloudFilm::kRows);
            double sumSqV = 0, sumSqO = 0, sumSqK = 0, sumSqKO = 0, sumSqM = 0, sumSqMO = 0;
            for (std::size_t f = 0; f < orig->frames.size(); ++f)
            {
                const double rM = orig->frames[f].radiusM;
                for (std::size_t j = 0; j < slice; ++j)
                {
                    const std::size_t i = f * slice + j;
                    const double vo = (CloudFilm::kDustM2Kg * orig->matter[i][0] + CloudFilm::kDropsM2Kg * orig->matter[i][1] +
                                       CloudFilm::kBrownM2Kg[1] * orig->matter[i][2]) * 0.1 * rM;
                    const double vl = (CloudFilm::kDustM2Kg * loaded->matter[i][0] + CloudFilm::kDropsM2Kg * loaded->matter[i][1] +
                                       CloudFilm::kBrownM2Kg[1] * loaded->matter[i][2]) * 0.1 * rM;
                    sumSqV += (vl - vo) * (vl - vo);
                    sumSqO += vo * vo;
                    const double dk = loaded->matter[i][3] - orig->matter[i][3];
                    sumSqK += dk * dk;
                    sumSqKO += orig->matter[i][3] * orig->matter[i][3];
                    for (int c = 0; c < 3; ++c)
                    {
                        const double dv = loaded->motion[i][static_cast<std::size_t>(c)] - orig->motion[i][static_cast<std::size_t>(c)];
                        sumSqM += dv * dv;
                        sumSqMO += orig->motion[i][static_cast<std::size_t>(c)] * orig->motion[i][static_cast<std::size_t>(c)];
                    }
                }
            }
            const double veilRel = std::sqrt(sumSqV / std::max(sumSqO, 1e-12));
            const double tempRel = std::sqrt(sumSqK / std::max(sumSqKO, 1e-12));
            const double motRel = std::sqrt(sumSqM / std::max(sumSqMO, 1e-12));
            truth("cloud veil rel RMSE < 0.5%", veilRel < 0.005);
            truth("cloud temp rel RMSE < 0.5%", tempRel < 0.005);
            truth("cloud motion rel RMSE < 0.5%", motRel < 0.005);
        }
    }

    // 3. StillEarth + 33 steps
    {
        constexpr int kSteps = 32;
        BakedStillEarth orig;
        orig.earth = StillEarth::make(*relief);
        std::vector<double> turnings;
        for (int s = 0; s <= kSteps; ++s)
        {
            const double t = std::sqrt(std::max(0.0, 1.0 - static_cast<double>(s) / kSteps));
            turnings.push_back(t);
            orig.worlds.push_back(orig.earth->world(t));
        }
        orig.lives = orig.earth->lives(people, turnings);
        truth("saveStillEarth", store.saveStillEarth(*relief, orig, kSteps, {}, 5));
        const auto loaded = store.loadStillEarth(*relief, kSteps);
        truth("loadStillEarth", loaded.has_value() && loaded->earth != nullptr);
        if (loaded && loaded->earth)
        {
            near("still drowned exact", loaded->lives[kSteps].drowned, orig.lives[kSteps].drowned, 0);
            near("still noAir exact", loaded->lives[kSteps].noAir, orig.lives[kSteps].noAir, 0);
            near("still floodedKm2 exact", loaded->worlds[16].floodedKm2, orig.worlds[16].floodedKm2, 0);
            near("still seaRiseM London", loaded->earth->seaRiseM(51.5, -0.12, 0.5), orig.earth->seaRiseM(51.5, -0.12, 0.5), 1e-6);
            near("still changes precision", loaded->earth->changes(1080, 540), orig.earth->changes(1080, 540), 1e-4, 1e-4);
        }
    }

    // 4. StarPass ("dark" is ~0.3 s)
    {
        const PassingStar ps = imaginedPasses().front().star;
        const StarPass orig(ps, *relief, weather);
        truth("saveStarPass", store.saveStarPass(orig, 5));
        const auto loaded = store.loadStarPass(ps, weather);
        truth("loadStarPass", loaded != nullptr);
        if (loaded)
        {
            truth("starPass fate exact", loaded->fate() == orig.fate());
            truth("starPass keepsMoon exact", loaded->keepsMoon() == orig.keepsMoon());
            near("starPass leftDays", loaded->leftDays(), orig.leftDays(), 0);
            near("starPass world 10y", loaded->world(3650), orig.world(3650), 0);
            near("starPass celsius London", loaded->celsius(51.5, -0.12, 3650), orig.celsius(51.5, -0.12, 3650), 0.005, 0.06);
            near("starPass iceM", loaded->iceM(60, -20, 3650), orig.iceM(60, -20, 3650), 1e-9);
            near("starPass passage earth x", loaded->passage().at(1000).at[3].x, orig.passage().at(1000).at[3].x, 1e-9);
        }
    }

    // 5. SunYears ("sunout" is ~0.8 s)
    {
        const SunChange sc = imaginedSuns().front().change;
        const SunYears orig(sc, *relief, weather);
        truth("saveSunYears", store.saveSunYears(orig, 5));
        const auto loaded = store.loadSunYears(sc, weather);
        truth("loadSunYears", loaded != nullptr);
        if (loaded)
        {
            near("sunYears lastDays", loaded->lastDays(), orig.lastDays(), 0);
            near("sunYears world 5y", loaded->world(1825), orig.world(1825), 0);
            near("sunYears celsius Paris", loaded->celsius(48.85, 2.35, 1825), orig.celsius(48.85, 2.35, 1825), 0.005, 0.06);
            near("sunYears frozenSea", loaded->frozenSea(1825), orig.frozenSea(1825), 0);
        }
    }

    // 6. DarkYears (ries)
    {
        Preset ries{};
        for (const Preset &p : presets())
            if (std::strcmp(p.id, "ries") == 0)
                ries = p;
        const Simulation sim(ries.scenario);
        const DarkSpread orig = darkYearsOf(sim, *relief, weather, ries.latitudeDeg, ries.longitudeDeg);
        truth("darkYearsOf ries", orig.best != nullptr);
        truth("saveDarkRock", store.saveDarkRock(ries.scenario, ries.latitudeDeg, ries.longitudeDeg, orig, 5));
        const auto loaded = store.loadDarkRock(ries.scenario, ries.latitudeDeg, ries.longitudeDeg, weather);
        truth("loadDarkRock", loaded.has_value() && loaded->best != nullptr);
        if (loaded && loaded->best && orig.best)
        {
            near("dark coldestWorld", loaded->best->coldestWorld(), orig.best->coldestWorld(), 0);
            near("dark light 100d", loaded->best->light(100), orig.best->light(100), 1e-9);
            near("dark celsius", loaded->best->celsius(48.8, 10.5, 300), orig.best->celsius(48.8, 10.5, 300), 0.005, 0.06);
        }
    }

    // 7. Comet (compact 3-piece comet with sky + reach)
    {
        CometScenario cs = imaginedComets().front().scenario;
        cs.pieces = 3;
        const auto depth = [&relief](double lat, double lon) {
            const Place p = relief->at(lat, lon);
            return p.ocean ? std::clamp(std::round(-p.heightM / 10) * 10, 10.0, 11000.0) : 0.0;
        };
        BakedComet orig;
        orig.comet = std::make_shared<Comet>(cs, depth);
        orig.comet->workOutSky();
        orig.reach = orig.comet->reach(&people);
        truth("saveComet", store.saveComet(orig, 5));
        const auto loaded = store.loadComet(cs, depth);
        truth("loadComet", loaded.has_value() && loaded->comet != nullptr);
        if (loaded && loaded->comet)
        {
            near("comet toll killed exact", loaded->reach.toll.killed, orig.reach.toll.killed, 0);
            truth("comet rings count", loaded->reach.rings.size() == orig.reach.rings.size());
            if (!orig.reach.rings.empty() && !loaded->reach.rings.empty())
            {
                near("comet ring 0 people exact", loaded->reach.rings[0].people, orig.reach.rings[0].people, 0);
                near("comet ring 0 killed exact", loaded->reach.rings[0].killed, orig.reach.rings[0].killed, 0);
                truth("comet ring 0 name valid", std::strcmp(loaded->reach.rings[0].zone.name, orig.reach.rings[0].zone.name) == 0);
            }
            const auto ha = orig.comet->at(40.4, -3.7), hb = loaded->comet->at(40.4, -3.7);
            near("comet at() killed", hb.killed, ha.killed, 1e-9);
        }
    }

    // 8. Winter::peopleOf
    {
        const std::vector<float> orig = Winter::peopleOf(people);
        truth("saveWinterPeople", store.saveWinterPeople(people, orig, 5));
        const auto loaded = store.loadWinterPeople(people);
        truth("loadWinterPeople", loaded.has_value() && *loaded == orig);
    }

    // 9. Sea::Chart round trip
    {
        truth("bakeSeaChart 384", bakeSeaChart(store, 384, relief, 5));
        const std::string prevRo = BakeStore::global().readOnlyDir();
        const std::string prevRw = BakeStore::global().cacheDir();
        const std::string prevSt = BakeStore::global().stamp();
        BakeStore::global().configure(dir.string(), "", "");
        Sea::clearChartCache();
        Scenario wr{2000, 3000, 20000, 45, 2500, 4000, 0};
        const Simulation sim(wr);
        const SeaSettings cfg{.hours = 0.2, .columns = 384, .snapshotSeconds = 180};
        Sea fromBake(wr, 35.0, 145.0, relief, SeaSource::fromLaws(sim), cfg);
        while (!fromBake.progress().finished)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        BakeStore::global().configure("", "", "");
        Sea::clearChartCache();
        Sea fromLive(wr, 35.0, 145.0, relief, SeaSource::fromLaws(sim), cfg);
        while (!fromLive.progress().finished)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        near("sea chart baked matches live", fromBake.heightAt(35.0, 145.0, 600), fromLive.heightAt(35.0, 145.0, 600), 1e-9);
        BakeStore::global().configure(prevRo, prevRw, prevSt);
    }

    // 10. FluidRun (giant at cellsAcross=3 for fast test runtime)
    {
        Scenario giantSc;
        for (const Preset &p : presets())
            if (std::strcmp(p.id, "giant") == 0)
                giantSc = p.scenario;
        FluidSettings fs = FluidRun::settings(giantSc, 3.0);
        fs.threads = 4;
        FluidRun orig(giantSc, fs);
        while (!orig.progress().finished)
            std::this_thread::sleep_for(std::chrono::milliseconds(15));
        truth("FluidRun finished", orig.progress().finished && orig.air() != nullptr);
        truth("saveFluid", store.saveFluid(orig, 5, 40));
        const auto loaded = store.loadFluid(giantSc, 3.0);
        truth("loadFluid", loaded != nullptr && loaded->progress().finished && loaded->air() != nullptr);
        if (loaded && loaded->air() && orig.air())
        {
            const FluidProgress pa = orig.progress(), pb = loaded->progress();
            near("fluid widestCavityM exact", pb.widestCavityM, pa.widestCavityM, 0);
            near("fluid rimDiameterM exact", pb.rimDiameterM, pa.rimDiameterM, 0);
            near("fluid meltedKg exact", pb.meltedKg, pa.meltedKg, 0);
            near("fluid escapedKg exact", pb.escapedKg, pa.escapedKg, 0);
            truth("fluid zones count match", loaded->zones().size() == orig.zones().size());
            truth("fluid risks count match", loaded->risks().size() == orig.risks().size());
            const auto wa = orig.air()->worldAt(1800), wb = loaded->air()->worldAt(1800);
            truth("fluid air worldAt valid", wa.has_value() && wb.has_value());
            if (wa && wb)
                near("fluid air worldAt airK exact", wb->airK, wa->airK, 1e-6);
            FluidMesh ma, mb;
            const double tMid = 0.5 * pa.until;
            orig.mesh(tMid, ma, 2);
            loaded->mesh(tMid, mb, 2);
            truth("fluid mesh produces vertices", !mb.vertices.empty() && !mb.triangles.empty());
            near("fluid mesh vertex count within 2%", static_cast<double>(mb.vertices.size()), static_cast<double>(ma.vertices.size()), 0.02);
        }
    }

    // 11. Sea (quake + estimated crater wave, cols=384, hours=2 for fast runtime)
    {
        const auto faults = Faults::load("Content/Data/Faults.bin");
        FamousQuake tohoku{};
        for (const FamousQuake &q : famousQuakes())
            if (std::strcmp(q.id, "tohoku2011") == 0)
                tohoku = q;
        const Quake q(tohoku.scenario, tohoku.latitudeDeg, tohoku.longitudeDeg, faults ? &*faults : nullptr);
        const SeaSettings cfg{.hours = 2.0, .columns = 384, .snapshotSeconds = 180};
        Sea orig(Scenario(), tohoku.latitudeDeg, tohoku.longitudeDeg, relief, q.sea(), cfg);
        while (!orig.progress().finished)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        const BakeKey key = BakeStore::seaQuakeKey(tohoku.scenario, tohoku.latitudeDeg, tohoku.longitudeDeg,
                                                   q.onKnownPlate(), cfg.columns, cfg.hours);
        truth("saveSea quake", store.saveSea(key, orig, 5, true));
        const auto loaded = store.loadSea(key, Scenario(), tohoku.latitudeDeg, tohoku.longitudeDeg, relief, cfg);
        truth("loadSea quake", loaded != nullptr && loaded->progress().finished);
        if (loaded)
        {
            const SeaAt a = orig.at(38.268, 140.872), b = loaded->at(38.268, 140.872); // Sendai
            near("sea quake Sendai peakM < 0.2%", b.peakM.best, a.peakM.best, 0.002);
            near("sea quake Sendai shoreM < 0.2%", b.shoreM.best, a.shoreM.best, 0.002);
            truth("sea quake Sendai arrival <= 2 s", std::abs(b.arrivalSeconds - a.arrivalSeconds) <= 2.1);
            std::vector<float> ha, hb;
            orig.heights(3600, 180, 90, ha, false);
            loaded->heights(3600, 180, 90, hb, false);
            truth("sea quake heights size match", ha.size() == hb.size());
        }
    }
    {
        Preset elt{};
        for (const Preset &p : presets())
            if (std::strcmp(p.id, "eltanin") == 0)
                elt = p;
        const Simulation sim(elt.scenario);
        const SeaSettings cfg{.hours = 2.0, .columns = 384, .snapshotSeconds = 180};
        Sea orig(elt.scenario, elt.latitudeDeg, elt.longitudeDeg, relief, SeaSource::fromLaws(sim), cfg);
        while (!orig.progress().finished)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        const BakeKey key = BakeStore::seaRockKey(elt.scenario, elt.latitudeDeg, elt.longitudeDeg, cfg.columns, 0.0, cfg.hours);
        truth("saveSea eltanin estimate", store.saveSea(key, orig, 5, true));
        const auto loaded = store.loadSea(key, elt.scenario, elt.latitudeDeg, elt.longitudeDeg, relief, cfg);
        truth("loadSea eltanin estimate", loaded != nullptr && loaded->progress().craterWave == orig.progress().craterWave);
        if (loaded)
        {
            const SeaAt a = orig.at(-55.0, -70.0), b = loaded->at(-55.0, -70.0);
            near("sea eltanin peakM < 0.5%", b.peakM.best, a.peakM.best, 0.005);
            near("sea eltanin shoreM < 0.5%", b.shoreM.best, a.shoreM.best, 0.005);
            const Sea::Crest ca = orig.crest(180, 90), cb = loaded->crest(180, 90);
            near("sea eltanin crest period", cb.periodSeconds, ca.periodSeconds, 1e-6);
            truth("sea eltanin crest size", cb.metres.size() == ca.metres.size());
        }
    }

    // 12. SuddenStop + Toll (along=20, hours=4 for fast runtime)
    {
        const auto still = StillEarth::make(*relief);
        const StopSettings cfg{.hours = 4.0, .along = 20, .threads = 4};
        SuddenStop orig(relief, still, 0.0, cfg);
        while (!orig.progress().finished)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        const auto ext = orig.extremes();
        const SuddenStop::Toll toll = SuddenStop::toll(*ext, *relief, people, 0.0);
        truth("saveSuddenStop", store.saveSuddenStop(*relief, orig, toll, 5));
        const auto loaded = store.loadSuddenStop(relief, still, 0.0, cfg);
        truth("loadSuddenStop", loaded.has_value() && loaded->stop != nullptr && loaded->toll.has_value());
        if (loaded && loaded->stop && loaded->toll)
        {
            near("stop toll thrown exact", loaded->toll->thrown, toll.thrown, 0);
            near("stop toll flooded exact", loaded->toll->flooded, toll.flooded, 0);
            near("stop toll blown exact", loaded->toll->blown, toll.blown, 0);
            const auto wa = orig.whole(7200), wb = loaded->stop->whole(7200);
            near("stop whole landWet exact", wb.landWet, wa.landWet, 1e-9);
            near("stop whole airMovingJ exact", wb.airMovingJ, wa.airMovingJ, 1e-9);
            const auto ha = orig.at(0.0, -50.0, 7200), hb = loaded->stop->at(0.0, -50.0, 7200);
            near("stop at windEast < 0.2%", hb.windEastMps, ha.windEastMps, 0.002);
            near("stop at waterM < 0.5%", hb.waterM, ha.waterM, 0.005);
            const auto hsA = orig.at(0.0, 10.0, 7200), hsB = loaded->stop->at(0.0, 10.0, 7200);
            if (hsA.waterM > 5.0)
                near("stop shallow waterM < 0.5%", hsB.waterM, hsA.waterM, 0.005);
            const auto exA = orig.extremes(), exB = loaded->stop->extremes();
            near("stop extremes strongest exact", exB->strongestMps(10.0, 20.0), exA->strongestMps(10.0, 20.0), 1e-6);
        }
    }

    // 13. Tides + Toll (cols=192, days=2 for fast runtime)
    {
        NearMoon m = imaginedMoons().front().moon;
        m.comesDays = 0.5;
        m.days = 2.0;
        const TideSettings cfg{.columns = 192, .threads = 4};
        Tides orig(relief, m, cfg);
        while (!orig.progress().finished)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        const auto ext = orig.extremes();
        const Tides::Toll toll = Tides::toll(*ext, *relief, people);
        truth("saveTides", store.saveTides(*relief, orig, toll, 5));
        const auto loaded = store.loadTides(relief, m, cfg);
        truth("loadTides", loaded.has_value() && loaded->tides != nullptr && loaded->toll.has_value());
        if (loaded && loaded->tides && loaded->toll)
        {
            near("tides toll flooded exact", loaded->toll->flooded, toll.flooded, 0);
            near("tides toll wet exact", loaded->toll->wet, toll.wet, 0);
            near("tides toll land exact", loaded->toll->land, toll.land, 0);
            const auto wa = orig.whole(100000), wb = loaded->tides->whole(100000);
            near("tides whole landWet exact", wb.landWet, wa.landWet, 1e-9);
            const auto exA = orig.extremes(), exB = loaded->tides->extremes();
            near("tides extremes spinWatts exact", exB->spinWatts, exA->spinWatts, 0);
            near("tides extremes highestM exact", exB->highestM(51.5, 0.0), exA->highestM(51.5, 0.0), 1e-6);
            const auto ha = orig.at(0.0, -30.0, 120000), hb = loaded->tides->at(0.0, -30.0, 120000);
            near("tides at seaM < 0.5%", hb.seaM, ha.seaM, 0.005);
            const auto wvA = orig.wave(0.0, -30.0, m.passesS() / 2, 2), wvB = loaded->tides->wave(0.0, -30.0, m.passesS() / 2, 2);
            near("tides wave metres < 0.5%", wvB.metres, wvA.metres, 0.005);
            const auto stA = orig.story(19.08, 72.88), stB = loaded->tides->story(19.08, 72.88);
            near("tides story deepestM < 0.5%", stB.deepestM, stA.deepestM, 0.005);
            near("tides story fastestMps < 0.5%", stB.fastestMps, stA.fastestMps, 0.005);
        }
    }
}

int main(int argc, char **argv)
{
    if (argc == 5 && std::strcmp(argv[1], "--worker") == 0)
        return runWorker(argv[2], std::atoi(argv[3]), std::atoi(argv[4]));

    const fs::path root = fs::temp_directory_path() / ("impactor_bake_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::error_code ec;
    fs::create_directories(root, ec);

    testStamp(root);
    testDamagedAndUntrusted(root);
    testEvictionAndFolders(root);
    testForeignLetters(root);
    testKeysForgiveRounding();
    testTwoProcesses(argv[0], root);
    testRoundTrips(root);

    fs::remove_all(root, ec);
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures > 0 ? 1 : 0;
}
