#include "ImpactCore/Bake.h"

#include "ImpactCore/Reentry.h"
#include "BakeIO.h"
#include "ZstdCodec.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <thread>

#ifdef _WIN32
extern "C" __declspec(dllimport) unsigned long __stdcall GetCurrentProcessId(void);
#else
#include <unistd.h>
#endif

namespace impact
{
namespace
{
namespace fs = std::filesystem;
using namespace bakeio;

constexpr char kMagic[4] = {'I', 'M', 'P', 'B'};
constexpr std::uint16_t kContainerVersion = 1;
constexpr std::size_t kHeaderBytes = 64;
constexpr std::uint16_t kFlagZstd = 1;

constexpr std::uint16_t kBlastFormat = 1;
constexpr std::uint16_t kCloudFormat = 1;
constexpr std::uint16_t kStillFormat = 1;
constexpr std::uint16_t kStarPassFormat = 1;
constexpr std::uint16_t kSunYearsFormat = 1;
constexpr std::uint16_t kDarkYearsFormat = 1;
constexpr std::uint16_t kCometFormat = 1;
constexpr std::uint16_t kWinterPeopleFormat = 1;
constexpr std::uint16_t kSeaChartFormat = 1;
constexpr std::uint16_t kFluidFormat = 1;
constexpr std::uint16_t kSeaFormat = 1;
constexpr std::uint16_t kSuddenStopFormat = 1;
constexpr std::uint16_t kTidesFormat = 1;

// Folders come in and go out as UTF-8. Windows would take a plain std::string for its own code page.
fs::path pathOf(const std::string &utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }
std::string textOf(const fs::path &path)
{
    const std::u8string text = path.u8string();
    return std::string(text.begin(), text.end());
}

std::uint64_t currentPid()
{
#ifdef _WIN32
    return static_cast<std::uint64_t>(GetCurrentProcessId());
#else
    return static_cast<std::uint64_t>(getpid());
#endif
}

const char *kindName(BakeKind kind)
{
    switch (kind)
    {
    case BakeKind::Blast: return "blast";
    case BakeKind::Cloud: return "cloud";
    case BakeKind::StillEarth: return "still";
    case BakeKind::StarPass: return "pass";
    case BakeKind::SunYears: return "sun";
    case BakeKind::DarkYears: return "dark";
    case BakeKind::Comet: return "comet";
    case BakeKind::WinterPeople: return "winter";
    case BakeKind::SeaChart: return "chart";
    case BakeKind::Fluid: return "fluid";
    case BakeKind::Sea: return "sea";
    case BakeKind::SuddenStop: return "stop";
    case BakeKind::Tides: return "tides";
    }
    return "item";
}

BakeKey finishKey(BakeKind kind, std::uint16_t formatVersion, Sha256 &sha)
{
    const auto full = sha.finish();
    BakeKey key;
    key.kind = kind;
    key.formatVersion = formatVersion;
    std::memcpy(key.hash.data(), full.data(), key.hash.size());
    return key;
}

void hashScenario(Sha256 &sha, const Scenario &s)
{
    sha.updateDouble(s.diameterM);
    sha.updateDouble(s.densityKgM3);
    sha.updateDouble(s.speedMps);
    sha.updateDouble(s.angleDeg);
    sha.updateDouble(s.targetDensityKgM3);
    sha.updateDouble(s.waterDepthM);
    sha.updateDouble(s.strengthPa);
}

void hashCometScenario(Sha256 &sha, const CometScenario &s)
{
    hashScenario(sha, s.piece);
    sha.updateDouble(s.latitudeDeg);
    sha.updateDouble(s.longitudeDeg);
    sha.updateDouble(s.headingDeg);
    sha.updateI32(s.pieces);
    sha.updateBool(s.circling);
    sha.updateDouble(s.seconds);
}

void hashRelief(Sha256 &sha, const Relief &relief)
{
    const int cols = relief.columns(), rows = relief.rows();
    sha.updateI32(cols);
    sha.updateI32(rows);
    if (cols <= 0 || rows <= 0)
        return;
    // Strided sample across the entire grid (~1024 cells) so synthetic test reliefs never collide.
    const int sx = std::max(1, cols / 32), sy = std::max(1, rows / 32);
    for (int y = 0; y < rows; y += sy)
        for (int x = 0; x < cols; x += sx)
        {
            const Place p = relief.cell(x, y);
            sha.updateBool(p.ocean);
            sha.updateDouble(p.heightM);
        }
}

void hashPeople(Sha256 &sha, const People &people)
{
    sha.updateDouble(people.total());
    sha.updateI32(people.tileRows());
}

bool isTextExtension(const std::string &ext)
{
    return ext == ".h" || ext == ".hpp" || ext == ".c" || ext == ".cpp" || ext == ".inc" || ext == ".tsv" || ext == ".txt";
}

bool hashFileForStamp(Sha256 &sha, const fs::path &path, const std::string &relPath)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return false;
    std::vector<char> raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad())
        return false;
    const std::string ext = textOf(path.extension());
    std::vector<std::uint8_t> norm;
    const void *bytes = raw.data();
    std::size_t len = raw.size();
    if (isTextExtension(ext))
    {
        norm.reserve(raw.size());
        for (std::size_t i = 0; i < raw.size(); ++i)
        {
            if (raw[i] == '\r')
            {
                if (i + 1 < raw.size() && raw[i + 1] == '\n')
                    continue;
                norm.push_back(static_cast<std::uint8_t>('\n'));
            }
            else
                norm.push_back(static_cast<std::uint8_t>(raw[i]));
        }
        bytes = norm.data();
        len = norm.size();
    }
    sha.update(relPath.data(), relPath.size());
    sha.updateU8(0);
    sha.updateU64(static_cast<std::uint64_t>(len));
    if (len > 0)
        sha.update(bytes, len);
    return true;
}

std::string toHex(const std::uint8_t *data, std::size_t n)
{
    static constexpr char digits[] = "0123456789abcdef";
    std::string out(n * 2, '0');
    for (std::size_t i = 0; i < n; ++i)
    {
        out[2 * i] = digits[data[i] >> 4];
        out[2 * i + 1] = digits[data[i] & 0x0f];
    }
    return out;
}

bool readAllBytes(const fs::path &path, std::vector<std::uint8_t> &out)
{
    std::error_code ec;
    const auto sz = fs::file_size(path, ec);
    if (ec || sz < kHeaderBytes || sz > 512ull * 1024 * 1024)
        return false;
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return false;
    out.resize(static_cast<std::size_t>(sz));
    in.read(reinterpret_cast<char *>(out.data()), static_cast<std::streamsize>(out.size()));
    return in.good() && static_cast<std::size_t>(in.gcount()) == out.size();
}

void writeHeader(std::uint8_t hdr[kHeaderBytes], const BakeKey &key, std::uint16_t flags, std::uint64_t rawBytes,
                 std::uint64_t compBytes, const void *payload)
{
    std::memset(hdr, 0, kHeaderBytes);
    std::memcpy(hdr, kMagic, 4);
    const auto put16 = [&](std::size_t off, std::uint16_t v) {
        hdr[off] = static_cast<std::uint8_t>(v);
        hdr[off + 1] = static_cast<std::uint8_t>(v >> 8);
    };
    const auto put64 = [&](std::size_t off, std::uint64_t v) {
        for (int i = 0; i < 8; ++i)
            hdr[off + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(v >> (8 * i));
    };
    put16(4, kContainerVersion);
    put16(6, static_cast<std::uint16_t>(key.kind));
    put16(8, key.formatVersion);
    put16(10, flags);
    // 12..15 reserved = 0
    std::memcpy(hdr + 16, key.hash.data(), 16);
    put64(32, rawBytes);
    put64(40, compBytes);

    Sha256 sha;
    sha.update(hdr, 48);
    if (compBytes > 0)
        sha.update(payload, static_cast<std::size_t>(compBytes));
    const auto digest = sha.finish();
    std::memcpy(hdr + 48, digest.data(), 16);
}

bool validStampString(const std::string &s)
{
    if (s.size() != 32)
        return false;
    for (char c : s)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
            return false;
    return true;
}
} // namespace

// ---------------------------------------------------------------- friend codec

struct BakeCodec
{
    static void writeBlast(BinWriter &w, const BlastMap &map)
    {
        w.f64(map.m_cellM);
        w.f64(map.m_reachM);
        w.f64(map.m_shortM);
        w.u16(static_cast<std::uint16_t>(BlastMap::kBearings));
        w.u16(static_cast<std::uint16_t>(BlastMap::kRings));
        const std::size_t n = map.m_table.size();
        std::vector<float> p(n), wind(n), arr(n);
        for (std::size_t i = 0; i < n; ++i)
        {
            p[i] = map.m_table[i].overpressurePa;
            wind[i] = map.m_table[i].windMps;
            arr[i] = map.m_table[i].arrivalSeconds;
        }
        w.shuffledF32(p.data(), n);
        w.shuffledF32(wind.data(), n);
        w.shuffledF32(arr.data(), n);
        w.shuffledF32(map.m_strongest.data(), map.m_strongest.size());
        w.shuffledF32(map.m_first.data(), map.m_first.size());
    }

    static std::shared_ptr<const BlastMap> readBlast(BinReader &r)
    {
        std::shared_ptr<BlastMap> map(new BlastMap);
        map->m_cellM = r.f64();
        map->m_reachM = r.f64();
        map->m_shortM = r.f64();
        const std::uint16_t bearings = r.u16();
        const std::uint16_t rings = r.u16();
        if (!r.ok() || bearings != BlastMap::kBearings || rings != BlastMap::kRings ||
            !allFinite(map->m_cellM, map->m_reachM, map->m_shortM) || !(map->m_cellM > 0) || !(map->m_reachM > 0))
            return nullptr;
        const std::size_t n = static_cast<std::size_t>(bearings) * static_cast<std::size_t>(rings);
        std::vector<float> p(n), wind(n), arr(n);
        if (!r.shuffledF32(p.data(), n) || !r.shuffledF32(wind.data(), n) || !r.shuffledF32(arr.data(), n))
            return nullptr;
        map->m_table.resize(n);
        for (std::size_t i = 0; i < n; ++i)
        {
            if (!std::isfinite(p[i]) || !std::isfinite(wind[i]) || !std::isfinite(arr[i]))
                return nullptr;
            map->m_table[i] = {p[i], wind[i], arr[i]};
        }
        map->m_strongest.resize(rings);
        map->m_first.resize(rings);
        if (!r.shuffledF32(map->m_strongest.data(), rings) || !r.shuffledF32(map->m_first.data(), rings) || !r.atEnd())
            return nullptr;
        for (std::size_t i = 0; i < rings; ++i)
            if (!std::isfinite(map->m_strongest[i]) || !std::isfinite(map->m_first[i]))
                return nullptr;
        return map;
    }

