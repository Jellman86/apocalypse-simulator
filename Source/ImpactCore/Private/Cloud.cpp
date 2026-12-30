// [GD]   Glasstone & Dolan (1977), The Effects of Nuclear Weapons, 3rd edition.
// [K12]  Kok, Parteli, Michaels & Bou Karam (2012), The physics of wind-blown sand and dust, Rep. Prog. Phys. 75, 106901.
// [G83]  Gutmacher, Higgins & Tewes (1983), Total Mass and Concentration of Particles in Dust Clouds, UCRL-14397 Rev. 2.
// [N85]  National Research Council (1985), The Effects on the Atmosphere of a Major Nuclear Exchange.
#include "ImpactCore/Cloud.h"

#include "ImpactCore/Nuclear.h"
#include "ImpactCore/Simulation.h"
#include "Parallel.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <numeric>
#include <thread>

#if defined(__clang__)
#pragma clang diagnostic ignored "-Wpass-failed"
#define CLOUD_VECTOR_LOOP _Pragma("clang loop vectorize(assume_safety)")
#elif defined(__GNUC__)
#define CLOUD_VECTOR_LOOP _Pragma("GCC ivdep")
#else
#define CLOUD_VECTOR_LOOP
#endif

namespace impact
{
namespace
{
constexpr double kHighestM = 1000e3; // the box of the simulation is not made larger once it is higher than this
constexpr float kGas = static_cast<float>(StillAir::kHeatRatio);
constexpr float kStep = 0.45F, kThinnest = 1e-5F, kColdest = 30.F, kCliff = 10.F; // share of a cell, share of still air, K, and between two cells
constexpr float kDry = 287.053F, kSteam = 461.5F, kHeat = 1004.7F; // J/kg/K: gas constants of air and steam, heat of air
constexpr float kLatent = 2.5e6F;                                   // J/kg, of water at 0 C
constexpr double kCloudPi = 3.14159265358979323846;

// Air that shoots up into empty space gets very cold, but no colder than this.
inline float leastPa(float densityKgM3) { return kDry * kColdest * densityKgM3; }

inline float slope(float before, float after)
{
    const float middle = 0.5F * (before + after), most = 2 * std::min(std::abs(before), std::abs(after));
    return before * after > 0 ? std::copysign(std::min(std::abs(middle), most), middle) : 0.F;
}

// Power of e to seven digits (Cephes), in a form the compiler can vectorise.
inline float expOf(float x)
{
    x = std::clamp(x, -80.F, 80.F);
    const float nf = std::floor(x * 1.44269504F + 0.5F);
    const std::int32_t n = static_cast<std::int32_t>(nf);
    const float r = x - nf * 0.693359375F + nf * 2.12194440e-4F;
    const float y = ((((1.9875691500e-4F * r + 1.3981999507e-3F) * r + 8.3334519073e-3F) * r + 4.1665795894e-2F) * r + 1.6666665459e-1F) * r + 5.0000001201e-1F;
    return (y * r * r + r + 1) * std::bit_cast<float>((n + 127) << 23);
}

// Most vapour that air can hold, as a share of its mass: Alduchov & Eskridge (1996), J. Appl. Meteorol. 35, 601, Eqs. 21
// and 23, over water above freezing and over ice from 23 degrees below it. There is next to none at 150 degrees below,
// and near 35 K they divide by nothing.
inline float mostVapour(float kelvin, float pascals)
{
    const float c = std::max(kelvin - 273.15F, -150.F), wet = 610.94F * expOf(17.625F * c / (c + 243.04F)), icy = 611.21F * expOf(22.587F * c / (c + 273.86F));
    const float share = std::clamp(1 + c / 23, 0.F, 1.F), push = std::min(icy + (wet - icy) * share, 0.5F * pascals);
    return kDry / kSteam * push / pascals;
}

void share(int threads, int blocks, const std::function<void(int)> &work)
{
    parallel(
        threads, blocks,
        [&](int from, int to) {
            for (int i = from; i < to; ++i)
                work(i);
        },
        1);
}
} // namespace

struct CloudFlow::Work
{
    alignas(64) float q[kQuantities][kLongest][kLanes];
    alignas(64) float before[kQuantities][kLongest][kLanes];
    alignas(64) float volume[kLongest][kLanes], half[kLongest][kLanes]; // of a kilogram, and the pressure half a step on
    alignas(64) float low[kQuantities][kLongest][kLanes], high[kQuantities][kLongest][kLanes];
    alignas(64) float flux[kQuantities][kLongest][kLanes];
};

CloudFlow::CloudFlow(double cellM, int columns, double damp, int threads)
    : m_air(StillAir::standard()), m_columns(std::clamp(columns / 32, 2, kMostLayers * 3 / 4 / 32) * 32),
      m_layers((m_columns * 4 / 3 + 31) / 32 * 32), m_cellM(cellM), m_damp(damp), m_gravity(static_cast<float>(m_air.gravity()))
{
    for (int v = 0; v < kQuantities; ++v)
    {
        m_now[v].assign(index(0, m_layers), 0.F);
        m_next[v] = m_now[v];
    }
    still();
    for (int k = 0; k < m_layers; ++k)
        std::fill_n(&at(kWater, 0, k), m_columns, m_vapour[static_cast<size_t>(k)] * m_density[static_cast<size_t>(k)]);
    m_threads = threads > 0 ? threads : std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 4, 1, 6); // more gain nothing
}

CloudFlow::~CloudFlow() = default;

void CloudFlow::still()
{
    m_pressure.clear(), m_density.clear(), m_vapour.clear(), m_pressureBetween.clear(), m_densityBetween.clear(), m_exner.clear(), m_invExner.clear();
    for (int k = 0; k <= m_layers; ++k)
    {
        m_pressureBetween.push_back(static_cast<float>(m_air.pressure(k * m_cellM)));
        m_densityBetween.push_back(static_cast<float>(m_air.density(k * m_cellM)));
    }
    for (size_t k = 0; k < static_cast<size_t>(m_layers); ++k)
    {
        const double below = m_pressureBetween[k], above = m_pressureBetween[k + 1];
        m_pressure.push_back(static_cast<float>(0.5 * (below + above)));
        m_density.push_back(static_cast<float>((below - above) / (m_air.gravity() * m_cellM)));
        // How it gets drier with height on average over the globe: Manabe & Wetherald (1967), J. Atmos. Sci. 24, 241, Eq. 2.
        const float damp = static_cast<float>(m_damp) * std::max(0.F, m_pressure[k] / m_pressureBetween[0] - 0.02F) / 0.98F;
        m_vapour.push_back(damp * mostVapour(m_pressure[k] / (kDry * m_density[k]), m_pressure[k]));
        m_exner.push_back(std::pow(m_pressureBetween[0] / m_pressure[k], 0.2857F));
        m_invExner.push_back(std::pow(m_pressure[k] / m_pressureBetween[0], 0.2857F));
    }
}

void CloudFlow::add(double heightM, double spreadM, double energyJ, double smokeKg, double dustKg, double least)
{
    const double wide = std::max(1.0, spreadM / m_cellM), z = heightM / m_cellM;
    const auto each = [&](const auto &what) {
        for (int k = 0; k < m_layers; ++k)
            for (int i = 0; i < m_columns; ++i)
                if (const double away = std::hypot(i + 0.5, k + 0.5 - z); away < 4 * wide)
                    what(i, k, std::exp(-away * away / (2 * wide * wide)));
    };
    double sum = 0;
    each([&](int i, int, double share) { sum += share * 2 * kCloudPi * (i + 0.5); });
    const double per = 1 / (sum * std::pow(m_cellM, 3));
    double inside = 0;
    each([&](int i, int, double share) { inside += share > least ? share * 2 * kCloudPi * (i + 0.5) : 0; });
    const double solid = 1 / (std::max(inside, 1e-30) * std::pow(m_cellM, 3));
    each([&](int i, int k, double share) {
        at(kEnergy, i, k) += static_cast<float>(energyJ * per * share);
        if (share > least)
            at(kSmoke, i, k) += static_cast<float>(smokeKg * solid * share), at(kDust, i, k) += static_cast<float>(dustKg * solid * share);
        const Cell c = cell(i, k);
        m_fastest = std::max(m_fastest, std::sqrt(kGas * kDry * c.kelvin) + std::hypot(c.outwards, c.up));
    });
}

void CloudFlow::settle(double soundMps)
{
    if (m_hottest <= 0)
    {
        // To begin with, the eddies move as fast as the air does and are a tenth of the cloud's width in size. Our own choice. None is faster
        // than sound, or a plume that shoots into space would get as much energy again from nowhere.
        float most = 0;
        double wide = 0, sum = 0;
        for (const float smoke : m_now[kSmoke])
            most = std::max(most, smoke);
        for (int k = 0; k < m_layers; ++k)
            for (int i = 0; i < m_columns; ++i)
                wide += at(kSmoke, i, k) * std::pow(i + 0.5, 2), sum += at(kSmoke, i, k) * (i + 0.5);
        const float size = static_cast<float>(0.1 * 2 * 1.5 * wide / std::max(sum, 1e-30) * m_cellM);
        for (int k = 0; k < m_layers; ++k)
            for (int i = 0; i < m_columns; ++i)
                if (at(kSmoke, i, k) > 0.01F * most)
                {
                    const Cell c = cell(i, k);
                    const float energy = 0.5F * std::min(c.outwards * c.outwards + c.up * c.up, kGas * kDry * c.kelvin);
                    at(kEddies, i, k) = c.densityKgM3 * energy, at(kEddyLoss, i, k) = c.densityKgM3 * 0.164F * std::pow(energy, 1.5F) / size;
                }
    }
    m_hottest = static_cast<float>(1 / (soundMps * soundMps));
}

double CloudFlow::step(double longest)
{
    if (m_steps % 8 == 0 && crowded())
        widen();
    const float dt = std::min(static_cast<float>(longest), kStep * static_cast<float>(m_cellM) / std::max(m_fastest, 350.F));
    m_fastest = 0;
    sweep(m_steps % 2 != 0, dt);
    sweep(m_steps % 2 == 0, dt);
    ground(dt);
    if (m_hottest > 0)
        stir(dt, m_damp > 0);
    else if (m_damp > 0)
        condense();
    ++m_steps;
    m_seconds += dt;
    return dt;
}

