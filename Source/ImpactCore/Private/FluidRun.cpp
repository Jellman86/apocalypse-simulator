#include "ImpactCore/FluidRun.h"

#include "ImpactCore/Bake.h"
#include "BakeIO.h"
#include "Parallel.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <thread>
#include <vector>

namespace impact
{
namespace
{
constexpr double kPiR = 3.14159265358979323846;
constexpr double kReach = 2.4; // of the smoothing used for the surface, in particle spacings
constexpr float kPressureScale = 1e12f;
constexpr double kDay = 24 * 3600.0; // the blast takes 17 hours to reach the far side of Earth
// Rock this hot boils off the surface when nothing presses on it, and clouds of it condensing hide anything
// hotter underneath.
constexpr float kHottestSeenK = static_cast<float>(kRockVapourK);

struct Point
{
    float x, y, z;
};

double heightAbove(const Point &p)
{
    const double up = p.z + kEarthRadiusM;
    const double flat = double(p.x) * p.x + double(p.y) * p.y;
    // Written this way to keep precision close to the ground.
    return (flat + p.z * (up + kEarthRadiusM)) / (std::sqrt(flat + up * up) + kEarthRadiusM);
}

// Carries spray on along its orbits after the rock simulation has ended, and drops what has come down.
void coast(std::vector<FluidMesh::Lump> &lumps, double seconds, int threads)
{
    parallel(threads, static_cast<int>(lumps.size()), [&](int first, int last) {
        for (int n = first; n < last; ++n)
        {
            FluidMesh::Lump &l = lumps[static_cast<size_t>(n)];
            double at[3] = {l.x, l.y, l.z + kEarthRadiusM}, v[3] = {l.vx, l.vy, l.vz};
            const int steps = static_cast<int>(std::ceil(std::clamp(seconds / 20, 1.0, 1e4)));
            const double dt = seconds / steps;
            const auto pull = [&](double time) {
                const double r2 = at[0] * at[0] + at[1] * at[1] + at[2] * at[2];
                const double g = kGravity * kEarthRadiusM * kEarthRadiusM / (r2 * std::sqrt(r2));
                for (int i = 0; i < 3; ++i)
                    v[i] -= g * at[i] * time;
                return r2 > kEarthRadiusM * kEarthRadiusM;
            };
            bool flying = pull(dt / 2);
            for (int k = 0; k < steps && flying; ++k)
            {
                for (int i = 0; i < 3; ++i)
                    at[i] += v[i] * dt;
                flying = pull(k + 1 < steps ? dt : dt / 2);
            }
            l.x = static_cast<float>(at[0]), l.y = static_cast<float>(at[1]), l.z = static_cast<float>(at[2] - kEarthRadiusM);
            l.vx = static_cast<float>(v[0]), l.vy = static_cast<float>(v[1]), l.vz = static_cast<float>(v[2]);
            if (!flying)
                l.radiusM = 0;
        }
    });
    lumps.erase(std::remove_if(lumps.begin(), lumps.end(), [](const FluidMesh::Lump &l) { return l.radiusM <= 0; }), lumps.end());
}
} // namespace

// Positions are kept as 16-bit steps within a box around the patch, 11 bytes per particle in all. Rock that has
// left the box is listed separately at full precision.
struct FluidRun::Snapshot
{
    double seconds = 0;
    double box = 1; // half its width
    std::vector<std::uint16_t> place; // three per particle, by id; all zero = gone
    std::vector<std::uint16_t> temperature; // K, with the heat held by vapour counted as if it warmed the rock instead
    std::vector<std::uint16_t> pressure;
    std::vector<std::uint8_t> volume; // relative to undisturbed, 64 steps per doubling, 64 = unchanged
    struct Far
    {
        std::uint32_t id;
        Point at;
    };
    std::vector<Far> far;