    static bool writeCloud(BinWriter &w, const CloudFilm &film, int bitsMatter, int bitsMotion)
    {
        constexpr int C = CloudFilm::kColumns, R = CloudFilm::kRows;
        const std::size_t F = film.frames.size();
        const std::size_t slice = static_cast<std::size_t>(C) * static_cast<std::size_t>(R);
        if (F == 0 || F > 256 || film.matter.size() != F * slice || film.motion.size() != F * slice)
            return false;
        const int bm = std::clamp(bitsMatter, 8, 12);
        const int bv = std::clamp(bitsMotion, 8, 12);
        w.u16(static_cast<std::uint16_t>(C));
        w.u16(static_cast<std::uint16_t>(R));
        w.u16(static_cast<std::uint16_t>(F));
        w.u8(static_cast<std::uint8_t>(bm));
        w.u8(static_cast<std::uint8_t>(bv));
        w.f64(film.power);

        // Identify duplicate voxel slices (e.g. bounced late frames).
        std::vector<std::uint16_t> sameAs(F, 0xFFFFu);
        std::vector<std::size_t> uniqueFrames;
        for (std::size_t f = 0; f < F; ++f)
        {
            for (std::size_t prev : uniqueFrames)
            {
                if (std::memcmp(&film.matter[f * slice], &film.matter[prev * slice], slice * sizeof(CloudFilm::Point)) == 0 &&
                    std::memcmp(&film.motion[f * slice], &film.motion[prev * slice], slice * sizeof(CloudFilm::Point)) == 0)
                {
                    sameAs[f] = static_cast<std::uint16_t>(prev);
                    break;
                }
            }
            if (sameAs[f] == 0xFFFFu)
                uniqueFrames.push_back(f);
        }

        for (std::size_t f = 0; f < F; ++f)
        {
            const CloudFilm::Frame &fr = film.frames[f];
            w.u16(sameAs[f]);
            w.f64(fr.seconds);
            w.f64(fr.radiusM);
            w.f64(fr.baseM);
            w.f64(fr.topM);
            w.f64(fr.cloudRadiusM);
            w.f64(fr.cloudTopM);
            w.f64(fr.hottestK);
            w.f64(fr.thinK);
            w.f64(fr.fogRadiusM);
            w.f64(fr.fogTopM);
            w.f64(fr.smokeRadiusM);
            w.f64(fr.smokeTopM);
            w.f64(fr.smokeMiddleM);
            w.f64(fr.cellM);
            w.f64(fr.footM);
            w.f64(fr.skinK);
        }

        const std::size_t U = uniqueFrames.size();
        const std::size_t total = U * slice;
        const std::uint32_t maxCodeM = (1u << bm) - 1u;
        const std::uint32_t maxCodeV = (1u << bv) - 1u;
        const int zeroV = 1 << (bv - 1), halfV = zeroV - 1;

        std::vector<std::uint8_t> m8;
        std::vector<std::uint16_t> m16;
        std::vector<std::uint8_t> v8;
        std::vector<std::uint16_t> v16;
        if (bm == 8)
            m8.resize(total * 4);
        else
            m16.resize(total * 4);
        if (bv == 8)
            v8.resize(total * 3);
        else
            v16.resize(total * 3);

        for (std::size_t u = 0; u < U; ++u)
        {
            const std::size_t f = uniqueFrames[u];
            float maxM[3] = {1e-20f, 1e-20f, 1e-20f};
            float minK = 1e9f, maxK = -1e9f;
            float maxV[3] = {1e-6f, 1e-6f, 1e-6f};
            std::uint8_t eddySigned = 0;
            for (std::size_t j = 0; j < slice; ++j)
            {
                const auto &mp = film.matter[f * slice + j];
                const auto &vp = film.motion[f * slice + j];
                for (int c = 0; c < 3; ++c)
                    maxM[c] = std::max(maxM[c], mp[static_cast<std::size_t>(c)]);
                minK = std::min(minK, mp[3]);
                maxK = std::max(maxK, mp[3]);
                for (int c = 0; c < 3; ++c)
                    maxV[c] = std::max(maxV[c], std::abs(vp[static_cast<std::size_t>(c)]));
                if (vp[2] < 0.f)
                    eddySigned = 1;
            }
            if (!(minK <= maxK))
                minK = 0.f, maxK = 1.f;
            const float spanK = std::max(maxK - minK, 1.f);
            for (int c = 0; c < 3; ++c)
                w.f32(maxM[c]);
            w.f32(minK);
            w.f32(spanK);
            for (int c = 0; c < 3; ++c)
                w.f32(maxV[c]);
            w.u8(eddySigned);

            for (std::size_t j = 0; j < slice; ++j)
            {
                const auto &mp = film.matter[f * slice + j];
                const auto &vp = film.motion[f * slice + j];
                const std::size_t idx = u * slice + j;
                for (int c = 0; c < 3; ++c)
                {
                    const float norm = std::clamp(mp[static_cast<std::size_t>(c)] / maxM[c], 0.f, 1.f);
                    const auto code = static_cast<std::uint16_t>(std::lround(static_cast<float>(maxCodeM) * std::cbrt(norm)));
                    if (bm == 8)
                        m8[static_cast<std::size_t>(c) * total + idx] = static_cast<std::uint8_t>(code);
                    else
                        m16[static_cast<std::size_t>(c) * total + idx] = code;
                }
                {
                    const float norm = std::clamp((mp[3] - minK) / spanK, 0.f, 1.f);
                    const auto code = static_cast<std::uint16_t>(std::lround(static_cast<float>(maxCodeM) * std::sqrt(norm)));
                    if (bm == 8)
                        m8[3 * total + idx] = static_cast<std::uint8_t>(code);
                    else
                        m16[3 * total + idx] = code;
                }
                for (int c = 0; c < 3; ++c)
                {
                    const float val = vp[static_cast<std::size_t>(c)];
                    std::uint16_t code = 0;
                    if (c < 2 || eddySigned != 0)
                    {
                        const float s = std::clamp(val / maxV[c], -1.f, 1.f);
                        code = static_cast<std::uint16_t>(std::clamp<long>(std::lround(static_cast<float>(zeroV) + static_cast<float>(halfV) * s), 0, static_cast<long>(maxCodeV)));
                    }
                    else
                    {
                        const float s = std::clamp(val / maxV[c], 0.f, 1.f);
                        code = static_cast<std::uint16_t>(std::lround(static_cast<float>(maxCodeV) * s));
                    }
                    if (bv == 8)
                        v8[static_cast<std::size_t>(c) * total + idx] = static_cast<std::uint8_t>(code);
                    else
                        v16[static_cast<std::size_t>(c) * total + idx] = code;
                }
            }
        }
        // 2D Average spatial predictor (Left+Up)/2 per frame/channel shrinks smooth radial/vertical cloud gradients.
        const auto diff8 = [&](std::vector<std::uint8_t> &buf, std::size_t chs) {
            constexpr std::size_t W = static_cast<std::size_t>(CloudFilm::kColumns);
            constexpr std::size_t H = static_cast<std::size_t>(CloudFilm::kRows);
            for (std::size_t ch = 0; ch < chs; ++ch)
                for (std::size_t u = 0; u < U; ++u)
                {
                    std::uint8_t *p = &buf[ch * total + u * slice];
                    for (std::size_t y = H; y-- > 0;)
                        for (std::size_t x = W; x-- > 0;)
                        {
                            const std::size_t j = y * W + x;
                            if (x == 0 && y == 0)
                                continue;
                            const int pred = y == 0 ? p[j - 1] : x == 0 ? p[j - W] : (static_cast<int>(p[j - 1]) + static_cast<int>(p[j - W])) >> 1;
                            p[j] = static_cast<std::uint8_t>(static_cast<int>(p[j]) - pred);
                        }
                }
        };
        const auto diff16 = [&](std::vector<std::uint16_t> &buf, std::size_t chs) {
            constexpr std::size_t W = static_cast<std::size_t>(CloudFilm::kColumns);
            constexpr std::size_t H = static_cast<std::size_t>(CloudFilm::kRows);
            for (std::size_t ch = 0; ch < chs; ++ch)
                for (std::size_t u = 0; u < U; ++u)
                {
                    std::uint16_t *p = &buf[ch * total + u * slice];
                    for (std::size_t y = H; y-- > 0;)
                        for (std::size_t x = W; x-- > 0;)
                        {
                            const std::size_t j = y * W + x;
                            if (x == 0 && y == 0)
                                continue;
                            const int pred = y == 0 ? p[j - 1] : x == 0 ? p[j - W] : (static_cast<int>(p[j - 1]) + static_cast<int>(p[j - W])) >> 1;
                            p[j] = zigzag16(static_cast<std::int16_t>(static_cast<int>(p[j]) - pred));
                        }
                }
        };
        if (bm == 8)
        {
            diff8(m8, 4);
            w.bytes(m8.data(), m8.size());
        }
        else
        {
            diff16(m16, 4);
            w.shuffledU16(m16.data(), m16.size());
        }
        if (bv == 8)
        {
            diff8(v8, 3);
            w.bytes(v8.data(), v8.size());
        }
        else
        {
            diff16(v16, 3);
            w.shuffledU16(v16.data(), v16.size());
        }
        return true;
    }

