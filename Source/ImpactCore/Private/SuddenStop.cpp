// Two layers on the same grid, Shell.h: the sea, and the air above it.
//
// Before the stop both turn with the ground, and their speed keeps them up on the bulge of the turning Earth. Seen from the
// ground after it, they move east at the speed that the ground has lost. Nothing holds them up any more once they slow down.
#include "ImpactCore/SuddenStop.h"

#include "ImpactCore/Bake.h"
#include "ImpactCore/Cloud.h"
#include "ImpactCore/Shell.h"
#include "BakeIO.h"
#include "Parallel.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>
#include <thread>
#include <vector>

namespace impact
{
namespace
{
constexpr double kDeg = std::numbers::pi / 180;
constexpr double kSpin = 7.292115e-5; // turns against the stars, in radians per second
constexpr double kManning = 0.025;    // of the sea floor, as for the tsunamis: Docs/SEA.md

// Wind over rough ground: speed u*/0.4 ln(height / roughness), the law of the wall. Averaged over a layer that is so high,
// it is u*/0.4 (ln(high / roughness) - 1), and the ground takes u* squared from it.
constexpr double kKarman = 0.4;
constexpr double kLandM = 0.5;    // roughness length of land with trees and houses: Stull 1988, Fig. 9.6
constexpr double kSeaM = 0.0024;  // of the sea in a hurricane, where its drag at 10 m grows no more than to 0.0023: Donelan et al. 2004
double againstMean(double roughM, double highM) { return kKarman / (std::log(highM / roughM) - 1); } // u* over the mean speed

// The wind at 10 m as a share of that of all the air. The slow air near the ground grows upwards at 0.4 u*, until it is as
// high as the air itself.
double nearGround(double windMps, double seconds, bool wet)
{
    const double rough = wet ? kSeaM : kLandM;
    const double high = std::clamp(kKarman * againstMean(rough, Shell::kAirM) * windMps * seconds, 10 * std::numbers::e, Shell::kAirM);
    return std::min(1.0, std::log(10 / rough) / (std::log(high / rough) - 1));
}

constexpr float kDry = -1e6F; // where there is no water
// Between the cells that have some.
template <typename Get> double surface(const Shell::Between &at, const Get &get)
{
    double sum = 0, share = 0;
    for (std::size_t k = 0; k < 3; ++k)
        if (const float s = get(static_cast<std::size_t>(at.cell[k])); s > kDry)
            sum += static_cast<double>(at.share[k]) * static_cast<double>(s), share += static_cast<double>(at.share[k]);
    return share > 0.02 ? sum / share : static_cast<double>(kDry);
}

// 16 bits for each number: a tenth of a metre a second, and water to 4 mm where it is shallow and 3 m in the deep sea.
std::int16_t packSpeed(double v) { return static_cast<std::int16_t>(std::clamp(std::lround(v * 40), -32767L, 32767L)); }
double unpackSpeed(std::int16_t v) { return v / 40.0; }
std::uint16_t packDepth(double d) { return static_cast<std::uint16_t>(std::min(std::lround(std::sqrt(std::max(d, 0.0) * 300000)), 65535L)); }
float unpackDepth(std::uint16_t d) { return static_cast<float>(d) * static_cast<float>(d) / 300000.F; }
} // namespace

struct SuddenStop::Net
{
    int columns = 0, rows = 0;
    std::vector<Shell::Between> points;
    // Of the grid itself only
    std::vector<bool> land;
    std::vector<float> ground; // average, above the sea of today
    std::shared_ptr<const Shell> grid;
};

struct SuddenStop::Snapshot
{
    double seconds = 0;
    std::vector<std::uint16_t> depth;
    std::vector<std::int16_t> waterEast, waterNorth, windEast, windNorth;
    Whole whole;
    float surface(std::size_t c, const std::vector<float> &ground) const
    {
        const float deep = unpackDepth(depth[c]);
        return deep > 1 ? ground[c] + deep : kDry;
    }
};

double SuddenStop::groundSpeedMps(double latitudeDeg, double turning) { return (1 - turning) * kSpin * kEarthRadiusM * std::cos(latitudeDeg * kDeg); }

SuddenStop::SuddenStop(std::shared_ptr<const Relief> relief, std::shared_ptr<const StillEarth> still, double turning, const StopSettings &settings)
    : m_relief(std::move(relief)), m_still(std::move(still)), m_turning(std::clamp(turning, 0.0, 1.0)), m_settings(settings)
{
    m_progress.until = m_settings.hours * 3600;
    m_thread = std::thread([this] { work(); });
}

SuddenStop::~SuddenStop()
{
    m_cancel = true;
    if (m_thread.joinable())
        m_thread.join();
}

SuddenStop::Progress SuddenStop::progress() const
{
    const std::lock_guard hold(m_lock);
    return m_progress;
}

void SuddenStop::work()
{
    const auto began = std::chrono::steady_clock::now();
    const int threads = m_settings.threads > 0 ? m_settings.threads : std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 3, 1, 8);
    const auto grid = std::make_shared<Shell>(Shell::Kind::Water, m_settings.along);
    Shell &sea = *grid, air(Shell::Kind::Air, m_settings.along);
    const int count = sea.cells();
    const auto cells = std::make_shared<Net>();
    cells->land.resize(static_cast<std::size_t>(count)), cells->ground.resize(static_cast<std::size_t>(count));
    cells->grid = std::make_shared<const Shell>(Shell::Kind::Water, m_settings.along);
    sea.turn(m_turning * kSpin), air.turn(m_turning * kSpin);
    const double onLand = againstMean(kLandM, Shell::kAirM), onSea = againstMean(kSeaM, Shell::kAirM);
    double landAll = 0;
    // The average ground of each cell, sea or land, whichever fills more of it.
    constexpr int kFine = 4;
    std::vector<double> sums(static_cast<std::size_t>(count) * 4);
    const int columns = m_relief->columns(), rows = m_relief->rows();
    for (int y = 0; y < rows; y += 1)
        for (int x = 0; x < columns; x += 1)
        {
            const double la = -90 + 180 * (y + 0.5) / rows, lo = -180 + 360 * (x + 0.5) / columns, weight = std::cos(la * kDeg);
            if (std::fmod(x + 0.5, std::max(1.0, std::floor(0.5 / weight))) >= 1) // enough of them near the poles
                continue;
            const Place p = m_relief->cell(x, y);
            const std::size_t c = static_cast<std::size_t>(grid->cellAt(la, lo)) * kFine;
            sums[c + (p.ocean ? 0 : 2)] += 1, sums[c + (p.ocean ? 1 : 3)] += p.heightM;
        }
    for (int c = 0; c < count; ++c)
    {
        if (m_cancel)
            return;
        const double la = sea.latitude(c), lo = sea.longitude(c), *s = &sums[static_cast<std::size_t>(c) * kFine];
        const bool land = s[2] >= s[0];
        const double ground = land ? std::max(s[2] > 0 ? s[3] / s[2] : 0.0, 0.0) : std::min(s[1] / s[0], -1.0);
        const double level = -m_still->seaRiseM(la, lo, m_turning), lost = groundSpeedMps(la, m_turning);
        cells->land[static_cast<std::size_t>(c)] = land;
        cells->ground[static_cast<std::size_t>(c)] = static_cast<float>(ground);
        landAll += land ? sea.areaM2(c) : 0;
        sea.lay(c, level + ground, std::max(-ground, 0.0));
        sea.push(c, lost, 0);
        sea.roughen(c, kManning);
        const double top = std::max(ground, 0.0);
        air.lay(c, level + top, 101325 / Shell::kGround * std::exp(-top / Shell::kAirM));
        air.push(c, lost, 0);
        air.slide(c, land ? 0 : lost, 0);
        air.roughen(c, land ? onLand * onLand : onSea * onSea);
    }
    {
        const std::lock_guard hold(m_lock);
        m_cells = cells;
    }
    const double seaAtFirst = sea.movingJ() + sea.liftedJ(), airAtFirst = air.movingJ(), seaKg = sea.total() * Shell::kSeaWater, airKg = air.total();
    Extremes worst;
    worst.m_grid = cells->grid;
    worst.m_highest.assign(static_cast<std::size_t>(count), kDry), worst.m_strongest.assign(static_cast<std::size_t>(count), 0.F);
    const auto watch = [&] {
        parallel(threads, count, [&](int from, int to) {
            for (int c = from; c < to; ++c)
            {
                const std::size_t i = static_cast<std::size_t>(c);
                const bool wet = sea.amount(c) > 1;
                const double wind = air.speedMps(c);
                if (wet)
                    worst.m_highest[i] = std::max(worst.m_highest[i], cells->ground[i] + static_cast<float>(sea.amount(c)));
                if (wind > static_cast<double>(worst.m_strongest[i])) // near the ground it is less than that
                    worst.m_strongest[i] = std::max(worst.m_strongest[i], static_cast<float>(wind * nearGround(wind, sea.seconds(), wet)));
            }
        }, 512);
    };
    watch();
    double ahead = 0, aheadAt = 0, turns = 0;
    const auto keep = [&] {
        const auto s = std::make_shared<Snapshot>();
        s->seconds = sea.seconds();
        const std::size_t n = static_cast<std::size_t>(count);
        s->depth.resize(n), s->waterEast.resize(n), s->waterNorth.resize(n), s->windEast.resize(n), s->windNorth.resize(n);
        double wet = 0, momentum = 0, inertia = 0; // the last two of the air about the axis
        for (int c = 0; c < count; ++c)
        {
            const std::size_t i = static_cast<std::size_t>(c);
            const double arm = kEarthRadiusM * std::cos(sea.latitude(c) * kDeg), kg = air.amount(c) * sea.areaM2(c);
            momentum += kg * arm * air.eastMps(c), inertia += kg * arm * arm;
            s->depth[i] = packDepth(sea.amount(c));
            s->waterEast[i] = packSpeed(sea.eastMps(c)), s->waterNorth[i] = packSpeed(sea.northMps(c));
            s->windEast[i] = packSpeed(air.eastMps(c)), s->windNorth[i] = packSpeed(air.northMps(c));
            wet += cells->land[i] && sea.amount(c) > 1 ? sea.areaM2(c) : 0;
        }
        const double now = momentum / inertia;
        ahead += 0.5 * (turns + now) * (s->seconds - aheadAt), turns = now, aheadAt = s->seconds;
        s->whole.airAheadRad = ahead;
        s->whole.landWet = wet / landAll;
        s->whole.seaMovingJ = sea.movingJ(), s->whole.airMovingJ = air.movingJ();
        s->whole.seaWarmerC = std::max(0.0, seaAtFirst - s->whole.seaMovingJ - sea.liftedJ()) / (seaKg * 3990); // J/kg/K, sea water
        s->whole.airWarmerC = std::max(0.0, airAtFirst - s->whole.airMovingJ) / (airKg * 1005);
        const auto known = std::make_shared<const Extremes>(worst);
        const std::lock_guard hold(m_lock);
        m_snapshots.push_back(s);
        m_extremes = known;
        m_progress.seconds = s->seconds;
        m_progress.workSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    };
    keep();
    double next = 0;
    bool cut = false;
    while (!m_cancel && !cut && sea.seconds() < m_settings.hours * 3600)
    {
        sea.step(300, threads);
        // The air follows, over the sea as it lies and moves now.
        air.slideFrom(sea, 1.0, threads);
        parallel(threads, count, [&](int from, int to) {
            for (int c = from; c < to; ++c)
            {
                const bool wet = sea.amount(c) > 1;
                air.raise(c, sea.groundM(c) + sea.amount(c));
                air.roughen(c, wet ? onSea * onSea : onLand * onLand);
            }
        }, 512);
        while (!m_cancel && air.seconds() < sea.seconds())
            air.step(sea.seconds() - air.seconds() + 1e-3, threads);
        watch();
        cut = m_finish && sea.seconds() < m_settings.hours * 3600;
        if (cut || sea.seconds() >= next)
        {
            keep();
            // Often at first, when everything moves.
            next = sea.seconds() + (sea.seconds() < 6 * 3600 ? 300 : sea.seconds() < 24 * 3600 ? 900 : 3600);
        }
    }
    const std::lock_guard hold(m_lock);
    m_progress.finished = !m_cancel;
    m_progress.cut = cut;
    if (cut)
        m_progress.until = sea.seconds();
    m_progress.seconds = std::max(m_progress.seconds, m_progress.finished ? m_progress.until : 0);
}