    bool has(size_t id) const { return place[3 * id] != 0; }
    Point at(size_t id) const
    {
        const auto wide = [this](std::uint16_t v) { return static_cast<float>((v - 32768.0) / 32767.0 * box); };
        return {wide(place[3 * id]), wide(place[3 * id + 1]), wide(place[3 * id + 2])};
    }
};

bool FluidRun::suits(const Scenario &s)
{
    return validate(s).empty() && s.diameterM >= kSmallestM && s.waterDepthM < 0.2 * s.diameterM;
}

FluidSettings FluidRun::settings(const Scenario &scenario, double cellsAcross)
{
    FluidSettings s;
    s.cellsAcross = cellsAcross;
    s.halfWidth = std::clamp(0.9 * Simulation(scenario).summary().craterDiameterM.best / scenario.diameterM, 6.0, 9.5);
    s.depth = 4;
    return s;
}

FluidRun::FluidRun(const Scenario &scenario, const FluidSettings &settings) : m_scenario(scenario), m_settings(settings)
{
    const Summary law = Simulation(scenario).summary();
    // A slow one that comes in flat touches the ground long before it really digs in.
    const double arrival = approach(scenario, contactHeight(scenario, scenario.diameterM / settings.cellsAcross)).seconds;
    m_opening = arrival + 1.5 * law.excavationSeconds;
    m_until = arrival + 5 * law.excavationSeconds; // it has settled by then
    m_impactJ = 0.5 * law.massKg * scenario.speedMps * scenario.speedMps;
    m_progress.until = m_until;
    m_thread = std::thread([this] { work(); });
}

FluidRun::~FluidRun()
{
    m_cancel = true;
    if (m_thread.joinable())
        m_thread.join();
}

FluidProgress FluidRun::progress() const
{
    const std::lock_guard<std::mutex> hold(m_lock);
    return m_progress;
}

std::shared_ptr<const Air> FluidRun::air() const
{
    const std::lock_guard<std::mutex> hold(m_lock);
    return m_air;
}

std::vector<Zone> FluidRun::zones() const
{
    const std::lock_guard<std::mutex> hold(m_lock);
    return m_zones;
}

std::vector<RiskRing> FluidRun::risks() const
{
    const std::lock_guard<std::mutex> hold(m_lock);
    return m_risks;
}

void FluidRun::work()
{
    using Clock = std::chrono::steady_clock;
    const Clock::time_point begin = Clock::now();
    Fluid sim(m_scenario, m_settings);
    {
        std::vector<FluidParticle> start(sim.size());
        for (const FluidParticle &p : sim.particles())
            start[p.id] = p;
        m_melted.assign(start.size(), 0), m_boiled.assign(start.size(), 0);
        const std::lock_guard<std::mutex> hold(m_lock);
        m_start = std::move(start);
        m_progress.particles = sim.size();
        m_progress.spacingM = sim.spacing();
        m_progress.patchRadiusM = sim.patchRadius();
    }
    const double before = sim.totals().sum();
    record(sim);

    // Moments worth keeping get further apart as things slow down.
    const double shortest = 0.12 * m_scenario.diameterM / m_scenario.speedMps;
    double nextRecord = shortest, nextAir = 0.1 * m_opening, widest = 0;
    std::vector<Landing> course(m_start.size(), Landing{}); // by id: where each particle was last heading while in flight
    // What comes down outside the patch, without what came down inside it first and then slid over the edge.
    const auto beyond = [&] {
        std::vector<Landing> out = sim.landings(true);
        std::erase_if(out, [&](const Landing &l) { return course[l.id].massKg > 0 && course[l.id].distanceM < sim.patchRadius(); });
        return out;
    };
    bool cut = false;
    while (!m_cancel && !cut && sim.time() < m_until)
    {
        sim.step();
        cut = m_finish && sim.time() < m_until;
        const bool last = cut || sim.time() >= m_until;
        if (sim.time() >= nextRecord || last)
        {
            nextRecord = sim.time() + std::max(shortest, 0.03 * sim.time());
            // Speeds at the end come from the last interval, so do not let that be a very short one.
            if (nextRecord + shortest > m_until)
                nextRecord = m_until;
            record(sim);
            for (const auto &[id, landing] : sim.falling())
                if (const Landing &known = course[id]; !(known.massKg > 0 && known.seconds < sim.time())) // or it slides on
                    course[id] = landing;
            const double cavity = sim.cavityDiameter();
            if (sim.time() < m_opening)
                widest = std::max(widest, cavity);
            const double drift = (sim.totals().sum() - before) / m_impactJ;
            double falling = 0;
            for (const Landing &l : beyond())
                falling += l.massKg;
            const double escaped = sim.escapedKg();
            const std::lock_guard<std::mutex> hold(m_lock);
            m_progress.seconds = sim.time();
            m_progress.cavityDiameterM = cavity;
            m_progress.widestCavityM = widest;
            m_progress.energyDrift = drift;
            m_progress.fallingKg = falling;
            m_progress.escapedKg = escaped;
            m_progress.workSeconds = std::chrono::duration<double>(Clock::now() - begin).count();
        }
        if (sim.time() >= nextAir || last)
        {
            nextAir = sim.time() * 1.8;
            AirSettings settings;
            // Debris that comes down within the patch lights the sky there too.
            const double inner = 0.55 * widest;
            std::vector<Landing> all = beyond();
            for (const Landing &l : course)
                if (l.massKg > 0 && l.distanceM >= inner && l.distanceM < sim.patchRadius())
                    all.push_back(l);
            settings.patchRadiusM = inner;
            auto air = std::make_shared<const Air>(all, sim.pistons(), kDay, settings);
            const Simulation laws(m_scenario);
            std::vector<Zone> rings = impact::zones(laws, *air, widest);
            std::vector<RiskRing> risks = impact::risks(laws, *air, widest);
            const std::lock_guard<std::mutex> hold(m_lock);
            m_air = std::move(air);
            m_landings = std::move(all);
            m_pistons = sim.pistons();
            m_widest = widest;
            m_zones = std::move(rings);
            m_risks = std::move(risks);
        }
    }
    const double rim = m_cancel || cut ? 0 : rimDiameter(); // it takes shape at the very end
    const std::lock_guard<std::mutex> hold(m_lock);
    m_progress.rimDiameterM = rim;
    m_progress.finished = !m_cancel;
    m_progress.cut = cut;
    if (cut)
        m_progress.until = sim.time();
}

// The highest ground around the finished crater, averaged over all directions, further out than the hole once reached:
// what stands higher inside is a peak in the middle. The largest impacts leave several rings of much the same height,
// and then there is no one answer.
double FluidRun::rimDiameter() const
{
    FluidMesh ground;
    const double widest = progress().widestCavityM, ring = progress().spacingM, patch = 0.92 * progress().patchRadiusM;
    if (widest <= 0 || mesh(m_until, ground, m_settings.threads) < 0)
        return 0;
    const auto height = [](const FluidMesh::Vertex &v) { return std::hypot(double(v.x), double(v.y), double(v.z) + kEarthRadiusM) - kEarthRadiusM; };
    // One that came in at an angle digs its crater to one side of the point it was aimed at.
    double x = 0, y = 0, low = 0;
    for (const FluidMesh::Vertex &v : ground.vertices)
        if (const double h = height(v); h < 0 && v.nz > 0.5f && std::hypot(v.x, v.y) < 0.8 * patch)
            x -= h * v.x, y -= h * v.y, low -= h;
    if (low <= 0)
        return 0;
    x /= low, y /= low;
    const size_t rings = static_cast<size_t>((patch - std::hypot(x, y)) / ring);
    std::vector<double> sum(rings, 0), count(rings, 0), level(rings, 0);
    for (const FluidMesh::Vertex &v : ground.vertices)
        if (const size_t k = static_cast<size_t>(std::hypot(v.x - x, v.y - y) / ring); k < rings && v.nz > 0.5f)
            sum[k] += height(v), ++count[k];
    // A single ring of particles is uneven, so take three together.
    for (size_t k = 1; k + 1 < rings; ++k)
        level[k] = (sum[k - 1] + sum[k] + sum[k + 1]) / std::max(1.0, count[k - 1] + count[k] + count[k + 1]);
    const size_t first = std::max<size_t>(1, static_cast<size_t>(0.5 * widest / ring));
    size_t best = 0;
    for (size_t k = first; k + 1 < rings; ++k)
        if (level[k] > level[best])
            best = k;
    if (best == 0 || best + 2 >= rings)
        return 0;
    for (size_t k = first + 1; k + 2 < rings; ++k)
        if (level[k] > level[k - 1] && level[k] >= level[k + 1] && level[k] > 0.8 * level[best] && std::max(k, best) - std::min(k, best) > 3)
            return 0;
    return 2 * (static_cast<double>(best) + 0.5) * ring;
}

void FluidRun::record(const Fluid &sim)
{
    const std::vector<FluidParticle> now = sim.particles();
    const size_t total = m_start.size();
    auto s = std::make_shared<Snapshot>();
    s->seconds = sim.time();
    s->box = 2.5 * sim.patchRadius();
    s->place.assign(3 * total, 0);
    s->temperature.assign(total, 0);
    s->pressure.assign(total, 0);
    s->volume.assign(total, 64);
    double peak = 0;
    for (const FluidParticle &p : now)
    {
        const FluidParticle &first = m_start[p.id];
        if (std::max({std::abs(p.x), std::abs(p.y), std::abs(p.z)}) < s->box)
        {
            const auto narrow = [&](float v) { return static_cast<std::uint16_t>(32768 + std::lround(v / s->box * 32767)); };
            s->place[3 * p.id] = narrow(p.x);
            s->place[3 * p.id + 1] = narrow(p.y);
            s->place[3 * p.id + 2] = narrow(p.z);
        }
        else
            s->far.push_back({p.id, {p.x, p.y, p.z}});
        s->temperature[p.id] = static_cast<std::uint16_t>(std::clamp(p.temperatureK + p.boiledK, 0.f, 65535.f));
        const float shock = std::max(0.f, p.pressure - first.pressure);
        s->pressure[p.id] = static_cast<std::uint16_t>(65535 * std::sqrt(std::min(1.f, shock / kPressureScale)));
        s->volume[p.id] = static_cast<std::uint8_t>(std::clamp(64 + 64 * std::log2(first.density / p.density), 1.f, 255.f));
        peak = std::max(peak, double(p.peakPressure));
        m_melted[p.id] = std::max(0.f, p.molten - first.molten);
        m_boiled[p.id] = p.vapour;
    }
    double melted = 0, vaporised = 0;
    for (size_t i = 0; i < total; ++i)
        melted += double(m_melted[i]) * m_start[i].mass, vaporised += double(m_boiled[i]) * m_start[i].mass;
    const std::lock_guard<std::mutex> hold(m_lock);
    m_snapshots.push_back(std::move(s));
    m_progress.peakPressurePa = std::max(m_progress.peakPressurePa, peak);
    m_progress.meltedKg = melted;
    m_progress.vaporisedKg = std::max(m_progress.vaporisedKg, vaporised);
}

namespace
{
// A particle that lands stands for a sheet of rubble, not for a hill as wide and high as itself. So where rock lies still,
// spread what sticks out over the ground around it, by one and a half particles, which is finer than anything the simulation
// can tell. The ground becomes a map of heights for that, `side` cells of `cell` metres each way from (x0, x0).
void settle(FluidMesh &mesh, const std::vector<float> &calm, float x0, float cell, int side, double spacing)
{
    constexpr size_t kValues = 7; // how still it is, then times that: the height, and what the rock is like
    using Values = std::array<float, kValues>;
    const size_t wide = static_cast<size_t>(side);
    std::vector<Values> map(wide * wide, Values{});
    std::vector<float> top(wide * wide, -1e30f);
    // Which way it lies from Earth's centre, as for where it came from.
    const auto outward = [](const FluidMesh::Vertex &v) {
        const double up = double(v.z) + kEarthRadiusM, r = std::sqrt(double(v.x) * v.x + double(v.y) * v.y + up * up);
        return std::array<float, 2>{static_cast<float>(v.x / r), static_cast<float>(v.y / r)};
    };
    const auto cellOf = [&](float v) { return std::clamp(static_cast<int>((v - x0) / cell), 0, side - 1); };
    for (size_t i = 0; i < mesh.vertices.size(); ++i)
    {
        const FluidMesh::Vertex &v = mesh.vertices[i];
        const size_t at = static_cast<size_t>(cellOf(v.y)) * wide + static_cast<size_t>(cellOf(v.x));
        const float height = static_cast<float>(heightAbove({v.x, v.y, v.z})), c = calm[i];
        if (c <= 0 || height <= top[at])
            continue;
        top[at] = height;
        // How far it has moved, not where it came from: that rises from one side to the other, so next to the edge of the
        // patch, with neighbours on one side only, the average would be off.
        const auto [x, y] = outward(v);
        map[at] = {c, c * height, c * (v.fromX - x), c * (v.fromY - y), c * v.depth, c * v.temperatureK, c * v.shockPa};
    }
    // A Gaussian, along one axis and then along the other.
    const double sigma = 1.5 * spacing / cell;
    const int reach = static_cast<int>(3 * sigma) + 1;
    std::vector<float> weight(static_cast<size_t>(reach) + 1);
    for (int k = 0; k <= reach; ++k)
        weight[static_cast<size_t>(k)] = static_cast<float>(std::exp(-0.5 * k * k / (sigma * sigma)));
    std::vector<Values> blurred(map.size());
    for (const bool across : {true, false})
    {
        for (int y = 0; y < side; ++y)
            for (int x = 0; x < side; ++x)
            {
                Values sum{};
                for (int k = -reach; k <= reach; ++k)
                {
                    const int a = across ? x + k : x, b = across ? y : y + k;
                    if (a < 0 || b < 0 || a >= side || b >= side)
                        continue;
                    const Values &from = map[static_cast<size_t>(b) * wide + static_cast<size_t>(a)];
                    const float w = weight[static_cast<size_t>(std::abs(k))];
                    for (size_t n = 0; n < kValues; ++n)
                        sum[n] += w * from[n];
                }
                blurred[static_cast<size_t>(y) * wide + static_cast<size_t>(x)] = sum;
            }
        map.swap(blurred);
    }
    for (size_t i = 0; i < mesh.vertices.size(); ++i)
    {
        FluidMesh::Vertex &v = mesh.vertices[i];
        const float t = calm[i];
        if (t <= 0)
            continue;
        const float fx = (v.x - x0) / cell - 0.5f, fy = (v.y - x0) / cell - 0.5f;
        const int x = std::clamp(static_cast<int>(fx), 0, side - 2), y = std::clamp(static_cast<int>(fy), 0, side - 2);
        const float px = fx - static_cast<float>(x), py = fy - static_cast<float>(y);
        const auto near = [&](int a, int b) { return map[static_cast<size_t>(y + b) * wide + static_cast<size_t>(x + a)]; };
        const Values q[4] = {near(0, 0), near(1, 0), near(0, 1), near(1, 1)};
        if (std::min({q[0][0], q[1][0], q[2][0], q[3][0]}) < 1e-3f)
            continue;
        Values is{};
        for (size_t n = 1; n < kValues; ++n)
            is[n] = (q[0][n] / q[0][0] * (1 - px) + q[1][n] / q[1][0] * px) * (1 - py) + (q[2][n] / q[2][0] * (1 - px) + q[3][n] / q[3][0] * px) * py;
        const auto height = [&](int k) { return q[k][1] / q[k][0]; };
        const float slopeX = ((height(1) - height(0)) * (1 - py) + (height(3) - height(2)) * py) / cell, slopeY = ((height(2) - height(0)) * (1 - px) + (height(3) - height(1)) * px) / cell;
        const double up = double(v.z) + kEarthRadiusM, r = std::sqrt(double(v.x) * v.x + double(v.y) * v.y + up * up);
        const float nx = static_cast<float>(v.x / r) - slopeX, ny = static_cast<float>(v.y / r) - slopeY, nz = static_cast<float>(up / r), whole = std::sqrt(nx * nx + ny * ny + nz * nz);
        const float mx = v.nx + t * (nx / whole - v.nx), my = v.ny + t * (ny / whole - v.ny), mz = v.nz + t * (nz / whole - v.nz), length = std::sqrt(mx * mx + my * my + mz * mz);
        if (length > 0)
            v.nx = mx / length, v.ny = my / length, v.nz = mz / length;
        const double lift = t * (is[1] - heightAbove({v.x, v.y, v.z})) / r;
        v.x += static_cast<float>(v.x * lift), v.y += static_cast<float>(v.y * lift), v.z += static_cast<float>(up * lift);
        const auto [ox, oy] = outward(v);
        v.fromX += t * (ox + is[2] - v.fromX), v.fromY += t * (oy + is[3] - v.fromY), v.depth += t * (is[4] - v.depth);
        v.temperatureK += t * (is[5] - v.temperatureK), v.shockPa += t * (is[6] - v.shockPa);
    }
}
} // namespace

double FluidRun::mesh(double seconds, FluidMesh &out, int threads, const FluidLook &look) const
{
    out.vertices.clear();
    out.triangles.clear();
    out.lumps.clear();

    // Four snapshots around the wanted time, for a smooth path through them.
    std::shared_ptr<const Snapshot> s[4];
    double dx = 0, patch = 0;
    bool over = false;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        if (m_snapshots.empty())
            return -1;
        const auto after = std::upper_bound(m_snapshots.begin(), m_snapshots.end(), seconds, [](double t, const auto &x) { return t < x->seconds; });
        const std::ptrdiff_t i = after - m_snapshots.begin(), last = static_cast<std::ptrdiff_t>(m_snapshots.size()) - 1;
        for (std::ptrdiff_t k = 0; k < 4; ++k)
            s[k] = m_snapshots[static_cast<size_t>(std::clamp<std::ptrdiff_t>(i - 2 + k, 0, last))];
        over = m_progress.finished;
        dx = m_progress.spacingM;
        patch = m_progress.patchRadiusM;
    }
    // Past the last snapshot, take the last interval so that speeds are known.
    if (s[1] == s[2])
        s[1] = s[0], s[0] = s[1];
    const double from = s[1]->seconds, to = s[2]->seconds, span = to - from;
    const double shown = std::clamp(seconds, from, to);
    const float f = span > 0 ? static_cast<float>((shown - from) / span) : 0.f;
    // Hermite weights, with slopes taken across the neighbouring snapshots.
    const float h01 = f * f * (3 - 2 * f), h00 = 1 - h01, h10 = f * (1 - f) * (1 - f), h11 = -f * f * (1 - f);
    const double wideA = s[2]->seconds - s[0]->seconds, wideB = s[3]->seconds - s[1]->seconds;
    const float slopeA = wideA > 0 ? static_cast<float>(span / wideA) : 0.f, slopeB = wideB > 0 ? static_cast<float>(span / wideB) : 0.f;

