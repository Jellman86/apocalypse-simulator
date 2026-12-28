// The Euler equations for a perfect gas under gravity, by a Godunov method of second order. Each step sweeps along the
// three axes in turn and the next step goes the other way round [S68]. In a sweep every quantity is given a slope
// within its cell, moved on by half a step, and handed to a Riemann solver that knows shocks and contact surfaces.
//
// What is stored is the difference from air at rest, and the weight of air at rest is taken out of the equations before
// they are solved, not after. Still air therefore stays still to within rounding, and a wave of a few pascals on the ground is not
// lost in the rounding of 101,325. The idea is that of [B04], for an atmosphere whose rest state is known beforehand.
//
// [Toro] Toro (2009), Riemann Solvers and Numerical Methods for Fluid Dynamics, 3rd edition: MUSCL-Hancock, Section
//        14.4; HLLC, Section 10.4; wave speeds of Einfeldt, Eqs. 10.52 to 10.54.
// [S68]  Strang (1968), On the construction and comparison of difference schemes, SIAM J. Numer. Anal. 5, 506-517.
// [V77]  Van Leer (1977), Towards the ultimate conservative difference scheme III, J. Comput. Phys. 23, 263-275: the
//        monotonized central limiter.
// [B04]  Botta, Klein, Langenberg & Luetzenkirchen (2004), Well balanced finite volume methods for nearly hydrostatic
//        flows, J. Comput. Phys. 196, 539-565.
// [B55]  Brode (1955), Numerical solutions of spherical blast waves, J. Appl. Phys. 26, 766-775.
// [K85]  Kinney & Graham (1985), Explosive Shocks in Air, 2nd edition: the modified Friedlander form of a blast wave.
#include "ImpactCore/Shock.h"

#include "Parallel.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <cstring>
#include <thread>
#include <vector>