void CloudFlow::sweep(bool up, float dt)
{
    const int blocks = (up ? m_columns : m_layers) / kLanes;
    float fastest[kMostLayers / kLanes] = {};
    share(m_threads, blocks, [&](int block) {
        static thread_local Work work;
        fastest[block] = advance(work, block, up, dt);
    });
    for (int v = 0; v < kQuantities; ++v)
        std::swap(m_now[v], m_next[v]);
    for (int b = 0; b < blocks; ++b)
        m_fastest = std::max(m_fastest, fastest[b]);
}

// Sixteen columns or layers side by side. As in Shock.cpp, with two differences: outwards there is ever more room, and
// what only goes along with the flow is carried by the mass that passes between cells.
float CloudFlow::advance(Work &w, int block, bool up, float dt) const
{
    const int length = up ? m_layers : m_columns, first = block * kLanes;
    const int order[kQuantities] = {kDensity, up ? kAcross : kAlong, up ? kAlong : kAcross, kEnergy, kSmoke, kDust, kWater, kDrops, kFiller, kEddies, kEddyLoss};
    const float cellM = static_cast<float>(m_cellM), ratio = dt / cellM, half = 0.5F * ratio, weight = up ? m_gravity : 0.F;

    if (up)
    {
        for (int s = 0; s < length + 2 * kGhosts; ++s)
        {
            int n = s - kGhosts;
            float flip = 1;
            if (n < 0) // the ground
                n = -1 - n, flip = -1;
            const bool outside = n >= length;
            n = std::min(n, length - 1);
            for (int v = 0; v < kQuantities; ++v)
            {
                const float *from = m_now[order[v]].data() + n * m_columns + first, sign = v == 1 ? flip : 1.F;
                float *to = w.q[v][s];
                for (int l = 0; l < kLanes; ++l)
                    to[l] = sign * from[l];
                if (outside && v != 1) // still air lies above
                    std::fill_n(to, kLanes, v == kWater ? m_vapour[static_cast<size_t>(n)] * m_density[static_cast<size_t>(n)] : 0.F);
                else if (outside) // and must not pour in, or it would never stop
                    for (int l = 0; l < kLanes; ++l)
                        to[l] = std::max(to[l], 0.F);
            }
            if (outside) // But a plume that is far denser than that air goes out as it is.
                for (int l = 0; l < kLanes; ++l)
                    if (const std::size_t at = static_cast<std::size_t>(n * m_columns + first + l); m_now[kDensity][at] > m_density[static_cast<size_t>(n)] && w.q[1][s][l] > 0)
                        for (int v = 0; v < kQuantities; ++v)
                            w.q[v][s][l] = m_now[order[v]][at];
        }
    }
    else
    {
        // Read each row sequentially into L1-resident transpose buffer.
        for (int v = 0; v < kQuantities; ++v)
        {
            const float *base = m_now[order[v]].data();
            const float flip = v == 1 ? -1.F : 1.F;
            for (int l = 0; l < kLanes; ++l)
            {
                const float *row = base + static_cast<size_t>(first + l) * static_cast<size_t>(m_columns);
                for (int s = 0; s < kGhosts; ++s)
                    w.q[v][s][l] = flip * row[kGhosts - 1 - s];
                for (int n = 0; n < length; ++n)
                    w.q[v][n + kGhosts][l] = row[n];
                for (int s = 0; s < kGhosts; ++s)
                    w.q[v][length + kGhosts + s][l] = row[length - 1];
            }
        }
    }
    const auto layerOf = [&](int s, int l) { const int k = up ? s - kGhosts : first + l; return static_cast<size_t>(std::clamp(k < 0 ? -1 - k : k, 0, m_layers - 1)); };
    alignas(64) float stillPa[kLanes], stillKg[kLanes], invStillPa[kLanes];
    if (!up)
        for (int l = 0; l < kLanes; ++l)
        {
            const size_t k = static_cast<size_t>(first + l);
            stillPa[l] = m_pressure[k], stillKg[l] = m_density[k], invStillPa[l] = 1.F / stillPa[l];
        }
    const auto rest = [&](int s) {
        if (!up)
            return;
        const size_t k = layerOf(s, 0);
        const float pa = m_pressure[k], kg = m_density[k];
        for (int l = 0; l < kLanes; ++l)
            stillPa[l] = pa, stillKg[l] = kg;
    };

    for (int s = 0; s < length + 2 * kGhosts; ++s)
    {
        rest(s);
        for (int v = 0; v < kQuantities; ++v)
            std::memcpy(w.before[v][s], w.q[v][s], sizeof w.before[v][s]);
        float *r = w.q[0][s], *u = w.q[1][s], *v = w.q[2][s], *e = w.q[3][s];
        for (int l = 0; l < kLanes; ++l)
        {
            const float density = std::max(r[l] + stillKg[l], kThinnest * stillKg[l]), per = 1 / density;
            u[l] *= per, v[l] *= per;
            e[l] = std::max((kGas - 1) * (e[l] - 0.5F * density * (u[l] * u[l] + v[l] * v[l])), leastPa(density) - stillPa[l]);
            w.volume[s][l] = per;
            r[l] = density - stillKg[l];
        }
        for (int m = kMarks; m < kQuantities; ++m)
            for (int l = 0; l < kLanes; ++l)
                w.q[m][s][l] *= w.volume[s][l];
    }

    for (int s = 1; s < length + 2 * kGhosts - 1; ++s)
    {
        rest(s);
        alignas(64) float d[kQuantities][kLanes];
        for (int v = 0; v < kQuantities; ++v)
            for (int l = 0; l < kLanes; ++l)
                d[v][l] = slope(w.q[v][s][l] - w.q[v][s - 1][l], w.q[v][s + 1][l] - w.q[v][s][l]);
        // Where the pressure changes tenfold from one cell to the next, straight lines through them would make pressure from nothing.
        if (up)
        {
            const float invPrev = 1.F / m_pressure[layerOf(s - 1, 0)], invHere = 1.F / stillPa[0], invNext = 1.F / m_pressure[layerOf(s + 1, 0)];
            for (int l = 0; l < kLanes; ++l)
            {
                const float before = 1 + w.q[3][s - 1][l] * invPrev, here = 1 + w.q[3][s][l] * invHere, after = 1 + w.q[3][s + 1][l] * invNext;
                if (std::max({before, here, after}) > kCliff * std::min({before, here, after}))
                    for (int v = 0; v < kQuantities; ++v)
                        d[v][l] = 0;
            }
        }
        else
        {
            for (int l = 0; l < kLanes; ++l)
            {
                const float inv = invStillPa[l];
                const float before = 1 + w.q[3][s - 1][l] * inv, here = 1 + w.q[3][s][l] * inv, after = 1 + w.q[3][s + 1][l] * inv;
                if (std::max({before, here, after}) > kCliff * std::min({before, here, after}))
                    for (int v = 0; v < kQuantities; ++v)
                        d[v][l] = 0;
            }
        }
        const float *r = w.q[0][s], *u = w.q[1][s], *p = w.q[3][s], *volume = w.volume[s];
        const float widening = up ? 0.F : 1 / (std::abs(static_cast<float>(s - kGhosts) + 0.5F)) * (s < kGhosts ? -1.F : 1.F); // cell over radius
        for (int l = 0; l < kLanes; ++l)
        {
            const float fallPa = -weight * stillKg[l] * cellM, fallKg = fallPa * stillKg[l] / stillPa[l];
            const float grows = d[1][l] + u[l] * widening;
            const float then0 = r[l] - half * (u[l] * (d[0][l] + fallKg) + (r[l] + stillKg[l]) * grows);
            const float then1 = u[l] - half * (u[l] * d[1][l] + volume[l] * (d[3][l] + weight * cellM * r[l]));
            const float then3 = p[l] - half * (u[l] * (d[3][l] + fallPa) + kGas * (p[l] + stillPa[l]) * grows);
            w.low[0][s][l] = then0 - 0.5F * d[0][l], w.high[0][s][l] = then0 + 0.5F * d[0][l];
            w.low[1][s][l] = then1 - 0.5F * d[1][l], w.high[1][s][l] = then1 + 0.5F * d[1][l];
            w.low[3][s][l] = then3 - 0.5F * d[3][l], w.high[3][s][l] = then3 + 0.5F * d[3][l];
            w.half[s][l] = then3;
        }
        // What is left of the air in a very hot place, or far out in a plume, is so little beside the still air there that the small
        // change of the still air within a cell would drown it. There lines are drawn through all of the air, not through its difference.
        if (up)
        {
            const float sKg = stillKg[0], sPa = stillPa[0];
            for (int l = 0; l < kLanes; ++l)
            {
                const float all = r[l] + sKg, whole = p[l] + sPa;
                if (all > 0.5F * sKg && all < 2 * sKg && whole > 0.5F * sPa && whole < 2 * sPa)
                    continue;
                const auto kilograms = [&](int at) { return w.q[0][at][l] + m_density[layerOf(at, l)]; };
                const auto pascals = [&](int at) { return w.q[3][at][l] + m_pressure[layerOf(at, l)]; };
                float d0 = slope(all - kilograms(s - 1), kilograms(s + 1) - all), d3 = slope(whole - pascals(s - 1), pascals(s + 1) - whole);
                if (d[1][l] == 0 && d[0][l] == 0 && d[3][l] == 0) // beside a cliff
                    d0 = d3 = 0;
                const float grows = d[1][l];
                const float then0 = all - half * (u[l] * d0 + all * grows);
                const float then1 = u[l] - half * (u[l] * d[1][l] + volume[l] * (d3 + weight * cellM * all));
                const float then3 = whole - half * (u[l] * d3 + kGas * whole * grows);
                const int k = std::clamp(s - kGhosts, 0, m_layers - 1);
                const float kgBelow = m_densityBetween[static_cast<size_t>(k)], kgAbove = m_densityBetween[static_cast<size_t>(k) + 1], paBelow = m_pressureBetween[static_cast<size_t>(k)], paAbove = m_pressureBetween[static_cast<size_t>(k) + 1];
                w.low[0][s][l] = then0 - 0.5F * d0 - kgBelow, w.high[0][s][l] = then0 + 0.5F * d0 - kgAbove;
                w.low[1][s][l] = then1 - 0.5F * d[1][l], w.high[1][s][l] = then1 + 0.5F * d[1][l];
                w.low[3][s][l] = then3 - 0.5F * d3 - paBelow, w.high[3][s][l] = then3 + 0.5F * d3 - paAbove;
                w.half[s][l] = then3 - sPa;
            }
        }
        for (int v = 2; v < kQuantities; v += v == 2 ? 2 : 1)
            for (int l = 0; l < kLanes; ++l)
            {
                const float then = w.q[v][s][l] - half * u[l] * d[v][l];
                w.low[v][s][l] = then - 0.5F * d[v][l], w.high[v][s][l] = then + 0.5F * d[v][l];
            }
    }

    for (int f = 0; f <= length; ++f)
    {
        const int s = f + kGhosts - 1;
        if (up)
        {
            const float pa = m_pressureBetween[static_cast<size_t>(f)], kg = m_densityBetween[static_cast<size_t>(f)];
            for (int l = 0; l < kLanes; ++l)
                stillPa[l] = pa, stillKg[l] = kg;
        }
        alignas(64) float massFlux[kLanes];
        for (int l = 0; l < kLanes; ++l)
        {
            const float rL = std::max(w.high[0][s][l] + stillKg[l], kThinnest * stillKg[l]), rR = std::max(w.low[0][s + 1][l] + stillKg[l], kThinnest * stillKg[l]);
            const float uL = w.high[1][s][l], vL = w.high[2][s][l], uR = w.low[1][s + 1][l], vR = w.low[2][s + 1][l];
            const float overL = std::max(w.high[3][s][l], leastPa(rL) - stillPa[l]), overR = std::max(w.low[3][s + 1][l], leastPa(rR) - stillPa[l]);
            const float pL = overL + stillPa[l], pR = overR + stillPa[l];
            const float soundL = kGas * pL / rL, soundR = kGas * pR / rR;
            const float rootL = std::sqrt(rL), rootR = std::sqrt(rR), share = 1 / (rootL + rootR);
            const float mean = (rootL * uL + rootR * uR) * share;
            const float spreading = std::sqrt((rootL * soundL + rootR * soundR) * share + 0.5F * rootL * rootR * share * share * (uR - uL) * (uR - uL));
            const float start = std::min(uL - std::sqrt(soundL), mean - spreading), last = std::max(uR + std::sqrt(soundR), mean + spreading);
            const float massL = rL * (start - uL), massR = rR * (last - uR);
            const float contact = std::clamp((overR - overL + uL * massL - uR * massR) / (massL - massR), start, last);
            const bool left = contact >= 0;
            const float r = left ? rL : rR, u = left ? uL : uR, v = left ? vL : vR;
            const float over = left ? overL : overR, p = left ? pL : pR, edge = left ? start : last;
            const float energy = p * (1.F / (kGas - 1)) + 0.5F * r * (u * u + v * v);
            const bool carried = left ? start >= 0 : last <= 0;
            // The edge and the middle of a wave can fall together where hardly any air is left. No shock squeezes air more than sixfold.
            const float du = edge - u;
            const float star = std::min(r * du / (edge - contact), 10 * r), jump = carried ? 0.F : edge;
            const float energyStar = star * (energy / r + (contact - u) * (contact + p / (r * du)));
            const float mass = r * u + jump * (star - r);
            massFlux[l] = mass;
            w.flux[0][f][l] = mass;
            w.flux[1][f][l] = r * u * u + over + jump * (star * contact - r * u);
            w.flux[2][f][l] = mass * v;
            w.flux[3][f][l] = u * (energy + p) + jump * (energyStar - energy);
        }
        for (int m = kMarks; m < kQuantities; ++m)
        {
            const float *hi = w.high[m][s], *lo = w.low[m][s + 1];
            float *dst = w.flux[m][f];
            CLOUD_VECTOR_LOOP
            for (int l = 0; l < kLanes; ++l)
                dst[l] = massFlux[l] * (massFlux[l] >= 0 ? hi[l] : lo[l]);
        }
    }

    // Waves grow as the air gets thinner, and would come back from the top. So the highest eighth, which the cloud never
    // reaches because of widen(), slows the air down more and more: Klemp & Lilly (1978), J. Atmos. Sci. 35, 78. Sound
    // that crosses it loses most of its strength.
    const int calm = up ? length - length / 8 : length;

    float fastest = 0;
    for (int f = 0; f < length; ++f)
    {
        const int s = f + kGhosts;
        rest(s);
        float slower = 1.F;
        if (f >= calm)
        {
            const float deep = std::sin(1.5708F * static_cast<float>(f - calm + 1) / static_cast<float>(length / 8));
            slower = std::exp(-4 * 340 * dt / (cellM * static_cast<float>(length / 8)) * deep * deep);
        }
        // Room at either face of a ring, over the room in its middle.
        const float middle = static_cast<float>(f) + 0.5F, inner = up ? 1.F : static_cast<float>(f) / middle, outer = up ? 1.F : static_cast<float>(f + 1) / middle;
        alignas(64) float out[kQuantities][kLanes], signal[kLanes];
        for (int v = 0; v < kQuantities; ++v)
            for (int l = 0; l < kLanes; ++l)
                out[v][l] = w.before[v][s][l] - ratio * (outer * w.flux[v][f + 1][l] - inner * w.flux[v][f][l]);
        // The push of the air on either side of a wedge. Taken at the start of the step instead of half way, it would feed
        // waves along the axis until they are a storm.
        if (!up)
            for (int l = 0; l < kLanes; ++l)
                out[1][l] += ratio / middle * w.half[s][l];
        for (int l = 0; l < kLanes; ++l)
        {
            out[1][l] -= dt * weight * 0.5F * (w.before[0][s][l] + out[0][l]);
            out[3][l] -= dt * weight * 0.5F * (w.flux[0][f][l] + w.flux[0][f + 1][l]);
            const float thin = std::max(out[0][l] + stillKg[l], kThinnest * stillKg[l]);
            const float moving = 0.5F * (out[1][l] * out[1][l] + out[2][l] * out[2][l]) / thin;
            const float over = std::max((kGas - 1) * (out[3][l] - moving), leastPa(thin) - stillPa[l]), pressure = over + stillPa[l];
            // As much filler as it takes and no more. Hot air that has cooled gives it back. Still air never needs any, not even 300 km up.
            const float hottest = std::min(m_hottest, 0.5F * stillKg[l] / (kGas * stillPa[l]));
            const float real = std::max(thin - out[kFiller][l], kThinnest * stillKg[l]), density = std::max(real, kGas * pressure * hottest), kinetic = slower * slower * moving * thin / density;
            out[kFiller][l] = density - real;
            out[0][l] = density - stillKg[l], out[1][l] *= slower, out[2][l] *= slower;
            out[3][l] = over / (kGas - 1) + kinetic;
            signal[l] = std::sqrt(kGas * pressure / density) + std::sqrt(2 * kinetic / density);
        }
        for (int l = 0; l < kLanes; ++l)
            fastest = std::max(fastest, signal[l]);
        if (up)
            for (int v = 0; v < kQuantities; ++v)
                std::memcpy(m_next[order[v]].data() + f * m_columns + first, out[v], sizeof out[v]);
        else
            for (int v = 0; v < kQuantities; ++v)
                std::memcpy(w.q[v][f], out[v], sizeof out[v]);
    }
    if (!up)
        for (int v = 0; v < kQuantities; ++v)
        {
            float *base = m_next[order[v]].data();
            for (int l = 0; l < kLanes; ++l)
            {
                float *row = base + static_cast<size_t>(first + l) * static_cast<size_t>(m_columns);
                for (int f = 0; f < length; ++f)
                    row[f] = w.q[v][f][l];
            }
        }
    return fastest;
}