    // For a cutaway, the ground that lay on the near side goes, apart from the outermost layers, which make a
    // bowl to look into. Flying rock and the asteroid stay.
    const double floorDepth = std::min(m_settings.depth * m_scenario.diameterM, 0.45 * kEarthRadiusM);
    const auto gone = [&](size_t i) {
        const FluidParticle &p = m_start[i];
        if (!look.cutaway || p.y <= 0 || p.rock == Rock::Asteroid)
            return false;
        const Point o{p.x, p.y, p.z};
        const double along = kEarthRadiusM * std::atan2(std::hypot(p.x, p.y), p.z + kEarthRadiusM);
        return along < patch - 5 * dx && heightAbove(o) > -floorDepth + 5 * dx;
    };

    // Where everything is. Rock that has been removed by either end of the interval is left out.
    const size_t total = m_start.size();
    std::vector<Point> at(total);
    std::vector<std::uint8_t> here(total);
    parallel(threads, static_cast<int>(total), [&](int first, int last) {
        for (size_t i = static_cast<size_t>(first); i < static_cast<size_t>(last); ++i)
        {
            here[i] = !gone(i) && s[1]->has(i) && s[2]->has(i) && (seconds >= 0 || m_start[i].rock != Rock::Asteroid);
            if (!here[i])
                continue;
            const Point b = s[1]->at(i), c = s[2]->at(i), a = s[0]->has(i) ? s[0]->at(i) : b, d = s[3]->has(i) ? s[3]->at(i) : c;
            const auto path = [&](float pa, float pb, float pc, float pd) { return h00 * pb + h01 * pc + h10 * slopeA * (pc - pa) + h11 * slopeB * (pd - pb); };
            at[i] = {path(a.x, b.x, c.x, d.x), path(a.y, b.y, c.y, d.y), path(a.z, b.z, c.z, d.z)};
        }
    });
    const auto mix = [f](double a, double b) { return static_cast<float>(a + (b - a) * f); };
    const auto temperatureOf = [&](size_t i) { return mix(s[1]->temperature[i], s[2]->temperature[i]); };
    const auto volumeOf = [&](size_t i) { return std::min(2.f, std::exp2((mix(s[1]->volume[i], s[2]->volume[i]) - 64) / 64)); };

