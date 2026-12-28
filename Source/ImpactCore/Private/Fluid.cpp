#include "ImpactCore/Fluid.h"

#include "Parallel.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <thread>
#include <vector>

// Sums in the inner loop may be reordered so that the compiler can use vector instructions.
#if defined(__clang__)
#define IMPACT_VECTOR_LOOP _Pragma("clang fp reassociate(on) contract(fast)") _Pragma("clang loop vectorize(enable)")
#else
#define IMPACT_VECTOR_LOOP
#endif

namespace impact
{
namespace
{
constexpr double kPiF = 3.14159265358979323846;
constexpr double kCrustM = 35000.0; // typical continental crust
constexpr double kMantleDensity = 3300.0;
constexpr double kViscosityA = 1.5, kViscosityB = 3.0; // Monaghan (1992)
constexpr double kSmoothing = 1.3; // smoothing length over particle spacing
constexpr double kCourant = 0.3;

// Strength of broken rock: friction that levels off at a ceiling and fades towards the melting point (Collins et al.
// 2004, with the values Meier et al. 2026 use for fractured silicate targets, arXiv:2603.19764). Its stiffness against shear
// follows from that against squeezing and a Poisson ratio of 0.25, as in the same paper.
constexpr double kFriction = 0.8, kStrongestPa = 3.5e9, kSoftening = 1.2, kShearShare = 0.6;
// Rock that shakes hard enough slips under its own weight for a moment at a time, so that on average it flows like
// thick mud: the block model of acoustic fluidisation, with the values recommended for craters on Earth (Table 1 of
// Hay et al. 2024, doi:10.1029/2024JE008544).
constexpr double kShakenShare = 0.1, kMostShakingMps = 200, kShakingSound = 5000, kShakingLasts = 115, kShakingMud = 0.008;

// Rough temperature of undisturbed rock: a steady rise to the 1600 K base of the plates, then nearly even.
double restTemperature(double depthM) { return 288 + (1600 - 288) * std::min(1.0, std::max(0.0, depthM) / 100000); }
} // namespace

// Granite (Benz 1986), iron (Benz 1987) and olivine (Marinova 2011), as listed in Table A1 of Reinhardt &
// Stadel (2017), arXiv:1701.08296. The density at rest is changed to suit the scenario, and for the crust and the
// asteroid the stiffness with it, so that light rock does not carry sound faster than solid rock does.
Tillotson rockModel(Rock rock, double density)
{
    constexpr double kSilicate = 1200, kIron = 449; // heat capacities, J/kg/K: rock and melt, and Table A1
    if (rock == Rock::Mantle)
        return {density, 0.5, 1.4, 1.31e11, 4.9e10, 5.5e8, 4.5e6, 1.5e7, 5, 5, kSilicate};
    if (rock == Rock::Asteroid && density > 6000)
        return {density, 0.5, 1.5, 1.28e11 * density / 7860, 1.05e11 * density / 7860, 9.5e6, 1.42e6, 8.45e6, 5, 5, kIron};
    return {density, 0.5, 1.3, 1.8e10 * density / 2700, 1.8e10 * density / 2700, 1.6e7, 3.5e6, 1.8e7, 5, 5, kSilicate};
}

Approach approach(const Scenario &s, double heightM)
{
    // Back along its orbit from ground zero. Slower than escape velocity it may never have been that high. Then
    // take a straight line.
    const double lean = s.angleDeg * kPiF / 180, dt = heightM / (400 * s.speedMps);
    for (const double pull : {kGravity * kEarthRadiusM * kEarthRadiusM, 0.0})
    {
        double x = 0, up = kEarthRadiusM, vx = -s.speedMps * std::cos(lean), vz = s.speedMps * std::sin(lean);
        for (int i = 0; x * vx + up * vz > 0; ++i)
        {
            const double r = std::hypot(x, up);
            if (r >= kEarthRadiusM + heightM)
            {
                // Turned about Earth's centre if that would touch the ground too far back.
                const double turn = std::max(0.0, std::atan2(-x, up) - 2 * s.diameterM / kEarthRadiusM);
                const double c = std::cos(turn), t = std::sin(turn);
                return {i * dt, x * c + up * t, up * c - x * t - kEarthRadiusM, -vx * c - vz * t, vx * t - vz * c};
            }
            const double g = pull / (r * r * r);
            const double hx = vx - 0.5 * dt * g * x, hz = vz - 0.5 * dt * g * up;
            x += dt * hx, up += dt * hz;
            const double r2 = std::hypot(x, up), g2 = pull / (r2 * r2 * r2);
            vx = hx - 0.5 * dt * g2 * x, vz = hz - 0.5 * dt * g2 * up;
        }
    }
    return {};
}

std::vector<Approach> pathBefore(const Approach &at, double heightM)
{
    std::vector<Approach> out = {at};
    const double pull = kGravity * kEarthRadiusM * kEarthRadiusM;
    double x = at.x, up = at.z + kEarthRadiusM, vx = -at.vx, vz = -at.vz, seconds = at.seconds;
    for (int i = 0; i < 4000 && x * vx + up * vz > 0; ++i)
    {
        const double r = std::hypot(x, up), height = r - kEarthRadiusM;
        if (height >= heightM)
            break;
        // Steps of about a fiftieth of the height, shorter where it is nearly standing still and at the end.
        const double climb = (x * vx + up * vz) / r, g = pull / (r * r * r), speed = std::hypot(vx, vz);
        const double dt = std::min({0.02 * std::max(height, 5000.0) / speed, 0.02 * (speed + 50) / (g * r), 1.001 * (heightM - height) / climb + 1e-3});
        const double hx = vx - 0.5 * dt * g * x, hz = vz - 0.5 * dt * g * up;
        x += dt * hx, up += dt * hz;
        const double r2 = std::hypot(x, up), g2 = pull / (r2 * r2 * r2);
        vx = hx - 0.5 * dt * g2 * x, vz = hz - 0.5 * dt * g2 * up;
        seconds -= dt;
        out.push_back({seconds, x, up - kEarthRadiusM, -vx, -vz});
    }
    std::reverse(out.begin(), out.end());
    return out;
}

double contactHeight(const Scenario &scenario, double spacingM) { return 0.5 * scenario.diameterM + 0.5 * spacingM; }

double Tillotson::pressure(double density, double energy) const
{
    const double eta = density / density0;
    const double mu = eta - 1;
    const double u = std::max(0.0, energy);
    const double w = u / (energy0 * eta * eta) + 1;
    const double condensed = (a + b / w) * density * u + A * mu + B * mu * mu;
    if (eta >= 1 || u <= energyIncipient)
        return condensed;
    const double thin = 1 / eta - 1;
    const double vapour = a * density * u + (b * density * u / w + A * mu * std::exp(-beta * thin)) * std::exp(-alpha * thin * thin);
    if (u >= energyComplete)
        return vapour;
    const double f = (u - energyIncipient) / (energyComplete - energyIncipient);
    return vapour * f + condensed * (1 - f);
}

double Tillotson::soundSpeed(double density, double energy) const
{
    const double p = pressure(density, energy);
    const double dr = 1e-3 * density, du = 1e3 + 1e-3 * std::max(0.0, energy);
    const double slope = (pressure(density + dr, energy) - p) / dr + std::max(0.0, p) / (density * density) * (pressure(density, energy + du) - p) / du;
    // Thin vapour and broken rock still need a finite speed for the time step.
    return std::sqrt(std::max(slope, 0.02 * A / density0));
}

namespace
{
// Rock squeezed without heating: density against pressure, and the energy that takes.
struct Isentrope
{
    std::vector<double> density, energy, pressure;
    double step = 0;

