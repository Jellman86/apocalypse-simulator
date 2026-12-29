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
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <thread>
#include <vector>

#if defined(__clang__)
#pragma clang diagnostic ignored "-Wpass-failed"
#define SHOCK_VECTOR_LOOP _Pragma("clang loop vectorize(assume_safety) vectorize_width(4)")
#elif defined(__GNUC__)
#define SHOCK_VECTOR_LOOP _Pragma("GCC ivdep")
#else
#define SHOCK_VECTOR_LOOP
#endif

namespace impact
{
namespace
{
constexpr float kGas = static_cast<float>(StillAir::kHeatRatio);
constexpr float kInvGm1 = 1.F / (kGas - 1.F);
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
    bool touched[2] = {false, false}; // false guarantees every cell in that buffer is exactly zero
};

// Streaming tile workspace (~212 KB total, 25 KB active in L1D across slice-by-slice reconstruction/HLLC/update).
struct Shock::Work
{
    alignas(64) float q[kQuantities][kLong][kLanes];
    alignas(64) float before[kQuantities][kTile][kLanes]; // Way 0/1: initial conserved state, then Way 0 transpose buffer
    alignas(64) float layerPa[kLanes], layerKg[kLanes];   // Way 0/1: ambient rest state (2 KB reused across all slices/faces)
    alignas(64) float layerInvPa[kLanes], layerInvKg[kLanes];
    alignas(64) float high[2][kQuantities][kLanes];       // streaming right-edge state for slice s-1 / s
    alignas(64) float low[kQuantities][kLanes];           // streaming left-edge state for slice s
    alignas(64) float flux[2][kQuantities][kLanes];       // streaming HLLC flux for face f-1 / f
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
    m_tileStillSound.resize(static_cast<size_t>(tilesZ));
    m_tileStillSound2.resize(static_cast<size_t>(tilesZ));
    for (int c = 0; c < tilesZ; ++c)
    {
        float maxC2 = 0.F;
        for (int n = 0; n < kTile; ++n)
        {
            const size_t k = static_cast<size_t>(c * kTile + n);
            maxC2 = std::max(maxC2, kGas * m_pressure[k] / m_density[k]);
        }
        m_tileStillSound2[static_cast<size_t>(c)] = maxC2;
        m_tileStillSound[static_cast<size_t>(c)] = std::sqrt(maxC2);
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
        t.touched[m_now] = true;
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
                fastest[static_cast<size_t>(n)] = way == 0 ? advance<0>(work, t.a, t.b, t.c, dt)
                                                  : way == 1 ? advance<1>(work, t.a, t.b, t.c, dt)
                                                             : advance<2>(work, t.a, t.b, t.c, dt);
            }
        },
        1);
    m_now = 1 - m_now;
    for (const float speed : fastest)
        m_fastest = std::max(m_fastest, speed);
}