float dustLifted(float densityKgM3, float frictionMps)
{
    constexpr float needed = 0.2F, factor = 1e-5F / (1.225F * needed * (1 - needed * needed));
    return frictionMps > needed ? factor * densityKgM3 * needed * (frictionMps * frictionMps - needed * needed) : 0.F;
}

void CloudFlow::ground(float dt)
{
    // Friction speed from the wind in the lowest layer, by the law of the wall over open country, 3 cm rough.
    // The blast of a bomb is far beyond any storm that dust was ever measured in. Where the friction speed is ten times what the soil needs to start
    // blowing, the wind keeps the grains up and scours the ground as it blows (Owen 1964, J. Fluid Mech. 20, 225), and what they add to a boundary
    // layer follows from Mirels (1984), AIAA J. 22, 1582. Both as in Gaj & Small (1991), DNA-TR-90-71, eqs. 2, 4 and 6. The soil is bare dry silt loam
    // (Gillette 1988, J. Geophys. Res. 93, 12645, table 1). Wet ground, grass and streets give much less. Low explosions then lift 0.08 to 0.2 million
    // tonnes a megaton, and their clouds held about 0.1 (National Research Council 2005, Effects of Nuclear Earth-Penetrator and Other Weapons).
    // The dust ends 2 to 3 fireballs out, as at the tests in Nevada, and there is none below bombs that burst as high as that of Hiroshima.
    constexpr float loam = 1.08F;
    const float cellM = static_cast<float>(m_cellM), drag = 0.4F / std::log(std::max(2.F, 0.5F * cellM / 0.03F));
    for (int i = 0; i < m_columns; ++i)
    {
        const float density = at(kDensity, i, 0) + m_density[0], wind = std::abs(at(kAlong, i, 0)) / density, friction = drag * wind;
        if (m_dusty)
        {
            float lifted = dustLifted(density, friction);
            if (friction > 10 * loam)
                lifted = std::max(lifted, 3.92F * std::pow(friction / loam, 0.24F) * density * friction * drag);
            at(kDust, i, 0) += lifted * dt / cellM;
        }
    }
}