    void build(const Tillotson &rock)
    {
        step = rock.density0 * 0.001;
        double r = rock.density0, u = 0;
        for (int i = 0; i < 2000; ++i)
        {
            const double p = rock.pressure(r, u);
            density.push_back(r), energy.push_back(u), pressure.push_back(p);
            // Midpoint rule for du = P / rho^2 d(rho).
            const double mid = r + step / 2;
            const double half = u + p / (r * r) * step / 2;
            u += rock.pressure(mid, half) / (mid * mid) * step;
            r += step;
        }
    }
    double energyAt(double rho) const
    {
        const double at = (rho - density.front()) / step;
        if (at <= 0)
            return 0;
        const size_t i = std::min(density.size() - 2, static_cast<size_t>(at));
        return energy[i] + (at - static_cast<double>(i)) * (energy[i + 1] - energy[i]);
    }
    double densityAt(double p) const
    {
        const size_t i = std::clamp<size_t>(static_cast<size_t>(std::lower_bound(pressure.begin(), pressure.end(), p) - pressure.begin()), 1, pressure.size() - 1);
        const double f = std::clamp((p - pressure[i - 1]) / (pressure[i] - pressure[i - 1]), 0.0, 1.0);
        return density[i - 1] + f * step;
    }
};

// Where chondritic rock starts to melt: the fit of Manske et al. (2025), arXiv:2506.18718, Table 1.
double solidus(double pressurePa)
{
    const double p = pressurePa / 1e9;
    return p < 27.5 ? 1337.159 * std::pow(p + 0.9717, 0.1663) : 520.735 * std::pow(p + 9.6535, 0.4155);
}

double gravityAt(double r) { return kGravity * (r > kEarthRadiusM ? (kEarthRadiusM / r) * (kEarthRadiusM / r) : 1.0); }
} // namespace

struct Fluid::State
{
    enum Field { X, Y, Z, VX, VY, VZ, Density, Energy, Mass, Peak, AX, AY, AZ, HeatRate, DensityRate, Plain, SXX = Plain, SYY, SXY, SXZ, SYZ, SXXRate, SYYRate, SXYRate, SXZRate, SYZRate, Shaking, Shocked, Fields };
    static constexpr int kRates = 10; // the last five only with strength
    static constexpr int rateField(int k) { return k < 5 ? AX + k : SXXRate + k - 5; }
    std::vector<float> f[Fields], spare[Fields];
    std::vector<std::uint32_t> id, spareId;
    std::vector<float> pressure;
    // What a particle's neighbours need to know about it, side by side in memory.
    struct Packed
    {
        float x, y, z, vx, vy, vz, mass, squeeze, sound, density; // squeeze = pressure / density^2
        float shocked; // 1 where rock is squeezed together, 0 where it only slides past itself
    };
    std::vector<Packed> packed;
    struct Stress
    {
        float xx, yy, xy, xz, yz; // over density^2
    };
    std::vector<Stress> stress;
    std::vector<float> limit, shearing; // most shear it bears, Pa, and how fast it is being sheared, 1/s
    bool strength = false;
    double friction = kFriction, impactorRadius = 0, shakenUntil = 0;
    int fields() const { return strength ? Fields : Plain; }
    int rates() const { return strength ? kRates : 5; }
    double bears(size_t i) const;
    void yield(size_t i);

    // By particle id
    std::vector<Rock> rock;
    std::vector<std::uint8_t> fixed;
    std::vector<float> sponge, restT;

    Tillotson model[3];
    Isentrope cold[3];
    double dx = 0, h = 0, time = 0, dt = 0, halfWidth = 0, depth = 0, removedJ = 0;
    bool gravity = true;
    int threads = 1;
    std::vector<Landing> landed;

    std::vector<int> cellOf, cellStart, slot;
    int nx = 1, ny = 1, nz = 1;
    float ox = 0, oy = 0, oz = 0, cell = 1; // cells are half as long along x, which gives fewer false neighbours

    int count() const { return static_cast<int>(id.size()); }
    void add(const FluidParticle &p, float spongeRate, float rest);
    void setUp(int wantedThreads);
    void fill(const Scenario &scenario, const FluidSettings &settings);
    void sort();
    void forces(std::vector<float> (&rate)[kRates]);
    void land();
    double heat(size_t i) const; // J/kg beyond what squeezing alone gives
    double boiled(size_t i) const;
    double molten(size_t i) const;
    double vapour(size_t i) const;
    double temperature(size_t i) const;
    std::vector<double> topLayers() const;
    std::vector<double> fullLayers;
    void trackSheet();
    std::vector<std::pair<std::uint32_t, Landing>> follow() const;
    std::vector<Piston> sheet;
};

void Fluid::State::add(const FluidParticle &p, float spongeRate, float rest)
{
    const float values[Fields] = {p.x, p.y, p.z, p.vx, p.vy, p.vz, p.density, p.energy, p.mass};
    for (int i = 0; i < fields(); ++i)
        f[i].push_back(i == Shocked ? 1.f : values[i]);
    id.push_back(static_cast<std::uint32_t>(id.size()));
    rock.push_back(p.rock);
    fixed.push_back(p.fixed);
    sponge.push_back(spongeRate);
    restT.push_back(rest);
}

void Fluid::State::setUp(int wantedThreads)
{
    h = kSmoothing * dx;
    cell = static_cast<float>(2 * h);
    threads = wantedThreads > 0 ? wantedThreads : std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 2);
    for (int i = 0; i < 3; ++i)
        cold[i].build(model[i]);
}

Fluid::Fluid(const Scenario &scenario, const FluidSettings &settings) : m(std::make_unique<State>())
{
    m->model[0] = rockModel(Rock::Crust, scenario.targetDensityKgM3);
    m->model[1] = rockModel(Rock::Mantle, kMantleDensity);
    m->model[2] = rockModel(Rock::Asteroid, scenario.densityKgM3);
    m->dx = scenario.diameterM / settings.cellsAcross;
    m->strength = settings.strength;
    m->impactorRadius = scenario.diameterM / 2;
    m->setUp(settings.threads);
    m->fill(scenario, settings);
    m->fullLayers = m->topLayers();
    // By convention rock starts to shake only until the shock has reached the edge.
    m->shakenUntil = m->halfWidth / kShakingSound;

    const double drop = kEarthRadiusM * (1 - std::cos(m->halfWidth / kEarthRadiusM));
    m->ox = m->oy = static_cast<float>(-2 * m->halfWidth);
    m->oz = static_cast<float>(-m->depth - drop - m->cell);
    m->ny = static_cast<int>(4 * m->halfWidth / m->cell) + 1;
    m->nx = 2 * m->ny;
    m->nz = static_cast<int>((m->depth + drop + 1.5 * m->halfWidth) / m->cell) + 2;

    m->sort();
    std::vector<float> rate[State::kRates];
    m->forces(rate);
    for (int i = 0; i < m->rates(); ++i)
        m->f[State::rateField(i)].swap(rate[i]);
}