    // Particles sorted into cells as wide as the smoothing reaches.
    const float reach = static_cast<float>(kReach * dx);
    float top = 0;
    const double drop = kEarthRadiusM * (1 - std::cos(patch / kEarthRadiusM));
    const float ceiling = static_cast<float>(1.5 * patch);
    const float x0 = static_cast<float>(-patch - 2 * reach), z0 = static_cast<float>(-drop - 0.45 * kEarthRadiusM);
    double lowest = 0;
    for (size_t i = 0; i < total; ++i)
        if (here[i])
        {
            top = std::max(top, std::min(ceiling, at[i].z));
            lowest = std::min(lowest, double(at[i].z));
        }
    const float floorZ = std::max(z0, static_cast<float>(lowest) - 2 * reach);
    const int nx = static_cast<int>(-2 * x0 / reach) + 1, nz = static_cast<int>((top - floorZ) / reach) + 3;
    const int cells = nx * nx * nz;
    std::vector<int> cellOf(total, -1), start(static_cast<size_t>(cells) + 1, 0);
    for (size_t i = 0; i < total; ++i)
    {
        if (!here[i])
            continue;
        const float gx = (at[i].x - x0) / reach, gy = (at[i].y - x0) / reach, gz = (at[i].z - floorZ) / reach;
        if (gx < 0 || gy < 0 || gz < 0 || gx >= static_cast<float>(nx) || gy >= static_cast<float>(nx) || gz >= static_cast<float>(nz))
            continue;
        cellOf[i] = (static_cast<int>(gz) * nx + static_cast<int>(gy)) * nx + static_cast<int>(gx);
        ++start[static_cast<size_t>(cellOf[i]) + 1];
    }
    for (size_t c = 1; c < start.size(); ++c)
        start[c] += start[c - 1];
    struct Packed
    {
        Point p;
        float volume;
        std::uint32_t id;
    };
    std::vector<Packed> packed(static_cast<size_t>(start.back()));
    {
        std::vector<int> next(start.begin(), start.end() - 1);
        for (size_t i = 0; i < total; ++i)
            if (cellOf[i] >= 0)
                packed[static_cast<size_t>(next[static_cast<size_t>(cellOf[i])]++)] = {at[i], volumeOf(i), static_cast<std::uint32_t>(i)};
    }

    // Cells packed with rock and surrounded by packed cells are certainly inside. Most of the patch is, and
    // leaving it out makes this several times faster.
    const auto cellAt = [&](int x, int y, int z) { return static_cast<size_t>((z * nx + y) * nx + x); };
    std::vector<std::uint8_t> full(static_cast<size_t>(cells), 0), inside = full, buried = full;
    const double crowd = 0.62 * kReach * kReach * kReach; // out of 13.8 if perfectly even
    for (size_t c = 0; c < full.size(); ++c)
        full[c] = start[c + 1] - start[c] > crowd;
    const auto erode = [&](const std::vector<std::uint8_t> &in, std::vector<std::uint8_t> &result) {
        for (int z = 1; z + 1 < nz; ++z)
            for (int y = 1; y + 1 < nx; ++y)
                for (int x = 1; x + 1 < nx; ++x)
                {
                    bool all = true;
                    for (int c = -1; all && c <= 1; ++c)
                        for (int b = -1; all && b <= 1; ++b)
                            for (int a = -1; all && a <= 1; ++a)
                                all = in[cellAt(x + a, y + b, z + c)] != 0;
                    result[cellAt(x, y, z)] = all;
                }
    };
    erode(full, inside);   // the field here is taken as solid
    erode(inside, buried); // particles here only reach solid cells