std::shared_ptr<const SuddenStop::Net> SuddenStop::net(int columns, int rows) const
{
    std::shared_ptr<const Net> cells;
    {
        const std::lock_guard hold(m_lock);
        if (m_net && m_net->columns == columns && m_net->rows == rows)
            return m_net;
        cells = m_cells;
    }
    if (!cells)
        return nullptr;
    const auto n = std::make_shared<Net>();
    n->columns = columns, n->rows = rows;
    n->points.reserve(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows));
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < columns; ++x)
            n->points.push_back(cells->grid->between(-90 + 180 * (y + 0.5) / rows, -180 + 360 * (x + 0.5) / columns));
    const std::lock_guard hold(m_lock);
    return m_net = n;
}

SuddenStop::Pair SuddenStop::around(double seconds) const
{
    const std::lock_guard hold(m_lock);
    if (m_snapshots.empty())
        return {};
    const auto after = std::lower_bound(m_snapshots.begin(), m_snapshots.end(), seconds, [](const auto &s, double t) { return s->seconds < t; });
    if (after == m_snapshots.end())
        return {m_snapshots.back(), m_snapshots.back(), 0};
    if (after == m_snapshots.begin())
        return {*after, *after, 0};
    const auto before = after - 1;
    return {*before, *after, (seconds - (*before)->seconds) / ((*after)->seconds - (*before)->seconds)};
}