Fluid::Fluid(std::vector<FluidParticle> particles, double spacingM, double density, int threads, bool strength, double friction, bool gravity) : m(std::make_unique<State>())
{
    m->gravity = gravity;
    m->strength = strength;
    m->friction = friction;
    for (int i = 0; i < 3; ++i)
        m->model[i] = rockModel(static_cast<Rock>(i), density);
    m->dx = spacingM;
    m->setUp(threads);
    float low[3] = {1e30f, 1e30f, 1e30f}, high[3] = {-1e30f, -1e30f, -1e30f};
    for (const FluidParticle &p : particles)
    {
        const float at[3] = {p.x, p.y, p.z};
        for (int i = 0; i < 3; ++i)
            low[i] = std::min(low[i], at[i]), high[i] = std::max(high[i], at[i]);
        m->add(p, 0, 288);
    }
    const auto cells = [&](int i) { return static_cast<int>((high[i] - low[i]) * 1.5f / m->cell) + 3; };
    const auto from = [&](int i) { return low[i] - 0.25f * (high[i] - low[i]) - m->cell; };
    m->ox = from(0), m->oy = from(1), m->oz = from(2);
    m->nx = 2 * cells(0), m->ny = cells(1), m->nz = cells(2);
    m->halfWidth = 1e30;

    m->sort();
    std::vector<float> rate[State::kRates];
    m->forces(rate);
    for (int i = 0; i < m->rates(); ++i)
        m->f[State::rateField(i)].swap(rate[i]);
}

Fluid::~Fluid() = default;

void Fluid::State::fill(const Scenario &scenario, const FluidSettings &settings)
{
    const double diameter = scenario.diameterM;
    halfWidth = std::min(settings.halfWidth * diameter, kEarthRadiusM * 1.2);
    depth = std::min(settings.depth * diameter, kEarthRadiusM * 0.45); // stay above the core
    const int wide = static_cast<int>(halfWidth / dx);
    const int deep = static_cast<int>(depth / dx);

    // Undisturbed ground: pressure rises with the weight of the squeezed rock above, d(P) = rho g dz.
    std::vector<double> density(static_cast<size_t>(deep)), energy(static_cast<size_t>(deep));
    double load = 0;
    const double crust = std::max(kCrustM, dx); // at least one layer, or the choice of rock would do nothing
    for (int k = 0; k < deep; ++k)
    {
        constexpr int kParts = 40;
        for (int i = 0; i < kParts; ++i)
        {
            const double z = (k + (i + 0.5) / kParts) * dx;
            const Isentrope &c = cold[z < crust ? 0 : 1];
            const double half = load + c.densityAt(load) * kGravity * dx / kParts / 2;
            if (i == kParts / 2)
            {
                const Isentrope &own = cold[(k + 0.5) * dx < crust ? 0 : 1];
                density[static_cast<size_t>(k)] = own.densityAt(load);
                energy[static_cast<size_t>(k)] = own.energyAt(density[static_cast<size_t>(k)]);
            }
            load += c.densityAt(half) * kGravity * dx / kParts;
        }
    }

    // A round patch that follows Earth's curve. Each particle carries the mass of its cell. Waves heading out
    // of the patch are damped in the outermost part of it so that they do not bounce back.
    const double zone = std::min(1.5 * diameter, 0.3 * depth);
    for (int k = 0; k < deep; ++k)
    {
        const double below = (k + 0.5) * dx;
        const double r = kEarthRadiusM - below;
        const Rock kind = below < crust ? Rock::Crust : Rock::Mantle;
        const double speed = model[static_cast<int>(kind)].soundSpeed(density[static_cast<size_t>(k)], energy[static_cast<size_t>(k)]);
        for (int i = -wide; i <= wide; ++i)
            for (int j = -wide; j <= wide; ++j)
            {
                const double across = std::hypot(i, j) * dx;
                if (across > halfWidth)
                    continue;
                const double angle = across / kEarthRadiusM;
                const double out = r * std::sin(angle);
                const double shrink = (r / kEarthRadiusM) * (r / kEarthRadiusM) * (angle > 1e-9 ? std::sin(angle) / angle : 1);
                const double half = std::sin(angle / 2);
                FluidParticle q;
                q.x = static_cast<float>(across > 0 ? out * i * dx / across : 0);
                q.y = static_cast<float>(across > 0 ? out * j * dx / across : 0);
                q.z = static_cast<float>(-below - 2 * r * half * half);
                q.density = static_cast<float>(density[static_cast<size_t>(k)]);
                q.energy = static_cast<float>(energy[static_cast<size_t>(k)]);
                q.mass = static_cast<float>(density[static_cast<size_t>(k)] * dx * dx * dx * shrink);
                q.rock = kind;
                q.fixed = across > halfWidth - 3 * dx || k >= deep - 3;
                const double inside = std::min(halfWidth - across, depth - below) / zone;
                const double damping = inside < 1 ? (1 - inside) * (1 - inside) : 0;
                add(q, static_cast<float>(3 * damping * speed / zone), static_cast<float>(restTemperature(below)));
            }
    }

    if (!settings.asteroid)
        return;

    // The asteroid, just touching the ground on its way to ground zero.
    const double radius = diameter / 2;
    const Approach start = approach(scenario, contactHeight(scenario, dx));
    const int n = static_cast<int>(radius / dx) + 1;
    const size_t first = id.size();
    for (int i = -n; i < n; ++i)
        for (int j = -n; j < n; ++j)
            for (int k = -n; k < n; ++k)
            {
                const double x = (i + 0.5) * dx, y = (j + 0.5) * dx, z = (k + 0.5) * dx;
                if (x * x + y * y + z * z > radius * radius)
                    continue;
                FluidParticle q;
                q.x = static_cast<float>(x + start.x);
                q.y = static_cast<float>(y);
                q.z = static_cast<float>(z + start.z);
                q.vx = static_cast<float>(start.vx);
                q.vz = static_cast<float>(start.vz);
                q.density = static_cast<float>(scenario.densityKgM3);
                q.rock = Rock::Asteroid;
                add(q, 0, 288);
            }
    // A coarse ball does not have quite the right volume, so share out the exact mass.
    const double mass = scenario.densityKgM3 * kPiF / 6 * std::pow(diameter, 3) / static_cast<double>(id.size() - first);
    for (size_t i = first; i < id.size(); ++i)
        f[Mass][i] = static_cast<float>(mass);
}