// The eddies that are too small for the cells, or that would need a third dimension, mix the cloud with the air around it.
// The usual k-epsilon model with its usual constants: Launder & Spalding (1974), Comput. Methods Appl. Mech. Eng. 3, 269.
// Turbulence grows with the turning of the flow and not with its squeezing, so that a shock makes none: Kato & Launder
// (1993), 9th Symp. Turbulent Shear Flows, 10-4. Layers with warmer air above calm it: Rodi (1987), J. Geophys. Res. 92, 5305.
void CloudFlow::stir(float dt, bool withCondense)
{
    constexpr float cMu = 0.09F, c1 = 1.44F, c2 = 1.92F, prandtl = 0.85F;
    const size_t cells = index(0, m_layers), across = static_cast<size_t>(m_columns);
    for (std::vector<float> *v : {&m_out, &m_up, &m_heat, &m_push, &m_real})
        v->resize(cells);
    for (int q = kMarks; q < kQuantities; ++q)
        m_share[q].resize(cells);
    const float cellM = static_cast<float>(m_cellM), per = 1 / cellM, stepScale = dt * per * per;
    const auto rows = [this](const auto &work) {
        share(m_threads, m_layers / 8, [&work](int block) {
            for (int k = 8 * block; k < 8 * (block + 1); ++k)
                work(k);
        });
    };
    rows([&](int k) {
        const float stillPa = m_pressure[static_cast<size_t>(k)], stillKg = m_density[static_cast<size_t>(k)], exner = m_exner[static_cast<size_t>(k)];
        const size_t row = index(0, k);
        const float *nowD = m_now[kDensity].data() + row, *nowX = m_now[kAlong].data() + row, *nowZ = m_now[kAcross].data() + row, *nowE = m_now[kEnergy].data() + row;
        float *real = m_real.data() + row, *out = m_out.data() + row, *up = m_up.data() + row, *heat = m_heat.data() + row;
        alignas(64) float inv[kMostLayers];
        const float heatFactor = exner / kDry;
        for (size_t c = 0; c < across; ++c)
        {
            const float density = std::max(nowD[c] + stillKg, kThinnest * stillKg), one = 1 / density;
            const float u = nowX[c] * one, w = nowZ[c] * one;
            const float pressure = std::max((kGas - 1) * (nowE[c] - 0.5F * density * (u * u + w * w)) + stillPa, leastPa(density));
            real[c] = density, inv[c] = one, out[c] = u, up[c] = w;
            heat[c] = pressure * one * heatFactor; // potential temperature, near enough: waves of pressure are left in
        }
        for (int q = kMarks; q < kQuantities; ++q)
        {
            const float *src = m_now[q].data() + row;
            float *dst = m_share[q].data() + row;
            for (size_t c = 0; c < across; ++c)
                dst[c] = src[c] * inv[c];
        }
    });
    rows([&](int k) {
        const size_t row = index(0, k);
        const size_t below = k > 0 ? across : 0, above = k < m_layers - 1 ? across : 0;
        const float tall = k > 0 && k < m_layers - 1 ? 0.5F * per : per, halfPer = 0.5F * per, stillKg = m_density[static_cast<size_t>(k)];
        const float *outHere = m_out.data() + row, *outBelow = outHere - below, *outAbove = outHere + above;
        const float *upHere = m_up.data() + row, *upBelow = upHere - below, *upAbove = upHere + above;
        const float *heatHere = m_heat.data() + row, *heatBelow = heatHere - below, *heatAbove = heatHere + above;
        const float *eddies = m_share[kEddies].data() + row, *eddyLoss = m_share[kEddyLoss].data() + row, *nowD = m_now[kDensity].data() + row;
        float *push = m_push.data() + row, *nowEd = m_now[kEddies].data() + row, *nowEl = m_now[kEddyLoss].data() + row;
        const auto cellEddy = [&](size_t c, size_t in, size_t out, float wide) {
            const float energy = std::max(eddies[c], 1e-6F), loss = std::max(eddyLoss[c], 1e-9F);
            const float du = (outAbove[c] - outBelow[c]) * tall, dw = (upHere[out] - upHere[in]) * wide;
            const float turning = std::abs(du - dw), shearing = std::abs(du + dw);
            const float squeeze = (outHere[out] - outHere[in]) * wide, stretch = (upAbove[c] - upBelow[c]) * tall;
            const float strain = std::sqrt(shearing * shearing + 2 * (squeeze * squeeze + stretch * stretch));
            // Eddies never outlast the flow that makes them: Durbin (1996), Int. J. Heat Fluid Flow 17, 89.
            const float lasts = std::min(energy / loss, 0.6F / (2.449F * cMu * std::max(strain, 1e-6F)));
            const float mixing = cMu * energy * lasts; // m2/s
            const float layered = m_gravity / heatHere[c] * (heatAbove[c] - heatBelow[c]) * tall;
            const float lift = -mixing / prandtl * layered, made = mixing * turning * strain;
            const float fade = 1 / lasts;
            const float nextEnergy = (energy + dt * (made + std::max(lift, 0.F))) / (1 + dt * (loss / energy + std::max(-lift, 0.F) / energy));
            const float nextLoss = (loss + dt * c1 * fade * (made + std::max(lift, 0.F))) / (1 + dt * c2 * fade);
            push[c] = mixing;
            const float density = nowD[c] + stillKg;
            nowEd[c] += density * (nextEnergy - energy), nowEl[c] += density * (nextLoss - loss);
        };
        cellEddy(0, 0, 1, per);
        for (size_t c = 1; c + 1 < across; ++c)
            cellEddy(c, c - 1, c + 1, halfPer);
        cellEddy(across - 1, across - 2, across - 1, per);
    });
    // No more than these explicit steps can take.
    const float most = 0.2F * cellM * cellM / dt;
    rows([&](int k) {
        const size_t row = index(0, k);
        const float exner = m_invExner[static_cast<size_t>(k)];
        const size_t below = k > 0 ? across : 0, above = k < m_layers - 1 ? across : 0;
        const float *pushHere = m_push.data() + row, *pushBelow = pushHere - below, *pushAbove = pushHere + above;
        const float *realHere = m_real.data() + row, *realBelow = realHere - below, *realAbove = realHere + above;
        alignas(64) float pOut[kMostLayers], pIn[kMostLayers], pAbove[kMostLayers], pBelow[kMostLayers];
        // Precompute the four face conductances once for every group of quantities sharing `easier`.
        const auto weights = [&](float easier) {
            const float halfEase = 0.5F * easier;
            pIn[0] = 0.F;
            pOut[0] = 2.F * std::min(halfEase * (pushHere[0] + pushHere[1]), most) * std::min(realHere[0], realHere[1]);
            pAbove[0] = std::min(halfEase * (pushHere[0] + pushAbove[0]), most) * std::min(realHere[0], realAbove[0]);
            pBelow[0] = std::min(halfEase * (pushHere[0] + pushBelow[0]), most) * std::min(realHere[0], realBelow[0]);
            for (size_t c = 1; c + 1 < across; ++c)
            {
                const float cf = static_cast<float>(c), invMid = 1.F / (cf + 0.5F);
                const float h = pushHere[c], r = realHere[c];
                pOut[c] = (cf + 1.F) * invMid * std::min(halfEase * (h + pushHere[c + 1]), most) * std::min(r, realHere[c + 1]);
                pIn[c] = cf * invMid * std::min(halfEase * (h + pushHere[c - 1]), most) * std::min(r, realHere[c - 1]);
                pAbove[c] = std::min(halfEase * (h + pushAbove[c]), most) * std::min(r, realAbove[c]);
                pBelow[c] = std::min(halfEase * (h + pushBelow[c]), most) * std::min(r, realBelow[c]);
            }
            const size_t last = across - 1;
            const float cf = static_cast<float>(last), invMid = 1.F / (cf + 0.5F);
            pOut[last] = 0.F;
            pIn[last] = cf * invMid * std::min(halfEase * (pushHere[last] + pushHere[last - 1]), most) * std::min(realHere[last], realHere[last - 1]);
            pAbove[last] = std::min(halfEase * (pushHere[last] + pushAbove[last]), most) * std::min(realHere[last], realAbove[last]);
            pBelow[last] = std::min(halfEase * (pushHere[last] + pushBelow[last]), most) * std::min(realHere[last], realBelow[last]);
        };
        const auto apply = [&](const std::vector<float> &ofVec, std::vector<float> &toVec, float worth) {
            const float *of = ofVec.data() + row, *ofAbove = of + above, *ofBelow = of - below;
            float *to = toVec.data() + row;
            const float scale = worth * stepScale;
            to[0] += scale * (pOut[0] * (of[1] - of[0]) + pAbove[0] * (ofAbove[0] - of[0]) - pBelow[0] * (of[0] - ofBelow[0]));
            for (size_t c = 1; c + 1 < across; ++c)
                to[c] += scale * (pOut[c] * (of[c + 1] - of[c]) - pIn[c] * (of[c] - of[c - 1]) + pAbove[c] * (ofAbove[c] - of[c]) - pBelow[c] * (of[c] - ofBelow[c]));
            const size_t last = across - 1;
            to[last] += scale * (-pIn[last] * (of[last] - of[last - 1]) + pAbove[last] * (ofAbove[last] - of[last]) - pBelow[last] * (of[last] - ofBelow[last]));
        };
        weights(1.F);
        apply(m_out, m_now[kAlong], 1.F);
        apply(m_up, m_now[kAcross], 1.F);
        apply(m_share[kEddies], m_now[kEddies], 1.F);
        weights(1.F / prandtl);
        apply(m_heat, m_now[kEnergy], kHeat * exner);
        for (int q : {kSmoke, kDust, kWater, kDrops, kFiller})
            apply(m_share[q], m_now[q], 1.F);
        weights(1.F / 1.3F);
        apply(m_share[kEddyLoss], m_now[kEddyLoss], 1.F);
        if (withCondense)
            condenseRow(k);
    });
}

void CloudFlow::condenseRow(int k)
{
    const float stillPa = m_pressure[static_cast<size_t>(k)], stillKg = m_density[static_cast<size_t>(k)];
    const float *filler = &at(kFiller, 0, k), *r = &at(kDensity, 0, k), *x = &at(kAlong, 0, k), *z = &at(kAcross, 0, k), *all = &at(kWater, 0, k);
    float *e = &at(kEnergy, 0, k), *drops = &at(kDrops, 0, k);
    CLOUD_VECTOR_LOOP
    for (int i = 0; i < m_columns; ++i)
    {
        const float density = r[i] + stillKg, pressure = std::max((kGas - 1) * (e[i] - 0.5F * (x[i] * x[i] + z[i] * z[i]) / density) + stillPa, leastPa(density));
        const float real = std::max(density - filler[i], kThinnest * stillKg), kelvin = pressure / (kDry * real), most = mostVapour(std::min(kelvin, 370.F), pressure);
        const float vapour = (all[i] - drops[i]) / real;
        const float change = (vapour - most) / (1 + kLatent * kLatent * most / (kHeat * kSteam * kelvin * kelvin));
        const float more = std::max(kelvin > 370 ? -drops[i] : change * real, -drops[i]);
        drops[i] += more;
        e[i] += kLatent * more;
    }
}