SuddenStop::Here SuddenStop::at(double latitudeDeg, double longitudeDeg, double seconds) const
{
    const Pair two = around(seconds);
    std::shared_ptr<const Net> cells;
    {
        const std::lock_guard hold(m_lock);
        cells = m_cells;
    }
    if (!two.before || !cells)
        return {};
    const Shell::Between spot = cells->grid->between(latitudeDeg, longitudeDeg);
    const std::size_t c = static_cast<std::size_t>(spot.cell[0]);
    const auto mix = [&](auto member, auto unpack) { return std::lerp(static_cast<double>(unpack((two.before.get()->*member)[c])), static_cast<double>(unpack((two.after.get()->*member)[c])), two.part); };
    Here h;
    const Place place = m_relief->at(latitudeDeg, longitudeDeg);
    const double ground = place.ocean ? place.heightM : std::max(place.heightM, 0.0);
    const auto over = [&](const Snapshot &s) { return std::max(0.0, surface(spot, [&](std::size_t i) { return s.surface(i, cells->ground); }) - ground); };
    h.groundM = ground;
    h.waterM = std::lerp(over(*two.before), over(*two.after), two.part);
    h.waterEastMps = mix(&Snapshot::waterEast, unpackSpeed), h.waterNorthMps = mix(&Snapshot::waterNorth, unpackSpeed);
    h.windEastMps = mix(&Snapshot::windEast, unpackSpeed), h.windNorthMps = mix(&Snapshot::windNorth, unpackSpeed);
    h.nearGround = nearGround(std::hypot(h.windEastMps, h.windNorthMps), seconds, h.waterM > 1);
    return h;
}