namespace impact
{
namespace
{
constexpr float kGas = static_cast<float>(StillAir::kHeatRatio);
constexpr int kGhosts = 2;                              // cells needed from the tile on either side
constexpr int kLong = Shock::kTile + 2 * kGhosts;       // cells along a sweep
constexpr int kLanes = Shock::kTile * Shock::kTile;     // rows of cells swept side by side
constexpr float kStep = 0.45F;                          // share of a cell that the fastest signal crosses in a step
constexpr float kThinnest = 1e-4F, kEmptiest = 0.98F;   // least density, and most pressure lost, as shares of still air
constexpr float kStirred = 1e-4F;                       // changes smaller than this share do not wake the next tile
constexpr double kDryAir = 287.053, kWeight = 9.80665;  // J/kg/K and m/s2, both of the standard atmosphere
constexpr double kStandardStepM = 10, kStandardTopM = 1000e3;

// Slope between neighbours that never creates a new high or low [V77].
inline float slope(float before, float after)
{
    const float middle = 0.5F * (before + after), most = 2 * std::min(std::abs(before), std::abs(after));
    return before * after > 0 ? std::copysign(std::min(std::abs(middle), most), middle) : 0.F;
}

double standardTemperature(double heightM)
{
    // Up to 71 km as the standard has it. Above 86 km it gives the temperature that air of the usual weight would need for the
    // same pressure and density, which takes in that the air there is lighter: oxygen falls apart, and nitrogen stays below.
    // Made from its table of pressure and density at these heights.
    constexpr double height[] = {0, 11e3, 20e3, 32e3, 47e3, 51e3, 71e3, 86e3, 91e3, 100e3, 110e3, 120e3, 150e3, 200e3, 300e3, 400e3, 500e3, 1000e3};
    constexpr double kelvin[] = {288.15, 216.65, 216.65, 228.65, 270.65, 270.65, 214.65, 186.95, 186.9, 199, 255, 398, 762, 1162, 1594, 1804, 2020, 7351};
    constexpr int last = std::size(height) - 1;
    for (int i = 0; i < last; ++i)
        if (heightM < height[i + 1])
            return kelvin[i] + (kelvin[i + 1] - kelvin[i]) * (heightM - height[i]) / (height[i + 1] - height[i]);
    return kelvin[last];
}

// How a blast wave dies away behind its front: p(t) = P (1 - t/T) exp(-a t/T) [K85]. The steepness `a` depends on the
// strength. This is our fit to a simulation of a spherical explosion with 200 cells per blast length, which agrees
// with [B55]: 0.40 at 0.093 atm, 0.52 at 0.164, 0.74 at 0.316, 1.0 at 0.58, 1.45 at 1.22 and 2.3 at 2.77.
double steepness(double pressurePa) { return 1.36 * std::pow(std::max(pressurePa, 1.0) / 101325, 0.515); }

struct Push
{
    double impulse, middle; // of p(t) for P = 1 and T = 1: its area, and where the centre of that area lies
};
Push push(double a)
{
    const double e = std::exp(-a), impulse = (1 - (1 - e) / a) / a;
    return {impulse, ((1 - e * (1 + a)) / a - (2 - e * (a * a + 2 * a + 2)) / (a * a)) / (a * impulse)};
}
} // namespace

void PressureGauge::record(double now, double dt, float pressure)
{
    if (pressure > 0)
    {
        if (m_last <= 0)
            m_impulse = m_moment = m_raw = 0, m_begun = static_cast<float>(now - dt);
        const double more = 0.5 * (std::max(m_last, 0.F) + pressure) * dt;
        m_impulse += static_cast<float>(more);
        m_moment += static_cast<float>(more * (now - 0.5 * dt - m_begun));
        m_raw = std::max(m_raw, pressure);
    }
    else if (m_last > 0)
    {
        const double part = dt * m_last / (m_last - pressure), more = 0.5 * m_last * part, end = now - dt + part;
        m_impulse += static_cast<float>(more);
        m_moment += static_cast<float>(more * (end - 0.5 * part - m_begun));
        finish(end);
    }
    m_last = pressure;
}

void PressureGauge::finish(double end)
{
    constexpr float faintest = 2; // Pa
    if (m_raw < faintest)
        return;
    const double left = end - m_begun - m_moment / m_impulse; // from the middle of the push to its end
    double peak = m_raw, length = 0;
    for (int i = 0; i < 40; ++i)
    {
        const Push shape = push(steepness(peak));
        length = left / (1 - shape.middle);
        peak = 0.5 * (peak + m_impulse / (length * shape.impulse));
    }
    peak = std::max(peak, static_cast<double>(m_raw));
    if (peak > 1.5 * m_peakPa) // later ones only count if there is no mistaking them for echoes
        m_peakPa = static_cast<float>(peak), m_rawPa = m_raw, m_arrival = static_cast<float>(end - length);
    m_done = true;
}

StillAir StillAir::standard()
{
    StillAir air;
    air.m_gravity = kWeight;
    air.m_pressure.push_back(101325);
    for (double z = 0.5 * kStandardStepM; z < kStandardTopM; z += kStandardStepM)
        air.m_pressure.push_back(air.m_pressure.back() * std::exp(-kWeight * kStandardStepM / (kDryAir * standardTemperature(z))));
    return air;
}

StillAir StillAir::even(double pressurePa, double densityKgM3)
{
    StillAir air;
    air.m_evenPa = pressurePa, air.m_evenKgM3 = densityKgM3;
    return air;
}

double StillAir::pressure(double heightM) const
{
    if (m_pressure.empty())
        return m_evenPa;
    const double at = std::max(heightM, 0.0) / kStandardStepM;
    const size_t i = std::min(static_cast<size_t>(at), m_pressure.size() - 2);
    return m_pressure[i] * std::pow(m_pressure[i + 1] / m_pressure[i], at - static_cast<double>(i));
}

double StillAir::density(double heightM) const
{
    return m_pressure.empty() ? m_evenKgM3 : pressure(heightM) / (kDryAir * standardTemperature(heightM));
}

struct Shock::Tile
{
    float q[2][kQuantities][kTile][kTile][kTile] = {}; // Z, Y, X. Per cubic metre, less that of still air
    int a, b, c;
    bool stirred = false;
};

// Room for one tile and its neighbours' nearest cells. The first index after the quantity runs along the sweep.
struct Shock::Work
{
    alignas(64) float q[kQuantities][kLong][kLanes];
    alignas(64) float before[kQuantities][kTile][kLanes];
    alignas(64) float volume[kLong][kLanes]; // of a kilogram
    alignas(64) float stillPa[kLong][kLanes], stillKg[kLong][kLanes];
    alignas(64) float betweenPa[kTile + 1][kLanes], betweenKg[kTile + 1][kLanes];
    alignas(64) float low[kQuantities][kLong][kLanes], high[kQuantities][kLong][kLanes]; // at either end of a cell
    alignas(64) float flux[kQuantities][kTile + 1][kLanes];
};

Shock::Shock(int tilesX, int tilesY, int tilesZ, double cellM, const StillAir &air, int threads)
    : m_tiles{tilesX, tilesY, tilesZ}, m_cellM(cellM), m_gravity(static_cast<float>(air.gravity())),
      m_threads(threads > 0 ? threads : std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 2)),
      m_air(static_cast<size_t>(tilesX) * static_cast<size_t>(tilesY) * static_cast<size_t>(tilesZ))
{
    for (int k = 0; k <= layers(); ++k)
    {
        m_pressureBetween.push_back(static_cast<float>(air.pressure(k * cellM)));
        m_densityBetween.push_back(static_cast<float>(air.density(k * cellM)));
    }
    for (size_t k = 0; k < static_cast<size_t>(layers()); ++k)
    {
        // The density that holds up exactly the difference in pressure from one side of the layer to the other.
        const double below = m_pressureBetween[k], above = m_pressureBetween[k + 1];
        m_pressure.push_back(static_cast<float>(0.5 * (below + above)));
        m_density.push_back(air.gravity() > 0 ? static_cast<float>((below - above) / (air.gravity() * cellM)) : m_densityBetween[k]);
    }
}