void CloudFlow::condense()
{
    share(m_threads, m_layers / 8, [this](int block) {
        for (int k = 8 * block; k < 8 * (block + 1); ++k)
            condenseRow(k);
    });
}

// The cloud, or the hot air that will be part of it, comes near the edge. What gets higher than kHighestM leaves through the edge and is lost.
bool CloudFlow::crowded() const
{
    if (m_cellM * m_layers > kHighestM)
        return false;
    // Waves that run ahead of it do not count, only air that came out of the fireball.
    float most = 0;
    for (const float smoke : m_now[kSmoke])
        most = std::max(most, smoke);
    // Above 50 km or so, where the air has less than a thousandth of the density at the ground, much less of it is a cloud too.
    const auto marked = [this, most](int i, int k) { return at(kSmoke, i, k) > 1e-3F * most * std::clamp(1e3F * m_density[static_cast<size_t>(k)], 1e-8F, 1.F); };
    for (int i = 0; i < m_columns; ++i)
        if (marked(i, m_layers * 7 / 8))
            return true;
    for (int k = 0; k < m_layers; ++k)
        if (marked(m_columns * 7 / 8, k))
            return true;
    return false;
}

void CloudFlow::widen()
{
    m_cellM *= 2;
    still();
    for (int v = 0; v < kQuantities; ++v)
    {
        for (int k = 0; k < m_layers; ++k)
            for (int i = 0; i < m_columns; ++i)
            {
                float &to = m_next[v][index(i, k)];
                if (k < m_layers / 2 && i < m_columns / 2)
                {
                    const float inner = (2 * static_cast<float>(i) + 0.5F) / (4 * static_cast<float>(i) + 2), outer = 1 - inner;
                    to = 0.5F * (inner * (at(v, 2 * i, 2 * k) + at(v, 2 * i, 2 * k + 1)) + outer * (at(v, 2 * i + 1, 2 * k) + at(v, 2 * i + 1, 2 * k + 1)));
                }
                else
                    to = v == kWater ? m_vapour[static_cast<size_t>(k)] * m_density[static_cast<size_t>(k)] : 0.F;
            }
        std::swap(m_now[v], m_next[v]);
    }
}

CloudFlow::Cell CloudFlow::cell(int i, int k) const
{
    const float stillPa = m_pressure[static_cast<size_t>(k)], stillKg = m_density[static_cast<size_t>(k)];
    Cell c;
    c.densityKgM3 = at(kDensity, i, k) + stillKg;
    c.outwards = at(kAlong, i, k) / c.densityKgM3, c.up = at(kAcross, i, k) / c.densityKgM3;
    c.overpressurePa = (kGas - 1) * (at(kEnergy, i, k) - 0.5F * c.densityKgM3 * (c.outwards * c.outwards + c.up * c.up));
    c.kelvin = (c.overpressurePa + stillPa) / (kDry * std::max(c.densityKgM3 - at(kFiller, i, k), kThinnest * stillKg));
    c.eddies = at(kEddies, i, k) / c.densityKgM3;
    c.smoke = at(kSmoke, i, k), c.dust = at(kDust, i, k), c.drops = at(kDrops, i, k);
    return c;
}

CloudFlow::Totals CloudFlow::totals() const
{
    Totals t;
    for (int i = 0; i < m_columns; ++i)
    {
        const double room = 2 * kCloudPi * (i + 0.5) * std::pow(m_cellM, 3);
        for (int k = 0; k < m_layers; ++k)
        {
            t.energyJ += room * at(kEnergy, i, k), t.massKg += room * (at(kDensity, i, k) - at(kFiller, i, k));
            t.smokeKg += room * at(kSmoke, i, k), t.dustKg += room * at(kDust, i, k), t.waterKg += room * (at(kWater, i, k) - m_vapour[static_cast<size_t>(k)] * m_density[static_cast<size_t>(k)]), t.dropsKg += room * at(kDrops, i, k);
        }
    }
    return t;
}

// ---------------------------------------------------------------- from an explosion to a film

// Sea water in the cloud of a megaton that went off on a barge over deep water, the shot Apache: [G83], Table 1.
constexpr double kSprayKgMt = 2.9e8;

CloudCause CloudCause::fromNuclear(const Nuclear &bomb)
{
    const NuclearSummary &m = bomb.summary();
    const double megatons = bomb.scenario().yieldKt / 1000;
    CloudCause out;
    out.energyJ = 0.95 * m.energyJ - m.heatEnergyJ; // a twentieth leaves as gamma rays and neutrons [GD, Fig. 1.24]
    out.heightM = bomb.scenario().burstHeightM;
    // [N85]: 0.2 to 0.5 million tonnes a megaton for explosions on the ground.
    out.craterM = m.craterRadiusM.best;
    out.dustKg = out.craterM > 0 ? 0.3e9 * megatons : 0;
    out.sprayKg = out.craterM > 0 ? kSprayKgMt * megatons : 0;
    // From Little Boy, 4.4 t, to a W88, 0.36 t. Our choice. A bomb gives at most about 6 kt for every kilogram it weighs:
    // T. Taylor in 1987, by https://blog.nuclearsecrecy.com/2013/12/23/kilotons-per-kilogram/.
    out.debrisKg = std::max(1000.0, bomb.scenario().yieldKt / 6);
    out.oxides = 1e32 * megatons; // [N85], give or take a factor of two
    // The rays of the bomb heat the air around it before anything can move. From 300,000 K on the air does: at 20 kt that is a ball of 40 feet [GD, Sec.
    // 2.115]. The same energy heats the same mass, which fills far more room high up. The bell that starts the simulation has the mass of that ball.
    static const StillAir still = StillAir::standard();
    out.wideM = std::cbrt(4.0 / 3 * kCloudPi / std::pow(2 * kCloudPi, 1.5) * bomb.scenario().yieldKt / 20 * still.density(0) / still.density(out.heightM)) * 40 * 0.3048;
    return out;
}

// Hot air rises straight up from where the asteroid left it, so the axis lies on the path at first and gets steeper as the cloud grows: its top
// stays above the place where the top of the hot trail was.
double CloudCause::leanAt(double firstTopM, double topM) const { return lean * firstTopM / std::max({topM, firstTopM, 1.0}); }

std::optional<CloudCause> CloudCause::fromImpact(const Simulation &run)
{
    static const double kGroundKgM3 = StillAir::standard().density(0);
    const Summary &m = run.summary();
    const double megatons = m.surfaceEnergyJ / 4.184e15;
    // About 3 km of stone at 20 km/s. Clouds of larger ones reach so far that the Earth falls away under them by more than 150 km, and so high
    // that gravity is much weaker there. The simulation has flat ground and the same gravity everywhere. Where to stop is our choice.
    if (megatons > 2e6)
        return {};
    const bool burst = m.outcome == Outcome::Airburst;
    CloudCause out;
    // The air blast of an impact is taken to be that of a nuclear explosion with the same energy. So is its cloud, except
    // that half of the energy goes into the ground. That half is our choice. If it is too slow to turn rock into gas, all of it does.
    out.energyJ = m.fireballRadiusM > 0 && !burst ? 0.5 * m.surfaceEnergyJ : 0;
    // What the asteroid leaves in the air on its way down, without what shines away. It stands here in a column above the crater,
    // though the path is a slanting one.
    constexpr double step = 500;
    const std::vector<Simulation::Wake> path = run.wake();
    for (std::size_t i = 1; i < path.size(); ++i)
    {
        const Simulation::Wake &a = path[i - 1], &b = path[i];
        const double heightM = 0.5 * (a.altitudeM + b.altitudeM), metres = std::hypot(b.altitudeM - a.altitudeM, b.downrangeM - a.downrangeM);
        const std::size_t at = static_cast<std::size_t>(std::max(heightM, 0.0) / step);
        for (std::size_t k = out.way.size(); k <= at; ++k)
            out.way.push_back({(static_cast<double>(k) + 0.5) * step, 0, 0});
        const double joules = 0.5 * (a.heatJPerM + b.heatJPerM) * metres;
        out.way[at].energyJ += joules, out.way[at].wideM += joules * 0.25 * (a.bodyM + b.bodyM) / std::sqrt(2);
    }
    for (Heat &h : out.way)
        h.wideM /= std::max(h.energyJ, 1e-30);
    const double all = out.allJ();
    std::erase_if(out.way, [all](const Heat &h) { return h.energyJ < 1e-3 * all; }); // hardly any air is there to be warmed by the rest
    if (all < 0.5 * 2e-4 * 4.184e15)
        return {};
    if (burst)
    {
        // The asteroid leaves a channel of thin hot air behind it, all the way out of the atmosphere, and the explosion goes that way: Boslough &
        // Crawford (2008), Int. J. Impact Eng. 35, 1441.
        const double flat = 1 / std::tan(run.scenario().angleDeg * kCloudPi / 180);
        out.lean = flat;
        // Tunguska, at 35 degrees, is thought to have had such a plume. Chelyabinsk, at 18, had none: its heat was spread along the path, and
        // its trail rolled up into two long clouds (Boslough 2015, Handbook of Cosmic Hazards and Planetary Defense). So the stretch on which
        // the middle eight tenths of the heat are left must not be much longer than the cloud gets wide. What is too long, between those two,
        // is our choice.
        double sum = 0, low = 0, high = 0;
        for (const Heat &h : out.way)
        {
            if (sum <= 0.1 * all)
                low = h.heightM;
            if (sum <= 0.9 * all)
                high = h.heightM;
            sum += h.energyJ;
        }
        if ((high - low) * flat > 4 * out.lengthM())
            return {};
        out.rockKg = m.massKg;
        return out;
    }
    out.craterM = 0.5 * m.transientDiameterM.best;
    out.dustKg = 0.3e9 * megatons;
    out.sprayKg = kSprayKgMt * megatons;
    // What it was made of itself: vapour and melt, which end as drops and grains. That all of it goes up is our choice.
    out.rockKg = m.massKg;
    out.wideM = std::cbrt(out.rockKg / (std::pow(2 * kCloudPi, 1.5) / 2 * kGroundKgM3));
    out.water = run.scenario().waterDepthM > 0;
    return out;
}