// Puts particles in order of grid cell so that neighbours are close in memory. Two extra cells follow the
// grid: one for lumps that have flown out of it, which no longer push on anything, and one for lumps that
// have landed and are dropped here.
void Fluid::State::sort()
{
    const int n = count();
    const int cells = nx * ny * nz;
    cellOf.resize(id.size());
    slot.resize(id.size());
    parallel(threads, n, [&](int from, int to) {
        for (int i = from; i < to; ++i)
        {
            const size_t s = static_cast<size_t>(i);
            const float gx = (f[X][s] - ox) / (0.5f * cell), gy = (f[Y][s] - oy) / cell, gz = (f[Z][s] - oz) / cell;
            int at = cells;
            if (f[Mass][s] <= 0)
                at = cells + 1;
            else if (gx >= 0 && gy >= 0 && gz >= 0 && gx < static_cast<float>(nx) && gy < static_cast<float>(ny) && gz < static_cast<float>(nz))
                at = (static_cast<int>(gz) * ny + static_cast<int>(gy)) * nx + static_cast<int>(gx);
            cellOf[s] = at;
        }
    });
    cellStart.assign(static_cast<size_t>(cells) + 3, 0);
    for (int c : cellOf)
        ++cellStart[static_cast<size_t>(c) + 1];
    for (size_t c = 1; c < cellStart.size(); ++c)
        cellStart[c] += cellStart[c - 1];
    std::vector<int> &next = cellStart; // shifted back below
    for (int i = 0; i < n; ++i)
        slot[static_cast<size_t>(i)] = next[static_cast<size_t>(cellOf[static_cast<size_t>(i)])]++;
    for (size_t c = cellStart.size() - 1; c > 0; --c)
        cellStart[c] = cellStart[c - 1];
    cellStart[0] = 0;

    const size_t kept = static_cast<size_t>(cellStart[static_cast<size_t>(cells) + 1]);
    std::atomic<int> job{0};
    const auto move = [&] {
        for (int k = job++; k <= fields(); k = job++)
        {
            const auto shuffle = [&](auto &from, auto &to) {
                to.resize(from.size());
                for (size_t i = 0; i < from.size(); ++i)
                    to[static_cast<size_t>(slot[i])] = from[i];
                to.resize(kept);
                from.swap(to);
            };
            if (k < fields())
                shuffle(f[k], spare[k]);
            else
                shuffle(id, spareId);
        }
    };
    std::vector<std::thread> pool;
    for (int i = 1; i < std::min(threads, 6); ++i)
        pool.emplace_back(move);
    move();
    for (std::thread &t : pool)
        t.join();
}

// The most shear that broken rock bears, by its pressure and heat.
double Fluid::State::bears(size_t i) const
{
    const double p = pressure[i];
    if (p <= 0)
        return 0;
    const Tillotson &t = model[static_cast<int>(rock[id[i]])];
    const double melts = solidus(p), warm = temperature(i) * std::max(1.0, f[Density][i] / t.density0);
    return warm < melts ? friction * p / (1 + friction * p / kStrongestPa) * std::tanh(kSoftening * (melts / warm - 1)) : 0;
}

// Takes back the shear beyond what the rock bears. The work done on it stays behind as heat.
void Fluid::State::yield(size_t i)
{
    const float xx = f[SXX][i], yy = f[SYY][i], xy = f[SXY][i], xz = f[SXZ][i], yz = f[SYZ][i], zz = -xx - yy;
    const float now = std::sqrt(0.5f * (xx * xx + yy * yy + zz * zz) + xy * xy + xz * xz + yz * yz);
    float most = limit[i];
    if (f[Shaking][i] > 0.01f)
    {
        const double rho = f[Density][i];
        const double loose = std::max(0.0, friction * (pressure[i] - rho * kShakingSound * f[Shaking][i])) + kShakingMud * impactorRadius * kShakingSound * rho * shearing[i];
        most = std::min(most, static_cast<float>(loose));
    }
    if (now <= most)
        return;
    const float keep = most / now;
    for (int k = SXX; k <= SYZ; ++k)
        f[k][i] *= keep;
}