    // How much of the space around each grid point is rock: 1 deep inside, 1/2 at a flat surface.
    const float s1 = static_cast<float>(look.detail * dx);
    const int gx = static_cast<int>(static_cast<float>(nx) * reach / s1), gz = static_cast<int>(static_cast<float>(nz) * reach / s1);
    std::vector<float> field(static_cast<size_t>(gx) * static_cast<size_t>(gx) * static_cast<size_t>(gz), 0.f);
    const auto node = [&](int x, int y, int z) { return (static_cast<size_t>(z) * static_cast<size_t>(gx) + static_cast<size_t>(y)) * static_cast<size_t>(gx) + static_cast<size_t>(x); };
    const double hs = kReach / 2; // Wendland C2, as in Fluid.cpp
    const float peak = static_cast<float>(21 / (16 * kPiR * hs * hs * hs));
    const auto kernel = [&](float r2) { // r2 over reach^2, times one particle's volume
        const float q = std::sqrt(r2), k = 1 - q;
        return peak * k * k * k * k * (4 * q + 1);
    };
    const int slabs = std::max(1, gz / 6);
    parallel(
        threads, slabs,
        [&](int first, int last) {
            const int zLow = first * gz / slabs, zHigh = last * gz / slabs;
            const int cellLow = std::max(0, static_cast<int>(static_cast<float>(zLow) * s1 / reach) - 1);
            const int cellHigh = std::min(nz - 1, static_cast<int>(static_cast<float>(zHigh) * s1 / reach) + 1);
            for (size_t c = cellAt(0, 0, cellLow); c < cellAt(0, 0, cellHigh + 1); ++c)
            {
                if (buried[c])
                    continue;
                for (int n = start[c]; n < start[c + 1]; ++n)
                {
                    const Packed &q = packed[static_cast<size_t>(n)];
                    const float cx = (q.p.x - x0) / s1, cy = (q.p.y - x0) / s1, cz = (q.p.z - floorZ) / s1, wide = reach / s1;
                    const float shrink = 1 / (wide * wide);
                    for (int z = std::max(zLow, static_cast<int>(std::ceil(cz - wide))); z <= std::min(zHigh - 1, static_cast<int>(cz + wide)); ++z)
                        for (int y = std::max(0, static_cast<int>(std::ceil(cy - wide))); y <= std::min(gx - 1, static_cast<int>(cy + wide)); ++y)
                        {
                            const float dz = static_cast<float>(z) - cz, dy = static_cast<float>(y) - cy;
                            const float side = (dz * dz + dy * dy) * shrink;
                            if (side >= 1)
                                continue;
                            const float half = wide * std::sqrt(1 - side);
                            const int xa = std::max(0, static_cast<int>(std::ceil(cx - half))), xb = std::min(gx - 1, static_cast<int>(cx + half));
                            float *row = field.data() + node(0, y, z);
                            for (int x = xa; x <= xb; ++x)
                            {
                                const float ex = static_cast<float>(x) - cx;
                                row[x] += q.volume * kernel(std::min(1.f, side + ex * ex * shrink));
                            }
                        }
                }
            }
            for (int z = zLow; z < zHigh; ++z)
                for (int y = 0; y < gx; ++y)
                    for (int x = 0; x < gx; ++x)
                    {
                        const auto in = [&](int v) { return static_cast<int>(static_cast<float>(v) * s1 / reach); };
                        if (inside[cellAt(std::min(nx - 1, in(x)), std::min(nx - 1, in(y)), std::min(nz - 1, in(z)))])
                            field[node(x, y, z)] = 1;
                    }
        },
        1);

    // Surface nets: one vertex in every grid cube that the surface passes through, joined up across the cube
    // edges it cuts. The sides and floor of the patch are not real surfaces, so cubes there are skipped.
    constexpr float kLevel = 0.5f;
    const double rim = patch - 3.2 * dx;
    std::vector<int> vertexAt(field.size(), -1);
    const auto position = [&](float x, float y, float z) { return Point{x0 + x * s1, x0 + y * s1, floorZ + z * s1}; };
    for (int z = 0; z + 1 < gz; ++z)
        for (int y = 0; y + 1 < gx; ++y)
            for (int x = 0; x + 1 < gx; ++x)
            {
                float v[8];
                int in = 0;
                for (int k = 0; k < 8; ++k)
                {
                    v[k] = field[node(x + (k & 1), y + ((k >> 1) & 1), z + (k >> 2))];
                    in += v[k] > kLevel;
                }
                if (in == 0 || in == 8)
                    continue;
                float sx = 0, sy = 0, sz = 0;
                int cuts = 0;
                for (int a = 0; a < 8; ++a)
                    for (int axis = 1; axis < 8; axis <<= 1)
                    {
                        const int b = a | axis;
                        if (b == a || (v[a] > kLevel) == (v[b] > kLevel))
                            continue;
                        const float t = (kLevel - v[a]) / (v[b] - v[a]);
                        sx += static_cast<float>(a & 1) + (axis == 1 ? t : 0);
                        sy += static_cast<float>((a >> 1) & 1) + (axis == 2 ? t : 0);
                        sz += static_cast<float>(a >> 2) + (axis == 4 ? t : 0);
                        ++cuts;
                    }
                const float n = static_cast<float>(cuts);
                const Point p = position(static_cast<float>(x) + sx / n, static_cast<float>(y) + sy / n, static_cast<float>(z) + sz / n);
                const double height = heightAbove(p), along = kEarthRadiusM * std::atan2(std::hypot(p.x, p.y), p.z + kEarthRadiusM);
                if (height < 2 * dx && (along > rim || height < -std::min(floorDepth, 0.45 * kEarthRadiusM) + 3.5 * dx))
                    continue;
                vertexAt[node(x, y, z)] = static_cast<int>(out.vertices.size());
                FluidMesh::Vertex w{};
                w.x = p.x, w.y = p.y, w.z = p.z;
                out.vertices.push_back(w);
            }
    const auto quad = [&](int a, int b, int c, int d, bool flip) {
        if (a < 0 || b < 0 || c < 0 || d < 0)
            return;
        const auto u = [](int i) { return static_cast<std::uint32_t>(i); };
        if (flip)
            std::swap(b, d);
        for (const std::uint32_t i : {u(a), u(b), u(c), u(a), u(c), u(d)})
            out.triangles.push_back(i);
    };
    for (int z = 1; z + 1 < gz; ++z)
        for (int y = 1; y + 1 < gx; ++y)
            for (int x = 1; x + 1 < gx; ++x)
            {
                if (vertexAt[node(x, y, z)] < 0)
                    continue;
                const auto id = [&](int a, int b, int c) { return vertexAt[node(x - a, y - b, z - c)]; };
                const bool in = field[node(x, y, z)] > kLevel;
                if (in != (field[node(x + 1, y, z)] > kLevel))
                    quad(id(0, 0, 0), id(0, 1, 0), id(0, 1, 1), id(0, 0, 1), !in);
                if (in != (field[node(x, y + 1, z)] > kLevel))
                    quad(id(0, 0, 0), id(0, 0, 1), id(1, 0, 1), id(1, 0, 0), !in);
                if (in != (field[node(x, y, z + 1)] > kLevel))
                    quad(id(0, 0, 0), id(1, 0, 0), id(1, 1, 0), id(0, 1, 0), !in);
            }