Shock::~Shock() = default;

Shock::Tile *Shock::tile(int a, int b, int c) const
{
    return m_air[static_cast<size_t>((c * m_tiles[1] + b) * m_tiles[0] + a)].get();
}

Shock::Tile &Shock::wake(int a, int b, int c)
{
    const int at = (c * m_tiles[1] + b) * m_tiles[0] + a;
    std::unique_ptr<Tile> &t = m_air[static_cast<size_t>(at)];
    if (!t)
    {
        t = std::make_unique<Tile>();
        t->a = a, t->b = b, t->c = c;
        m_awake.push_back(at);
    }
    return *t;
}

void Shock::add(double xM, double zM, double spreadM, double energyJ, double pushX, double pushZ)
{
    const double wide = std::max(1.0, spreadM / m_cellM), x = xM / m_cellM, z = zM / m_cellM;
    const int reach = static_cast<int>(3 * wide + 0.5), middleX = static_cast<int>(std::floor(x)), middleZ = static_cast<int>(std::floor(z));
    const auto each = [&](const auto &what) {
        for (int k = std::max(0, middleZ - reach); k <= std::min(layers() - 1, middleZ + reach); ++k)
            for (int j = 0; j <= std::min(rows() - 1, reach); ++j)
                for (int i = std::max(0, middleX - reach); i <= std::min(columns() - 1, middleX + reach); ++i)
                    what(i, j, k, std::exp(-(std::pow(i + 0.5 - x, 2) + std::pow(j + 0.5, 2) + std::pow(k + 0.5 - z, 2)) / (2 * wide * wide)));
    };
    double sum = 0;
    each([&sum](int, int, int, double share) { sum += share; });
    if (!(sum > 0))
        return;
    const double part = 0.5 / (sum * std::pow(m_cellM, 3));
    each([&](int i, int j, int k, double share) {
        Tile &t = wake(i / kTile, j / kTile, k / kTile);
        t.stirred = true;
        const auto place = [&](int what) -> float & { return t.q[m_now][what][k % kTile][j % kTile][i % kTile]; };
        place(kEnergy) += static_cast<float>(energyJ * part * share);
        place(kAlong) += static_cast<float>(pushX * part * share);
        place(kUp) += static_cast<float>(pushZ * part * share);
        const Cell now = cell(i, j, k);
        const float sound = std::sqrt(kGas * (now.overpressurePa + m_pressure[static_cast<size_t>(k)]) / now.densityKgM3);
        m_fastest = std::max(m_fastest, sound + std::hypot(now.x, now.y, now.z));
    });
}