    static std::shared_ptr<const CloudFilm> readCloud(BinReader &r)
    {
        const std::uint16_t cols = r.u16();
        const std::uint16_t rows = r.u16();
        const std::uint16_t F = r.u16();
        const std::uint8_t bm = r.u8();
        const std::uint8_t bv = r.u8();
        const double power = r.f64();
        if (!r.ok() || cols != CloudFilm::kColumns || rows != CloudFilm::kRows || F == 0 || F > 256 ||
            bm < 8 || bm > 12 || bv < 8 || bv > 12 || !std::isfinite(power) || !(power > 0))
            return nullptr;

        auto film = std::make_shared<CloudFilm>();
        film->power = power;
        film->frames.resize(F);
        std::vector<std::uint16_t> sameAs(F);
        std::vector<std::size_t> uniqueFrames;
        for (std::size_t f = 0; f < F; ++f)
        {
            sameAs[f] = r.u16();
            if (!r.ok() || (sameAs[f] != 0xFFFFu && sameAs[f] >= f))
                return nullptr;
            if (sameAs[f] == 0xFFFFu)
                uniqueFrames.push_back(f);
            CloudFilm::Frame &fr = film->frames[f];
            fr.seconds = r.f64();
            fr.radiusM = r.f64();
            fr.baseM = r.f64();
            fr.topM = r.f64();
            fr.cloudRadiusM = r.f64();
            fr.cloudTopM = r.f64();
            fr.hottestK = r.f64();
            fr.thinK = r.f64();
            fr.fogRadiusM = r.f64();
            fr.fogTopM = r.f64();
            fr.smokeRadiusM = r.f64();
            fr.smokeTopM = r.f64();
            fr.smokeMiddleM = r.f64();
            fr.cellM = r.f64();
            fr.footM = r.f64();
            fr.skinK = r.f64();
            if (!r.ok() || !allFinite(fr.seconds, fr.radiusM, fr.baseM, fr.topM, fr.cloudRadiusM, fr.cloudTopM,
                                      fr.hottestK, fr.thinK, fr.fogRadiusM, fr.fogTopM, fr.smokeRadiusM, fr.smokeTopM,
                                      fr.smokeMiddleM, fr.cellM, fr.footM, fr.skinK))
                return nullptr;
        }

        const std::size_t U = uniqueFrames.size();
        struct Scales
        {
            float maxM[3], minK, spanK, maxV[3];
            std::uint8_t eddySigned;
        };
        std::vector<Scales> scales(U);
        for (std::size_t u = 0; u < U; ++u)
        {
            Scales &sc = scales[u];
            for (int c = 0; c < 3; ++c)
                sc.maxM[c] = r.f32();
            sc.minK = r.f32();
            sc.spanK = r.f32();
            for (int c = 0; c < 3; ++c)
                sc.maxV[c] = r.f32();
            sc.eddySigned = r.u8();
            if (!r.ok() || !allFinite(sc.maxM[0], sc.maxM[1], sc.maxM[2], sc.minK, sc.spanK, sc.maxV[0], sc.maxV[1], sc.maxV[2]) ||
                !(sc.maxM[0] > 0 && sc.maxM[1] > 0 && sc.maxM[2] > 0 && sc.spanK > 0 && sc.maxV[0] > 0 && sc.maxV[1] > 0 && sc.maxV[2] > 0))
                return nullptr;
        }

        const std::size_t slice = static_cast<std::size_t>(cols) * static_cast<std::size_t>(rows);
        const std::size_t total = U * slice;
        const float invM = 1.f / static_cast<float>((1u << bm) - 1u);
        const float invV = 1.f / static_cast<float>((1u << bv) - 1u);
        const int zeroV = 1 << (bv - 1), halfV = zeroV - 1;
        const float invHalfV = 1.f / static_cast<float>(halfV);

        std::vector<std::uint8_t> m8, v8;
        std::vector<std::uint16_t> m16, v16;
        if (bm == 8)
        {
            if (r.remaining() < total * 4)
                return nullptr;
            m8.resize(total * 4);
            if (!r.readBytes(m8.data(), m8.size()))
                return nullptr;
        }
        else
        {
            if (r.remaining() < total * 8)
                return nullptr;
            m16.resize(total * 4);
            if (!r.shuffledU16(m16.data(), m16.size()))
                return nullptr;
        }
        if (bv == 8)
        {
            if (r.remaining() < total * 3)
                return nullptr;
            v8.resize(total * 3);
            if (!r.readBytes(v8.data(), v8.size()))
                return nullptr;
        }
        else
        {
            if (r.remaining() < total * 6)
                return nullptr;
            v16.resize(total * 3);
            if (!r.shuffledU16(v16.data(), v16.size()))
                return nullptr;
        }
        if (!r.atEnd())
            return nullptr;

        const auto undiff8 = [&](std::vector<std::uint8_t> &buf, std::size_t chs) {
            constexpr std::size_t W = static_cast<std::size_t>(CloudFilm::kColumns);
            constexpr std::size_t H = static_cast<std::size_t>(CloudFilm::kRows);
            for (std::size_t ch = 0; ch < chs; ++ch)
                for (std::size_t u = 0; u < U; ++u)
                {
                    std::uint8_t *p = &buf[ch * total + u * slice];
                    for (std::size_t y = 0; y < H; ++y)
                        for (std::size_t x = 0; x < W; ++x)
                        {
                            const std::size_t j = y * W + x;
                            if (x == 0 && y == 0)
                                continue;
                            const int pred = y == 0 ? p[j - 1] : x == 0 ? p[j - W] : (static_cast<int>(p[j - 1]) + static_cast<int>(p[j - W])) >> 1;
                            p[j] = static_cast<std::uint8_t>(pred + static_cast<int>(p[j]));
                        }
                }
        };
        const auto undiff16 = [&](std::vector<std::uint16_t> &buf, std::size_t chs) {
            constexpr std::size_t W = static_cast<std::size_t>(CloudFilm::kColumns);
            constexpr std::size_t H = static_cast<std::size_t>(CloudFilm::kRows);
            for (std::size_t ch = 0; ch < chs; ++ch)
                for (std::size_t u = 0; u < U; ++u)
                {
                    std::uint16_t *p = &buf[ch * total + u * slice];
                    for (std::size_t y = 0; y < H; ++y)
                        for (std::size_t x = 0; x < W; ++x)
                        {
                            const std::size_t j = y * W + x;
                            if (x == 0 && y == 0)
                                continue;
                            const int pred = y == 0 ? p[j - 1] : x == 0 ? p[j - W] : (static_cast<int>(p[j - 1]) + static_cast<int>(p[j - W])) >> 1;
                            p[j] = static_cast<std::uint16_t>(pred + unzigzag16(p[j]));
                        }
                }
        };
        if (bm == 8)
            undiff8(m8, 4);
        else
            undiff16(m16, 4);
        if (bv == 8)
            undiff8(v8, 3);
        else
            undiff16(v16, 3);

        film->matter.resize(F * slice);
        film->motion.resize(F * slice);
        for (std::size_t u = 0; u < U; ++u)
        {
            const std::size_t f = uniqueFrames[u];
            const Scales &sc = scales[u];
            for (std::size_t j = 0; j < slice; ++j)
            {
                const std::size_t idx = u * slice + j;
                CloudFilm::Point mp{};
                for (int c = 0; c < 3; ++c)
                {
                    const std::uint16_t code = bm == 8 ? m8[static_cast<std::size_t>(c) * total + idx]
                                                       : m16[static_cast<std::size_t>(c) * total + idx];
                    const float t = static_cast<float>(code) * invM;
                    mp[static_cast<std::size_t>(c)] = sc.maxM[c] * t * t * t;
                }
                {
                    const std::uint16_t code = bm == 8 ? m8[3 * total + idx] : m16[3 * total + idx];
                    const float t = static_cast<float>(code) * invM;
                    mp[3] = sc.minK + sc.spanK * t * t;
                }
                CloudFilm::Point vp{};
                for (int c = 0; c < 3; ++c)
                {
                    const std::uint16_t code = bv == 8 ? v8[static_cast<std::size_t>(c) * total + idx]
                                                       : v16[static_cast<std::size_t>(c) * total + idx];
                    if (c < 2 || sc.eddySigned != 0)
                    {
                        const float t = static_cast<float>(static_cast<int>(code) - zeroV) * invHalfV;
                        vp[static_cast<std::size_t>(c)] = sc.maxV[c] * t;
                    }
                    else
                    {
                        const float t = static_cast<float>(code) * invV;
                        vp[static_cast<std::size_t>(c)] = sc.maxV[c] * t;
                    }
                }
                vp[3] = 0.f;
                film->matter[f * slice + j] = mp;
                film->motion[f * slice + j] = vp;
            }
        }
        for (std::size_t f = 0; f < F; ++f)
            if (sameAs[f] != 0xFFFFu)
            {
                const std::size_t src = sameAs[f];
                std::memcpy(&film->matter[f * slice], &film->matter[src * slice], slice * sizeof(CloudFilm::Point));
                std::memcpy(&film->motion[f * slice], &film->motion[src * slice], slice * sizeof(CloudFilm::Point));
            }
        return film;
    }

    static bool writeStillEarth(BinWriter &w, const BakedStillEarth &baked, int steps)
    {
        if (!baked.earth)
            return false;
        const StillEarth &e = *baked.earth;
        const std::size_t needTable = static_cast<std::size_t>(steps) + 1;
        if (baked.worlds.size() != needTable || baked.lives.size() != needTable)
            return false;
        w.i32(e.m_columns);
        w.i32(e.m_rows);
        w.i32(steps);
        for (int s = 0; s <= StillEarth::kSteps; ++s)
            w.f64(e.m_air[s]);
        // m_rise[0] is always 0; store m_rise[1..kSteps] losslessly as shuffled float32.
        const std::size_t gridCells = static_cast<std::size_t>(StillEarth::kWide) * static_cast<std::size_t>(StillEarth::kHigh);
        for (int s = 1; s <= StillEarth::kSteps; ++s)
        {
            if (e.m_rise[s].size() != gridCells)
                return false;
            w.shuffledF32(e.m_rise[s].data(), gridCells);
        }
        // m_changes in [0, 1] or 2.f: 16-bit uniform gives 7.6e-6 precision.
        const std::size_t n = e.m_changes.size();
        std::vector<std::uint16_t> q(n);
        for (std::size_t i = 0; i < n; ++i)
        {
            const float c = e.m_changes[i];
            q[i] = c > 1.f ? 65535u : static_cast<std::uint16_t>(std::lround(std::clamp(c, 0.f, 1.f) * 65534.f));
        }
        w.shuffledU16(q.data(), n);
        for (const StillEarth::Whole &wh : baked.worlds)
        {
            w.f64(wh.landShare);
            w.f64(wh.floodedKm2);
            w.f64(wh.driedKm2);
            w.f64(wh.highestRiseM);
            w.f64(wh.deepestFallM);
            w.f64(wh.airAtSeaKPa);
        }
        for (const StillEarth::Lives &lv : baked.lives)
        {
            w.f64(lv.drowned);
            w.f64(lv.noAir);
        }
        return true;
    }