// One tile, one axis. Returns the fastest signal.
template <int Way> float Shock::advance(Work &w, int a, int b, int c, float dt)
{
    Tile &own = *tile(a, b, c);
    int prevPos[] = {a, b, c}, nextPos[] = {a, b, c};
    prevPos[Way] -= 1;
    nextPos[Way] += 1;
    const Tile *prevTile = prevPos[Way] >= 0 ? tile(prevPos[0], prevPos[1], prevPos[2]) : nullptr;
    const Tile *nextTile = nextPos[Way] < m_tiles[Way] ? tile(nextPos[0], nextPos[1], nextPos[2]) : nullptr;
    const bool canSkipStill = m_tileStillSound2[static_cast<size_t>(c)] * m_hottest <= 1.F;
    // If this tile and both sweep-adjacent tiles are identically at rest, the sweep leaves all cells at zero.
    if (!own.touched[m_now] && !(prevTile && prevTile->touched[m_now]) && !(nextTile && nextTile->touched[m_now]) && canSkipStill)
    {
        if (own.touched[1 - m_now])
        {
            std::memset(own.q[1 - m_now], 0, sizeof own.q[1 - m_now]);
            own.touched[1 - m_now] = false;
        }
        return m_tileStillSound[static_cast<size_t>(c)];
    }

    // The speed along the sweep comes first, so that the same lines serve all three axes.
    constexpr int order[] = {kDensity, kAlong + Way, Way == 0 ? kAcross : kAlong, Way == 2 ? kAcross : kUp, kEnergy};
    const int layer = c * kTile;
    const int now = m_now, nxt = 1 - m_now;

    // Gather ghost slices and interior slices in the tile's natural memory order.
    const auto gatherSlice = [&](int s) {
        const Tile *from = &own;
        int at = s - kGhosts;
        float flip = 1.F;
        if (at < 0 || at >= kTile)
        {
            const int side = at < 0 ? -1 : 1;
            const int coord = (Way == 0 ? a : Way == 1 ? b : c) + side;
            if (coord >= 0 && coord < m_tiles[Way])
            {
                from = side < 0 ? prevTile : nextTile;
                at -= side * kTile;
            }
            else if (side < 0 && Way > 0) // the mirror, or the ground
            {
                at = -1 - at;
                flip = -1.F;
            }
            else // the open sides let everything out
                at = std::clamp(at, 0, kTile - 1);
        }
        for (int v = 0; v < kQuantities; ++v)
        {
            float *__restrict to = w.q[v][s];
            if (!from || !from->touched[now])
            {
                std::fill_n(to, kLanes, 0.F);
                continue;
            }
            const auto &q = from->q[now][order[v]];
            const bool negate = v == 1 && flip < 0.F;
            if constexpr (Way == 2)
            {
                const float *__restrict src = &q[at][0][0];
                if (!negate)
                    std::memcpy(to, src, kLanes * sizeof(float));
                else
                {
                    SHOCK_VECTOR_LOOP
                    for (int l = 0; l < kLanes; ++l)
                        to[l] = -src[l];
                }
            }
            else if constexpr (Way == 1)
            {
                if (!negate)
                {
                    for (int n = 0; n < kTile; ++n)
                        std::memcpy(to + n * kTile, &q[n][at][0], kTile * sizeof(float));
                }
                else
                {
                    for (int n = 0; n < kTile; ++n)
                    {
                        const float *__restrict src = &q[n][at][0];
                        float *__restrict dst = to + n * kTile;
                        SHOCK_VECTOR_LOOP
                        for (int m = 0; m < kTile; ++m)
                            dst[m] = -src[m];
                    }
                }
            }
            else
            {
                const float sign = negate ? -1.F : 1.F;
                for (int n = 0; n < kTile; ++n)
                    for (int m = 0; m < kTile; ++m)
                        to[n * kTile + m] = sign * q[n][m][at];
            }
        }
    };

    // Gather the four ghost slices first; if own is untouched and all four ghost slices are identically zero, skip the tile.
    gatherSlice(0);
    gatherSlice(1);
    gatherSlice(kGhosts + kTile);
    gatherSlice(kGhosts + kTile + 1);
    if (!own.touched[now] && canSkipStill)
    {
        std::uint32_t anyNonZero = 0;
        for (int v = 0; v < kQuantities && !anyNonZero; ++v)
            for (const int s : {0, 1, kGhosts + kTile, kGhosts + kTile + 1})
            {
                const float *__restrict src = w.q[v][s];
                for (int l = 0; l < kLanes; ++l)
                    anyNonZero |= std::bit_cast<std::uint32_t>(src[l]) & 0x7fffffffU;
            }
        if (!anyNonZero)
        {
            if (own.touched[nxt])
            {
                std::memset(own.q[nxt], 0, sizeof own.q[nxt]);
                own.touched[nxt] = false;
            }
            return m_tileStillSound[static_cast<size_t>(c)];
        }
    }

    if (!own.touched[now])
    {
        for (int v = 0; v < kQuantities; ++v)
            std::memset(w.q[v][kGhosts], 0, kTile * kLanes * sizeof(float));
    }
    else if constexpr (Way == 0)
    {
        // Sequential read over own.q[n][m][0..15] instead of stride-16 gather per slice.
        for (int v = 0; v < kQuantities; ++v)
        {
            const auto &q = own.q[now][order[v]];
            for (int n = 0; n < kTile; ++n)
                for (int m = 0; m < kTile; ++m)
                {
                    const int l = n * kTile + m;
                    const float *__restrict src = q[n][m];
                    for (int at = 0; at < kTile; ++at)
                        w.q[v][kGhosts + at][l] = src[at];
                }
        }
    }
    else
    {
        for (int s = kGhosts; s < kGhosts + kTile; ++s)
            gatherSlice(s);
    }

    if constexpr (Way != 2)
    {
        for (int v = 0; v < kQuantities; ++v)
            std::memcpy(w.before[v], w.q[v][kGhosts], sizeof w.before[v]);
        for (int n = 0; n < kTile; ++n)
        {
            const size_t k = static_cast<size_t>(layer + n);
            const float pa = m_pressure[k], kg = m_density[k];
            std::fill_n(w.layerPa + n * kTile, kTile, pa);
            std::fill_n(w.layerKg + n * kTile, kTile, kg);
            std::fill_n(w.layerInvPa + n * kTile, kTile, 1.F / pa);
            std::fill_n(w.layerInvKg + n * kTile, kTile, 1.F / kg);
        }
    }

    const auto sliceLayer = [&](int s) -> size_t {
        int k = layer + s - kGhosts;
        return static_cast<size_t>(std::min(k < 0 ? -1 - k : k, layers() - 1));
    };

    // From density, momentum and energy to density, velocity and pressure. Density and pressure stay differences.
    for (int s = 0; s < kLong; ++s)
    {
        float *__restrict r = w.q[0][s], *__restrict u = w.q[1][s], *__restrict v = w.q[2][s], *__restrict x = w.q[3][s], *__restrict e = w.q[4][s];
        if constexpr (Way == 2)
        {
            const size_t k = sliceLayer(s);
            const float sPa = m_pressure[k], sKg = m_density[k], minKg = kThinnest * sKg, minOver = -0.99F * sPa;
            SHOCK_VECTOR_LOOP
            for (int l = 0; l < kLanes; ++l)
            {
                const float density = std::max(r[l] + sKg, minKg), per = 1.F / density;
                const float ul = u[l] * per, vl = v[l] * per, xl = x[l] * per;
                u[l] = ul, v[l] = vl, x[l] = xl;
                const float moving = 0.5F * density * (ul * ul + vl * vl + xl * xl);
                e[l] = std::max((kGas - 1.F) * (e[l] - moving), minOver);
                r[l] = density - sKg;
            }
        }
        else
        {
            const float *__restrict stillPa = w.layerPa, *__restrict stillKg = w.layerKg;
            SHOCK_VECTOR_LOOP
            for (int l = 0; l < kLanes; ++l)
            {
                const float sKg = stillKg[l], density = std::max(r[l] + sKg, kThinnest * sKg), per = 1.F / density;
                const float ul = u[l] * per, vl = v[l] * per, xl = x[l] * per;
                u[l] = ul, v[l] = vl, x[l] = xl;
                const float moving = 0.5F * density * (ul * ul + vl * vl + xl * xl);
                e[l] = std::max((kGas - 1.F) * (e[l] - moving), -0.99F * stillPa[l]);
                r[l] = density - sKg;
            }
        }
    }

    // Stream slice-by-slice: slopes + half-step -> HLLC flux -> conservative cell update (25 KB hot in L1D).
    const float cell = static_cast<float>(m_cellM), ratio = dt / cell, half = 0.5F * ratio;
    const float weight = Way == 2 ? m_gravity : 0.F, weightCell = weight * cell, halfDtWeight = 0.5F * dt * weight;

    const auto reconstruct = [&]<bool NeedLow, bool NeedHigh>(int s, float (*__restrict lowOut)[kLanes], float (*__restrict highOut)[kLanes]) {
        const float *__restrict rM = w.q[0][s - 1], *__restrict rC = w.q[0][s], *__restrict rP = w.q[0][s + 1];
        const float *__restrict uM = w.q[1][s - 1], *__restrict uC = w.q[1][s], *__restrict uP = w.q[1][s + 1];
        const float *__restrict vM = w.q[2][s - 1], *__restrict vC = w.q[2][s], *__restrict vP = w.q[2][s + 1];
        const float *__restrict xM = w.q[3][s - 1], *__restrict xC = w.q[3][s], *__restrict xP = w.q[3][s + 1];
        const float *__restrict pM = w.q[4][s - 1], *__restrict pC = w.q[4][s], *__restrict pP = w.q[4][s + 1];
        if constexpr (Way == 2)
        {
            const size_t k = sliceLayer(s);
            const float sPa = m_pressure[k], sKg = m_density[k];
            const float fallPa = -weightCell * sKg, fallKg = fallPa * sKg / sPa;
            SHOCK_VECTOR_LOOP
            for (int l = 0; l < kLanes; ++l)
            {
                const float rl = rC[l], ul = uC[l], vl = vC[l], xl = xC[l], pl = pC[l];
                const float d0 = slope(rl - rM[l], rP[l] - rl);
                const float d1 = slope(ul - uM[l], uP[l] - ul);
                const float d2 = slope(vl - vM[l], vP[l] - vl);
                const float d3 = slope(xl - xM[l], xP[l] - xl);
                const float d4 = slope(pl - pM[l], pP[l] - pl);
                const float rho = rl + sKg;
                const float t0 = rl - half * (ul * (d0 + fallKg) + rho * d1);
                const float t1 = ul - half * (ul * d1 + (d4 + weightCell * rl) / rho);
                const float t2 = vl - half * ul * d2;
                const float t3 = xl - half * ul * d3;
                const float t4 = pl - half * (ul * (d4 + fallPa) + kGas * (pl + sPa) * d1);
                if constexpr (NeedLow)
                {
                    lowOut[0][l] = t0 - 0.5F * d0, lowOut[1][l] = t1 - 0.5F * d1, lowOut[2][l] = t2 - 0.5F * d2;
                    lowOut[3][l] = t3 - 0.5F * d3, lowOut[4][l] = t4 - 0.5F * d4;
                }
                if constexpr (NeedHigh)
                {
                    highOut[0][l] = t0 + 0.5F * d0, highOut[1][l] = t1 + 0.5F * d1, highOut[2][l] = t2 + 0.5F * d2;
                    highOut[3][l] = t3 + 0.5F * d3, highOut[4][l] = t4 + 0.5F * d4;
                }
            }
        }
        else
        {
            const float *__restrict stillPa = w.layerPa, *__restrict stillKg = w.layerKg;
            SHOCK_VECTOR_LOOP
            for (int l = 0; l < kLanes; ++l)
            {
                const float rl = rC[l], ul = uC[l], vl = vC[l], xl = xC[l], pl = pC[l];
                const float d0 = slope(rl - rM[l], rP[l] - rl);
                const float d1 = slope(ul - uM[l], uP[l] - ul);
                const float d2 = slope(vl - vM[l], vP[l] - vl);
                const float d3 = slope(xl - xM[l], xP[l] - xl);
                const float d4 = slope(pl - pM[l], pP[l] - pl);
                const float rho = rl + stillKg[l];
                const float t0 = rl - half * (ul * d0 + rho * d1);
                const float t1 = ul - half * (ul * d1 + d4 / rho);
                const float t2 = vl - half * ul * d2;
                const float t3 = xl - half * ul * d3;
                const float t4 = pl - half * (ul * d4 + kGas * (pl + stillPa[l]) * d1);
                if constexpr (NeedLow)
                {
                    lowOut[0][l] = t0 - 0.5F * d0, lowOut[1][l] = t1 - 0.5F * d1, lowOut[2][l] = t2 - 0.5F * d2;
                    lowOut[3][l] = t3 - 0.5F * d3, lowOut[4][l] = t4 - 0.5F * d4;
                }
                if constexpr (NeedHigh)
                {
                    highOut[0][l] = t0 + 0.5F * d0, highOut[1][l] = t1 + 0.5F * d1, highOut[2][l] = t2 + 0.5F * d2;
                    highOut[3][l] = t3 + 0.5F * d3, highOut[4][l] = t4 + 0.5F * d4;
                }
            }
        }
    };

    reconstruct.template operator()<false, true>(1, w.low, w.high[0]);
    float fastest = 0.F, most = 0.F;
    for (int f = 0; f <= kTile; ++f)
    {
        const int highIn = f & 1, highNext = 1 - highIn;
        const int fluxOut = f & 1, fluxPrev = 1 - fluxOut;
        if (f < kTile)
            reconstruct.template operator()<true, true>(f + kGhosts, w.low, w.high[highNext]);
        else
            reconstruct.template operator()<true, false>(f + kGhosts, w.low, w.high[highNext]);

        // HLLC Riemann flux across face f.
        const float *__restrict h0 = w.high[highIn][0], *__restrict h1 = w.high[highIn][1], *__restrict h2 = w.high[highIn][2];
        const float *__restrict h3 = w.high[highIn][3], *__restrict h4 = w.high[highIn][4];
        const float *__restrict l0 = w.low[0], *__restrict l1 = w.low[1], *__restrict l2 = w.low[2], *__restrict l3 = w.low[3], *__restrict l4 = w.low[4];
        float *__restrict fl0 = w.flux[fluxOut][0], *__restrict fl1 = w.flux[fluxOut][1], *__restrict fl2 = w.flux[fluxOut][2];
        float *__restrict fl3 = w.flux[fluxOut][3], *__restrict fl4 = w.flux[fluxOut][4];
        const float facePa = Way == 2 ? m_pressureBetween[static_cast<size_t>(layer + f)] : 0.F;
        const float faceKg = Way == 2 ? m_densityBetween[static_cast<size_t>(layer + f)] : 0.F;
        const float *__restrict stillPa = w.layerPa, *__restrict stillKg = w.layerKg;
        SHOCK_VECTOR_LOOP
        for (int l = 0; l < kLanes; ++l)
        {
            const float sPa = Way == 2 ? facePa : stillPa[l];
            const float sKg = Way == 2 ? faceKg : stillKg[l];
            const float minKg = kThinnest * sKg, minOver = -0.99F * sPa;
            const float rL = std::max(h0[l] + sKg, minKg), rR = std::max(l0[l] + sKg, minKg);
            const float uL = h1[l], vL = h2[l], xL = h3[l], uR = l1[l], vR = l2[l], xR = l3[l];
            const float overL = std::max(h4[l], minOver), overR = std::max(l4[l], minOver);
            const float pL = overL + sPa, pR = overR + sPa;
            const float soundL = kGas * pL / rL, soundR = kGas * pR / rR; // squared
            const float rootL = std::sqrt(rL), rootR = std::sqrt(rR), share = 1.F / (rootL + rootR);
            const float mean = (rootL * uL + rootR * uR) * share;
            const float du = uR - uL;
            const float spreading = std::sqrt((rootL * soundL + rootR * soundR) * share + 0.5F * rootL * rootR * share * share * du * du);
            const float first = std::min(uL - std::sqrt(soundL), mean - spreading), last = std::max(uR + std::sqrt(soundR), mean + spreading);
            const float massL = rL * (first - uL), massR = rR * (last - uR);
            const float contact = (overR - overL + uL * massL - uR * massR) / (massL - massR); // Eq. 10.37
            const bool left = contact >= 0.F;
            const float r = left ? rL : rR, u = left ? uL : uR, v = left ? vL : vR, x = left ? xL : xR;
            const float over = left ? overL : overR, p = left ? pL : pR, edge = left ? first : last;
            const float energy = p * kInvGm1 + 0.5F * r * (u * u + v * v + x * x);
            const bool carried = left ? first >= 0.F : last <= 0.F;
            const float rEdgeU = r * (edge - u), invEC = 1.F / (edge - contact);
            const float star = rEdgeU * invEC, jump = carried ? 0.F : edge;
            // Cancel r and rEdgeU algebraically from star * (energy/r + (contact-u)*(contact + p/rEdgeU)).
            const float energyStar = ((edge - u) * energy + (contact - u) * (p + rEdgeU * contact)) * invEC;
            const float mass = r * u + jump * (star - r);
            fl0[l] = mass;
            fl1[l] = r * u * u + over + jump * (star * contact - r * u);
            fl2[l] = mass * v;
            fl3[l] = mass * x;
            fl4[l] = u * (energy + p) + jump * (energyStar - energy);
        }

        if (f == 0)
            continue;
        const int cellIdx = f - 1;
        const float *__restrict fp0 = w.flux[fluxPrev][0], *__restrict fp1 = w.flux[fluxPrev][1], *__restrict fp2 = w.flux[fluxPrev][2];
        const float *__restrict fp3 = w.flux[fluxPrev][3], *__restrict fp4 = w.flux[fluxPrev][4];
        const float *__restrict b0 = Way == 2 ? &own.q[now][order[0]][cellIdx][0][0] : w.before[0][cellIdx];
        const float *__restrict b1 = Way == 2 ? &own.q[now][order[1]][cellIdx][0][0] : w.before[1][cellIdx];
        const float *__restrict b2 = Way == 2 ? &own.q[now][order[2]][cellIdx][0][0] : w.before[2][cellIdx];
        const float *__restrict b3 = Way == 2 ? &own.q[now][order[3]][cellIdx][0][0] : w.before[3][cellIdx];
        const float *__restrict b4 = Way == 2 ? &own.q[now][order[4]][cellIdx][0][0] : w.before[4][cellIdx];
        alignas(64) float outBuf[kQuantities][kLanes];
        float *__restrict o0 = Way == 2 ? &own.q[nxt][order[0]][cellIdx][0][0] : outBuf[0];
        float *__restrict o1 = Way == 2 ? &own.q[nxt][order[1]][cellIdx][0][0] : outBuf[1];
        float *__restrict o2 = Way == 2 ? &own.q[nxt][order[2]][cellIdx][0][0] : outBuf[2];
        float *__restrict o3 = Way == 2 ? &own.q[nxt][order[3]][cellIdx][0][0] : outBuf[3];
        float *__restrict o4 = Way == 2 ? &own.q[nxt][order[4]][cellIdx][0][0] : outBuf[4];
        alignas(64) float signal[kLanes], changed[kLanes];
        const float cellPa = Way == 2 ? m_pressure[static_cast<size_t>(layer + cellIdx)] : 0.F;
        const float cellKg = Way == 2 ? m_density[static_cast<size_t>(layer + cellIdx)] : 0.F;
        const float invCellPa = Way == 2 ? 1.F / cellPa : 0.F;
        const float invCellKg = Way == 2 ? 1.F / cellKg : 0.F;
        const float *__restrict invStillPa = w.layerInvPa, *__restrict invStillKg = w.layerInvKg;
        SHOCK_VECTOR_LOOP
        for (int l = 0; l < kLanes; ++l)
        {
            const float sPa = Way == 2 ? cellPa : stillPa[l];
            const float sKg = Way == 2 ? cellKg : stillKg[l];
            const float invPa = Way == 2 ? invCellPa : invStillPa[l];
            const float invKg = Way == 2 ? invCellKg : invStillKg[l];
            float q0 = b0[l] - ratio * (fl0[l] - fp0[l]);
            float q1 = b1[l] - ratio * (fl1[l] - fp1[l]);
            const float q2 = b2[l] - ratio * (fl2[l] - fp2[l]);
            const float q3 = b3[l] - ratio * (fl3[l] - fp3[l]);
            float q4 = b4[l] - ratio * (fl4[l] - fp4[l]);
            if constexpr (Way == 2)
            {
                q1 -= halfDtWeight * (b0[l] + q0);
                q4 -= halfDtWeight * (fp0[l] + fl0[l]);
            }
            const float thin = std::max(q0 + sKg, kThinnest * sKg);
            const float p2 = q1 * q1 + q2 * q2 + q3 * q3;
            const float moving = 0.5F * p2 / thin;
            const float over = std::max((kGas - 1.F) * (q4 - moving), -kEmptiest * sPa), pressure = over + sPa;
            const float density = std::max(thin, kGas * pressure * m_hottest);
            const float invD = 1.F / density;
            const float kinetic = 0.5F * p2 * invD;
            q0 = density - sKg;
            o0[l] = q0;
            o1[l] = q1;
            o2[l] = q2;
            o3[l] = q3;
            o4[l] = over * kInvGm1 + kinetic;
            signal[l] = std::sqrt(kGas * pressure * invD) + std::sqrt(p2) * invD;
            changed[l] = std::max(std::abs(over) * invPa, std::abs(q0) * invKg);
        }
        std::int32_t fastBits = std::bit_cast<std::int32_t>(fastest), mostBits = std::bit_cast<std::int32_t>(most);
        SHOCK_VECTOR_LOOP
        for (int l = 0; l < kLanes; ++l)
        {
            fastBits = std::max(fastBits, std::bit_cast<std::int32_t>(signal[l]));
            mostBits = std::max(mostBits, std::bit_cast<std::int32_t>(changed[l]));
        }
        fastest = std::bit_cast<float>(fastBits), most = std::bit_cast<float>(mostBits);
        if constexpr (Way == 0)
        {
            for (int v = 0; v < kQuantities; ++v)
                std::memcpy(w.before[v][cellIdx], outBuf[v], kLanes * sizeof(float));
        }
        else if constexpr (Way == 1)
        {
            for (int v = 0; v < kQuantities; ++v)
            {
                auto &q = own.q[nxt][order[v]];
                for (int n = 0; n < kTile; ++n)
                    std::memcpy(&q[n][cellIdx][0], outBuf[v] + n * kTile, kTile * sizeof(float));
            }
        }
    }

    if constexpr (Way == 0)
    {
        for (int v = 0; v < kQuantities; ++v)
        {
            auto &q = own.q[nxt][order[v]];
            for (int n = 0; n < kTile; ++n)
                for (int m = 0; m < kTile; ++m)
                {
                    const int l = n * kTile + m;
                    float *__restrict dst = q[n][m];
                    for (int f = 0; f < kTile; ++f)
                        dst[f] = w.before[v][f][l];
                }
        }
    }

    own.stirred = own.stirred || most > kStirred;
    own.touched[nxt] = true;
    return fastest;
}

Shock::Cell Shock::cell(int i, int j, int k) const
{
    const float stillKg = m_density[static_cast<size_t>(k)];
    const Tile *t = tile(i / kTile, j / kTile, k / kTile);
    if (!t || !t->touched[m_now])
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
    {
        const Tile &t = *m_air[static_cast<size_t>(at)];
        if (!t.touched[m_now])
            continue;
        for (const auto &layer : t.q[m_now][kEnergy])
            for (const auto &row : layer)
                for (const float e : row)
                    sum += e;
    }
    return 2 * sum * std::pow(m_cellM, 3);
}

std::size_t Shock::bytes() const
{
    return m_awake.size() * sizeof(Tile);
}
} // namespace impact