void Shock::thicken(double soundMps)
{
    m_hottest = static_cast<float>(1 / (soundMps * soundMps));
}

// Wakes the tiles around those where something has happened.
void Shock::spread()
{
    for (size_t n = 0, count = m_awake.size(); n < count; ++n)
    {
        const Tile &t = *m_air[static_cast<size_t>(m_awake[n])];
        if (!t.stirred)
            continue;
        const int here[] = {t.a, t.b, t.c};
        for (int c = std::max(0, here[2] - 1); c <= std::min(m_tiles[2] - 1, here[2] + 1); ++c)
            for (int b = std::max(0, here[1] - 1); b <= std::min(m_tiles[1] - 1, here[1] + 1); ++b)
                for (int a = std::max(0, here[0] - 1); a <= std::min(m_tiles[0] - 1, here[0] + 1); ++a)
                    wake(a, b, c);
    }
}

double Shock::step(double longestSeconds)
{
    spread();
    const float dt = std::min(static_cast<float>(longestSeconds), kStep * static_cast<float>(m_cellM) / std::max(m_fastest, 350.F));
    m_fastest = 0;
    for (int n = 0; n < 3; ++n)
        sweep(m_steps % 2 ? 2 - n : n, dt);
    ++m_steps;
    m_seconds += dt;
    return dt;
}

void Shock::sweep(int way, float dt)
{
    std::vector<float> fastest(m_awake.size(), 0.F);
    parallel(
        m_threads, static_cast<int>(m_awake.size()),
        [&](int from, int to) {
            static thread_local Work work;
            for (int n = from; n < to; ++n)
            {
                const Tile &t = *m_air[static_cast<size_t>(m_awake[static_cast<size_t>(n)])];
                fastest[static_cast<size_t>(n)] = advance(work, t.a, t.b, t.c, way, dt);
            }
        },
        1);
    m_now = 1 - m_now;
    for (const float speed : fastest)
        m_fastest = std::max(m_fastest, speed);
}