double CloudCause::allJ() const
{
    return std::accumulate(way.begin(), way.end(), energyJ, [](double sum, const Heat &h) { return sum + h.energyJ; });
}

// What an asteroid throws out of the atmosphere takes about twice as long as other clouds, until it has fallen back and spread out. Above twice
// the height in which the air gets thinner by a factor of e, nothing holds it back.
// The heat of a bomb starts out in less air than that of an asteroid. In these simulations its cloud rises past 100 km from about 450 Mt on the ground
// on, which is three times that height.
bool CloudCause::leaves() const { return lengthM() > (rockKg > 0 ? 1.5 : 2.85) * 8500; }

double CloudCause::untilS() const { return leaves() ? 2 * CloudRun::kUntil : CloudRun::kUntil; }

double CloudCause::lengthM() const
{
    static const StillAir still = StillAir::standard(); // takes a while to work out
    return std::cbrt(allJ() / still.pressure(heightM));
}

double CloudFilm::frameAt(double seconds) const
{
    if (frames.empty() || seconds <= frames.front().seconds)
        return 0;
    const auto after = std::upper_bound(frames.begin(), frames.end(), seconds, [](double t, const Frame &f) { return t < f.seconds; });
    if (after == frames.end())
        return static_cast<double>(frames.size()) - 1;
    // Between two pictures the clock runs evenly on a logarithmic scale, as the pictures themselves are spaced.
    const auto before = after - 1;
    return static_cast<double>(before - frames.begin()) + std::log(seconds / before->seconds) / std::log(after->seconds / before->seconds);
}

CloudFilm::Frame CloudFilm::between(double frame) const
{
    if (frames.empty())
        return {};
    const double last = static_cast<double>(frames.size()) - 1, at = std::clamp(frame, 0.0, last), whole = std::min(std::floor(at), std::max(last - 1, 0.0)), share = at - whole;
    const Frame &a = frames[static_cast<size_t>(whole)], &b = frames[std::min(static_cast<size_t>(whole) + 1, frames.size() - 1)];
    const auto mix = [&](double Frame::*what) { return (1 - share) * a.*what + share * b.*what; };
    return {mix(&Frame::seconds), mix(&Frame::radiusM), mix(&Frame::baseM), mix(&Frame::topM), mix(&Frame::cloudRadiusM), mix(&Frame::cloudTopM), mix(&Frame::hottestK), mix(&Frame::thinK), mix(&Frame::fogRadiusM), mix(&Frame::fogTopM), mix(&Frame::smokeRadiusM), mix(&Frame::smokeTopM), mix(&Frame::smokeMiddleM), mix(&Frame::cellM), mix(&Frame::footM), mix(&Frame::skinK)};
}

UnderCloud CloudFilm::shadeAt(double seconds, double distanceM, double sunHighDeg, double sunAwayDeg) const
{
    if (frames.empty())
        return {};
    const double frame = frameAt(seconds);
    const Frame f = between(frame);
    if (f.topM <= 0 || f.radiusM <= 0)
        return {};
    const std::size_t slice = static_cast<std::size_t>(kColumns * kRows), before = static_cast<std::size_t>(frame), after = std::min(before + 1, frames.size() - 1);
    const float share = static_cast<float>(frame - static_cast<double>(before));
    const auto stops = [&](double awayM, double highM) { // per metre
        const double x = std::pow(awayM / f.radiusM, power) * kColumns, z = (highM - f.baseM) / (f.topM - f.baseM) * kRows;
        if (x >= kColumns || z < 0 || z >= kRows)
            return 0.0;
        const std::size_t at = static_cast<std::size_t>(z) * kColumns + static_cast<std::size_t>(x);
        const Point &a = matter[before * slice + at], &b = matter[after * slice + at];
        return kDustM2Kg * static_cast<double>((1 - share) * a[0] + share * b[0]) + kDropsM2Kg * static_cast<double>((1 - share) * a[1] + share * b[1]);
    };
    // What comes through along a line that starts on the ground, as in the shader of the cloud: Bohren (1987), for dust that keeps 6% of the light
    // at every bounce and throws most of the rest forwards.
    const auto left = [&](double highRad, double awayRad) {
        const double up = std::sin(highRad), along = std::cos(highRad), outwards = along * std::cos(awayRad), aside = along * std::sin(awayRad);
        const double furthest = distanceM + f.radiusM;
        double depth = 0, t = 0;
        for (const double step = std::max(f.topM, furthest) / 150; t < 4 * std::max(f.topM, furthest) && depth < 300;)
        {
            const double here = t + 0.5 * step, flat = here * along, high = here * up + flat * flat / (2 * kEarthRadiusM), away = std::hypot(distanceM + here * outwards, here * aside);
            if (high > f.topM || (away > f.radiusM && (outwards >= 0 || here * -outwards > distanceM))) // never to come back
                break;
            depth += step * stops(away, high);
            t += step;
        }
        return 2 / (2 + 0.2 * depth) * std::exp(-0.21 * depth);
    };
    constexpr double rad = kCloudPi / 180, kSky = 0.15; // of the light of a clear day comes from the sky
    double sky = 0, horizon = 0;
    constexpr int kRound = 8, kHighs = 4;
    for (int a = 0; a < kRound; ++a)
    {
        const double away = (a + 0.5) * 2 * kCloudPi / kRound;
        for (int h = 0; h < kHighs; ++h) // each counts the same for the ground
            sky += left(std::asin(std::sqrt((h + 0.5) / kHighs)), away) / (kRound * kHighs);
        horizon = std::max(horizon, left(3 * rad, away));
    }
    UnderCloud out;
    out.through = left(std::max(sunHighDeg, 0.5) * rad, sunAwayDeg * rad);
    out.aside = kSky * sky * (1 - out.through);
    out.horizon = horizon;
    return out;
}

// Molecules in equilibrium with their atoms: the ideal dissociating gas of Lighthill (1957), J. Fluid Mech. 2, 1, with the numbers of Vincenti &
// Kruger (1965), Introduction to Physical Gas Dynamics. Atoms with their electrons: the Saha equation, for nitrogen. Second electrons are left out,
// for all of this is white-hot long before. Light is stopped by electrons that pass an ion, and by atoms in high states, after Kramers and Unsoeld:
// Zel'dovich & Raizer (1966), Physics of Shock Waves, chapter V. Bands of molecules are left out, and they matter in dense air.
HotAir HotAir::of(double joulesPerKg, double kgM3)
{
    constexpr double kR = 8.314462, kMole = 0.028965, kAvogadro = 6.02214076e23; // J/mol/K, kg of air
    constexpr double kOxygenK = 59500, kNitrogenK = 113000, kIonK = 168600, kBeatK = 3390;                   // energies of the bonds, of the electron, of the swinging molecule
    constexpr double kOxygen = 0.2320, kNitrogen = 0.7680;                                                  // shares by weight
    constexpr double kGreenHz = 5.45e14, kGreenK = 26160;                                                   // light of 550 nm
    const double atoms = 2 * kgM3 / kMole * kAvogadro; // for every cubic metre
    // From x^2 / (1 - x) = q
    const auto split = [](double q) { return q > 1e8 ? 1.0 : 2 / (1 + std::sqrt(1 + 4 / std::max(q, 1e-300))); };
    HotAir out;
    double loose = 0;
    const auto energyAt = [&](double t) {
        const double oxygen = split(150e3 / (kOxygen * kgM3) * std::exp(-kOxygenK / t)), nitrogen = split(130e3 / (kNitrogen * kgM3) * std::exp(-kNitrogenK / t));
        loose = 0.21 * oxygen + 0.79 * nitrogen;
        // 4.5 = 2 g+ / g0. The other number is (2 pi m k / h^2)^(3/2).
        out.electrons = loose * split(4.5 * 2.4146e21 * std::pow(t, 1.5) / std::max(loose * atoms, 1.0) * std::exp(-kIonK / t));
        const double swing = kBeatK / t / std::expm1(kBeatK / t);
        return kR / kMole * (t * ((1 - loose) * (2.5 + swing) + 3 * (loose + out.electrons)) + 0.21 * oxygen * kOxygenK + 0.79 * nitrogen * kNitrogenK + 2 * out.electrons * kIonK);
    };
    double low = 0, high = joulesPerKg / (2.5 * kR / kMole);
    for (int step = 0; step < 30; ++step)
        (energyAt(0.5 * (low + high)) < joulesPerKg ? low : high) = 0.5 * (low + high);
    out.kelvin = 0.5 * (low + high);
    energyAt(out.kelvin);
    const double each = 1e-6 * out.electrons * atoms; // in a cubic centimetre
    out.stopsPerM = 100 * 3.69e8 * each * each / (std::sqrt(out.kelvin) * kGreenHz * kGreenHz * kGreenHz) * std::expm1(std::min(kGreenK / out.kelvin, 60.0));
    return out;
}

double HotAir::looksK(double deepM) const
{
    // Planck's law, turned round, for a body that sends out this share of what a black one would
    constexpr double kGreenK = 26160;
    const double share = -std::expm1(-stopsPerM * deepM);
    return share <= 0 ? 0 : kGreenK / std::log1p(std::expm1(std::min(kGreenK / kelvin, 600.0)) / share);
}

