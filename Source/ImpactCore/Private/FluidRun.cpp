#include "ImpactCore/FluidRun.h"

#include "Parallel.h"

#include <algorithm>
#include <chrono>
#include <cmath>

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

FluidRun::FluidRun(const Scenario &scenario, const FluidSettings &settings) : m_scenario(scenario), m_settings(settings)
{
    const Summary law = Simulation(scenario).summary();
    // A slow one that comes in flat touches the ground long before it really digs in.
    const double arrival = approach(scenario, contactHeight(scenario, scenario.diameterM / settings.cellsAcross)).seconds;
    m_opening = arrival + 1.5 * law.excavationSeconds;
    m_until = arrival + 4 * law.excavationSeconds;
    m_impactJ = 0.5 * law.massKg * scenario.speedMps * scenario.speedMps;
    m_progress.until = m_until;
    m_thread = std::thread([this] { work(); });
}

FluidRun::~FluidRun()
{
    m_cancel = true;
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
    while (!m_cancel && sim.time() < m_until)
    {
        sim.step();
        const bool last = sim.time() >= m_until;
        if (sim.time() >= nextRecord || last)
        {
            nextRecord = sim.time() + std::max(shortest, 0.03 * sim.time());
            // Speeds at the end come from the last interval, so do not let that be a very short one.
            if (nextRecord + shortest > m_until)
                nextRecord = m_until;
            record(sim);
            for (const auto &[id, landing] : sim.falling())
                course[id] = landing;
            const double cavity = sim.cavityDiameter();
            if (sim.time() < m_opening)
                widest = std::max(widest, cavity);
            const double drift = (sim.totals().sum() - before) / m_impactJ;
            double falling = 0;
            for (const Landing &l : sim.landings(true))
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
            std::vector<Landing> all = sim.landings(true);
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
            m_zones = std::move(rings);
            m_risks = std::move(risks);
        }
    }
    const std::lock_guard<std::mutex> hold(m_lock);
    m_progress.finished = !m_cancel;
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
                                all = in[cellAt(x + a, y + b, z + c)];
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

    // What the rock at each vertex is like, averaged over the particles around it.
    parallel(threads, static_cast<int>(out.vertices.size()), [&](int first, int last) {
        for (int n = first; n < last; ++n)
        {
            FluidMesh::Vertex &v = out.vertices[static_cast<size_t>(n)];
            const int cx = static_cast<int>((v.x - x0) / reach), cy = static_cast<int>((v.y - x0) / reach), cz = static_cast<int>((v.z - floorZ) / reach);
            double sum = 0, fromX = 0, fromY = 0, depth = 0, heating = 0, rest = 0, shock = 0, gxs = 0, gys = 0, gzs = 0;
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
        }
    });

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
} // namespace impact