SuddenStop::Story SuddenStop::story(double latitudeDeg, double longitudeDeg) const
{
    std::vector<double> times;
    const bool land = !m_relief->at(latitudeDeg, longitudeDeg).ocean;
    {
        const std::lock_guard hold(m_lock);
        for (const auto &s : m_snapshots)
            times.push_back(s->seconds);
    }
    Story out;
    bool wet = false;
    for (double t : times)
    {
        const Here h = at(latitudeDeg, longitudeDeg, t);
        const double wind = h.nearGround * std::hypot(h.windEastMps, h.windNorthMps);
        if (land && h.waterM > 1 && out.comesS < 0)
            out.comesS = t;
        if (h.waterM > out.deepestM)
            out.deepestM = h.waterM, out.deepestS = t;
        if (wet && h.waterM <= 1)
            out.leavesS = t;
        wet = h.waterM > 1;
        if (wind > out.strongestMps)
            out.strongestMps = wind, out.strongestS = t;
        if (wind > kHurricaneMps)
            out.calmS = t;
    }
    if (wet)
        out.leavesS = -1;
    return out;
}

void SuddenStop::waters(double seconds, int columns, int rows, std::vector<float> &surfaceM) const
{
    const Pair two = around(seconds);
    const auto points = net(columns, rows);
    surfaceM.assign(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows), kDry);
    std::shared_ptr<const Net> cells;
    {
        const std::lock_guard hold(m_lock);
        cells = m_cells;
    }
    if (!two.before || !points || !cells)
        return;
    // At this moment, in every cell. Where water has only just come or gone, it is taken to be there all the same.
    const Snapshot &a = *two.before, &b = *two.after;
    const float part = static_cast<float>(two.part);
    std::vector<float> now(a.depth.size());
    for (std::size_t c = 0; c < now.size(); ++c)
    {
        const float x = a.surface(c, cells->ground), y = b.surface(c, cells->ground);
        now[c] = x > kDry && y > kDry ? std::lerp(x, y, part) : (part < 0.5F ? x : y);
    }
    parallel(4, static_cast<int>(surfaceM.size()), [&](int from, int to) {
        for (std::size_t i = static_cast<std::size_t>(from); i < static_cast<std::size_t>(to); ++i)
            surfaceM[i] = static_cast<float>(surface(points->points[i], [&](std::size_t c) { return now[c]; }));
    }, 4096);
}