namespace
{
constexpr double kHigh = 60e3; // hardly any cloud of a bomb gets there

// How wide and how high a cloud looks from beside it: out to where two thirds of what is behind it are hidden.
std::pair<double, double> seenFromAside(const std::vector<float> &stops, int columns, int layers, double cell)
{
    std::pair<double, double> out{0, 0};
    for (int k = 0; k < layers; ++k)
        for (int i = columns - 1; i >= 0; --i)
        {
            const double past = (i + 0.5) * (i + 0.5); // where the line of sight comes closest to the axis
            double depth = 0;
            for (int j = i; j < columns && depth < 1; ++j)
                depth += 2 * cell * (std::sqrt((j + 1.0) * (j + 1.0) - past) - std::sqrt(std::max(static_cast<double>(j) * j - past, 0.0))) * static_cast<double>(stops[static_cast<size_t>(k * columns + j)]);
            if (depth < 1)
                continue;
            out = {std::max(out.first, (i + 1) * cell), (k + 1) * cell};
            break;
        }
    return out;
}

// A picture of the flow as it is now.
CloudFilm::Frame picture(const CloudFlow &flow, const CloudCause &cause, const BrownGas &brown, const CloudFilm::Frame *last, std::vector<CloudFilm::Point> &matter, std::vector<CloudFilm::Point> &motion)
{
    CloudFilm::Frame out;
    out.seconds = flow.seconds();
    const double cell = out.cellM = flow.cellM();
    const float brownKg = static_cast<float>(brown.kg()), smokeKg = static_cast<float>(cause.debrisKg * CloudFilm::kDebrisM2Kg / CloudFilm::kDustM2Kg + cause.rockKg);
    // Fog is where nobody sees further than a kilometre, which takes 3.9 / km (Koschmieder). But through a plume that is higher than any
    // other cloud nobody sees even where one could see as far as it is wide. How that takes over above 60 km is our choice.
    const double wideM = last ? std::max(last->cloudRadiusM, 500.0) : 500, sightM = cause.rockKg > 0 ? 1000 : 1000 * std::clamp(std::pow((last ? last->cloudTopM : 0) / kHigh, 3), 1.0, std::max(1.0, wideM / 500));
    // The dust of an asteroid, or of a giant bomb, thins out over hundreds of kilometres up there. So its cloud ends where it stops to hide most of what is behind it.
    const double above = (cause.rockKg > 0 || cause.leaves()) && last ? std::clamp(last->topM / kHigh - 1, 0.0, 1.0) : 0;
    const bool plume = sightM > 1000 || above > 0;
    // The picture reaches out to where next to nothing is left, or the edge of all that dust would look cut off.
    const double thick = 3.9 / sightM, thin = cause.rockKg > 0 ? std::min(1e-4, 0.05 / wideM) : 1e-4;
    double base = 1e9, foot = 1e9, all = 0;
    float thickest = 0;
    for (int k = 0; k < flow.layers(); ++k)
        for (int i = 0; i < flow.columns(); ++i)
            thickest = std::max(thickest, flow.cell(i, k).smoke);
    std::vector<CloudFlow::Cell> cells;
    std::vector<float> stops; // light, per metre
    cells.reserve(static_cast<size_t>(flow.columns() * flow.layers()));
    stops.reserve(cells.capacity());
    for (int k = 0; k < flow.layers(); ++k)
        for (int i = 0; i < flow.columns(); ++i)
        {
            CloudFlow::Cell &c = cells.emplace_back(flow.cell(i, k));
            const bool glows = c.smoke > 1e-2F * thickest || (cause.rockKg <= 0 && out.seconds < 60);
            if (cause.water)
                c.drops += c.dust, c.dust = 0; // it is spray, whether that boils and turns to drops again on the way or not
            c.dust += smokeKg * c.smoke;
            const double share = (i + 0.5) * c.smoke;
            all += share, out.smokeMiddleM += share * (k + 0.5) * cell;
            // What reaches the edge of the last and largest box goes on beyond it, unseen. That it thins out on the way there, and to a dome instead
            // of to the walls of the box, is drawn. It is so much that a thousandth of it still hides what is behind.
            if (flow.layers() * cell > kHighestM)
            {
                const double way = std::hypot((i + 0.5) / flow.columns(), (k + 0.5) / flow.layers()), far = std::max(way - 0.65, 0.0) / 0.35;
                const float left = way < 1 ? static_cast<float>(std::exp(-30 * far * far)) : 0.F;
                c.dust *= left, c.drops *= left, c.smoke *= left;
            }
            // Hot air hides what is behind it, and glows, where there is enough of it. That this ends between a thousandth and a ten-thousandth
            // of the density at the ground, 50 to 65 km up, is our choice.
            const float dense = std::clamp(std::log10(c.densityKgM3) + 4, 0.F, 1.F);
            const bool thinned = dense < 1 && c.kelvin > 600;
            const HotAir air = thinned ? HotAir::of(2.5 * kDry * c.kelvin, c.densityKgM3) : HotAir();
            c.kelvin = std::min(c.kelvin, 300 + dense * std::max((thinned ? static_cast<float>(air.kelvin) : c.kelvin) - 300, 0.F));
            // The explosion's own air can be hotter still, and at first the air that the shock of a bomb runs through. Then its free electrons glow,
            // however thin it is, if there is enough of it one behind the other. Later on, hot air that is not the explosion's own falls back in
            // narrow streams that only a perfectly round flow has.
            if (glows && thinned)
                if (const float looks = static_cast<float>(air.looksK(wideM)); looks > c.kelvin)
                    c.kelvin = looks, out.thinK = std::max<double>(out.thinK, looks);
            out.hottestK = std::max<double>(out.hottestK, c.kelvin);
            const double hides = CloudFilm::kDustM2Kg * c.dust + CloudFilm::kDropsM2Kg * c.drops + CloudFilm::kBrownM2Kg[1] * brownKg * c.smoke;
            stops.push_back(static_cast<float>(hides));
            if (hides > thick || (c.kelvin > 1500 && dense < 1)) // nothing is seen through what glows like that
                out.cloudRadiusM = std::max(out.cloudRadiusM, (i + 1) * cell), out.cloudTopM = std::max(out.cloudTopM, (k + 1) * cell), foot = std::min(foot, k * cell);
            if (hides > thin || c.kelvin > 700)
                out.radiusM = std::max(out.radiusM, (i + 2) * cell), out.topM = std::max(out.topM, (k + 2) * cell), base = std::min(base, (k - 1) * cell);
        }
    out.smokeMiddleM /= std::max(all, 1e-30);
    if (above > 0)
    {
        const auto [radiusM, topM] = seenFromAside(stops, flow.columns(), flow.layers(), cell);
        out.cloudRadiusM = std::lerp(out.cloudRadiusM, std::max(radiusM, out.cloudRadiusM), above), out.cloudTopM = std::lerp(out.cloudTopM, std::max(topM, out.cloudTopM), above);
    }
    // Fog far outside the hot air can only be the work of the shock.
    for (int k = 0; k < flow.layers(); ++k)
        for (int i = 0; i < flow.columns(); ++i)
            if (const CloudFlow::Cell &c = cells[static_cast<size_t>(k * flow.columns() + i)]; c.smoke > 1e-2F * thickest)
                out.smokeRadiusM = std::max(out.smokeRadiusM, (i + 1) * cell), out.smokeTopM = std::max(out.smokeTopM, (k + 1) * cell);
            else if (CloudFilm::kDropsM2Kg * c.drops > 3.9e-3)
                out.fogRadiusM = std::max(out.fogRadiusM, (i + 1) * cell), out.fogTopM = std::max(out.fogTopM, (k + 1) * cell);
    // Between two billows one sees a sixth of the cloud's radius into it, which is how deep they are drawn. What the stem looks like does not count.
    double shines = 0, area = 0;
    for (int k = static_cast<int>(0.15 * out.smokeTopM / cell); k < std::min(flow.layers(), static_cast<int>(out.smokeTopM / cell)); ++k)
    {
        const auto row = static_cast<size_t>(k * flow.columns());
        int from = -1;
        double hidden = 0;
        float hottest = 0;
        for (int i = std::min(flow.columns(), static_cast<int>(1.05 * out.smokeRadiusM / cell) + 1) - 1; i >= 0 && (from < 0 || (from - i) * cell <= 0.16 * out.smokeRadiusM); --i)
        {
            hidden += stops[row + static_cast<size_t>(i)] * cell + (cells[row + static_cast<size_t>(i)].kelvin > 1500 ? 20 * cell / out.smokeRadiusM : 0);
            if (from < 0 && hidden > 0.7)
                from = i;
            if (from >= 0)
                hottest = std::max(hottest, cells[row + static_cast<size_t>(i)].kelvin);
        }
        if (from >= 0)
            area += from + 0.5, shines += (from + 0.5) * std::pow(std::min(hottest, 8000.F), 4);
    }
    out.skinK = area > 0 ? std::pow(shines / area, 0.25) : 0;
    if (out.fogRadiusM < 1.5 * out.smokeRadiusM || plume)
        out.fogRadiusM = out.fogTopM = 0;
    if (above < 1 && (out.cloudTopM < 0.8 * out.smokeTopM || out.cloudRadiusM < 0.8 * out.smokeRadiusM)) // so thin that one sees through most of it
        out.cloudRadiusM = out.smokeRadiusM, out.cloudTopM = out.smokeTopM;
    if (plume) // Such a plume is all hot air of the explosion, however thinly that is spread.
        out.smokeRadiusM = std::max(out.smokeRadiusM, out.cloudRadiusM), out.smokeTopM = std::max(out.smokeTopM, out.cloudTopM);
    // Room for the billows that are drawn on it.
    out.radiusM = std::max(out.radiusM, 1.2 * out.smokeRadiusM), out.topM = std::max(out.topM, out.smokeTopM + 0.2 * out.smokeRadiusM);
    out.baseM = std::clamp(base, 0.0, out.topM), out.footM = foot < out.topM ? foot : 0;
    out.radiusM = std::max(out.radiusM, 4 * cell), out.topM = std::max(out.topM, out.baseM + 4 * cell);
    if (last) // never jumps to a smaller size, which would show
        out.radiusM = std::max(out.radiusM, 0.9 * last->radiusM), out.topM = std::max(out.topM, 0.97 * last->topM), out.baseM = std::min(out.baseM, last->baseM);

    // The cloud of a bomb shoots above the height where it belongs and sinks back. In a flow that is perfectly round a thin column stays behind on the
    // axis, kilometres high, where no eddy can reach it. That it fades above what counts as the cloud is drawn.
    const bool sinks = cause.energyJ > 0 && cause.rockKg <= 0 && !plume && out.seconds > 60;
    for (int row = 0; row < CloudFilm::kRows; ++row)
        for (int column = 0; column < CloudFilm::kColumns; ++column)
        {
            const double x = (column + 0.5) / CloudFilm::kColumns * out.radiusM / cell - 0.5, z = (out.baseM + (row + 0.5) / CloudFilm::kRows * (out.topM - out.baseM)) / cell - 0.5;
            // A cubic B-spline through the sixteen cells around it. Straight lines between cells would show as terraces.
            const int i = static_cast<int>(std::floor(x)), k = static_cast<int>(std::floor(z));
            const auto weights = [](double t) { return std::array<double, 4>{(1 - t) * (1 - t) * (1 - t) / 6, (3 * t * t * t - 6 * t * t + 4) / 6, (3 * (t + t * t - t * t * t) + 1) / 6, t * t * t / 6}; };
            const std::array<double, 4> across = weights(x - i), upwards = weights(z - k);
            CloudFilm::Point what{}, how{};
            for (int corner = 0; corner < 16; ++corner)
            {
                const int ci = i - 1 + corner % 4, ck = k - 1 + corner / 4;
                const float share = static_cast<float>(across[static_cast<size_t>(corner % 4)] * upwards[static_cast<size_t>(corner / 4)]);
                const int inside = ci < 0 ? -1 - ci : std::min(ci, flow.columns() - 1), layer = ck < 0 ? -1 - ck : std::min(ck, flow.layers() - 1);
                const CloudFlow::Cell &c = cells[static_cast<size_t>(layer * flow.columns() + inside)];
                what[0] += share * c.dust, what[1] += share * c.drops, what[2] += share * c.smoke * brownKg, what[3] += share * c.kelvin;
                how[0] += share * (ci < 0 ? -c.outwards : c.outwards), how[1] += share * c.up, how[2] += share * std::sqrt(2 * std::max(c.eddies, 0.F));
            }
            if (const double over = (z + 0.5) * cell / out.cloudTopM - 1.02; sinks && over > 0)
                for (size_t kind = 0; kind < 3; ++kind)
                    what[kind] *= static_cast<float>(std::exp(-over * over / (0.05 * 0.05)));
            matter.push_back(what), motion.push_back(how);
        }
    return out;
}

// A cloud shoots above the height where it belongs, sinks back, and then bounces. In a simulation that is perfectly round,
// all the air that sinks meets on the axis, and the bounce throws a narrow jet kilometres up. The sides of a real cloud
// miss each other. So from the first bounce on, the last picture before it only grows wider, as fast as the simulated cloud.
// Not so a plume that has left the atmosphere, for it falls back over hundreds of kilometres.
void spread(CloudFilm &film, size_t held, size_t picture)
{
    const size_t points = static_cast<size_t>(CloudFilm::kColumns * CloudFilm::kRows);
    const CloudFilm::Frame &from = film.frames[held];
    CloudFilm::Frame &to = film.frames[picture];
    const double wider = std::max({1.0, to.cloudRadiusM / from.cloudRadiusM, film.frames[picture - 1].cloudRadiusM / from.cloudRadiusM});
    const float thinner = static_cast<float>(1 / (wider * wider));
    const double seconds = to.seconds, cell = to.cellM;
    to = from;
    to.seconds = seconds, to.cellM = cell;
    to.radiusM *= wider, to.cloudRadiusM *= wider, to.smokeRadiusM *= wider;
    for (size_t i = 0; i < points; ++i)
    {
        CloudFilm::Point matter = film.matter[held * points + i], motion = film.motion[held * points + i];
        for (size_t k = 0; k < 3; ++k)
            matter[k] *= thinner;
        motion[0] = motion[1] = 0;
        film.matter[picture * points + i] = matter, film.motion[picture * points + i] = motion;
    }
}
} // namespace