    // What the rock at each vertex is like, averaged over the particles around it, and how still it lies: from 1 down to 0 at
    // half the speed of rock that has fallen one particle deep.
    std::vector<float> calm(out.vertices.size(), 0.f);
    const double restless = 0.5 * std::sqrt(2 * kGravity * dx);
    parallel(threads, static_cast<int>(out.vertices.size()), [&](int first, int last) {
        for (int n = first; n < last; ++n)
        {
            FluidMesh::Vertex &v = out.vertices[static_cast<size_t>(n)];
            const int cx = static_cast<int>((v.x - x0) / reach), cy = static_cast<int>((v.y - x0) / reach), cz = static_cast<int>((v.z - floorZ) / reach);
            double sum = 0, fromX = 0, fromY = 0, depth = 0, heating = 0, rest = 0, shock = 0, gxs = 0, gys = 0, gzs = 0, vx = 0, vy = 0, vz = 0;
            for (int z = std::max(0, cz - 1); z <= std::min(nz - 1, cz + 1); ++z)
                for (int y = std::max(0, cy - 1); y <= std::min(nx - 1, cy + 1); ++y)
                    for (int k = start[cellAt(std::max(0, cx - 1), y, z)]; k < start[cellAt(std::min(nx - 1, cx + 1), y, z) + 1]; ++k)
                    {
                        const Packed &q = packed[static_cast<size_t>(k)];
                        const float x = v.x - q.p.x, y1 = v.y - q.p.y, z1 = v.z - q.p.z;
                        const float r2 = (x * x + y1 * y1 + z1 * z1) / (reach * reach);
                        if (r2 >= 1)
                            continue;
                        const float w = q.volume * kernel(r2), edge = 1 - std::sqrt(r2), pull = q.volume * edge * edge * edge;
                        const FluidParticle &origin = m_start[q.id];
                        const Point o{origin.x, origin.y, origin.z};
                        const double up = o.z + kEarthRadiusM, r = std::sqrt(double(o.x) * o.x + double(o.y) * o.y + up * up);
                        sum += w;
                        fromX += w * o.x / r, fromY += w * o.y / r;
                        // The asteroid did not come from the map, so it counts as deep rock.
                        depth += w * (origin.rock == Rock::Asteroid ? 6.0 : (kEarthRadiusM - r) / dx);
                        heating += w * (temperatureOf(q.id) - origin.temperatureK);
                        rest += w * origin.temperatureK;
                        shock += w * mix(s[1]->pressure[q.id], s[2]->pressure[q.id]);
                        gxs += pull * x, gys += pull * y1, gzs += pull * z1;
                        const Point b = s[1]->at(q.id), c = s[2]->at(q.id);
                        vx += w * (c.x - b.x), vy += w * (c.y - b.y), vz += w * (c.z - b.z);
                    }
            if (sum <= 0)
                continue;
            v.fromX = static_cast<float>(fromX / sum), v.fromY = static_cast<float>(fromY / sum);
            v.depth = static_cast<float>(depth / sum);
            // Undisturbed ground is cold on top however hot it is a layer down. Rock dug up from below brings
            // its own heat with it. A cutaway leaves that out, so that what the impact heated stands out.
            const double dugUp = look.cutaway ? 0.0 : std::clamp(v.depth - 1.0, 0.0, 1.0);
            v.temperatureK = std::min(kHottestSeenK, static_cast<float>(288 + std::max(0.0, heating / sum) + dugUp * std::max(0.0, rest / sum - 288)));
            const double share = shock / sum / 65535;
            v.shockPa = static_cast<float>(share * share * kPressureScale);
            const double length = std::sqrt(gxs * gxs + gys * gys + gzs * gzs) + 1e-30;
            v.nx = static_cast<float>(gxs / length), v.ny = static_cast<float>(gys / length), v.nz = static_cast<float>(gzs / length);
            const double speed = span > 0 ? std::sqrt(vx * vx + vy * vy + vz * vz) / (sum * span) : 0;
            calm[static_cast<size_t>(n)] = static_cast<float>(std::clamp(1 - speed / restless, 0.0, 1.0));
            if (look.cutaway) // its wall is no ground
                calm[static_cast<size_t>(n)] *= static_cast<float>(std::clamp(-v.y / (2 * dx) - 1, 0.0, 1.0));
        }
    });
    settle(out, calm, x0, s1, gx, dx);