void Fluid::State::forces(std::vector<float> (&rate)[kRates])
{
    const size_t total = id.size();
    const int n = count();
    pressure.resize(total), packed.resize(total);
    for (int i = 0; i < rates(); ++i)
        rate[i].resize(total);
    if (strength)
        stress.resize(total), limit.resize(total), shearing.resize(total);
    parallel(threads, n, [&](int from, int to) {
        for (size_t i = static_cast<size_t>(from); i < static_cast<size_t>(to); ++i)
        {
            const Tillotson &t = model[static_cast<int>(rock[id[i]])];
            const double rho = f[Density][i], u = f[Energy][i];
            // Broken rock cannot be pulled, so there is no tension.
            pressure[i] = static_cast<float>(std::max(0.0, t.pressure(rho, u)));
            packed[i] = {f[X][i], f[Y][i], f[Z][i], f[VX][i], f[VY][i], f[VZ][i], f[Mass][i], static_cast<float>(pressure[i] / (rho * rho)),
                         static_cast<float>(t.soundSpeed(rho, u)), f[Density][i], strength ? f[Shocked][i] : 1.f};
            f[Peak][i] = std::max(f[Peak][i], pressure[i]);
            if (!strength)
                continue;
            limit[i] = static_cast<float>(bears(i));
            if (limit[i] > 0)
                packed[i].sound = static_cast<float>(std::sqrt(double(packed[i].sound) * packed[i].sound + 4.0 / 3 * kShearShare * t.A / rho));
            const float thin = static_cast<float>(1 / (rho * rho));
            stress[i] = {f[SXX][i] * thin, f[SYY][i] * thin, f[SXY][i] * thin, f[SXZ][i] * thin, f[SYZ][i] * thin};
        }
    });

    const float hf = static_cast<float>(h), reach2 = 4 * hf * hf, soft = 0.01f * hf * hf, perH = 0.5f / hf;
    // Wendland C2 kernel: dW/dr / r = -5 (1 - q/2)^3 * 21 / (16 pi h^5), q = r / h
    const float slope = static_cast<float>(-5 * 21 / (16 * kPiF * std::pow(h, 5)));
    const float va = static_cast<float>(kViscosityA), vb = static_cast<float>(kViscosityB);
    const int cells = nx * ny * nz;
    const float *px = f[X].data(), *py = f[Y].data(), *pz = f[Z].data();
    std::atomic<float> fastest{0.f};
    parallel(threads, n, [&](int from, int to) {
        std::vector<int> near(4096);
        std::vector<float> distance(4096), gathered;
        // Seventeen columns in one block. The odd spacing stops them from competing for the same cache slots.
        size_t column = 0;
        const auto makeRoom = [&](size_t room) {
            near.resize(room);
            distance.resize(room);
            column = room + 80;
            gathered.resize(column * 17);
        };
        makeRoom(4096);
        float quickest = 0;
        for (size_t i = static_cast<size_t>(from); i < static_cast<size_t>(to); ++i)
        {
            const float x0 = px[i], y0 = py[i], z0 = pz[i];
            int found = 0;
            if (static_cast<int>(i) < cellStart[static_cast<size_t>(cells)])
            {
                // cellOf is out of date after sorting, so work the cell out again.
                const int cx = static_cast<int>((x0 - ox) / (0.5f * cell)), cy = static_cast<int>((y0 - oy) / cell), cz = static_cast<int>((z0 - oz) / cell);
                for (int kz = std::max(0, cz - 1); kz <= std::min(nz - 1, cz + 1); ++kz)
                    for (int ky = std::max(0, cy - 1); ky <= std::min(ny - 1, cy + 1); ++ky)
                    {
                        const int row = (kz * ny + ky) * nx;
                        const int first = cellStart[static_cast<size_t>(row + std::max(0, cx - 2))];
                        const int last = cellStart[static_cast<size_t>(row + std::min(nx - 1, cx + 2) + 1)];
                        if (static_cast<size_t>(found + last - first) > near.size())
                            makeRoom(static_cast<size_t>(found + last - first) * 2);
                        // Squared distances first, in a loop simple enough for vector instructions.
                        const int run = last - first;
                        float *away = distance.data();
                        const float *qx = px + first, *qy = py + first, *qz = pz + first;
                        for (int k = 0; k < run; ++k)
                            away[k] = (x0 - qx[k]) * (x0 - qx[k]) + (y0 - qy[k]) * (y0 - qy[k]) + (z0 - qz[k]) * (z0 - qz[k]);
                        int *out = near.data();
                        for (int k = 0; k < run; ++k)
                        {
                            out[found] = first + k;
                            found += away[k] < reach2;
                        }
                    }
            }
            const int *list = near.data();
            float *gx = gathered.data(), *gy = gx + column, *gz = gx + 2 * column, *gu = gx + 3 * column, *gv = gx + 4 * column, *gw = gx + 5 * column;
            float *gm = gx + 6 * column, *gs = gx + 7 * column, *gc = gx + 8 * column, *gr = gx + 9 * column, *quick = gx + 10 * column, *gb = gx + 16 * column;
            for (int k = 0; k < found; ++k)
            {
                const Packed &o = packed[static_cast<size_t>(list[k])];
                gx[k] = o.x, gy[k] = o.y, gz[k] = o.z, gu[k] = o.vx, gv[k] = o.vy, gw[k] = o.vz;
                gm[k] = o.mass, gs[k] = o.squeeze, gc[k] = o.sound, gr[k] = o.density, gb[k] = o.shocked;
            }
            const float u0 = f[VX][i], v0 = f[VY][i], w0 = f[VZ][i], s0 = packed[i].squeeze, c0 = packed[i].sound, r0 = f[Density][i], b0 = packed[i].shocked;
            float ax = 0, ay = 0, az = 0, heat = 0, thicken = 0, signal = c0;
            {
                IMPACT_VECTOR_LOOP
                for (int k = 0; k < found; ++k)
                {
                    const float x = x0 - gx[k], y = y0 - gy[k], z = z0 - gz[k];
                    const float r2 = x * x + y * y + z * z;
                    const float s = 1 - perH * std::sqrt(r2);
                    const float grad = gm[k] * slope * s * s * s;
                    const float closing = (u0 - gu[k]) * x + (v0 - gv[k]) * y + (w0 - gw[k]) * z;
                    // Monaghan's artificial viscosity, which turns shocks into heat.
                    const float mean = 0.5f * (c0 + gc[k]);
                    const float mu = hf * (closing < 0 ? closing : 0.f) / (r2 + soft);
                    const float rub = (vb * mu - va * mean) * mu * (b0 + gb[k]) / (r0 + gr[k]);
                    const float pull = (s0 + gs[k] + rub) * grad;
                    ax -= pull * x;
                    ay -= pull * y;
                    az -= pull * z;
                    heat += rub * grad * closing;
                    thicken += grad * closing;
                    quick[k] = mean - 2 * mu;
                }
            }
            for (int k = 0; k < found; ++k)
                signal = std::max(signal, quick[k]);
            if (strength)
            {
                float *txx = gx + 11 * column, *tyy = gx + 12 * column, *txy = gx + 13 * column, *txz = gx + 14 * column, *tyz = gx + 15 * column;
                for (int k = 0; k < found; ++k)
                {
                    const Stress &o = stress[static_cast<size_t>(list[k])];
                    txx[k] = o.xx, tyy[k] = o.yy, txy[k] = o.xy, txz[k] = o.xz, tyz[k] = o.yz;
                }
                const Stress own = stress[i];
                float hxx = 0, hxy = 0, hxz = 0, hyx = 0, hyy = 0, hyz = 0, hzx = 0, hzy = 0, hzz = 0; // how speed changes with place
                float cxx = 0, cyy = 0, czz = 0, cxy = 0, cxz = 0, cyz = 0; // and how evenly the neighbours sample it
                {
                IMPACT_VECTOR_LOOP
                for (int k = 0; k < found; ++k)
                {
                    const float x = x0 - gx[k], y = y0 - gy[k], z = z0 - gz[k];
                    const float s = 1 - perH * std::sqrt(x * x + y * y + z * z);
                    const float grad = gm[k] * slope * s * s * s;
                    const float wx = grad * x, wy = grad * y, wz = grad * z;
                    const float xx = own.xx + txx[k], yy = own.yy + tyy[k], xy = own.xy + txy[k], xz = own.xz + txz[k], yz = own.yz + tyz[k];
                    ax += xx * wx + xy * wy + xz * wz;
                    ay += xy * wx + yy * wy + yz * wz;
                    az += xz * wx + yz * wy - (xx + yy) * wz;
                    const float u = u0 - gu[k], v = v0 - gv[k], w = w0 - gw[k];
                    hxx += u * wx, hxy += u * wy, hxz += u * wz;
                    hyx += v * wx, hyy += v * wy, hyz += v * wz;
                    hzx += w * wx, hzy += w * wy, hzz += w * wz;
                    cxx += x * wx, cyy += y * wy, czz += z * wz, cxy += x * wy, cxz += x * wz, cyz += y * wz;
                }
                }
                heat -= 2 * (own.xx * hxx + own.yy * hyy - (own.xx + own.yy) * hzz + own.xy * (hxy + hyx) + own.xz * (hxz + hzx) + own.yz * (hyz + hzy));
                // The gradient of speed is H C^-1, which is exact for any steady turning or stretching.
                const float ixx = cyy * czz - cyz * cyz, ixy = cxz * cyz - cxy * czz, ixz = cxy * cyz - cxz * cyy;
                const float iyy = cxx * czz - cxz * cxz, iyz = cxy * cxz - cxx * cyz, izz = cxx * cyy - cxy * cxy;
                const float whole = cxx * ixx + cxy * ixy + cxz * ixz; // about -density^3 inside a body of rock
                shearing[i] = 0, f[Shocked][i] = 1;
                for (int k = 5; k < kRates; ++k)
                    rate[k][i] = 0;
                if (limit[i] > 0 && whole < -0.05f * r0 * r0 * r0)
                {
                    const float per = 1 / whole;
                    const float gxx = per * (hxx * ixx + hxy * ixy + hxz * ixz), gxy = per * (hxx * ixy + hxy * iyy + hxz * iyz), gxz = per * (hxx * ixz + hxy * iyz + hxz * izz);
                    const float gyx = per * (hyx * ixx + hyy * ixy + hyz * ixz), gyy = per * (hyx * ixy + hyy * iyy + hyz * iyz), gyz = per * (hyx * ixz + hyy * iyz + hyz * izz);
                    const float gzx = per * (hzx * ixx + hzy * ixy + hzz * ixz), gzy = per * (hzx * ixy + hzy * iyy + hzz * iyz), gzz = per * (hzx * ixz + hzy * iyz + hzz * izz);
                    const float third = (gxx + gyy + gzz) / 3;
                    const float exx = gxx - third, eyy = gyy - third, ezz = gzz - third, exy = 0.5f * (gxy + gyx), exz = 0.5f * (gxz + gzx), eyz = 0.5f * (gyz + gzy);
                    // Rock that only slides past itself is spared the viscosity meant for shocks (Balsara 1995,
                    // doi:10.1016/S0021-9991(95)90221-X), which would otherwise be thicker than the shaken rock is.
                    const float spin = std::sqrt((gzy - gyz) * (gzy - gyz) + (gxz - gzx) * (gxz - gzx) + (gyx - gxy) * (gyx - gxy)), squash = std::abs(3 * third);
                    f[Shocked][i] = squash / (squash + spin + 1e-4f * c0 / hf);
                    const float turnXY = 0.5f * (gxy - gyx), turnXZ = 0.5f * (gxz - gzx), turnYZ = 0.5f * (gyz - gzy);
                    shearing[i] = std::sqrt(0.5f * (exx * exx + eyy * eyy + ezz * ezz) + exy * exy + exz * exz + eyz * eyz);
                    const float stiff = static_cast<float>(2 * kShearShare * model[static_cast<int>(rock[id[i]])].A);
                    const float xx = f[SXX][i], yy = f[SYY][i], xy = f[SXY][i], xz = f[SXZ][i], yz = f[SYZ][i], zz = -xx - yy;
                    // Stress turns with the rock (Jaumann): dS/dt = 2 G e + W S - S W
                    rate[5][i] = stiff * exx + 2 * (turnXY * xy + turnXZ * xz);
                    rate[6][i] = stiff * eyy + 2 * (turnYZ * yz - turnXY * xy);
                    rate[7][i] = stiff * exy + turnXY * (yy - xx) + turnXZ * yz + turnYZ * xz;
                    rate[8][i] = stiff * exz + turnXZ * (zz - xx) + turnXY * yz - turnYZ * xy;
                    rate[9][i] = stiff * eyz + turnYZ * (zz - yy) - turnXY * xz - turnXZ * xy;
                }
            }
            if (gravity)
            {
                const double up = kEarthRadiusM + z0;
                const double r = std::sqrt(double(x0) * x0 + double(y0) * y0 + up * up);
                const double pullDown = gravityAt(r) / r;
                ax -= static_cast<float>(pullDown * x0);
                ay -= static_cast<float>(pullDown * y0);
                az -= static_cast<float>(pullDown * up);
            }
            rate[0][i] = ax, rate[1][i] = ay, rate[2][i] = az, rate[4][i] = thicken;
            // Each particle does its own share of the squeezing work, P / rho^2 d(rho) (Price 2012, J. Comput. Phys. 231,
            // 759). Sharing it equally conserves energy just as well, but lets hot rock cool cold rock below zero.
            rate[3][i] = s0 * thicken + 0.5f * heat;
            quickest = std::max(quickest, signal);
        }
        for (float seen = fastest; quickest > seen && !fastest.compare_exchange_weak(seen, quickest);)
        {
        }
    });
    dt = kCourant * h / fastest;
}