    static std::optional<BakedStillEarth> readStillEarth(BinReader &r, const Relief &relief, int wantSteps)
    {
        const int cols = r.i32(), rows = r.i32(), steps = r.i32();
        if (!r.ok() || cols != relief.columns() || rows != relief.rows() || steps != wantSteps || steps < 0 || steps > 256)
            return std::nullopt;
        std::shared_ptr<StillEarth> e(new StillEarth);
        e->m_columns = cols;
        e->m_rows = rows;
        const std::size_t n = static_cast<std::size_t>(cols) * static_cast<std::size_t>(rows);
        e->m_ground.resize(n);
        for (int y = 0; y < rows; ++y)
            for (int x = 0; x < cols; ++x)
                e->m_ground[e->index(x, y)] = relief.cell(x, y);
        for (int s = 0; s <= StillEarth::kSteps; ++s)
        {
            e->m_air[s] = r.f64();
            if (!r.ok() || !std::isfinite(e->m_air[s]))
                return std::nullopt;
        }
        const std::size_t gridCells = static_cast<std::size_t>(StillEarth::kWide) * static_cast<std::size_t>(StillEarth::kHigh);
        e->m_rise[0].assign(gridCells, 0.f);
        for (int s = 1; s <= StillEarth::kSteps; ++s)
        {
            e->m_rise[s].resize(gridCells);
            if (!r.shuffledF32(e->m_rise[s].data(), gridCells))
                return std::nullopt;
            for (float v : e->m_rise[s])
                if (!std::isfinite(v))
                    return std::nullopt;
        }
        std::vector<std::uint16_t> q(n);
        if (!r.shuffledU16(q.data(), n))
            return std::nullopt;
        e->m_changes.resize(n);
        for (std::size_t i = 0; i < n; ++i)
            e->m_changes[i] = q[i] == 65535u ? 2.f : static_cast<float>(q[i]) / 65534.f;

        BakedStillEarth out;
        out.earth = e;
        const std::size_t count = static_cast<std::size_t>(steps) + 1;
        out.worlds.resize(count);
        for (StillEarth::Whole &wh : out.worlds)
        {
            wh.landShare = r.f64();
            wh.floodedKm2 = r.f64();
            wh.driedKm2 = r.f64();
            wh.highestRiseM = r.f64();
            wh.deepestFallM = r.f64();
            wh.airAtSeaKPa = r.f64();
            if (!r.ok() || !allFinite(wh.landShare, wh.floodedKm2, wh.driedKm2, wh.highestRiseM, wh.deepestFallM, wh.airAtSeaKPa))
                return std::nullopt;
        }
        out.lives.resize(count);
        for (StillEarth::Lives &lv : out.lives)
        {
            lv.drowned = r.f64();
            lv.noAir = r.f64();
            if (!r.ok() || !allFinite(lv.drowned, lv.noAir))
                return std::nullopt;
        }
        if (!r.atEnd())
            return std::nullopt;
        return out;
    }

    static void writeWarmYears(BinWriter &w, const WarmYears &wy)
    {
        w.f64(wy.m_usualWorld);
        w.f64(wy.m_usualWarmest);
        w.f64(wy.m_usualColdest);
        w.f64(wy.m_startOfYear);

        constexpr std::size_t cells = static_cast<std::size_t>(Climate::kCells);
        std::vector<float> usual(cells * 12);
        for (std::size_t i = 0; i < cells; ++i)
            for (std::size_t m = 0; m < 12; ++m)
                usual[m * cells + i] = wy.m_usual[i][m];
        w.shuffledF32(usual.data(), usual.size());

        w.u32(static_cast<std::uint32_t>(wy.m_whole.size()));
        for (const WarmYears::Whole &wh : wy.m_whole)
        {
            w.f64(wh.days);
            w.f64(wh.world);
            w.f64(wh.frozenSea);
        }

        const std::size_t maps = wy.m_maps.size();
        w.u32(static_cast<std::uint32_t>(maps));
        for (const WarmYears::Map &m : wy.m_maps)
        {
            w.f64(m.days);
            w.f32(m.fades);
        }
        // Temporal delta of warmth and ice across maps is lossless and shrinks ~2x.
        std::vector<std::int16_t> prevW(cells, 0), delW(maps * cells);
        std::vector<std::uint8_t> prevI(cells, 0), delI(maps * cells);
        for (std::size_t k = 0; k < maps; ++k)
        {
            const WarmYears::Map &m = wy.m_maps[k];
            for (std::size_t i = 0; i < cells; ++i)
            {
                delW[k * cells + i] = static_cast<std::int16_t>(static_cast<std::uint16_t>(m.warmth[i]) - static_cast<std::uint16_t>(prevW[i]));
                prevW[i] = m.warmth[i];
                delI[k * cells + i] = static_cast<std::uint8_t>(m.ice[i] - prevI[i]);
                prevI[i] = m.ice[i];
            }
        }
        w.shuffledI16(delW.data(), delW.size());
        w.bytes(delI.data(), delI.size());
    }

    static bool readWarmYears(BinReader &r, WarmYears &wy)
    {
        wy.m_usualWorld = r.f64();
        wy.m_usualWarmest = r.f64();
        wy.m_usualColdest = r.f64();
        wy.m_startOfYear = r.f64();
        if (!r.ok() || !allFinite(wy.m_usualWorld, wy.m_usualWarmest, wy.m_usualColdest, wy.m_startOfYear))
            return false;

        constexpr std::size_t cells = static_cast<std::size_t>(Climate::kCells);
        std::vector<float> usual(cells * 12);
        if (!r.shuffledF32(usual.data(), usual.size()))
            return false;
        wy.m_usual.resize(cells);
        for (std::size_t i = 0; i < cells; ++i)
            for (std::size_t m = 0; m < 12; ++m)
            {
                const float v = usual[m * cells + i];
                if (!std::isfinite(v))
                    return false;
                wy.m_usual[i][m] = v;
            }

        std::size_t wholeCount = 0;
        if (!r.readCount(wholeCount, 200000, 24) || wholeCount == 0)
            return false;
        wy.m_whole.resize(wholeCount);
        for (WarmYears::Whole &wh : wy.m_whole)
        {
            wh.days = r.f64();
            wh.world = r.f64();
            wh.frozenSea = r.f64();
            if (!r.ok() || !allFinite(wh.days, wh.world, wh.frozenSea))
                return false;
        }

        std::size_t mapCount = 0;
        if (!r.readCount(mapCount, 10000, 12 + cells * 3) || mapCount == 0)
            return false;
        wy.m_maps.resize(mapCount);
        for (WarmYears::Map &m : wy.m_maps)
        {
            m.days = r.f64();
            m.fades = r.f32();
            if (!r.ok() || !std::isfinite(m.days) || !std::isfinite(m.fades))
                return false;
        }
        std::vector<std::int16_t> delW(mapCount * cells);
        std::vector<std::uint8_t> delI(mapCount * cells);
        if (!r.shuffledI16(delW.data(), delW.size()) || !r.readBytes(delI.data(), delI.size()))
            return false;
        std::vector<std::int16_t> curW(cells, 0);
        std::vector<std::uint8_t> curI(cells, 0);
        for (std::size_t k = 0; k < mapCount; ++k)
        {
            WarmYears::Map &m = wy.m_maps[k];
            m.warmth.resize(cells);
            m.ice.resize(cells);
            for (std::size_t i = 0; i < cells; ++i)
            {
                curW[i] = static_cast<std::int16_t>(static_cast<std::uint16_t>(curW[i]) + static_cast<std::uint16_t>(delW[k * cells + i]));
                curI[i] = static_cast<std::uint8_t>(curI[i] + delI[k * cells + i]);
                m.warmth[i] = curW[i];
                m.ice[i] = curI[i];
            }
        }
        return true;
    }

    static void writeStarPass(BinWriter &w, const StarPass &sp)
    {
        writeWarmYears(w, sp);
        // Passage
        const Passage &p = sp.m_passage;
        w.f64(p.m_star.massSuns);
        w.f64(p.m_star.speedKmS);
        w.f64(p.m_star.closestAu);
        w.f64(p.m_star.fromLongitudeDeg);
        w.f64(p.m_star.fromLatitudeDeg);
        w.f64(p.m_star.turnDeg);
        w.f64(p.m_star.day);
        w.u8(p.m_star.shines ? 1 : 0);
        w.f64(p.m_startDay);
        w.f64(p.m_closest);
        for (int i = 0; i < kOrbs; ++i)
            w.f64(p.m_pull[static_cast<std::size_t>(i)]);
        w.u8(static_cast<std::uint8_t>(p.m_hit));
        w.f64(p.m_hitDays);
        w.u32(static_cast<std::uint32_t>(p.m_days.size()));
        for (double d : p.m_days)
            w.f64(d);
        for (const Passage::Moment &m : p.m_moments)
        {
            for (int i = 0; i < kOrbs; ++i)
            {
                w.f64(m.at[static_cast<std::size_t>(i)].x);
                w.f64(m.at[static_cast<std::size_t>(i)].y);
                w.f64(m.at[static_cast<std::size_t>(i)].z);
                w.f64(m.moves[static_cast<std::size_t>(i)].x);
                w.f64(m.moves[static_cast<std::size_t>(i)].y);
                w.f64(m.moves[static_cast<std::size_t>(i)].z);
            }
        }
        // StarPass moments and summary
        w.u32(static_cast<std::uint32_t>(sp.m_moments.size()));
        for (const StarPass::Moment &m : sp.m_moments)
        {
            w.f64(m.sun.share);
            w.f64(m.sun.northDeg);
            w.f64(m.star.share);
            w.f64(m.star.northDeg);
            w.f64(m.sunAu);
            w.f64(m.starAu);
            w.f64(m.moonKm);
            w.f64(m.world);
            w.f64(m.frozenSea);
            w.f64(m.tide);
            w.u8(static_cast<std::uint8_t>(m.fate));
        }
        w.f64(sp.m_orbit.halfAxisAu);
        w.f64(sp.m_orbit.oval);
        w.f64(sp.m_orbit.closestAu);
        w.f64(sp.m_orbit.farthestAu);
        w.f64(sp.m_orbit.years);
        w.u8(sp.m_orbit.closed ? 1 : 0);
        w.f64(sp.m_left);
        w.u8(sp.m_moon ? 1 : 0);
    }