// The smoke marks where the air of the fireball is, and the oxides with it.
void BrownGas::wait(double seconds, const CloudFlow &flow)
{
    if (oxides <= 0)
        return;
    double all = 0, turns = 0;
    for (int k = 0; k < flow.layers(); ++k)
        for (int i = 0; i < flow.columns(); ++i)
            if (const CloudFlow::Cell c = flow.cell(i, k); c.smoke > 0)
            {
                const double part = (i + 0.5) * c.smoke, oxygenM3 = 0.2095 * c.densityKgM3 / 0.0289644 * 6.02214e23;
                all += part, turns += part * rate(c.kelvin) * oxygenM3 * oxides * c.smoke;
            }
    turn(2 * turns / std::max(all, 1e-30) * seconds);
}

CloudRun::CloudRun(const CloudCause &cause, int columns, int threads) : m_cause(cause), m_columns(columns), m_threads(threads), m_thread([this] { work(); }) {}

CloudRun::~CloudRun()
{
    m_cancel = true;
    wait();
}

void CloudRun::wait()
{
    if (m_thread.joinable())
        m_thread.join();
}

CloudProgress CloudRun::progress() const
{
    const std::lock_guard<std::mutex> hold(m_lock);
    return m_progress;
}

std::shared_ptr<const CloudFilm> CloudRun::film() const
{
    const std::lock_guard<std::mutex> hold(m_lock);
    return m_film;
}

void CloudRun::work()
{
    constexpr double kRough = 0.2; // of the work, with what it takes to start
    for (const int columns : {std::min(64, m_columns), m_columns})
        if (auto done = simulate(columns, columns < m_columns ? 0 : kRough, columns < m_columns ? kRough : 1); done && !m_cancel)
        {
            const std::lock_guard<std::mutex> hold(m_lock);
            m_film = std::move(done);
        }
    const std::lock_guard<std::mutex> hold(m_lock);
    m_progress.finished = !m_cancel;
}

std::shared_ptr<const CloudFilm> CloudRun::simulate(int columns, double from, double to)
{
    const auto begun = std::chrono::steady_clock::now();
    const double size = m_cause.lengthM(), layers = columns * 4.0 / 3;
    // For a bomb high up, or a giant one, that length is far more than the height in which the air gets thinner by a factor of e, which takes several cells.
    double cell = std::max(std::min(size / (0.2 * columns), m_cause.rockKg > 0 ? 1e9 : 8500.0 / 6), m_cause.heightM / (0.39 * layers));
    // The heat of an asteroid begins in as much air as it weighs and as it swept aside, whatever the size of the cells. They have to be small
    // enough for that, but the first box also has to hold the whole of its way.
    if (m_cause.rockKg > 0 && m_cause.energyJ > 0)
        cell = std::min(cell, m_cause.wideM / 1.5);
    for (const CloudCause::Heat &h : m_cause.way)
        cell = std::min(cell, h.wideM / 1.5);
    if (!m_cause.way.empty())
        cell = std::max(cell, m_cause.way.back().heightM / (0.5 * layers));
    CloudFlow flow(cell, columns, m_cause.damp, m_threads);
    const double all = m_cause.allJ();
    // An asteroid turns into so much dust that the last thousandth of it would hide the fireball, if some began outside of it.
    const double least = m_cause.rockKg > 0 ? 0.05 : 0;
    if (m_cause.energyJ > 0)
        flow.add(m_cause.heightM, std::max(1.5 * cell, m_cause.wideM), m_cause.energyJ, m_cause.energyJ / all, 0, least);
    for (const CloudCause::Heat &h : m_cause.way)
        flow.add(h.heightM, std::max(1.5 * cell, h.wideM), h.energyJ, h.energyJ / all, 0, least);
    if (m_cause.water)
        flow.overWater(), flow.add(0, m_cause.craterM / 1.2, 0, 0, m_cause.sprayKg, least);
    else
        flow.add(0, m_cause.craterM / 1.2, 0, 0, m_cause.dustKg, least);
    auto film = std::make_shared<CloudFilm>();
    // How the number of steps grows with the time simulated. Counted for 1 kt to 50 Mt, it is within 0.07 of this.
    const auto effort = [&](double seconds) {
        const double x = seconds / (size / 340);
        return std::pow(x, 0.9) / std::sqrt(1 + x / 12);
    };
    BrownGas brown{m_cause.oxides};
    double highest = 0, browned = 0;
    std::optional<size_t> lowest; // picture of the cloud since it began to sink
    bool bounced = false, left = false;
    // The column of air that an asteroid heats is hot from the ground to where the air ends, and its plume is fast, so its film starts at once. So it does
    // for a bomb that throws its cloud out of the atmosphere.
    const double shock = size / 340, until = m_cause.untilS(), first = m_cause.rockKg <= 0 && !m_cause.leaves() ? 0.1 * shock : std::min(0.1 * shock, 0.5), ratio = std::pow(until / first, 1.0 / (CloudFilm::kFrames - 1));
    for (double next = first; static_cast<int>(film->frames.size()) < CloudFilm::kFrames; next *= ratio)
    {
        while (flow.seconds() < next * (1 - 1e-6))
        {
            if (m_cancel)
                return nullptr;
            if (flow.seconds() > shock)
                flow.settle(800);
            flow.step(std::min(5.0, next - flow.seconds()));
            if (flow.seconds() > 1.04 * browned || flow.seconds() >= next * (1 - 1e-6))
                brown.wait(flow.seconds() - browned, flow), browned = flow.seconds();
            const std::lock_guard<std::mutex> hold(m_lock);
            m_progress.share = from + (to - from) * std::min(1.0, effort(flow.seconds()) / effort(until));
        }
        film->frames.push_back(picture(flow, m_cause, brown, film->frames.empty() ? nullptr : &film->frames.back(), film->matter, film->motion));
        const CloudFilm::Frame &now = film->frames.back();
        const size_t latest = film->frames.size() - 1;
        // Air in the stratosphere swings up and down once in 5 minutes, so nothing sinks back sooner than in a quarter of that.
        if (now.seconds > 75)
            highest = std::max(highest, now.smokeMiddleM);
        left |= now.smokeTopM > 100e3;
        if (!bounced && !left && now.smokeMiddleM < 0.99 * highest)
        {
            if (!lowest || now.smokeTopM <= film->frames[*lowest].smokeTopM)
                lowest = latest;
            bounced = now.smokeTopM > film->frames[*lowest].smokeTopM + 1.5 * now.cellM;
            for (size_t i = *lowest + 1; bounced && i < latest; ++i)
                spread(*film, *lowest, i);
        }
        if (bounced)
            spread(*film, *lowest, latest);
        const std::lock_guard<std::mutex> hold(m_lock);
        m_progress.seconds = flow.seconds();
        m_progress.workSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begun).count();
    }
    return film;
}
} // namespace impact