// One tile, one axis. Returns the fastest signal.
float Shock::advance(Work &w, int a, int b, int c, int way, float dt)
{
    Tile &own = *tile(a, b, c);
    // The speed along the sweep comes first, so that the same lines serve all three axes.
    const int order[] = {kDensity, kAlong + way, way == 0 ? kAcross : kAlong, way == 2 ? kAcross : kUp, kEnergy};
    const int layer = c * kTile;
    const auto lane = [](int n, int m) { return n * kTile + m; };

    // Collect the cells.
    for (int s = 0; s < kLong; ++s)
    {
        const Tile *from = &own;
        int at = s - kGhosts;
        float flip = 1;
        if (at < 0 || at >= kTile)
        {
            const int side = at < 0 ? -1 : 1;
            int where[] = {a, b, c};
            where[way] += side;
            if (where[way] >= 0 && where[way] < m_tiles[way])
            {
                from = tile(where[0], where[1], where[2]);
                at -= side * kTile;
            }
            else if (side < 0 && way > 0) // the mirror, or the ground
            {
                at = -1 - at;
                flip = -1;
            }
            else // the open sides let everything out
                at = std::clamp(at, 0, kTile - 1);
        }
        for (int v = 0; v < kQuantities; ++v)
        {
            float *to = w.q[v][s];
            if (!from)
            {
                std::fill_n(to, kLanes, 0.F);
                continue;
            }
            const auto &q = from->q[m_now][order[v]];
            const float sign = v == 1 ? flip : 1.F;
            for (int n = 0; n < kTile; ++n)
                for (int m = 0; m < kTile; ++m)
                    to[lane(n, m)] = sign * (way == 0 ? q[n][m][at] : way == 1 ? q[n][at][m] : q[at][n][m]);
        }
        for (int n = 0; n < kTile; ++n)
        {
            int k = layer + (way == 2 ? s - kGhosts : n);
            k = std::min(k < 0 ? -1 - k : k, layers() - 1);
            std::fill_n(w.stillPa[s] + lane(n, 0), kTile, m_pressure[static_cast<size_t>(k)]);
            std::fill_n(w.stillKg[s] + lane(n, 0), kTile, m_density[static_cast<size_t>(k)]);
        }
    }
    for (int f = 0; f <= kTile; ++f)
        for (int n = 0; n < kTile; ++n)
        {
            const size_t k = static_cast<size_t>(layer + (way == 2 ? f : n));
            std::fill_n(w.betweenPa[f] + lane(n, 0), kTile, way == 2 ? m_pressureBetween[k] : m_pressure[k]);
            std::fill_n(w.betweenKg[f] + lane(n, 0), kTile, way == 2 ? m_densityBetween[k] : m_density[k]);
        }
    for (int v = 0; v < kQuantities; ++v)
        std::memcpy(w.before[v], w.q[v][kGhosts], sizeof w.before[v]);

    // From density, momentum and energy to density, velocity and pressure. Density and pressure stay differences.
    for (int s = 0; s < kLong; ++s)
    {
        float *r = w.q[0][s], *u = w.q[1][s], *v = w.q[2][s], *x = w.q[3][s], *e = w.q[4][s], *volume = w.volume[s];
        const float *stillPa = w.stillPa[s], *stillKg = w.stillKg[s];
        for (int l = 0; l < kLanes; ++l)
        {
            const float density = std::max(r[l] + stillKg[l], kThinnest * stillKg[l]), per = 1 / density;
            u[l] *= per, v[l] *= per, x[l] *= per;
            const float moving = 0.5F * density * (u[l] * u[l] + v[l] * v[l] + x[l] * x[l]);
            e[l] = std::max((kGas - 1) * (e[l] - moving), -0.99F * stillPa[l]);
            volume[l] = per;
            r[l] = density - stillKg[l];
        }
    }

    // Slopes, and half a step onwards. Only on the way up does still air have a slope of its own.
    const float cell = static_cast<float>(m_cellM), ratio = dt / cell, half = 0.5F * ratio, weight = way == 2 ? m_gravity : 0.F;
    for (int s = 1; s < kLong - 1; ++s)
    {
        float d[kQuantities][kLanes];
        for (int v = 0; v < kQuantities; ++v)
        {
            const float *last = w.q[v][s - 1], *here = w.q[v][s], *next = w.q[v][s + 1];
            for (int l = 0; l < kLanes; ++l)
                d[v][l] = slope(here[l] - last[l], next[l] - here[l]);
        }
        const float *r = w.q[0][s], *u = w.q[1][s], *p = w.q[4][s], *volume = w.volume[s], *stillPa = w.stillPa[s], *stillKg = w.stillKg[s];
        for (int l = 0; l < kLanes; ++l)
        {
            const float fallPa = -weight * stillKg[l] * cell, fallKg = fallPa * stillKg[l] / stillPa[l];
            const float then[] = {r[l] - half * (u[l] * (d[0][l] + fallKg) + (r[l] + stillKg[l]) * d[1][l]),
                                  u[l] - half * (u[l] * d[1][l] + volume[l] * (d[4][l] + weight * cell * r[l])),
                                  w.q[2][s][l] - half * u[l] * d[2][l], w.q[3][s][l] - half * u[l] * d[3][l],
                                  p[l] - half * (u[l] * (d[4][l] + fallPa) + kGas * (p[l] + stillPa[l]) * d[1][l])};
            for (int v = 0; v < kQuantities; ++v)
                w.low[v][s][l] = then[v] - 0.5F * d[v][l], w.high[v][s][l] = then[v] + 0.5F * d[v][l];
        }
    }

    // What passes between cells. L is the side the sweep comes from. The pressure of still air is left out of the push,
    // because it is the same on both faces of a cell, or held up by the weight that is left out too.
    for (int f = 0; f <= kTile; ++f)
    {
        const int s = f + kGhosts - 1;
        const float *stillPa = w.betweenPa[f], *stillKg = w.betweenKg[f];
        for (int l = 0; l < kLanes; ++l)
        {
            const float rL = std::max(w.high[0][s][l] + stillKg[l], kThinnest * stillKg[l]), rR = std::max(w.low[0][s + 1][l] + stillKg[l], kThinnest * stillKg[l]);
            const float uL = w.high[1][s][l], vL = w.high[2][s][l], xL = w.high[3][s][l], uR = w.low[1][s + 1][l], vR = w.low[2][s + 1][l], xR = w.low[3][s + 1][l];
            const float overL = std::max(w.high[4][s][l], -0.99F * stillPa[l]), overR = std::max(w.low[4][s + 1][l], -0.99F * stillPa[l]);
            const float pL = overL + stillPa[l], pR = overR + stillPa[l];
            const float soundL = kGas * pL / rL, soundR = kGas * pR / rR; // squared
            const float rootL = std::sqrt(rL), rootR = std::sqrt(rR), share = 1 / (rootL + rootR);
            const float mean = (rootL * uL + rootR * uR) * share;
            const float spreading = std::sqrt((rootL * soundL + rootR * soundR) * share + 0.5F * rootL * rootR * share * share * (uR - uL) * (uR - uL));
            const float first = std::min(uL - std::sqrt(soundL), mean - spreading), last = std::max(uR + std::sqrt(soundR), mean + spreading);
            const float massL = rL * (first - uL), massR = rR * (last - uR);
            const float contact = (overR - overL + uL * massL - uR * massR) / (massL - massR); // Eq. 10.37
            const float energyL = pL / (kGas - 1) + 0.5F * rL * (uL * uL + vL * vL + xL * xL);
            const float energyR = pR / (kGas - 1) + 0.5F * rR * (uR * uR + vR * vR + xR * xR);
            const bool left = contact >= 0;
            const float r = left ? rL : rR, u = left ? uL : uR, v = left ? vL : vR, x = left ? xL : xR;
            const float over = left ? overL : overR, p = left ? pL : pR, energy = left ? energyL : energyR, edge = left ? first : last;
            // Behind the wave, Eq. 10.39, unless the wave itself has been carried across.
            const bool carried = left ? first >= 0 : last <= 0;
            const float star = r * (edge - u) / (edge - contact), jump = carried ? 0.F : edge;
            const float energyStar = star * (energy / r + (contact - u) * (contact + p / (r * (edge - u))));
            const float mass = r * u + jump * (star - r);
            w.flux[0][f][l] = mass;
            w.flux[1][f][l] = r * u * u + over + jump * (star * contact - r * u);
            w.flux[2][f][l] = mass * v;
            w.flux[3][f][l] = mass * x;
            w.flux[4][f][l] = u * (energy + p) + jump * (energyStar - energy);
        }
    }

    float fastest = 0, most = 0;
    for (int f = 0; f < kTile; ++f)
    {
        float out[kQuantities][kLanes], signal[kLanes], changed[kLanes];
        for (int v = 0; v < kQuantities; ++v)
            for (int l = 0; l < kLanes; ++l)
                out[v][l] = w.before[v][f][l] - ratio * (w.flux[v][f + 1][l] - w.flux[v][f][l]);
        const float *stillPa = w.stillPa[f + kGhosts], *stillKg = w.stillKg[f + kGhosts];
        for (int l = 0; l < kLanes; ++l)
        {
            // The weight of the air that is there on top of still air, and the work done against it.
            out[1][l] -= dt * weight * 0.5F * (w.before[0][f][l] + out[0][l]);
            out[4][l] -= dt * weight * 0.5F * (w.flux[0][f][l] + w.flux[0][f + 1][l]);
            const float thin = std::max(out[0][l] + stillKg[l], kThinnest * stillKg[l]);
            const float moving = 0.5F * (out[1][l] * out[1][l] + out[2][l] * out[2][l] + out[3][l] * out[3][l]) / thin;
            const float over = std::max((kGas - 1) * (out[4][l] - moving), -kEmptiest * stillPa[l]), pressure = over + stillPa[l];
            const float density = std::max(thin, kGas * pressure * m_hottest), kinetic = moving * thin / density;
            out[0][l] = density - stillKg[l];
            out[4][l] = over / (kGas - 1) + kinetic;
            signal[l] = std::sqrt(kGas * pressure / density) + std::sqrt(2 * kinetic / density);
            changed[l] = std::max(std::abs(over) / stillPa[l], std::abs(out[0][l]) / stillKg[l]);
        }
        for (int l = 0; l < kLanes; ++l)
            fastest = std::max(fastest, signal[l]), most = std::max(most, changed[l]);
        for (int v = 0; v < kQuantities; ++v)
        {
            auto &q = own.q[1 - m_now][order[v]];
            for (int n = 0; n < kTile; ++n)
                for (int m = 0; m < kTile; ++m)
                    (way == 0 ? q[n][m][f] : way == 1 ? q[n][f][m] : q[f][n][m]) = out[v][lane(n, m)];
        }
    }
    own.stirred = own.stirred || most > kStirred;
    return fastest;
}