double Fluid::step()
{
    State &s = *m;
    using S = State;
    const float dt = static_cast<float>(s.dt), half = 0.5f * dt;
    // A particle on its own still fills its kernel, so it cannot be thinner than this times its mass. Without the
    // limit, the work of spreading out would take more heat from vapour than it has.
    const float alone = static_cast<float>(21 / (16 * kPiF * s.h * s.h * s.h));
    // Velocity Verlet: move, guess the new speeds from the old forces, then correct with the new forces.
    parallel(s.threads, s.count(), [&](int from, int to) {
        for (size_t i = static_cast<size_t>(from); i < static_cast<size_t>(to); ++i)
        {
            const float free = s.fixed[s.id[i]] ? 0.f : 1.f;
            for (int k = 0; k < 3; ++k)
            {
                const float a = free * s.f[S::AX + k][i];
                s.f[S::X + k][i] += dt * (s.f[S::VX + k][i] + half * a);
                s.f[S::VX + k][i] += dt * a;
            }
            s.f[S::Energy][i] += dt * s.f[S::HeatRate][i];
            s.f[S::Density][i] = std::max(alone * s.f[S::Mass][i], s.f[S::Density][i] + dt * s.f[S::DensityRate][i]);
            if (s.strength)
            {
                for (int k = 0; k < 5; ++k)
                    s.f[S::SXX + k][i] += dt * s.f[S::SXXRate + k][i];
                s.yield(i);
            }
        }
    });
    s.time += dt;
    s.sort();
    std::vector<float> rate[S::kRates];
    s.forces(rate);
    std::vector<double> lost(static_cast<size_t>(s.count()), 0.0);
    const float fade = s.impactorRadius > 0 ? static_cast<float>(std::exp(-dt * kShakingSound / (kShakingLasts * s.impactorRadius))) : 0.f;
    parallel(s.threads, s.count(), [&](int from, int to) {
        for (size_t i = static_cast<size_t>(from); i < static_cast<size_t>(to); ++i)
        {
            const float free = s.fixed[s.id[i]] ? 0.f : 1.f;
            const float drag = std::exp(-dt * s.sponge[s.id[i]]);
            for (int k = 0; k < 3; ++k)
            {
                float &v = s.f[S::VX + k][i];
                v += half * free * (rate[k][i] - s.f[S::AX + k][i]);
                lost[i] += 0.5 * s.f[S::Mass][i] * double(v) * v * (1 - double(drag) * drag);
                v *= drag;
            }
            s.f[S::Energy][i] += half * (rate[3][i] - s.f[S::HeatRate][i]);
            s.f[S::Density][i] = std::max(alone * s.f[S::Mass][i], s.f[S::Density][i] + half * (rate[4][i] - s.f[S::DensityRate][i]));
            if (s.strength)
            {
                for (int k = 0; k < 5; ++k)
                    s.f[S::SXX + k][i] += half * (rate[5 + k][i] - s.f[S::SXXRate + k][i]);
                float &shaking = s.f[S::Shaking][i];
                shaking *= fade;
                if (s.time < s.shakenUntil)
                {
                    const double speed = std::sqrt(double(s.f[S::VX][i]) * s.f[S::VX][i] + double(s.f[S::VY][i]) * s.f[S::VY][i] + double(s.f[S::VZ][i]) * s.f[S::VZ][i]);
                    shaking = std::max(shaking, static_cast<float>(std::min(kMostShakingMps, kShakenShare * speed)));
                }
                s.yield(i);
            }
        }
    });
    for (double e : lost)
        s.removedJ += e;
    for (int i = 0; i < s.rates(); ++i)
        s.f[S::rateField(i)].swap(rate[i]);
    if (s.gravity)
    {
        s.land();
        s.trackSheet();
    }
    return dt;
}

// Takes out lumps that have come down outside the patch.
void Fluid::State::land()
{
    const double edge = std::cos(std::min(halfWidth / kEarthRadiusM, kPiF));
    for (size_t i = 0; i < id.size(); ++i)
    {
        if (fixed[id[i]] || f[Mass][i] <= 0)
            continue;
        const double x = f[X][i], y = f[Y][i], up = f[Z][i] + kEarthRadiusM;
        const double r = std::sqrt(x * x + y * y + up * up);
        if (r > kEarthRadiusM || up / r > edge)
            continue;
        const double v2 = double(f[VX][i]) * f[VX][i] + double(f[VY][i]) * f[VY][i] + double(f[VZ][i]) * f[VZ][i];
        landed.push_back({time, kEarthRadiusM * std::acos(std::clamp(up / r, -1.0, 1.0)), std::atan2(y, x), f[Mass][i], 0.5 * f[Mass][i] * v2, id[i]});
        removedJ += f[Mass][i] * (0.5 * v2 + f[Energy][i] + kGravity * (r - kEarthRadiusM));
        f[Mass][i] = 0; // dropped at the next sort
    }
}