    static std::shared_ptr<const StarPass> readStarPass(BinReader &r, const Weather &weather)
    {
        std::shared_ptr<StarPass> sp(new StarPass(weather));
        if (!readWarmYears(r, *sp))
            return nullptr;
        Passage &p = sp->m_passage;
        p.m_star.massSuns = r.f64();
        p.m_star.speedKmS = r.f64();
        p.m_star.closestAu = r.f64();
        p.m_star.fromLongitudeDeg = r.f64();
        p.m_star.fromLatitudeDeg = r.f64();
        p.m_star.turnDeg = r.f64();
        p.m_star.day = r.f64();
        p.m_star.shines = r.u8() != 0;
        p.m_startDay = r.f64();
        p.m_closest = r.f64();
        for (int i = 0; i < kOrbs; ++i)
            p.m_pull[static_cast<std::size_t>(i)] = r.f64();
        const std::uint8_t hitByte = r.u8();
        p.m_hitDays = r.f64();
        if (!r.ok() || hitByte >= static_cast<std::uint8_t>(kOrbs) || !allFinite(p.m_startDay, p.m_closest, p.m_hitDays))
            return nullptr;
        p.m_hit = static_cast<Orb>(hitByte);

        std::size_t pCount = 0;
        if (!r.readCount(pCount, 200000, 8 + kOrbs * 48) || pCount == 0)
            return nullptr;
        p.m_days.resize(pCount);
        for (double &d : p.m_days)
        {
            d = r.f64();
            if (!r.ok() || !std::isfinite(d))
                return nullptr;
        }
        p.m_moments.resize(pCount);
        for (Passage::Moment &m : p.m_moments)
            for (int i = 0; i < kOrbs; ++i)
            {
                auto &at = m.at[static_cast<std::size_t>(i)];
                auto &mv = m.moves[static_cast<std::size_t>(i)];
                at.x = r.f64();
                at.y = r.f64();
                at.z = r.f64();
                mv.x = r.f64();
                mv.y = r.f64();
                mv.z = r.f64();
                if (!r.ok() || !allFinite(at.x, at.y, at.z, mv.x, mv.y, mv.z))
                    return nullptr;
            }

        std::size_t mCount = 0;
        if (!r.readCount(mCount, 200000, 81) || mCount == 0)
            return nullptr;
        sp->m_moments.resize(mCount);
        for (StarPass::Moment &m : sp->m_moments)
        {
            m.sun.share = r.f64();
            m.sun.northDeg = r.f64();
            m.star.share = r.f64();
            m.star.northDeg = r.f64();
            m.sunAu = r.f64();
            m.starAu = r.f64();
            m.moonKm = r.f64();
            m.world = r.f64();
            m.frozenSea = r.f64();
            m.tide = r.f64();
            const std::uint8_t fb = r.u8();
            if (!r.ok() || fb > static_cast<std::uint8_t>(Fate::Burnt) ||
                !allFinite(m.sun.share, m.sun.northDeg, m.star.share, m.star.northDeg, m.sunAu, m.starAu, m.moonKm, m.world, m.frozenSea, m.tide))
                return nullptr;
            m.fate = static_cast<Fate>(fb);
        }
        sp->m_orbit.halfAxisAu = r.f64();
        sp->m_orbit.oval = r.f64();
        sp->m_orbit.closestAu = r.f64();
        sp->m_orbit.farthestAu = r.f64();
        sp->m_orbit.years = r.f64();
        sp->m_orbit.closed = r.u8() != 0;
        sp->m_left = r.f64();
        sp->m_moon = r.u8() != 0;
        if (!r.atEnd() || !allFinite(sp->m_orbit.halfAxisAu, sp->m_orbit.oval, sp->m_orbit.closestAu, sp->m_orbit.farthestAu, sp->m_orbit.years, sp->m_left))
            return nullptr;
        return sp;
    }

    static void writeSunYears(BinWriter &w, const SunYears &sy)
    {
        writeWarmYears(w, sy);
        w.f64(sy.m_change.share);
        w.f64(sy.m_change.years);
        w.f64(sy.m_change.day);
    }

    static std::shared_ptr<const SunYears> readSunYears(BinReader &r, const Weather &weather)
    {
        std::shared_ptr<SunYears> sy(new SunYears(weather));
        if (!readWarmYears(r, *sy))
            return nullptr;
        sy->m_change.share = r.f64();
        sy->m_change.years = r.f64();
        sy->m_change.day = r.f64();
        if (!r.atEnd() || !allFinite(sy->m_change.share, sy->m_change.years, sy->m_change.day))
            return nullptr;
        return sy;
    }

    static void writeDarkOne(BinWriter &w, const DarkYears &dy)
    {
        writeWarmYears(w, dy);
        const Veil &v = dy.m_veil;
        const std::size_t n = v.m_light.size();
        w.u32(static_cast<std::uint32_t>(n));
        w.shuffledF32(v.m_light.data(), n);
        w.shuffledF32(v.m_gives.data(), n);
        w.shuffledF32(v.m_keeps.data(), n);
        w.shuffledF32(v.m_soot.data(), n);
        w.shuffledF32(v.m_rest.data(), n);
        w.f64(dy.m_coldest);
        w.f64(dy.m_coldestDays);
        w.u32(static_cast<std::uint32_t>(dy.m_colder.size()));
        w.shuffledF32(dy.m_colder.data(), dy.m_colder.size());
    }

    static std::shared_ptr<const DarkYears> readDarkOne(BinReader &r, const Weather &weather)
    {
        std::shared_ptr<DarkYears> dy(new DarkYears(weather));
        if (!readWarmYears(r, *dy))
            return nullptr;
        std::size_t n = 0;
        if (!r.readCount(n, 200000, 20) || n == 0)
            return nullptr;
        Veil &v = dy->m_veil;
        v.m_light.resize(n);
        v.m_gives.resize(n);
        v.m_keeps.resize(n);
        v.m_soot.resize(n);
        v.m_rest.resize(n);
        if (!r.shuffledF32(v.m_light.data(), n) || !r.shuffledF32(v.m_gives.data(), n) || !r.shuffledF32(v.m_keeps.data(), n) ||
            !r.shuffledF32(v.m_soot.data(), n) || !r.shuffledF32(v.m_rest.data(), n))
            return nullptr;
        for (std::size_t i = 0; i < n; ++i)
            if (!std::isfinite(v.m_light[i]) || !std::isfinite(v.m_gives[i]) || !std::isfinite(v.m_keeps[i]) ||
                !std::isfinite(v.m_soot[i]) || !std::isfinite(v.m_rest[i]))
                return nullptr;
        dy->m_coldest = r.f64();
        dy->m_coldestDays = r.f64();
        std::size_t colderN = 0;
        if (!r.ok() || !allFinite(dy->m_coldest, dy->m_coldestDays) || !r.readCount(colderN, 200000, 4) || colderN == 0)
            return nullptr;
        dy->m_colder.resize(colderN);
        if (!r.shuffledF32(dy->m_colder.data(), colderN))
            return nullptr;
        for (float c : dy->m_colder)
            if (!std::isfinite(c))
                return nullptr;
        return dy;
    }

    static void writeDarkSpread(BinWriter &w, const DarkSpread &ds)
    {
        const auto putLoad = [&](const VeilLoad &l) {
            w.f64(l.soot);
            w.f64(l.sulphur);
            w.f64(l.rock);
            w.f64(l.vapour);
        };
        putLoad(ds.loads.least);
        putLoad(ds.loads.best);
        putLoad(ds.loads.most);
        w.f64(ds.loads.burntM2);
        const bool has = ds.least && ds.best && ds.most;
        w.u8(has ? 1 : 0);
        if (has)
        {
            writeDarkOne(w, *ds.least);
            writeDarkOne(w, *ds.best);
            writeDarkOne(w, *ds.most);
        }
    }

    static std::optional<DarkSpread> readDarkSpread(BinReader &r, const Weather &weather)
    {
        DarkSpread ds;
        const auto getLoad = [&](VeilLoad &l) {
            l.soot = r.f64();
            l.sulphur = r.f64();
            l.rock = r.f64();
            l.vapour = r.f64();
            return r.ok() && allFinite(l.soot, l.sulphur, l.rock, l.vapour);
        };
        if (!getLoad(ds.loads.least) || !getLoad(ds.loads.best) || !getLoad(ds.loads.most))
            return std::nullopt;
        ds.loads.burntM2 = r.f64();
        const std::uint8_t has = r.u8();
        if (!r.ok() || !std::isfinite(ds.loads.burntM2) || has > 1)
            return std::nullopt;
        if (has != 0)
        {
            ds.least = readDarkOne(r, weather);
            ds.best = readDarkOne(r, weather);
            ds.most = readDarkOne(r, weather);
            if (!ds.least || !ds.best || !ds.most)
                return std::nullopt;
        }
        if (!r.atEnd())
            return std::nullopt;
        return ds;
    }

    static void writeOutlook(BinWriter &w, const Outlook &o)
    {
        w.f64(o.overpressurePa.value);
        w.f64(o.overpressurePa.seconds);
        w.f64(o.windMps.value);
        w.f64(o.windMps.seconds);
        w.f64(o.airK.value);
        w.f64(o.airK.seconds);
        w.f64(o.groundFluxWm2.value);
        w.f64(o.groundFluxWm2.seconds);
        w.f64(o.blastSeconds);
        w.f64(o.groundHeatJm2);
        w.f64(o.rockKgM2);
        w.f64(o.buriedSeconds);
    }

    static bool readOutlook(BinReader &r, Outlook &o)
    {
        o.overpressurePa.value = r.f64();
        o.overpressurePa.seconds = r.f64();
        o.windMps.value = r.f64();
        o.windMps.seconds = r.f64();
        o.airK.value = r.f64();
        o.airK.seconds = r.f64();
        o.groundFluxWm2.value = r.f64();
        o.groundFluxWm2.seconds = r.f64();
        o.blastSeconds = r.f64();
        o.groundHeatJm2 = r.f64();
        o.rockKgM2 = r.f64();
        o.buriedSeconds = r.f64();
        return r.ok() && allFinite(o.overpressurePa.value, o.overpressurePa.seconds, o.windMps.value, o.windMps.seconds,
                                   o.airK.value, o.airK.seconds, o.groundFluxWm2.value, o.groundFluxWm2.seconds,
                                   o.blastSeconds, o.groundHeatJm2, o.rockKgM2, o.buriedSeconds);
    }