    // Spray: particles where rock fills too little of the space for the surface above to include them.
    const float ball = static_cast<float>(dx * std::cbrt(3 / (4 * kPiR)));
    const auto addLump = [&](size_t i, const Point &p, const Point &b, const Point &c) {
        const float perSecond = span > 0 ? static_cast<float>(1 / span) : 0.f;
        // The way covered between two snapshots gives the speed half way. Gravity does the rest.
        const double up = p.z + kEarthRadiusM, r2 = double(p.x) * p.x + double(p.y) * p.y + up * up;
        const double fall = kGravity * kEarthRadiusM * kEarthRadiusM / (r2 * std::sqrt(r2)) * (shown - 0.5 * (from + to));
        const auto speed = [&](float before, float after, double place) { return static_cast<float>((after - before) * perSecond - fall * place); };
        out.lumps.push_back({p.x, p.y, p.z, speed(b.x, c.x, p.x), speed(b.y, c.y, p.y), speed(b.z, c.z, up), ball * std::cbrt(volumeOf(i)), 0, temperatureOf(i), static_cast<std::uint32_t>(i)});
    };
    for (size_t i = 0; i < total; ++i)
    {
        if (!here[i] || m_start[i].fixed || heightAbove(at[i]) < 0.7 * dx)
            continue;
        if (cellOf[i] >= 0)
        {
            const float px = (at[i].x - x0) / s1, py = (at[i].y - x0) / s1, pz = (at[i].z - floorZ) / s1;
            const int x = static_cast<int>(px + 0.5f), y = static_cast<int>(py + 0.5f), z = static_cast<int>(pz + 0.5f);
            if (x >= 0 && y >= 0 && z >= 0 && x < gx && y < gx && z < gz && field[node(x, y, z)] > kLevel)
                continue;
        }
        addLump(i, at[i], s[1]->at(i), s[2]->at(i));
    }
    // Rock beyond the box, in either snapshot. Both lists are in the same order as the solver's particles, not
    // by id, so match them up.
    std::vector<std::pair<std::uint32_t, Point>> earlier;
    for (const Snapshot::Far &a : s[1]->far)
        earlier.emplace_back(a.id, a.at);
    std::sort(earlier.begin(), earlier.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    for (const Snapshot::Far &b : s[2]->far)
    {
        const auto a = std::lower_bound(earlier.begin(), earlier.end(), b.id, [](const auto &e, std::uint32_t id) { return e.first < id; });
        Point p = b.at;
        if (a != earlier.end() && a->first == b.id)
            p = a->second;
        else if (s[1]->has(b.id))
            p = s[1]->at(b.id);
        addLump(b.id, {p.x + (b.at.x - p.x) * f, p.y + (b.at.y - p.y) * f, p.z + (b.at.z - p.z) * f}, p, b.at);
    }
    for (const auto &[id, a] : earlier) // on its way back into the box
        if (s[2]->has(id))
        {
            const Point b = s[2]->at(id);
            addLump(id, {a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f, a.z + (b.z - a.z) * f}, a, b);
        }
    if (seconds > to && over)
        coast(out.lumps, seconds - to, threads);

    // A sheet of rock thins as it grows, and its fragments fill the gaps between these lumps. Take each lump to
    // reach half way to its fourth nearest neighbour, but no more than four times its first size.
    std::vector<FluidMesh::Lump> &lumps = out.lumps;
    parallel(threads, static_cast<int>(lumps.size()), [&](int first, int last) {
        for (size_t n = static_cast<size_t>(first); n < static_cast<size_t>(last); ++n)
        {
            float nearest[4] = {1e30f, 1e30f, 1e30f, 1e30f};
            for (size_t o = 0; o < lumps.size(); ++o)
            {
                const float x = lumps[o].x - lumps[n].x, y = lumps[o].y - lumps[n].y, z = lumps[o].z - lumps[n].z;
                float d = x * x + y * y + z * z;
                if (o != n && d < nearest[3])
                    for (float &slot : nearest)
                        if (d < slot)
                            std::swap(d, slot);
            }
            lumps[n].spreadM = std::clamp(0.5f * std::sqrt(nearest[3]), lumps[n].radiusM, 4 * lumps[n].radiusM);
        }
    });
    return shown;
}

bool BakeStore::saveFluid(const FluidRun &run, int level, int maxSnapshots) const
{
    using namespace bakeio;
    FluidProgress prog;
    std::vector<std::shared_ptr<const FluidRun::Snapshot>> snaps;
    std::vector<Landing> landings;
    std::vector<Piston> pistons;
    double widest = 0;
    {
        const std::lock_guard<std::mutex> hold(run.m_lock);
        if (!run.m_progress.finished || run.m_progress.cut || run.m_snapshots.empty() || run.m_start.empty())
            return false;
        prog = run.m_progress;
        snaps = run.m_snapshots;
        landings = run.m_landings;
        pistons = run.m_pistons;
        widest = run.m_widest;
    }

    // Thin interior snapshots softly if requested; mesh() uses 4-point Hermite interpolation.
    std::vector<std::size_t> keep;
    if (maxSnapshots <= 0 || snaps.size() <= static_cast<std::size_t>(maxSnapshots))
    {
        keep.resize(snaps.size());
        for (std::size_t i = 0; i < snaps.size(); ++i)
            keep[i] = i;
    }
    else
    {
        const std::size_t total = snaps.size();
        const std::size_t head = std::min<std::size_t>(8, total);
        const std::size_t tail = std::min<std::size_t>(6, total - head);
        for (std::size_t i = 0; i < head; ++i)
            keep.push_back(i);
        const std::size_t midSlots = static_cast<std::size_t>(maxSnapshots) > head + tail ? static_cast<std::size_t>(maxSnapshots) - head - tail : 0;
        const std::size_t midFirst = head, midLast = total - tail;
        if (midSlots > 0 && midLast > midFirst)
        {
            for (std::size_t m = 0; m < midSlots; ++m)
            {
                const std::size_t idx = midFirst + (m * (midLast - midFirst)) / midSlots;
                if (keep.empty() || keep.back() != idx)
                    keep.push_back(idx);
            }
        }
        for (std::size_t i = midLast; i < total; ++i)
            if (keep.empty() || keep.back() != i)
                keep.push_back(i);
    }

    const std::size_t N = run.m_start.size();
    const std::size_t K = keep.size();
    const double box = snaps[keep[0]]->box;
    for (std::size_t idx : keep)
        if (snaps[idx]->place.size() != 3 * N || snaps[idx]->temperature.size() != N ||
            snaps[idx]->pressure.size() != N || snaps[idx]->volume.size() != N ||
            std::abs(snaps[idx]->box - box) > 1e-6 * std::max(1.0, box))
            return false;

    BinWriter w;
    w.f64(run.m_until);
    w.f64(run.m_impactJ);
    w.f64(run.m_opening);
    w.f64(widest);
    w.f64(prog.seconds);
    w.f64(prog.until);
    w.u32(static_cast<std::uint32_t>(N));
    w.f64(prog.spacingM);
    w.f64(prog.patchRadiusM);
    w.f64(prog.energyDrift);
    w.f64(prog.cavityDiameterM);
    w.f64(prog.widestCavityM);
    w.f64(prog.rimDiameterM);
    w.f64(prog.fallingKg);
    w.f64(prog.escapedKg);
    w.f64(prog.peakPressurePa);
    w.f64(prog.meltedKg);
    w.f64(prog.vaporisedKg);

    w.u32(static_cast<std::uint32_t>(landings.size()));
    for (const Landing &l : landings)
    {
        w.f64(l.seconds);
        w.f64(l.distanceM);
        w.f64(l.bearingRad);
        w.f64(l.massKg);
        w.f64(l.energyJ);
        w.u32(l.id);
    }
    w.u32(static_cast<std::uint32_t>(pistons.size()));
    for (const Piston &p : pistons)
    {
        w.f64(p.seconds);
        w.f64(p.radiusM);
        w.f64(p.speedMps);
    }

    w.u32(static_cast<std::uint32_t>(K));
    w.f64(box);
    for (std::size_t idx : keep)
    {
        const FluidRun::Snapshot &s = *snaps[idx];
        w.f64(s.seconds);
        w.u32(static_cast<std::uint32_t>(s.far.size()));
        for (const FluidRun::Snapshot::Far &f : s.far)
        {
            w.u32(f.id);
            w.f32(f.at.x);
            w.f32(f.at.y);
            w.f32(f.at.z);
        }
    }

    // Planar temporal-delta encoding: 13-bit positions (exact 0 for gone), 8-bit sqrt temp, 8-bit shock pressure, 5-bit volume.
    // All reported figures come from m_progress, m_landings and m_pistons (stored exact above); snapshot fields drive 3D rendering.
    const auto qPlace = [](std::uint16_t v) -> std::uint16_t {
        if (v == 0)
            return 0;
        const std::uint16_t q = static_cast<std::uint16_t>((v + 4u) >> 3);
        return q == 0 ? 1u : std::min<std::uint16_t>(q, 8191u);
    };
    const std::size_t KN = K * N;
    for (int axis = 0; axis < 3; ++axis)
    {
        std::vector<std::uint16_t> prev(N, 0), del(KN);
        for (std::size_t k = 0; k < K; ++k)
        {
            const auto &pl = snaps[keep[k]]->place;
            for (std::size_t i = 0; i < N; ++i)
            {
                const std::uint16_t cur = qPlace(pl[3 * i + static_cast<std::size_t>(axis)]);
                del[k * N + i] = zigzag16(static_cast<std::int16_t>(static_cast<int>(cur) - static_cast<int>(prev[i])));
                prev[i] = cur;
            }
        }
        w.shuffledU16(del.data(), KN);
    }
    {
        std::vector<std::uint8_t> prev(N, 0), del(KN);
        for (std::size_t k = 0; k < K; ++k)
        {
            const auto &tp = snaps[keep[k]]->temperature;
            for (std::size_t i = 0; i < N; ++i)
            {
                const std::uint8_t cur = static_cast<std::uint8_t>(std::min<long>(std::lround(std::sqrt(static_cast<double>(tp[i]) / 65535.0) * 255.0), 255L));
                del[k * N + i] = static_cast<std::uint8_t>(cur - prev[i]);
                prev[i] = cur;
            }
        }
        w.bytes(del.data(), KN);
    }
    {
        std::vector<std::uint8_t> prev(N, 0), del(KN);
        for (std::size_t k = 0; k < K; ++k)
        {
            const auto &pr = snaps[keep[k]]->pressure;
            for (std::size_t i = 0; i < N; ++i)
            {
                const std::uint8_t cur = static_cast<std::uint8_t>(std::min<unsigned>((pr[i] + 128u) >> 8, 255u));
                del[k * N + i] = static_cast<std::uint8_t>(cur - prev[i]);
                prev[i] = cur;
            }
        }
        w.bytes(del.data(), KN);
    }
    {
        std::vector<std::uint8_t> prev(N, 0), del(KN);
        for (std::size_t k = 0; k < K; ++k)
        {
            const auto &vo = snaps[keep[k]]->volume;
            for (std::size_t i = 0; i < N; ++i)
            {
                const std::uint8_t cur = static_cast<std::uint8_t>(std::min<unsigned>((vo[i] + 4u) >> 3, 31u));
                del[k * N + i] = static_cast<std::uint8_t>(cur - prev[i]);
                prev[i] = cur;
            }
        }
        w.bytes(del.data(), KN);
    }
    return saveRaw(fluidKey(run.m_scenario, run.m_settings.cellsAcross), w.buf.data(), w.buf.size(), level);
}

std::shared_ptr<FluidRun> BakeStore::loadFluid(const Scenario &scenario, double cellsAcross) const
{
    using namespace bakeio;
    if (!FluidRun::suits(scenario))
        return nullptr;
    std::vector<std::uint8_t> raw;
    if (!loadRaw(fluidKey(scenario, cellsAcross), 768ull * 1024 * 1024, raw))
        return nullptr;
    BinReader r(raw.data(), raw.size());

    std::shared_ptr<FluidRun> out(new FluidRun);
    out->m_scenario = scenario;
    out->m_settings = FluidRun::settings(scenario, cellsAcross);
    out->m_until = r.f64();
    out->m_impactJ = r.f64();
    out->m_opening = r.f64();
    const double widest = r.f64();
    FluidProgress &prog = out->m_progress;
    prog.seconds = r.f64();
    prog.until = r.f64();
    const std::size_t N = r.u32();
    prog.particles = N;
    prog.spacingM = r.f64();
    prog.patchRadiusM = r.f64();
    prog.energyDrift = r.f64();
    prog.cavityDiameterM = r.f64();
    prog.widestCavityM = r.f64();
    prog.rimDiameterM = r.f64();
    prog.fallingKg = r.f64();
    prog.escapedKg = r.f64();
    prog.peakPressurePa = r.f64();
    prog.meltedKg = r.f64();
    prog.vaporisedKg = r.f64();
    prog.finished = true;
    prog.cut = false;
    if (!r.ok() || N == 0 || N > 2000000 ||
        !allFinite(out->m_until, out->m_impactJ, out->m_opening, widest, prog.seconds, prog.until, prog.spacingM,
                   prog.patchRadiusM, prog.energyDrift, prog.cavityDiameterM, prog.widestCavityM, prog.rimDiameterM,
                   prog.fallingKg, prog.escapedKg, prog.peakPressurePa, prog.meltedKg, prog.vaporisedKg))
        return nullptr;

    std::size_t nLandings = 0;
    if (!r.readCount(nLandings, 1000000, 44))
        return nullptr;
    std::vector<Landing> landings(nLandings);
    for (Landing &l : landings)
    {
        l.seconds = r.f64();
        l.distanceM = r.f64();
        l.bearingRad = r.f64();
        l.massKg = r.f64();
        l.energyJ = r.f64();
        l.id = r.u32();
        if (!r.ok() || !allFinite(l.seconds, l.distanceM, l.bearingRad, l.massKg, l.energyJ))
            return nullptr;
    }

    std::size_t nPistons = 0;
    if (!r.readCount(nPistons, 100000, 24))
        return nullptr;
    std::vector<Piston> pistons(nPistons);
    for (Piston &p : pistons)
    {
        p.seconds = r.f64();
        p.radiusM = r.f64();
        p.speedMps = r.f64();
        if (!r.ok() || !allFinite(p.seconds, p.radiusM, p.speedMps))
            return nullptr;
    }

    std::size_t K = 0;
    if (!r.readCount(K, 2000, 12) || K < 2)
        return nullptr;
    const double box = r.f64();
    if (!r.ok() || !std::isfinite(box) || !(box > 0))
        return nullptr;

    std::vector<std::shared_ptr<FluidRun::Snapshot>> snaps(K);
    for (std::size_t k = 0; k < K; ++k)
    {
        auto s = std::make_shared<FluidRun::Snapshot>();
        s->seconds = r.f64();
        s->box = box;
        if (!r.ok() || !std::isfinite(s->seconds) || (k > 0 && s->seconds < snaps[k - 1]->seconds))
            return nullptr;
        std::size_t nFar = 0;
        if (!r.readCount(nFar, N, 16))
            return nullptr;
        s->far.resize(nFar);
        for (FluidRun::Snapshot::Far &f : s->far)
        {
            f.id = r.u32();
            f.at.x = r.f32();
            f.at.y = r.f32();
            f.at.z = r.f32();
            if (!r.ok() || f.id >= N || !allFinite(f.at.x, f.at.y, f.at.z))
                return nullptr;
        }
        snaps[k] = std::move(s);
    }

    // Check remaining bytes before allocating the large snapshot arrays.
    const std::size_t KN = K * N;
    if (KN / N != K || r.remaining() != KN * (3 * 2 + 1 + 1 + 1))
        return nullptr;

    for (std::size_t k = 0; k < K; ++k)
    {
        snaps[k]->place.resize(3 * N);
        snaps[k]->temperature.resize(N);
        snaps[k]->pressure.resize(N);
        snaps[k]->volume.resize(N);
    }
    for (int axis = 0; axis < 3; ++axis)
    {
        std::vector<std::uint16_t> del(KN);
        if (!r.shuffledU16(del.data(), KN))
            return nullptr;
        std::vector<std::uint16_t> acc(N, 0);
        for (std::size_t k = 0; k < K; ++k)
        {
            auto &pl = snaps[k]->place;
            for (std::size_t i = 0; i < N; ++i)
            {
                acc[i] = static_cast<std::uint16_t>(static_cast<int>(acc[i]) + unzigzag16(del[k * N + i]));
                pl[3 * i + static_cast<std::size_t>(axis)] = acc[i] == 0 ? 0u : static_cast<std::uint16_t>(std::min<unsigned>(acc[i] << 3, 65535u));
            }
        }
    }
    {
        std::vector<std::uint8_t> del(KN);
        if (!r.readBytes(del.data(), KN))
            return nullptr;
        std::vector<std::uint8_t> acc(N, 0);
        for (std::size_t k = 0; k < K; ++k)
        {
            auto &tp = snaps[k]->temperature;
            for (std::size_t i = 0; i < N; ++i)
            {
                acc[i] = static_cast<std::uint8_t>(acc[i] + del[k * N + i]);
                const std::uint64_t q = acc[i];
                tp[i] = static_cast<std::uint16_t>(std::min<std::uint64_t>((q * q * 65535ull + 32512ull) / 65025ull, 65535ull));
            }
        }
    }
    {
        std::vector<std::uint8_t> del(KN);
        if (!r.readBytes(del.data(), KN))
            return nullptr;
        std::vector<std::uint8_t> acc(N, 0);
        for (std::size_t k = 0; k < K; ++k)
        {
            auto &pr = snaps[k]->pressure;
            for (std::size_t i = 0; i < N; ++i)
            {
                acc[i] = static_cast<std::uint8_t>(acc[i] + del[k * N + i]);
                pr[i] = static_cast<std::uint16_t>(static_cast<unsigned>(acc[i]) << 8);
            }
        }
    }
    {
        std::vector<std::uint8_t> del(KN);
        if (!r.readBytes(del.data(), KN))
            return nullptr;
        std::vector<std::uint8_t> acc(N, 0);
        for (std::size_t k = 0; k < K; ++k)
        {
            auto &vo = snaps[k]->volume;
            for (std::size_t i = 0; i < N; ++i)
            {
                acc[i] = static_cast<std::uint8_t>(acc[i] + del[k * N + i]);
                vo[i] = static_cast<std::uint8_t>(std::clamp<unsigned>(acc[i] << 3, 1u, 255u));
            }
        }
    }
    if (!r.atEnd())
        return nullptr;

    // Reconstruct initial particles (0 steps, fast) and Air/zones/risks deterministically.
    Fluid sim(scenario, out->m_settings);
    if (sim.size() != N)
        return nullptr;
    out->m_start.resize(N);
    for (const FluidParticle &p : sim.particles())
        out->m_start[p.id] = p;

    out->m_snapshots.reserve(K);
    for (auto &s : snaps)
        out->m_snapshots.push_back(std::move(s));

    AirSettings airSet;
    airSet.patchRadiusM = 0.55 * widest;
    auto air = std::make_shared<const Air>(landings, pistons, kDay, airSet);
    const Simulation laws(scenario);
    out->m_zones = impact::zones(laws, *air, widest);
    out->m_risks = impact::risks(laws, *air, widest);
    out->m_air = std::move(air);
    out->m_landings = std::move(landings);
    out->m_pistons = std::move(pistons);
    out->m_widest = widest;
    return out;
}
} // namespace impact