void SuddenStop::winds(double seconds, int columns, int rows, std::vector<float> &eastMps, std::vector<float> &northMps) const
{
    const Pair two = around(seconds);
    const auto points = net(columns, rows);
    for (auto *v : {&eastMps, &northMps})
        v->assign(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows), 0.F);
    if (!two.before || !points)
        return;
    parallel(4, static_cast<int>(eastMps.size()), [&](int from, int to) {
        for (std::size_t i = static_cast<std::size_t>(from); i < static_cast<std::size_t>(to); ++i)
            for (std::size_t k = 0; k < 3; ++k)
            {
                const std::size_t c = static_cast<std::size_t>(points->points[i].cell[k]);
                const double share = static_cast<double>(points->points[i].share[k]);
                eastMps[i] += static_cast<float>(share * std::lerp(unpackSpeed(two.before->windEast[c]), unpackSpeed(two.after->windEast[c]), two.part));
                northMps[i] += static_cast<float>(share * std::lerp(unpackSpeed(two.before->windNorth[c]), unpackSpeed(two.after->windNorth[c]), two.part));
            }
    }, 4096);
}

std::shared_ptr<const SuddenStop::Extremes> SuddenStop::extremes() const
{
    const std::lock_guard hold(m_lock);
    return m_extremes;
}

double SuddenStop::Extremes::deepestM(double latitudeDeg, double longitudeDeg, double groundM) const
{
    return std::max(0.0, surface(m_grid->between(latitudeDeg, longitudeDeg), [&](std::size_t c) { return m_highest[c]; }) - groundM);
}

double SuddenStop::Extremes::strongestMps(double latitudeDeg, double longitudeDeg) const
{
    const Shell::Between at = m_grid->between(latitudeDeg, longitudeDeg);
    double wind = 0;
    for (std::size_t k = 0; k < 3; ++k)
        wind += static_cast<double>(at.share[k]) * static_cast<double>(m_strongest[static_cast<std::size_t>(at.cell[k])]);
    return wind;
}

SuddenStop::Toll SuddenStop::toll(const Extremes &extremes, const Relief &relief, const People &people, double turning, const std::atomic<bool> *stop)
{
    Toll t;
    people.visit(0, 0, std::numbers::pi * kEarthRadiusM * 1.01, [&](double latitude, double longitude, double, double count) {
        if (stop && *stop)
            return;
        const Place p = relief.at(latitude, longitude);
        if (groundSpeedMps(latitude, turning) > kThrownMps)
            t.thrown += count;
        if (extremes.deepestM(latitude, longitude, p.ocean ? 0 : std::max(p.heightM, 0.0)) >= 2)
            t.flooded += count;
        else if (extremes.strongestMps(latitude, longitude) > kStrongestTornadoMps)
            t.blown += count;
    });
    return t;
}

SuddenStop::Whole SuddenStop::whole(double seconds) const
{
    const Pair two = around(seconds);
    if (!two.before)
        return {};
    const Whole &a = two.before->whole, &b = two.after->whole;
    const auto mix = [&](double x, double y) { return std::lerp(x, y, two.part); };
    return {mix(a.landWet, b.landWet), mix(a.seaMovingJ, b.seaMovingJ), mix(a.airMovingJ, b.airMovingJ), mix(a.seaWarmerC, b.seaWarmerC), mix(a.airWarmerC, b.airWarmerC), mix(a.airAheadRad, b.airAheadRad)};
}