    static bool writeComet(BinWriter &w, const BakedComet &baked)
    {
        if (!baked.comet)
            return false;
        const Comet &c = *baked.comet;
        const std::size_t pieces = c.m_hits.size();
        if (baked.reach.toll.alone.size() != pieces)
            return false;
        // Deduplicate shared Reentry pointers across comet pieces.
        std::vector<const Reentry *> skies;
        std::vector<std::int32_t> pieceSky(pieces, -1);
        for (std::size_t i = 0; i < pieces; ++i)
        {
            const Reentry *sk = c.m_hits[i]->sky().get();
            if (!sk)
                continue;
            int idx = -1;
            for (std::size_t k = 0; k < skies.size(); ++k)
                if (skies[k] == sk)
                {
                    idx = static_cast<int>(k);
                    break;
                }
            if (idx < 0)
            {
                idx = static_cast<int>(skies.size());
                skies.push_back(sk);
            }
            pieceSky[i] = idx;
        }
        w.u32(static_cast<std::uint32_t>(pieces));
        w.u32(static_cast<std::uint32_t>(skies.size()));
        for (const Reentry *sk : skies)
        {
            w.f64(sk->m_nearestM);
            w.f64(sk->m_cavityM);
            if (sk->m_table.size() != static_cast<std::size_t>(Reentry::kSteps))
                return false;
            for (const Outlook &o : sk->m_table)
                writeOutlook(w, o);
        }
        for (std::int32_t idx : pieceSky)
            w.i32(idx);

        w.f64(baked.reach.toll.killed);
        for (double a : baked.reach.toll.alone)
            w.f64(a);
        w.u32(static_cast<std::uint32_t>(baked.reach.rings.size()));
        for (const Comet::Ring &ring : baked.reach.rings)
        {
            w.f64(ring.people);
            w.f64(ring.killed);
        }
        return true;
    }

    static std::optional<BakedComet> readComet(BinReader &r, const CometScenario &scenario, const Comet::Depth &depth)
    {
        auto comet = std::make_shared<Comet>(scenario, depth);
        const std::size_t pieces = comet->m_hits.size();
        const std::uint32_t savedPieces = r.u32();
        if (!r.ok() || savedPieces != pieces)
            return std::nullopt;
        std::size_t skyCount = 0;
        if (!r.readCount(skyCount, 64, 16 + static_cast<std::size_t>(Reentry::kSteps) * 96))
            return std::nullopt;
        std::vector<std::shared_ptr<const Reentry>> skies(skyCount);
        for (std::size_t k = 0; k < skyCount; ++k)
        {
            std::shared_ptr<Reentry> re(new Reentry);
            re->m_nearestM = r.f64();
            re->m_cavityM = r.f64();
            if (!r.ok() || !allFinite(re->m_nearestM, re->m_cavityM) || !(re->m_nearestM > 0))
                return std::nullopt;
            re->m_table.resize(static_cast<std::size_t>(Reentry::kSteps));
            for (Outlook &o : re->m_table)
                if (!readOutlook(r, o))
                    return std::nullopt;
            skies[k] = re;
        }
        for (std::size_t i = 0; i < pieces; ++i)
        {
            const std::int32_t idx = r.i32();
            if (!r.ok() || idx < -1 || idx >= static_cast<std::int32_t>(skyCount))
                return std::nullopt;
            if (idx >= 0)
                comet->m_hits[i]->use(skies[static_cast<std::size_t>(idx)]);
        }

        // Reconstruct static Zone pointers, edges and radii deterministically from comet.
        Comet::Reach reach = comet->reach(nullptr);
        reach.toll.killed = r.f64();
        if (!r.ok() || !std::isfinite(reach.toll.killed))
            return std::nullopt;
        reach.toll.alone.resize(pieces);
        for (std::size_t i = 0; i < pieces; ++i)
        {
            reach.toll.alone[i] = r.f64();
            if (!r.ok() || !std::isfinite(reach.toll.alone[i]))
                return std::nullopt;
        }
        const std::uint32_t ringCount = r.u32();
        if (!r.ok() || ringCount != reach.rings.size())
            return std::nullopt;
        for (std::size_t k = 0; k < ringCount; ++k)
        {
            reach.rings[k].people = r.f64();
            reach.rings[k].killed = r.f64();
            if (!r.ok() || !allFinite(reach.rings[k].people, reach.rings[k].killed))
                return std::nullopt;
        }
        if (!r.atEnd())
            return std::nullopt;
        return BakedComet{std::move(comet), std::move(reach)};
    }
};

// ---------------------------------------------------------------- public helpers

double snapDamp(double damp) { return std::round(damp * 20.0) * 0.05; }

std::string BakeKey::hex() const { return toHex(hash.data(), hash.size()); }

std::string BakeKey::filename() const { return std::string(kindName(kind)) + "_" + hex() + ".bake"; }

std::string bakeStamp(const std::string &repoRoot)
{
    const fs::path root = pathOf(repoRoot);
    std::vector<std::pair<std::string, fs::path>> files;

    const auto addTree = [&](const fs::path &rel) {
        std::error_code ec;
        const fs::path dir = root / rel;
        if (!fs::is_directory(dir, ec))
            return;
        for (fs::recursive_directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        {
            std::error_code fec;
            if (!it->is_regular_file(fec) || fec)
                continue;
            const std::string name = textOf(it->path().filename());
            if (name.empty() || name[0] == '.')
                continue;
            const fs::path relative = fs::relative(it->path(), root, fec);
            if (!fec)
                files.emplace_back(relative.generic_string(), it->path());
        }
    };
    addTree(fs::path("Source") / "ImpactCore" / "Public");
    addTree(fs::path("Source") / "ImpactCore" / "Private");

    static constexpr const char *kDataFiles[] = {
        "Content/Data/Countries.bin", "Content/Data/Edges.bin", "Content/Data/Faults.bin",
        "Content/Data/Ozone.bin",     "Content/Data/People.bin", "Content/Data/Relief.bin",
        "Content/Data/Smoke.bin",     "Content/Data/Wars.tsv",   "Content/Data/Weather.bin",
    };
    for (const char *rel : kDataFiles)
    {
        std::error_code ec;
        const fs::path p = root / rel;
        if (fs::is_regular_file(p, ec))
            files.emplace_back(rel, p);
    }

    if (files.empty())
        return {};
    std::sort(files.begin(), files.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    Sha256 sha;
    for (const auto &[rel, path] : files)
        if (!hashFileForStamp(sha, path, rel))
            return {};
    const auto full = sha.finish();
    return toHex(full.data(), 16);
}

std::string readBakeStamp(const std::string &bakedDir)
{
    if (bakedDir.empty())
        return {};
    std::ifstream in(pathOf(bakedDir) / "stamp.txt", std::ios::binary);
    if (!in)
        return {};
    std::string line;
    std::getline(in, line);
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ' || line.back() == '\t'))
        line.pop_back();
    return validStampString(line) ? line : std::string();
}

bool writeBakeStamp(const std::string &bakedDir, const std::string &stamp)
{
    if (bakedDir.empty() || !validStampString(stamp))
        return false;
    std::error_code ec;
    fs::create_directories(pathOf(bakedDir), ec);
    if (ec)
        return false;
    static std::atomic<std::uint64_t> seq{0};
    const fs::path target = pathOf(bakedDir) / "stamp.txt";
    const fs::path tmp = pathOf(bakedDir) / ("stamp." + std::to_string(currentPid()) + "." + std::to_string(++seq) + ".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out)
            return false;
        out << stamp << '\n';
        out.flush();
        if (!out.good())
        {
            out.close();
            fs::remove(tmp, ec);
            return false;
        }
    }
    fs::rename(tmp, target, ec);
    if (ec)
    {
        std::error_code ec2;
        fs::remove(tmp, ec2);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------- BakeStore

BakeStore &BakeStore::global()
{
    static BakeStore &store = *new BakeStore;
    return store;
}

void BakeStore::configure(const std::string &readOnlyDir, const std::string &cacheRootDir, const std::string &stamp,
                          std::size_t cacheCapBytes)
{
    const std::lock_guard<std::mutex> hold(m_lock);
    m_readOnlyDir = readOnlyDir;
    m_stamp = stamp;
    m_cacheCapBytes = cacheCapBytes;
    m_toolMode = false;
    m_cacheDir.clear();
    if (!cacheRootDir.empty() && !stamp.empty())
    {
        const std::string currentName = "v-" + stamp;
        m_cacheDir = textOf(pathOf(cacheRootDir) / currentName);
        std::error_code ec;
        if (fs::is_directory(pathOf(cacheRootDir), ec))
        {
            for (fs::directory_iterator it(pathOf(cacheRootDir), ec), end; !ec && it != end; it.increment(ec))
            {
                std::error_code dec;
                const std::string name = textOf(it->path().filename());
                if (name.rfind("v-", 0) == 0 && name != currentName)
                    fs::remove_all(it->path(), dec);
            }
        }
    }
}

void BakeStore::configureTool(const std::string &outDir)
{
    const std::lock_guard<std::mutex> hold(m_lock);
    m_readOnlyDir = outDir;
    m_cacheDir = outDir;
    m_cacheCapBytes = 0;
    m_toolMode = true;
}

std::string BakeStore::readOnlyDir() const
{
    const std::lock_guard<std::mutex> hold(m_lock);
    return m_readOnlyDir;
}

std::string BakeStore::cacheDir() const
{
    const std::lock_guard<std::mutex> hold(m_lock);
    return m_cacheDir;
}

std::string BakeStore::stamp() const
{
    const std::lock_guard<std::mutex> hold(m_lock);
    return m_stamp;
}

bool BakeStore::hasInReadOnly(const BakeKey &key) const
{
    std::string ro;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        ro = m_readOnlyDir;
    }
    if (ro.empty())
        return false;
    std::error_code ec;
    return fs::is_regular_file(pathOf(ro) / key.filename(), ec);
}

bool BakeStore::has(const BakeKey &key) const
{
    std::string ro, rw;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        ro = m_readOnlyDir;
        rw = m_cacheDir;
    }
    const std::string name = key.filename();
    std::error_code ec;
    if (!ro.empty() && fs::is_regular_file(pathOf(ro) / name, ec))
        return true;
    if (!rw.empty() && rw != ro && fs::is_regular_file(pathOf(rw) / name, ec))
        return true;
    return false;
}

bool BakeStore::readFile(const std::string &path, const BakeKey &key, std::size_t maxRawBytes,
                         std::vector<std::uint8_t> &out) const
{
    std::vector<std::uint8_t> file;
    if (!readAllBytes(pathOf(path), file))
        return false;
    if (file.size() < kHeaderBytes || std::memcmp(file.data(), kMagic, 4) != 0)
        return false;
    BinReader hdr(file.data(), kHeaderBytes);
    hdr.u32(); // magic
    const std::uint16_t cver = hdr.u16();
    const std::uint16_t kind = hdr.u16();
    const std::uint16_t fver = hdr.u16();
    const std::uint16_t flags = hdr.u16();
    const std::uint32_t reserved = hdr.u32();
    std::uint8_t storedKey[16]{};
    hdr.readBytes(storedKey, 16);
    const std::uint64_t rawBytes = hdr.u64();
    const std::uint64_t compBytes = hdr.u64();
    std::uint8_t storedDigest[16]{};
    hdr.readBytes(storedDigest, 16);

    if (!hdr.atEnd() || cver != kContainerVersion || kind != static_cast<std::uint16_t>(key.kind) ||
        fver != key.formatVersion || (flags & ~kFlagZstd) != 0 || reserved != 0 ||
        std::memcmp(storedKey, key.hash.data(), 16) != 0 || rawBytes > maxRawBytes ||
        compBytes != file.size() - kHeaderBytes)
        return false;

    Sha256 sha;
    sha.update(file.data(), 48);
    if (compBytes > 0)
        sha.update(file.data() + kHeaderBytes, static_cast<std::size_t>(compBytes));
    const auto digest = sha.finish();
    if (std::memcmp(digest.data(), storedDigest, 16) != 0)
        return false;

    if ((flags & kFlagZstd) != 0)
    {
        if (!codec::decompress(file.data() + kHeaderBytes, static_cast<std::size_t>(compBytes), maxRawBytes, out))
            return false;
        if (out.size() != rawBytes)
        {
            out.clear();
            return false;
        }
        return true;
    }
    if (compBytes != rawBytes)
        return false;
    out.assign(file.begin() + static_cast<std::ptrdiff_t>(kHeaderBytes), file.end());
    return true;
}

bool BakeStore::loadRaw(const BakeKey &key, std::size_t maxRawBytes, std::vector<std::uint8_t> &out) const
{
    std::string ro, rw;
    bool tool = false;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        ro = m_readOnlyDir;
        rw = m_cacheDir;
        tool = m_toolMode;
    }
    const std::string name = key.filename();
    if (!ro.empty())
        if (readFile(textOf(pathOf(ro) / name), key, maxRawBytes, out))
            return true;
    if (!rw.empty() && rw != ro)
    {
        const fs::path p = pathOf(rw) / name;
        if (readFile(textOf(p), key, maxRawBytes, out))
        {
            if (!tool)
            {
                std::error_code ec;
                fs::last_write_time(p, fs::file_time_type::clock::now(), ec);
            }
            return true;
        }
    }
    return false;
}

void BakeStore::evictLocked(const std::string &dir, const std::string &keepFile) const
{
    if (m_cacheCapBytes == 0 || dir.empty())
        return;
    struct Entry
    {
        fs::path path;
        std::uint64_t size = 0;
        fs::file_time_type used;
    };
    std::vector<Entry> entries;
    std::vector<fs::path> leftovers;
    std::uint64_t total = 0;
    std::error_code ec;
    for (fs::directory_iterator it(pathOf(dir), ec), end; !ec && it != end; it.increment(ec))
    {
        std::error_code fec;
        if (!it->is_regular_file(fec) || fec)
            continue;
        const std::string name = textOf(it->path().filename());
        if (name.size() > 4 && name.compare(name.size() - 4, 4, ".tmp") == 0)
        {
            // Left by an app that was ended while it wrote. One being written now is a few seconds old at most.
            const auto written = it->last_write_time(fec);
            if (!fec && fs::file_time_type::clock::now() - written > std::chrono::hours(1))
                leftovers.push_back(it->path());
            continue;
        }
        if (name.size() < 5 || name.compare(name.size() - 5, 5, ".bake") != 0)
            continue;
        const std::uint64_t sz = it->file_size(fec);
        if (fec)
            continue;
        const auto mt = it->last_write_time(fec);
        if (fec)
            continue;
        total += sz;
        entries.push_back({it->path(), sz, mt});
    }
    for (const fs::path &path : leftovers)
        fs::remove(path, ec);
    if (total <= m_cacheCapBytes)
        return;
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.used < b.used; });
    for (const Entry &e : entries)
    {
        if (total <= m_cacheCapBytes)
            break;
        if (textOf(e.path.filename()) == keepFile)
            continue;
        std::error_code rec;
        fs::remove(e.path, rec);
        if (!rec)
            total -= std::min(total, e.size);
    }
}