Shock::Cell Shock::cell(int i, int j, int k) const
{
    const float stillKg = m_density[static_cast<size_t>(k)];
    const Tile *t = tile(i / kTile, j / kTile, k / kTile);
    if (!t)
        return {0.F, stillKg, 0.F, 0.F, 0.F};
    const auto q = [&](int what) { return t->q[m_now][what][k % kTile][j % kTile][i % kTile]; };
    Cell out;
    out.densityKgM3 = std::max(q(kDensity) + stillKg, kThinnest * stillKg);
    out.x = q(kAlong) / out.densityKgM3, out.y = q(kAcross) / out.densityKgM3, out.z = q(kUp) / out.densityKgM3;
    out.overpressurePa = (kGas - 1) * (q(kEnergy) - 0.5F * out.densityKgM3 * (out.x * out.x + out.y * out.y + out.z * out.z));
    return out;
}

bool Shock::still(int i, int j, int k) const
{
    const Tile *t = tile(i / kTile, j / kTile, k / kTile);
    return !t || !t->stirred;
}

double Shock::energyJ() const
{
    double sum = 0;
    for (const int at : m_awake)
        for (const auto &layer : m_air[static_cast<size_t>(at)]->q[m_now][kEnergy])
            for (const auto &row : layer)
                for (const float e : row)
                    sum += e;
    return 2 * sum * std::pow(m_cellM, 3);
}

std::size_t Shock::bytes() const
{
    return m_awake.size() * sizeof(Tile);
}
} // namespace impact