// How far out rock rising from the ground has closed into a wall, in each of 24 directions. That takes a particle for
// every spacing along the arc, within two layers of the ground. A single layer of particles outweighs the air above it
// hundreds of times over, so the air cannot hold it back.
void Fluid::State::trackSheet()
{
    constexpr int kSectors = 24;
    std::vector<double> reach[kSectors];
    for (size_t i = 0; i < id.size(); ++i)
    {
        const double x = f[X][i], y = f[Y][i], up = f[Z][i] + kEarthRadiusM;
        const double flat = x * f[VX][i] + y * f[VY][i];
        if (flat <= 0 || flat + up * f[VZ][i] <= 0)
            continue;
        const double height = std::sqrt(x * x + y * y + up * up) - kEarthRadiusM;
        if (height > 0.5 * dx && height < 2.5 * dx)
            reach[std::clamp(static_cast<int>((std::atan2(y, x) / (2 * kPiF) + 0.5) * kSectors), 0, kSectors - 1)].push_back(kEarthRadiusM * std::atan2(std::hypot(x, y), up));
    }
    double mean = 0;
    for (std::vector<double> &r : reach)
    {
        std::sort(r.begin(), r.end(), std::greater<>());
        size_t k = 0;
        while (k < r.size() && static_cast<double>(k + 1) * dx < kEarthRadiusM * std::sin(r[k] / kEarthRadiusM) * 2 * kPiF / kSectors)
            ++k;
        if (k < r.size())
            mean += std::min(r[k], halfWidth) / kSectors;
    }
    // The air it has already pushed aside does not come back while rock is falling.
    if (!sheet.empty())
        mean = std::max(mean, sheet.back().radiusM);
    sheet.push_back({time, mean, 0});
}

double Fluid::State::temperature(size_t i) const
{
    return restT[id[i]] + (heat(i) - boiled(i)) / model[static_cast<int>(rock[id[i]])].heatCapacity;
}

double Fluid::State::heat(size_t i) const
{
    return std::max(0.0, f[Energy][i] - cold[static_cast<int>(rock[id[i]])].energyAt(f[Density][i]));
}

// While rock boils, heat goes into vapour rather than temperature.
double Fluid::State::boiled(size_t i) const
{
    const Tillotson &t = model[static_cast<int>(rock[id[i]])];
    return std::clamp(heat(i) - t.energyIncipient, 0.0, t.energyComplete - t.energyIncipient);
}

// Share that has turned to melt. The temperatures where chondritic rock starts and finishes melting are the fits of
// Manske et al. (2025), arXiv:2506.18718, Table 1. Both rise with pressure, so shocked rock deep down can stay solid
// and melt on the way up. Heat above the first goes into melting and into further warming.
double Fluid::State::molten(size_t i) const
{
    constexpr double kFusion = 4e5; // J/kg, typical of mantle rock
    const Tillotson &t = model[static_cast<int>(rock[id[i]])];
    const double p = pressure[i] / 1e9;
    const double starts = solidus(pressure[i]);
    const double ends = 310.317 * std::pow(p + 29.102, 0.5337);
    // Squeezing warms rock in step with its density (a Grueneisen parameter of 1), which temperature() leaves out.
    const double warm = temperature(i) * std::max(1.0, f[Density][i] / t.density0);
    return std::clamp((warm - starts) / (kFusion / t.heatCapacity + ends - starts), 0.0, 1.0) * (1 - vapour(i));
}

// Share that has turned to vapour. Rock can only boil once the pressure is off and it has room.
double Fluid::State::vapour(size_t i) const
{
    const Tillotson &t = model[static_cast<int>(rock[id[i]])];
    return f[Density][i] < t.density0 ? std::clamp((f[Energy][i] - t.energyIncipient) / (t.energyComplete - t.energyIncipient), 0.0, 1.0) : 0.0;
}

double Fluid::time() const { return m->time; }
double Fluid::spacing() const { return m->dx; }
double Fluid::patchRadius() const { return m->halfWidth; }
std::size_t Fluid::size() const { return m->id.size(); }

std::vector<FluidParticle> Fluid::particles() const
{
    const State &s = *m;
    std::vector<FluidParticle> out(s.id.size());
    parallel(s.threads, s.count(), [&](int from, int to) {
        for (size_t i = static_cast<size_t>(from); i < static_cast<size_t>(to); ++i)
        {
            const auto &f = s.f;
            using S = State;
            out[i] = {f[S::X][i], f[S::Y][i], f[S::Z][i], f[S::VX][i], f[S::VY][i], f[S::VZ][i], f[S::Density][i], f[S::Energy][i], f[S::Mass][i],
                      s.pressure[i], f[S::Peak][i], static_cast<float>(s.temperature(i)), static_cast<float>(s.boiled(i) / s.model[static_cast<int>(s.rock[s.id[i]])].heatCapacity),
                      static_cast<float>(s.molten(i)), static_cast<float>(s.vapour(i)), {}, 0, s.id[i], s.rock[s.id[i]], s.fixed[s.id[i]] != 0};
            if (s.strength)
            {
                for (int k = 0; k < 5; ++k)
                    out[i].shear[k] = f[S::SXX + k][i];
                out[i].shaking = f[S::Shaking][i];
            }
        }
    });
    return out;
}

FluidTotals Fluid::totals() const
{
    FluidTotals t;
    t.removedJ = m->removedJ;
    const auto &f = m->f;
    using S = State;
    for (size_t i = 0; i < m->id.size(); ++i)
    {
        const double mass = f[S::Mass][i];
        const double x = f[S::X][i], y = f[S::Y][i], up = f[S::Z][i] + kEarthRadiusM;
        t.massKg += mass;
        t.momentumX += mass * f[S::VX][i];
        t.kineticJ += 0.5 * mass * (double(f[S::VX][i]) * f[S::VX][i] + double(f[S::VY][i]) * f[S::VY][i] + double(f[S::VZ][i]) * f[S::VZ][i]);
        t.internalJ += mass * f[S::Energy][i];
        if (m->gravity)
        {
            const double r = std::sqrt(x * x + y * y + up * up);
            t.potentialJ += mass * kGravity * (r > kEarthRadiusM ? kEarthRadiusM * (1 - kEarthRadiusM / r) : r - kEarthRadiusM);
        }
    }
    return t;
}

// Mass of the top two layers of ground, looking straight down on a grid of squares one particle wide.
std::vector<double> Fluid::State::topLayers() const
{
    const int half = static_cast<int>(halfWidth / dx) + 2, wide = 2 * half + 1;
    std::vector<double> mass(static_cast<size_t>(wide * wide), 0.0), smooth = mass;
    for (size_t i = 0; i < id.size(); ++i)
    {
        const double x = f[X][i], y = f[Y][i], up = f[Z][i] + kEarthRadiusM;
        const double across = std::hypot(x, y);
        const double height = std::sqrt(across * across + up * up) - kEarthRadiusM;
        if (height > 0 || height < -2 * dx)
            continue;
        // Shared between the four nearest squares.
        const double reach = kEarthRadiusM * std::atan2(across, up) / dx / std::max(across, 1.0);
        const double gx = x * reach + half, gy = y * reach + half;
        const int ix = static_cast<int>(gx), iy = static_cast<int>(gy);
        if (gx < 0 || gy < 0 || ix + 1 >= wide || iy + 1 >= wide)
            continue;
        const double fx = gx - ix, fy = gy - iy;
        const size_t at = static_cast<size_t>(iy * wide + ix), next = at + static_cast<size_t>(wide);
        mass[at] += f[Mass][i] * (1 - fx) * (1 - fy);
        mass[at + 1] += f[Mass][i] * fx * (1 - fy);
        mass[next] += f[Mass][i] * (1 - fx) * fy;
        mass[next + 1] += f[Mass][i] * fx * fy;
    }
    // Averaged over three squares by three, so that single gaps between particles do not count.
    for (int j = 1; j + 1 < wide; ++j)
        for (int i = 1; i + 1 < wide; ++i)
            for (int b = -1; b <= 1; ++b)
                for (int a = -1; a <= 1; ++a)
                    smooth[static_cast<size_t>(j * wide + i)] += mass[static_cast<size_t>((j + b) * wide + i + a)] / 9;
    return smooth;
}