bool BakeStore::writeFile(const std::string &dir, const BakeKey &key, const void *data, std::size_t bytes, int level,
                          bool enforceCap) const
{
    if (dir.empty())
        return false;
    std::vector<std::uint8_t> packed;
    std::uint16_t flags = 0;
    const void *payload = data;
    std::size_t payloadBytes = bytes;
    if (bytes > 0 && codec::compress(data, bytes, packed, level) && packed.size() < bytes)
    {
        flags = kFlagZstd;
        payload = packed.data();
        payloadBytes = packed.size();
    }

    const std::size_t totalFileBytes = kHeaderBytes + payloadBytes;
    if (enforceCap && m_cacheCapBytes > 0 && totalFileBytes > m_cacheCapBytes)
        return false;

    std::uint8_t hdr[kHeaderBytes];
    writeHeader(hdr, key, flags, static_cast<std::uint64_t>(bytes), static_cast<std::uint64_t>(payloadBytes), payload);

    std::error_code ec;
    fs::create_directories(pathOf(dir), ec);
    if (ec)
        return false;

    static std::atomic<std::uint64_t> seq{0};
    const std::string finalName = key.filename();
    const fs::path target = pathOf(dir) / finalName;
    const fs::path tmp = pathOf(dir) / (finalName + "." + std::to_string(currentPid()) + "." + std::to_string(++seq) + ".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out)
            return false;
        out.write(reinterpret_cast<const char *>(hdr), kHeaderBytes);
        if (payloadBytes > 0)
            out.write(static_cast<const char *>(payload), static_cast<std::streamsize>(payloadBytes));
        out.flush();
        if (!out.good())
        {
            out.close();
            fs::remove(tmp, ec);
            return false;
        }
    }

    bool renamed = false;
    for (int attempt = 0; attempt < 4; ++attempt)
    {
        ec.clear();
        fs::rename(tmp, target, ec);
        if (!ec)
        {
            renamed = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    if (!renamed)
    {
        std::error_code ec2;
        fs::remove(tmp, ec2);
        return fs::is_regular_file(target, ec2);
    }

    if (enforceCap)
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        evictLocked(dir, finalName);
    }
    return true;
}

bool BakeStore::saveRaw(const BakeKey &key, const void *data, std::size_t bytes, int level) const
{
    std::string rw;
    bool tool = false;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        rw = m_cacheDir;
        tool = m_toolMode;
    }
    if (rw.empty())
        return false;
    return writeFile(rw, key, data, bytes, level, !tool);
}

// ---------------------------------------------------------------- keys

BakeKey BakeStore::blastKey(const Scenario &s, double detail)
{
    Sha256 sha;
    sha.updateDouble(s.diameterM);
    sha.updateDouble(s.densityKgM3);
    sha.updateDouble(s.speedMps);
    sha.updateDouble(s.angleDeg);
    sha.updateDouble(s.strengthPa);
    sha.updateDouble(detail);
    return finishKey(BakeKind::Blast, kBlastFormat, sha);
}

BakeKey BakeStore::cloudKey(const CloudCause &c, int columns)
{
    Sha256 sha;
    sha.updateI32(columns);
    sha.updateDouble(c.energyJ);
    sha.updateU32(static_cast<std::uint32_t>(c.way.size()));
    for (const CloudCause::Heat &h : c.way)
    {
        sha.updateDouble(h.heightM);
        sha.updateDouble(h.energyJ);
        sha.updateDouble(h.wideM);
    }
    sha.updateDouble(c.wideM);
    sha.updateDouble(c.heightM);
    sha.updateDouble(c.dustKg);
    sha.updateDouble(c.sprayKg);
    sha.updateDouble(c.craterM);
    sha.updateDouble(c.debrisKg);
    sha.updateDouble(c.rockKg);
    sha.updateDouble(c.oxides);
    sha.updateDouble(c.damp);
    sha.updateDouble(c.lean);
    sha.updateBool(c.water);
    return finishKey(BakeKind::Cloud, kCloudFormat, sha);
}

BakeKey BakeStore::stillKey(const Relief &relief, int steps, const StillEarth::Rock &rock)
{
    Sha256 sha;
    hashRelief(sha, relief);
    sha.updateI32(steps);
    sha.updateDouble(rock.spin);
    sha.updateBool(rock.pulls);
    sha.updateBool(rock.rigid);
    return finishKey(BakeKind::StillEarth, kStillFormat, sha);
}

BakeKey BakeStore::starPassKey(const PassingStar &s)
{
    Sha256 sha;
    sha.updateDouble(s.massSuns);
    sha.updateDouble(s.speedKmS);
    sha.updateDouble(s.closestAu);
    sha.updateDouble(s.fromLongitudeDeg);
    sha.updateDouble(s.fromLatitudeDeg);
    sha.updateDouble(s.turnDeg);
    sha.updateDouble(s.day);
    sha.updateBool(s.shines);
    return finishKey(BakeKind::StarPass, kStarPassFormat, sha);
}

BakeKey BakeStore::sunYearsKey(const SunChange &c)
{
    Sha256 sha;
    sha.updateDouble(c.share);
    sha.updateDouble(c.years);
    sha.updateDouble(c.day);
    return finishKey(BakeKind::SunYears, kSunYearsFormat, sha);
}

BakeKey BakeStore::darkRockKey(const Scenario &s, double latitudeDeg, double longitudeDeg)
{
    Sha256 sha;
    sha.updateU8(1);
    hashScenario(sha, s);
    sha.updateDouble(latitudeDeg);
    sha.updateDouble(longitudeDeg);
    return finishKey(BakeKind::DarkYears, kDarkYearsFormat, sha);
}

BakeKey BakeStore::darkCometKey(const CometScenario &s)
{
    Sha256 sha;
    sha.updateU8(2);
    hashCometScenario(sha, s);
    return finishKey(BakeKind::DarkYears, kDarkYearsFormat, sha);
}