SuddenStop::Dust SuddenStop::dust(double latitudeDeg, double longitudeDeg, double seconds, double comesS) const
{
    const Place place = m_relief->at(latitudeDeg, longitudeDeg);
    if (place.ocean || seconds <= 0)
        return {};
    const double density = 1.225 * std::exp(-std::max(place.heightM, 0.0) / Shell::kAirM), drag = againstMean(kLandM, Shell::kAirM);
    // Grains with a radius of 10 micrometres sink at 3 cm/s in still air by Stokes' law. All the dust sinks out of the
    // bottom of a layer that the wind keeps stirring.
    constexpr double kSinks = 2 * 1e-5 * 1e-5 * 2600 * kGravity / (9 * 1.8e-5);
    constexpr int kSteps = 32;
    Dust out;
    double kg = 0;
    for (int i = 0; i < kSteps; ++i)
    {
        const double from = seconds * i * i / (kSteps * kSteps), to = seconds * (i + 1) * (i + 1) / (kSteps * kSteps), middle = 0.5 * (from + to);
        const Here here = at(latitudeDeg, longitudeDeg, middle);
        const double friction = drag * std::hypot(here.windEastMps, here.windNorthMps);
        const double blows = comesS < 0 ? to - from : std::clamp(comesS - from, 0.0, to - from);
        out.highM = std::clamp(kKarman * friction * to, std::max(out.highM, 10.0), Shell::kAirM); // it mixes as high as the slow air: nearGround
        kg = (kg + blows * static_cast<double>(dustLifted(static_cast<float>(density), static_cast<float>(friction)))) / (1 + kSinks * (to - from) / out.highM);
    }
    out.perM = CloudFilm::kDustM2Kg * kg / out.highM;
    return out;
}

bool BakeStore::saveSuddenStop(const Relief &relief, const SuddenStop &stop, const std::optional<SuddenStop::Toll> &toll,
                               int level) const
{
    using namespace bakeio;
    std::shared_ptr<const SuddenStop::Net> cells;
    std::shared_ptr<const SuddenStop::Extremes> ext;
    std::vector<std::shared_ptr<const SuddenStop::Snapshot>> snaps;
    SuddenStop::Progress prog;
    {
        const std::lock_guard hold(stop.m_lock);
        if (!stop.m_progress.finished || stop.m_progress.cut || !stop.m_cells || !stop.m_extremes || stop.m_snapshots.empty())
            return false;
        cells = stop.m_cells;
        ext = stop.m_extremes;
        snaps = stop.m_snapshots;
        prog = stop.m_progress;
    }

    const int along = stop.m_settings.along;
    const std::size_t count = cells->ground.size();
    if (count == 0 || ext->m_highest.size() != count || ext->m_strongest.size() != count)
        return false;
    for (const auto &s : snaps)
        if (!s || s->depth.size() != count || s->waterEast.size() != count || s->waterNorth.size() != count ||
            s->windEast.size() != count || s->windNorth.size() != count)
            return false;
    // Thin long runs gently (15 min hours 0-3, 1 h hours 3-24, 3 h days 1-5 -> ~67 snaps); Extremes and Toll stay exact.
    std::vector<std::size_t> keep;
    if (snaps.size() <= 40)
    {
        keep.resize(snaps.size());
        for (std::size_t i = 0; i < snaps.size(); ++i)
            keep[i] = i;
    }
    else
    {
        double lastT = -1e9;
        for (std::size_t i = 0; i < snaps.size(); ++i)
        {
            const double t = snaps[i]->seconds;
            const double step = t < 3 * 3600.0 ? 900.0 : t < 24 * 3600.0 ? 3600.0 : 10800.0;
            if (i == 0 || i + 1 == snaps.size() || t - lastT >= step - 1.0)
            {
                keep.push_back(i);
                lastT = t;
            }
        }
    }
    const std::size_t K = keep.size();

    BinWriter w;
    w.i32(along);
    w.u32(static_cast<std::uint32_t>(count));
    w.f64(prog.seconds);
    w.f64(prog.until);
    w.u8(toll.has_value() ? 1u : 0u);
    if (toll)
    {
        w.f64(toll->thrown);
        w.f64(toll->flooded);
        w.f64(toll->blown);
    }

    w.shuffledF32(cells->ground.data(), count);
    w.shuffledF32(ext->m_highest.data(), count);
    w.shuffledF32(ext->m_strongest.data(), count);

    w.u32(static_cast<std::uint32_t>(K));
    for (std::size_t idx : keep)
    {
        const auto &s = snaps[idx];
        w.f64(s->seconds);
        w.f64(s->whole.landWet);
        w.f64(s->whole.seaMovingJ);
        w.f64(s->whole.airMovingJ);
        w.f64(s->whole.seaWarmerC);
        w.f64(s->whole.airWarmerC);
        w.f64(s->whole.airAheadRad);
    }

    // 14-bit depth (step 4 in packDepth -> <= 0.32% even at 5 m shallow flood) and 0.5 m/s speeds (step 20 in packSpeed), zigzag temporal delta.
    const std::size_t KC = K * count;
    {
        std::vector<std::uint16_t> prev(count, 0), del(KC);
        for (std::size_t k = 0; k < K; ++k)
        {
            const auto &d = snaps[keep[k]]->depth;
            for (std::size_t c = 0; c < count; ++c)
            {
                const std::uint16_t cur = static_cast<std::uint16_t>(std::min<unsigned>((d[c] + 2u) >> 2, 16383u));
                del[k * count + c] = zigzag16(static_cast<std::int16_t>(static_cast<int>(cur) - static_cast<int>(prev[c])));
                prev[c] = cur;
            }
        }
        w.shuffledU16(del.data(), KC);
    }
    const auto writeVel = [&](const auto &pick, bool onlyWet) {
        std::vector<std::int16_t> prev(count, 0);
        std::vector<std::uint16_t> del(KC);
        for (std::size_t k = 0; k < K; ++k)
        {
            const auto &snap = *snaps[keep[k]];
            const auto &v = pick(snap);
            for (std::size_t c = 0; c < count; ++c)
            {
                const int val = (onlyWet && snap.depth[c] == 0) ? 0 : v[c];
                const std::int16_t cur = static_cast<std::int16_t>(val >= 0 ? (val + 10) / 20 : (val - 10) / 20);
                del[k * count + c] = zigzag16(static_cast<std::int16_t>(cur - prev[c]));
                prev[c] = cur;
            }
        }
        w.shuffledU16(del.data(), KC);
    };
    writeVel([](const SuddenStop::Snapshot &s) -> const auto & { return s.waterEast; }, true);
    writeVel([](const SuddenStop::Snapshot &s) -> const auto & { return s.waterNorth; }, true);
    writeVel([](const SuddenStop::Snapshot &s) -> const auto & { return s.windEast; }, false);
    writeVel([](const SuddenStop::Snapshot &s) -> const auto & { return s.windNorth; }, false);
    return saveRaw(suddenStopKey(relief, stop.m_turning, stop.m_settings), w.buf.data(), w.buf.size(), level);
}