double Fluid::cavityDiameter() const
{
    // The width of a circle with the same area as the ground that has lost half of its top two layers.
    if (m->fullLayers.empty())
        return 0;
    const std::vector<double> now = m->topLayers();
    const double full = *std::max_element(m->fullLayers.begin(), m->fullLayers.end());
    int gone = 0;
    for (size_t i = 0; i < now.size(); ++i)
        gone += m->fullLayers[i] > 0.9 * full && now[i] < 0.5 * m->fullLayers[i];
    return 2 * m->dx * std::sqrt(gone / kPiF);
}

std::vector<Landing> Fluid::landings(bool airborne) const
{
    std::vector<Landing> out = m->landed;
    if (airborne)
        for (const auto &[id, landing] : m->follow())
            if (landing.distanceM >= m->halfWidth)
                out.push_back(landing);
    return out;
}

std::vector<std::pair<std::uint32_t, Landing>> Fluid::falling() const
{
    std::vector<std::pair<std::uint32_t, Landing>> out;
    const State &s = *m;
    std::vector<char> clear(s.rock.size()); // by id, and ids are not reused when rock has landed
    for (size_t i = 0; i < s.id.size(); ++i)
        clear[s.id[i]] = s.f[State::Density][i] < 0.5 * s.model[static_cast<int>(s.rock[s.id[i]])].density0;
    for (const auto &fall : s.follow())
        if (clear[fall.first])
            out.push_back(fall);
    return out;
}

// Where and when everything in flight will come down, from its orbit.
std::vector<std::pair<std::uint32_t, Landing>> Fluid::State::follow() const
{
    std::vector<std::pair<std::uint32_t, Landing>> out;
    const State &s = *this;
    using S = State;
    const double edge = std::cos(std::min(s.halfWidth / kEarthRadiusM, kPiF));
    const double gm = kGravity * kEarthRadiusM * kEarthRadiusM;
    for (size_t i = 0; i < s.id.size(); ++i)
    {
        const double x = s.f[S::X][i], y = s.f[S::Y][i], up = s.f[S::Z][i] + kEarthRadiusM;
        const double vx = s.f[S::VX][i], vy = s.f[S::VY][i], vz = s.f[S::VZ][i];
        const double r = std::sqrt(x * x + y * y + up * up);
        // Beyond the patch everything above the ground is in flight.
        const double clear = up / r > edge ? s.dx : 0;
        if (s.fixed[s.id[i]] || r <= kEarthRadiusM + clear || s.f[S::Mass][i] <= 0)
            continue;
        const double energy = (vx * vx + vy * vy + vz * vz) / 2 - gm / r;
        if (energy >= 0)
            continue;
        const double rise = (x * vx + y * vy + up * vz) / r;
        // Unit vectors: away from Earth's centre, and along the ground in the direction of travel.
        const double ux = x / r, uy = y / r, uz = up / r;
        double tx = vx - rise * ux, ty = vy - rise * uy, tz = vz - rise * uz;
        const double level = std::sqrt(tx * tx + ty * ty + tz * tz) + 0.1; // straight up or down has no plane of its own
        tx /= level, ty /= level, tz /= level;
        const double momentum = r * level;
        const double p = momentum * momentum / gm;
        const double e = std::sqrt(std::max(0.0, 1 + 2 * energy * momentum * momentum / (gm * gm)));
        if (p / (1 + e) > kEarthRadiusM)
            continue; // stays in orbit
        const auto anomaly = [&](double radius) { return std::acos(std::clamp((p / radius - 1) / std::max(e, 1e-12), -1.0, 1.0)); };
        const double here = rise >= 0 ? anomaly(r) : 2 * kPiF - anomaly(r);
        const double end = 2 * kPiF - anomaly(kEarthRadiusM);
        const double turn = end - here;
        const double lx = ux * std::cos(turn) + tx * std::sin(turn), ly = uy * std::cos(turn) + ty * std::sin(turn), lz = uz * std::cos(turn) + tz * std::sin(turn);
        const double distance = kEarthRadiusM * std::acos(std::clamp(lz, -1.0, 1.0));
        // Kepler's equation gives the time of flight.
        const double axis = -gm / (2 * energy);
        const double rate = std::sqrt(gm / (axis * axis * axis));
        const auto mean = [&](double v) {
            double E = 2 * std::atan2(std::sqrt(1 - e) * std::sin(v / 2), std::sqrt(1 + e) * std::cos(v / 2));
            if (E < 0)
                E += 2 * kPiF;
            return E - e * std::sin(E);
        };
        const double mass = s.f[S::Mass][i];
        out.push_back({s.id[i], {s.time + (mean(end) - mean(here)) / rate, distance, std::atan2(ly, lx), mass, mass * (energy + gm / kEarthRadiusM), s.id[i]}});
    }
    return out;
}

std::vector<Piston> Fluid::pistons() const
{
    // Particles make the edge move in jumps of up to one spacing. Average those out with a sliding window of
    // seven steps, then take the speed from the smooth path.
    const std::vector<Piston> &raw = m->sheet;
    std::vector<Piston> out;
    for (size_t i = 0; i < raw.size(); ++i)
    {
        const size_t reach = std::min({i, raw.size() - 1 - i, size_t{3}});
        double sum = 0;
        for (size_t k = i - reach; k <= i + reach; ++k)
            sum += raw[k].radiusM;
        out.push_back({raw[i].seconds, sum / static_cast<double>(2 * reach + 1), 0});
    }
    for (size_t i = 1; i < out.size(); ++i)
        out[i].speedMps = (out[i].radiusM - out[i - 1].radiusM) / (out[i].seconds - out[i - 1].seconds);
    return out;
}

double Fluid::escapedKg() const
{
    const State &s = *m;
    using S = State;
    const double gm = kGravity * kEarthRadiusM * kEarthRadiusM;
    double out = 0;
    for (size_t i = 0; i < s.id.size(); ++i)
    {
        const double x = s.f[S::X][i], y = s.f[S::Y][i], up = s.f[S::Z][i] + kEarthRadiusM;
        const double r = std::sqrt(x * x + y * y + up * up);
        const double v2 = double(s.f[S::VX][i]) * s.f[S::VX][i] + double(s.f[S::VY][i]) * s.f[S::VY][i] + double(s.f[S::VZ][i]) * s.f[S::VZ][i];
        const bool leaving = x * s.f[S::VX][i] + y * s.f[S::VY][i] + up * s.f[S::VZ][i] > 0; // unlike the asteroid on its way in
        if (leaving && r > kEarthRadiusM + s.dx && v2 / 2 > gm / r)
            out += s.f[S::Mass][i];
    }
    return out;
}
} // namespace impact