BakeKey BakeStore::cometKey(const CometScenario &s)
{
    Sha256 sha;
    hashCometScenario(sha, s);
    return finishKey(BakeKind::Comet, kCometFormat, sha);
}

BakeKey BakeStore::winterPeopleKey(const People &people)
{
    Sha256 sha;
    hashPeople(sha, people);
    return finishKey(BakeKind::WinterPeople, kWinterPeopleFormat, sha);
}

BakeKey BakeStore::seaChartKey(int columns, const Relief &relief)
{
    Sha256 sha;
    sha.updateI32(columns);
    hashRelief(sha, relief);
    return finishKey(BakeKind::SeaChart, kSeaChartFormat, sha);
}

BakeKey BakeStore::fluidKey(const Scenario &s, double cellsAcross)
{
    Sha256 sha;
    hashScenario(sha, s);
    sha.updateDouble(cellsAcross);
    return finishKey(BakeKind::Fluid, kFluidFormat, sha);
}

BakeKey BakeStore::seaRockKey(const Scenario &s, double latitudeDeg, double longitudeDeg, int columns,
                              double fluidCellsAcross, double hours)
{
    Sha256 sha;
    sha.updateU8(1);
    hashScenario(sha, s);
    sha.updateDouble(latitudeDeg);
    sha.updateDouble(longitudeDeg);
    sha.updateI32(columns);
    sha.updateDouble(fluidCellsAcross);
    sha.updateDouble(hours);
    return finishKey(BakeKind::Sea, kSeaFormat, sha);
}

BakeKey BakeStore::seaQuakeKey(const QuakeScenario &q, double latitudeDeg, double longitudeDeg, bool onKnownPlate,
                               int columns, double hours)
{
    Sha256 sha;
    sha.updateU8(2);
    sha.updateDouble(q.magnitude);
    sha.updateI32(static_cast<std::int32_t>(q.kind));
    sha.updateDouble(q.depthM);
    sha.updateDouble(q.strikeDeg);
    sha.updateDouble(q.dipDeg);
    sha.updateDouble(q.rakeDeg);
    sha.updateBool(q.lengthM.has_value());
    sha.updateDouble(q.lengthM.value_or(0.0));
    sha.updateDouble(q.start);
    sha.updateDouble(latitudeDeg);
    sha.updateDouble(longitudeDeg);
    sha.updateBool(onKnownPlate);
    sha.updateI32(columns);
    sha.updateDouble(hours);
    return finishKey(BakeKind::Sea, kSeaFormat, sha);
}

BakeKey BakeStore::suddenStopKey(const Relief &relief, double turning, const StopSettings &settings)
{
    Sha256 sha;
    hashRelief(sha, relief);
    sha.updateDouble(std::clamp(turning, 0.0, 1.0));
    sha.updateDouble(settings.hours);
    sha.updateI32(settings.along);
    return finishKey(BakeKind::SuddenStop, kSuddenStopFormat, sha);
}

BakeKey BakeStore::tidesKey(const Relief &relief, const NearMoon &m, const TideSettings &settings)
{
    Sha256 sha;
    hashRelief(sha, relief);
    sha.updateDouble(m.distanceM);
    sha.updateDouble(m.comesDays);
    sha.updateDouble(m.days);
    sha.updateDouble(m.startsDay);
    sha.updateDouble(m.tiltDeg);
    sha.updateBool(m.sun);
    sha.updateI32(std::clamp(settings.columns, 128, 4096) / 32 * 32);
    return finishKey(BakeKind::Tides, kTidesFormat, sha);
}

// ---------------------------------------------------------------- typed load/save

std::shared_ptr<const BlastMap> BakeStore::loadBlast(const Scenario &scenario, double detail) const
{
    std::vector<std::uint8_t> raw;
    if (!loadRaw(blastKey(scenario, detail), 16 * 1024 * 1024, raw))
        return nullptr;
    BinReader r(raw.data(), raw.size());
    return BakeCodec::readBlast(r);
}

bool BakeStore::saveBlast(const Scenario &scenario, const BlastMap &map, double detail, int level) const
{
    BinWriter w;
    BakeCodec::writeBlast(w, map);
    return saveRaw(blastKey(scenario, detail), w.buf.data(), w.buf.size(), level);
}

std::shared_ptr<const CloudFilm> BakeStore::loadCloud(const CloudCause &cause, int columns) const
{
    std::vector<std::uint8_t> raw;
    if (!loadRaw(cloudKey(cause, columns), 64 * 1024 * 1024, raw))
        return nullptr;
    BinReader r(raw.data(), raw.size());
    return BakeCodec::readCloud(r);
}

bool BakeStore::saveCloud(const CloudCause &cause, int columns, const CloudFilm &film, int level, int bitsMatter,
                          int bitsMotion) const
{
    BinWriter w;
    if (!BakeCodec::writeCloud(w, film, bitsMatter, bitsMotion))
        return false;
    return saveRaw(cloudKey(cause, columns), w.buf.data(), w.buf.size(), level);
}

std::optional<BakedStillEarth> BakeStore::loadStillEarth(const Relief &relief, int steps,
                                                         const StillEarth::Rock &rock) const
{
    std::vector<std::uint8_t> raw;
    if (!loadRaw(stillKey(relief, steps, rock), 64 * 1024 * 1024, raw))
        return std::nullopt;
    BinReader r(raw.data(), raw.size());
    return BakeCodec::readStillEarth(r, relief, steps);
}

bool BakeStore::saveStillEarth(const Relief &relief, const BakedStillEarth &baked, int steps,
                               const StillEarth::Rock &rock, int level) const
{
    BinWriter w;
    if (!BakeCodec::writeStillEarth(w, baked, steps))
        return false;
    return saveRaw(stillKey(relief, steps, rock), w.buf.data(), w.buf.size(), level);
}

std::shared_ptr<const StarPass> BakeStore::loadStarPass(const PassingStar &star, const Weather &weather) const
{
    std::vector<std::uint8_t> raw;
    if (!loadRaw(starPassKey(star), 128 * 1024 * 1024, raw))
        return nullptr;
    BinReader r(raw.data(), raw.size());
    return BakeCodec::readStarPass(r, weather);
}

bool BakeStore::saveStarPass(const StarPass &pass, int level) const
{
    BinWriter w;
    BakeCodec::writeStarPass(w, pass);
    return saveRaw(starPassKey(pass.passage().star()), w.buf.data(), w.buf.size(), level);
}

std::shared_ptr<const SunYears> BakeStore::loadSunYears(const SunChange &change, const Weather &weather) const
{
    std::vector<std::uint8_t> raw;
    if (!loadRaw(sunYearsKey(change), 128 * 1024 * 1024, raw))
        return nullptr;
    BinReader r(raw.data(), raw.size());
    return BakeCodec::readSunYears(r, weather);
}

bool BakeStore::saveSunYears(const SunYears &years, int level) const
{
    BinWriter w;
    BakeCodec::writeSunYears(w, years);
    return saveRaw(sunYearsKey(years.change()), w.buf.data(), w.buf.size(), level);
}

std::optional<DarkSpread> BakeStore::loadDarkRock(const Scenario &scenario, double latitudeDeg, double longitudeDeg,
                                                  const Weather &weather) const
{
    std::vector<std::uint8_t> raw;
    if (!loadRaw(darkRockKey(scenario, latitudeDeg, longitudeDeg), 128 * 1024 * 1024, raw))
        return std::nullopt;
    BinReader r(raw.data(), raw.size());
    return BakeCodec::readDarkSpread(r, weather);
}

bool BakeStore::saveDarkRock(const Scenario &scenario, double latitudeDeg, double longitudeDeg, const DarkSpread &spread,
                             int level) const
{
    BinWriter w;
    BakeCodec::writeDarkSpread(w, spread);
    return saveRaw(darkRockKey(scenario, latitudeDeg, longitudeDeg), w.buf.data(), w.buf.size(), level);
}

std::optional<DarkSpread> BakeStore::loadDarkComet(const CometScenario &scenario, const Weather &weather) const
{
    std::vector<std::uint8_t> raw;
    if (!loadRaw(darkCometKey(scenario), 128 * 1024 * 1024, raw))
        return std::nullopt;
    BinReader r(raw.data(), raw.size());
    return BakeCodec::readDarkSpread(r, weather);
}

bool BakeStore::saveDarkComet(const CometScenario &scenario, const DarkSpread &spread, int level) const
{
    BinWriter w;
    BakeCodec::writeDarkSpread(w, spread);
    return saveRaw(darkCometKey(scenario), w.buf.data(), w.buf.size(), level);
}

std::optional<BakedComet> BakeStore::loadComet(const CometScenario &scenario, const Comet::Depth &depth) const
{
    std::vector<std::uint8_t> raw;
    if (!loadRaw(cometKey(scenario), 32 * 1024 * 1024, raw))
        return std::nullopt;
    BinReader r(raw.data(), raw.size());
    return BakeCodec::readComet(r, scenario, depth);
}

bool BakeStore::saveComet(const BakedComet &baked, int level) const
{
    if (!baked.comet)
        return false;
    BinWriter w;
    if (!BakeCodec::writeComet(w, baked))
        return false;
    return saveRaw(cometKey(baked.comet->scenario()), w.buf.data(), w.buf.size(), level);
}

std::optional<std::vector<float>> BakeStore::loadWinterPeople(const People &people) const
{
    std::vector<std::uint8_t> raw;
    if (!loadRaw(winterPeopleKey(people), 1024 * 1024, raw))
        return std::nullopt;
    BinReader r(raw.data(), raw.size());
    std::size_t n = 0;
    if (!r.readCount(n, static_cast<std::size_t>(Climate::kCells), 4) || n != static_cast<std::size_t>(Climate::kCells))
        return std::nullopt;
    std::vector<float> out(n);
    if (!r.shuffledF32(out.data(), n) || !r.atEnd())
        return std::nullopt;
    for (float v : out)
        if (!std::isfinite(v))
            return std::nullopt;
    return out;
}

bool BakeStore::saveWinterPeople(const People &people, const std::vector<float> &grid, int level) const
{
    if (grid.size() != static_cast<std::size_t>(Climate::kCells))
        return false;
    BinWriter w;
    w.u32(static_cast<std::uint32_t>(grid.size()));
    w.shuffledF32(grid.data(), grid.size());
    return saveRaw(winterPeopleKey(people), w.buf.data(), w.buf.size(), level);
}
} // namespace impact