std::optional<BakedSuddenStop> BakeStore::loadSuddenStop(const std::shared_ptr<const Relief> &relief,
                                                         const std::shared_ptr<const StillEarth> &still, double turning,
                                                         const StopSettings &settings) const
{
    using namespace bakeio;
    if (!relief)
        return std::nullopt;
    const double clamped = std::clamp(turning, 0.0, 1.0);
    std::vector<std::uint8_t> raw;
    if (!loadRaw(suddenStopKey(*relief, clamped, settings), 256ull * 1024 * 1024, raw))
        return std::nullopt;
    BinReader r(raw.data(), raw.size());

    const int along = r.i32();
    const std::size_t count = r.u32();
    if (!r.ok() || along != settings.along || along <= 0 || along > 256 ||
        count != static_cast<std::size_t>(6) * static_cast<std::size_t>(along) * static_cast<std::size_t>(along))
        return std::nullopt;

    SuddenStop::Progress prog;
    prog.seconds = r.f64();
    prog.until = r.f64();
    prog.finished = true;
    prog.cut = false;
    const std::uint8_t hasToll = r.u8();
    if (!r.ok() || !allFinite(prog.seconds, prog.until) || hasToll > 1)
        return std::nullopt;

    std::optional<SuddenStop::Toll> toll;
    if (hasToll != 0)
    {
        SuddenStop::Toll t;
        t.thrown = r.f64();
        t.flooded = r.f64();
        t.blown = r.f64();
        if (!r.ok() || !allFinite(t.thrown, t.flooded, t.blown))
            return std::nullopt;
        toll = t;
    }

    auto cells = std::make_shared<SuddenStop::Net>();
    cells->ground.resize(count);
    auto ext = std::make_shared<SuddenStop::Extremes>();
    ext->m_highest.resize(count);
    ext->m_strongest.resize(count);
    if (!r.shuffledF32(cells->ground.data(), count) || !r.shuffledF32(ext->m_highest.data(), count) ||
        !r.shuffledF32(ext->m_strongest.data(), count))
        return std::nullopt;
    for (std::size_t c = 0; c < count; ++c)
        if (!allFinite(cells->ground[c], ext->m_highest[c], ext->m_strongest[c]))
            return std::nullopt;

    std::size_t K = 0;
    if (!r.readCount(K, 2000, 56) || K == 0)
        return std::nullopt;
    std::vector<std::shared_ptr<SuddenStop::Snapshot>> snaps(K);
    for (std::size_t k = 0; k < K; ++k)
    {
        auto s = std::make_shared<SuddenStop::Snapshot>();
        s->seconds = r.f64();
        s->whole.landWet = r.f64();
        s->whole.seaMovingJ = r.f64();
        s->whole.airMovingJ = r.f64();
        s->whole.seaWarmerC = r.f64();
        s->whole.airWarmerC = r.f64();
        s->whole.airAheadRad = r.f64();
        if (!r.ok() || !allFinite(s->seconds, s->whole.landWet, s->whole.seaMovingJ, s->whole.airMovingJ,
                                  s->whole.seaWarmerC, s->whole.airWarmerC, s->whole.airAheadRad) ||
            (k > 0 && s->seconds < snaps[k - 1]->seconds))
            return std::nullopt;
        snaps[k] = std::move(s);
    }

    const std::size_t KC = K * count;
    if (KC / count != K || r.remaining() != KC * 10)
        return std::nullopt;

    for (auto &s : snaps)
    {
        s->depth.resize(count);
        s->waterEast.resize(count);
        s->waterNorth.resize(count);
        s->windEast.resize(count);
        s->windNorth.resize(count);
    }
    {
        std::vector<std::uint16_t> del(KC);
        if (!r.shuffledU16(del.data(), KC))
            return std::nullopt;
        std::vector<std::uint16_t> acc(count, 0);
        for (std::size_t k = 0; k < K; ++k)
        {
            auto &d = snaps[k]->depth;
            for (std::size_t c = 0; c < count; ++c)
            {
                acc[c] = static_cast<std::uint16_t>(static_cast<int>(acc[c]) + unzigzag16(del[k * count + c]));
                d[c] = static_cast<std::uint16_t>(std::min<unsigned>(acc[c] << 2, 65535u));
            }
        }
    }
    const auto readVel = [&](auto pick) -> bool {
        std::vector<std::uint16_t> del(KC);
        if (!r.shuffledU16(del.data(), KC))
            return false;
        std::vector<std::int16_t> acc(count, 0);
        for (std::size_t k = 0; k < K; ++k)
        {
            auto &v = pick(*snaps[k]);
            for (std::size_t c = 0; c < count; ++c)
            {
                acc[c] = static_cast<std::int16_t>(acc[c] + unzigzag16(del[k * count + c]));
                v[c] = static_cast<std::int16_t>(std::clamp<int>(acc[c] * 20, -32767, 32767));
            }
        }
        return true;
    };
    if (!readVel([](SuddenStop::Snapshot &s) -> auto & { return s.waterEast; }) ||
        !readVel([](SuddenStop::Snapshot &s) -> auto & { return s.waterNorth; }) ||
        !readVel([](SuddenStop::Snapshot &s) -> auto & { return s.windEast; }) ||
        !readVel([](SuddenStop::Snapshot &s) -> auto & { return s.windNorth; }) || !r.atEnd())
        return std::nullopt;

    auto grid = std::make_shared<const Shell>(Shell::Kind::Water, along);
    cells->grid = grid;
    ext->m_grid = grid;

    std::shared_ptr<SuddenStop> out(new SuddenStop);
    out->m_relief = relief;
    out->m_still = still;
    out->m_turning = clamped;
    out->m_settings = settings;
    out->m_cells = std::move(cells);
    out->m_extremes = std::move(ext);
    out->m_snapshots.reserve(K);
    for (auto &s : snaps)
        out->m_snapshots.push_back(std::move(s));
    out->m_progress = prog;
    return BakedSuddenStop{std::move(out), toll};
}
} // namespace impact
