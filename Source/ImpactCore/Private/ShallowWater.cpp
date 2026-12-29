// The shallow-water equations on a staggered grid: depths in the middle of cells, speeds on their faces. Each step
// first moves the speeds on, then the depths with the new speeds. Waves lose no energy to the method that way, which
// matters for a tsunami that crosses a whole ocean, and mass is exact because what leaves one cell enters the next.
//
// [SD03] Stelling & Duinmeijer (2003), A staggered conservative scheme for every Froude number in rapidly varied
//        shallow water flows, International Journal for Numerical Methods in Fluids 43, 1329-1354.
// [Toro] Toro (2009), Riemann Solvers and Numerical Methods for Fluid Dynamics, 3rd edition.
#include "ImpactCore/ShallowWater.h"
#include "Parallel.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <thread>
#include <utility>

// Promises the compiler that the arrays in the next loop do not overlap, so that it can do four cells at a time
// without stopping to check. Clang warns if it was told to make small code instead, which is fine.
#if defined(__clang__)
#pragma clang diagnostic ignored "-Wpass-failed"
#define SEPARATE_ARRAYS _Pragma("clang loop vectorize(assume_safety)")
#elif defined(__GNUC__)
#define SEPARATE_ARRAYS _Pragma("GCC ivdep")
#else
#define SEPARATE_ARRAYS
#endif

namespace impact
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr float kG = static_cast<float>(kGravity);
constexpr float kDryM = 1e-3F;     // a film thinner than this does not flow
constexpr float kStirredM = 1e-5F; // water moved by less than this is left alone, to save time
// The terms that carry momentum along with the water are left out while it moves at less than this share of the speed
// of waves, since they would change that speed by about as little.
constexpr double kLively = 0.005;
constexpr float kShelfM = 100; // the depth to reckon with where part of a tile is shallow
constexpr float kArrivalM = 0.01F, kFirstWaveS = 1800;
// Share of the longest step for waves without friction. The shortest wave, two cells long, stays bounded as long as
// this number c and the most that `shove` can take off its speed in a step, also c, satisfy 4 c^2 + 2 c <= 4, so up to
// 0.78.
constexpr double kStability = 0.75;
constexpr float kDeepM = 50; // water in narrow cells is moved together where it is deeper than this
constexpr int kBand = 32;    // rows that one thread takes at a time

// Slope between neighbours that never creates a new high or low [Toro, van Leer's limiter].
inline float gentle(float before, float after)
{
    const float product = before * after;
    return product > 0 ? 2 * product / (before + after) : 0.F;
}

// 1 / cube root, to 1 part in 1000, in a form the compiler can do several at a time.
inline float inverseCubeRoot(float x)
{
    float y = std::bit_cast<float>(0x548c2b4b - std::bit_cast<std::int32_t>(x) / 3);
    y *= 1.3333333F - 0.33333333F * x * y * y * y;
    return y * (1.3333333F - 0.33333333F * x * y * y * y);
}

// Depth of water passing between two cells. Where they lie at different depths it is the harmonic mean, which is what
// makes a long wave cross uneven ground in the right time: in one dimension the flow is the same all along and the
// slope of the surface goes with 1 / depth. Measured from the lower of the two surfaces, so a dry cell counts as a
// wall as high as its ground. Whatever stands above that level comes from the side the water leaves. On flat ground
// this is simply the depth on that side, as in [SD03].
inline float passage(float depthA, float surfaceA, float depthB, float surfaceB, float leavingDepth,
                     float leavingSurface)
{
    const float level = std::min(surfaceA, surfaceB);
    const float a = std::max(depthA - (surfaceA - level), 0.F), b = std::max(depthB - (surfaceB - level), 0.F);
    return 2 * a * b / (a + b + 1e-20F) + std::min(leavingSurface - level, leavingDepth);
}
} // namespace

WaterGrid WaterGrid::flat(int columns, int rows, double cellM)
{
    WaterGrid g;
    g.columns = columns, g.rows = rows, g.rowM = cellM;
    g.middleM.assign(static_cast<std::size_t>(rows), cellM);
    g.edgeM.assign(static_cast<std::size_t>(rows) + 1, cellM);
    return g;
}

WaterGrid WaterGrid::globe(int columns, int rows)
{
    WaterGrid g;
    g.columns = columns, g.rows = rows, g.round = true, g.rowM = kPi * kEarthRadiusM / rows;
    const double around = 2 * kPi * kEarthRadiusM / columns;
    for (int j = 0; j < rows; ++j)
    {
        g.middleM.push_back(around * std::sin(kPi * (j + 0.5) / rows));
        g.edgeM.push_back(around * std::sin(kPi * j / rows));
    }
    g.edgeM.push_back(0.0);
    return g;
}

ShallowWater::ShallowWater(WaterGrid grid, const std::vector<float> &groundM, const std::vector<float> &depthM,
                           double manning)
    : m_grid(std::move(grid)), m_stride(static_cast<std::size_t>(m_grid.columns + 2 * kPad)),
      m_across((m_grid.columns + kTile - 1) / kTile), m_drag(kGravity * manning * manning)
{
    const double invRowM = 1.0 / m_grid.rowM, sqrtG = std::sqrt(kGravity);
    for (int j = 0; j < rows(); ++j)
    {
        const double wide = m_grid.middleM[static_cast<std::size_t>(j)];
        m_area.push_back(wide * m_grid.rowM);
        int together = 1;
        while (m_grid.round && together < kTile && columns() % (2 * together) == 0 &&
               together * wide < 0.5 * m_grid.rowM)
            together *= 2;
        m_together.push_back(together);
        const double invWide = 1.0 / wide;
        m_invMiddleM.push_back(invWide);
        m_waveScale.push_back(sqrtG * std::hypot(invWide / together, invRowM));
        m_waveScale1.push_back(sqrtG * std::hypot(invWide, invRowM));
    }
    const std::size_t cells = m_stride * static_cast<std::size_t>(rows() + 2 * kPad);
    for (Floats *f : {&m_rest, &m_datum, &m_change, &m_spin, &m_pressure, &m_u, &m_v, &m_qu, &m_qv, &m_nextU, &m_nextV,
                      &m_nextQu, &m_nextQv, &m_peak})
        f->assign(cells, 0.F);
    m_peakTime.assign(cells, -1.F);
    m_arrival.assign(cells, -1e9F);
    m_arrivalSize.assign(cells, 0.1F * kArrivalM);
    m_tiles.assign(static_cast<std::size_t>(m_across * rows()), {});
    for (int j = 0; j < rows(); ++j)
    {
        for (int i = 0; i < columns(); ++i)
        {
            const std::size_t from =
                static_cast<std::size_t>(j) * static_cast<std::size_t>(columns()) + static_cast<std::size_t>(i);
            m_rest[at(i, j)] = depthM[from];
            m_datum[at(i, j)] = groundM[from] + depthM[from];
            Tile &t = m_tiles[tile(i / kTile, j)];
            t.deepest = std::max(t.deepest, depthM[from]);
            t.shallow |= depthM[from] < 500; // friction takes days to slow a tsunami in deeper water
        }
        wrap(m_rest, j);
        wrap(m_datum, j);
    }
}

void ShallowWater::setSpin(const std::vector<float> &perSecond)
{
    for (int j = 0; j < rows(); ++j)
    {
        for (int i = 0; i < columns(); ++i)
            m_spin[at(i, j)] = perSecond[static_cast<std::size_t>(j) * static_cast<std::size_t>(columns()) +
                                         static_cast<std::size_t>(i)];
        wrap(m_spin, j);
    }
}

void ShallowWater::setLoss(const std::vector<float> &perSecond)
{
    m_loss.assign(m_rest.size(), 0.F);
    for (int j = 0; j < rows(); ++j)
    {
        std::copy_n(&perSecond[static_cast<std::size_t>(j) * static_cast<std::size_t>(columns())], columns(), &m_loss[at(0, j)]);
        wrap(m_loss, j);
    }
}

void ShallowWater::wrap(Floats &values, int row) const
{
    if (!m_grid.round)
        return;
    for (int i = 0; i < kPad; ++i)
    {
        values[at(-1 - i, row)] = values[at(columns() - 1 - i, row)];
        values[at(columns() + i, row)] = values[at(i, row)];
    }
}

bool ShallowWater::awake(int across, int row) const
{
    if (row < 0 || row >= rows())
        return false;
    if (across < 0 || across >= m_across)
    {
        if (!m_grid.round)
            return false;
        across = (across + m_across) % m_across;
    }
    return m_tiles[tile(across, row)].awake;
}

// Finds which tiles the disturbance has reached, and the longest stable step for them.
double ShallowWater::wake(double longestSeconds)
{
    for (Tile &a : m_tiles)
        a.lively = false;
    for (int j = 0; j < rows(); ++j)
        for (int t = 0; t < m_across; ++t)
        {
            const Tile a = m_tiles[tile(t, j)];
            if (!(a.moved > kStirredM))
                continue;
            const bool lively =
                a.fastest > kLively * std::sqrt(kGravity * (a.shallow ? std::min(a.deepest, kShelfM) : a.deepest));
            for (int y = std::max(j - 1, 0); y <= std::min(j + 1, rows() - 1); ++y)
                for (int x = t - 1; x <= t + 1; ++x)
                    if (m_grid.round || (x >= 0 && x < m_across))
                    {
                        Tile &near = m_tiles[tile((x + m_across) % m_across, y)];
                        near.awake = true;
                        near.lively |= lively;
                    }
        }
    m_awake = 0;
    double most = 1e-9; // widths crossed per second
    const double y = 1.0 / m_grid.rowM;
    for (int j = 0; j < rows(); ++j)
    {
        const std::size_t jj = static_cast<std::size_t>(j);
        const double x = m_invMiddleM[jj], wScale = m_waveScale[jj], wScale1 = m_waveScale1[jj];
        const int together = m_together[jj];
        const Tile *rowTiles = &m_tiles[static_cast<std::size_t>(j * m_across)];
        if (together == 1)
        {
            const double xy = x + y;
            for (int t = 0; t < m_across; ++t)
                if (const Tile &a = rowTiles[t]; a.awake)
                {
                    ++m_awake;
                    most = std::max(most, static_cast<double>(a.fastest) * xy +
                                              std::sqrt(static_cast<double>(a.deepest)) * wScale);
                }
        }
        else
        {
            const double invTogetherX = x / together;
            for (int t = 0; t < m_across; ++t)
                if (const Tile &a = rowTiles[t]; a.awake)
                {
                    ++m_awake;
                    const double wMain = std::sqrt(static_cast<double>(a.deepest)) * wScale;
                    const double wThin =
                        std::sqrt(static_cast<double>(std::min(a.deepest, 2 * kDeepM + a.moved))) * wScale1;
                    most = std::max(most, static_cast<double>(a.eastward) * invTogetherX +
                                              static_cast<double>(a.fastest) * y + std::max(wMain, wThin));
                }
        }
    }
    return std::min(longestSeconds, kStability / most);
}

double ShallowWater::step(double longestSeconds)
{
    const double dt = wake(longestSeconds);
    const float seconds = static_cast<float>(dt);
    // Bands of rows, one per thread, and then the few rows on either side of each seam between two bands. It makes no
    // difference to the result how many there are.
    const int bands = std::max(rows() / kBand, 1);
    const auto seam = [&](int band) { return band < bands ? band * kBand : rows(); };
    const int most = m_threads > 0 ? m_threads : std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 1);
    const int threads = m_awake < 1000 ? 1 : most; // not worth it for less
    parallel(
        threads, bands,
        [&](int from, int to) {
            for (int band = from; band < to; ++band)
                sweep(seam(band), seam(band + 1), seconds);
        },
        1);
    parallel(
        threads, bands - 1,
        [&](int from, int to) {
            for (int band = from; band < to; ++band)
                join(seam(band + 1), seconds);
        },
        1);
    std::swap(m_u, m_nextU);
    std::swap(m_v, m_nextV);
    std::swap(m_qu, m_nextQu);
    std::swap(m_qv, m_nextQv);
    m_seconds += dt;
    return dt;
}

// One sweep over a band of rows. Each stage follows as closely behind the one before it as it can, so that a row is
// still in the processor's cache when it is needed again. Northward speeds need the new eastward speeds of the row
// below, limits need the flows on both sides of a row, and new depths need the limits of the rows next to them, while
// nobody may still need the old ones two rows away. What this leaves undone along a seam is for `join`.
void ShallowWater::sweep(int first, int last, float dt)
{
    const bool start = first == 0, end = last == rows();
    for (int j = first; j < last + 2; ++j)
    {
        if (j < last)
        {
            accelerate(j, true, dt);
            if (start || j > first)
                accelerate(j, false, dt);
        }
        if (const int k = j - 1; k >= first + (start ? 0 : 1) && k < last - (end ? 0 : 1))
            limit(k, dt);
        if (const int k = j - 2; k >= first + (start ? 0 : 2) && k < last - (end ? 0 : 2))
            settle(k, dt);
    }
}

void ShallowWater::join(int row, float dt)
{
    accelerate(row, false, dt);
    limit(row - 1, dt);
    limit(row, dt);
    for (int j = row - 2; j < row + 2; ++j)
        settle(j, dt);
}

// New speeds on the west or south faces of a row, and the water they carry.
void ShallowWater::accelerate(int row, bool west, float dt)
{
    Floats &speeds = west ? m_nextU : m_nextV, &flows = west ? m_nextQu : m_nextQv;
    for (int t = 0, end = 0; t < m_across; t = end)
    {
        const Tile &a = m_tiles[tile(t, row)];
        for (end = t + 1; end < m_across && m_tiles[tile(end, row)].awake == a.awake &&
                          m_tiles[tile(end, row)].lively == a.lively;)
            ++end;
        if (!a.awake)
            continue;
        a.lively ? accelerate<true>(row, t, end, west, dt) : accelerate<false>(row, t, end, west, dt);
        for (int k = t; k < end && m_drag > 0; ++k)
            if (m_tiles[tile(k, row)].shallow)
                rub(speeds, flows, row, k * kTile, std::min((k + 1) * kTile, columns()), dt);
        if (!m_loss.empty())
            fade(speeds, flows, row, t * kTile, std::min(end * kTile, columns()), west, dt);
    }
    if (m_together[static_cast<std::size_t>(row)] > 1)
    {
        gather(speeds, &flows, row, west ? 1 : 0, west ? 0 : 1);
        if (west)
            hem(row, dt);
    }
    wrap(speeds, row);
    wrap(flows, row);
}

// Carrying momentum in step with the mass that moves it makes breaking waves travel at the right speed [SD03,
// Eqs. 12-16].
template <bool Lively> void ShallowWater::accelerate(int row, int fromTile, int toTile, bool west, float dt)
{
    const std::size_t j = static_cast<std::size_t>(row);
    const auto s = static_cast<std::ptrdiff_t>(m_stride);
    const int first = fromTile * kTile, last = std::min(toTile * kTile, columns());
    const float dy = static_cast<float>(m_grid.rowM), perDensity = static_cast<float>(1 / kDensity), perDy = 1 / dy;
    const float *rest = &m_rest[at(0, row)], *datum = &m_datum[at(0, row)], *change = &m_change[at(0, row)];
    const float *spin = &m_spin[at(0, row)], *pressure = &m_pressure[at(0, row)];
    const float *u = &m_u[at(0, row)], *v = &m_v[at(0, row)], *qu = &m_qu[at(0, row)], *qv = &m_qv[at(0, row)];
    const auto depth = [=](std::ptrdiff_t i) { return rest[i] + change[i]; };
    const auto surface = [=](std::ptrdiff_t i) { return datum[i] + change[i]; };

    // Surface height at a face, for the side the water leaves, as a straight line between neighbours would give it.
    const auto lean = [=](std::ptrdiff_t up, std::ptrdiff_t down, std::ptrdiff_t before, float moved) {
        const bool wet = depth(up) > kDryM && depth(down) > kDryM && depth(before) > kDryM;
        const float slope = gentle(surface(up) - surface(before), surface(down) - surface(up));
        return wet ? 0.5F * (1 - moved) * slope : 0.F;
    };
    // Momentum carried along one axis into the space between two cells, less what that water had already. `at` is the
    // speed there and `n` the step along the axis. Flows are per second, `before` and `after` on its two sides.
    const auto carried = [=](const float *at, std::ptrdiff_t n, float before, float after, float stay) {
        const float far = at[-2 * n], near = at[-n], here = at[0], next = at[n], beyond = at[2 * n];
        const float bend = gentle(here - near, next - here);
        const float in = before > 0 ? near + stay * gentle(near - far, here - near) : here - stay * bend;
        const float out = after > 0 ? here + stay * bend : next - stay * gentle(next - here, beyond - next);
        return before * (in - here) - after * (out - here);
    };
    // The water that brings it. In a step, what was in the space can take on no more than the speed of what comes in, so where
    // more comes in than was there, that counts as the mass that is moved. A film would shoot off otherwise.
    const auto coming = [](float before, float after) { return std::max(before, 0.F) - std::min(after, 0.F); };
    // Breaking waves: where water runs into slower water ahead, the jump in speed that straight lines cannot explain is
    // resisted as it would be in Rusanov's solver, by half the speed of waves times the jump [Toro, section 10.5.1].
    // Smooth waves have no such jump, so they lose nothing. Per metre of front, over the density.
    const auto shove = [=](const float *at, std::ptrdiff_t n, float deep) {
        const float left = at[0] + 0.5F * gentle(at[0] - at[-n], at[n] - at[0]);
        const float right = at[n] - 0.5F * gentle(at[n] - at[0], at[2 * n] - at[n]);
        const float wet = std::max(deep, 0.F);
        return 0.5F * wet * std::sqrt(kG * wet) * std::max(left - right, 0.F);
    };

    if (west)
    {
        const float dx = static_cast<float>(m_grid.middleM[j]);
        const float low = static_cast<float>(m_grid.edgeM[j]), high = static_cast<float>(m_grid.edgeM[j + 1]);
        const float turn = (low - high) / (dy * dx), area = dx * dy, perDx = 1 / dx;
        float *__restrict next = &m_nextU[at(0, row)], *__restrict flow = &m_nextQu[at(0, row)];
        const int from = first + (awake(fromTile - 1, row) ? 0 : 1);
        SEPARATE_ARRAYS
        for (int k = from; k < last; ++k)
        {
            const std::ptrdiff_t i = k, w = i - 1;
            const float hw = depth(w), he = depth(i), ew = surface(w), ee = surface(i);
            const float cross = 0.25F * (v[w] + v[i] + v[w + s] + v[i + s]);
            float push = (kG * (ew - ee) + (pressure[w] - pressure[i]) * perDensity) * perDx +
                         0.5F * (spin[w] + spin[i]) * cross;
            const float moved = Lively ? std::min(std::abs(u[i]) * dt * perDx, 1.F) : 0.F;
            if constexpr (Lively)
            {
                const float mass = 0.5F * (hw + he) * area;
                const float fromW = 0.5F * (qu[w] + qu[i]) * dy, toE = 0.5F * (qu[i] + qu[i + 1]) * dy;
                const float fromS = 0.5F * (qv[w] + qv[i]) * low, toN = 0.5F * (qv[w + s] + qv[i + s]) * high;
                const float momentum = carried(u + i, 1, fromW, toE, 0.5F * (1 - moved)) + carried(u + i, s, fromS, toN, 0.5F) +
                                       (shove(u + w, 1, hw) - shove(u + i, 1, he)) * dy;
                const float moving = std::max(mass, dt * (coming(fromW, toE) + coming(fromS, toN)));
                push += turn * u[i] * cross + (mass > kDryM * area ? momentum / moving : 0.F);
            }
            const float speed = u[i] + dt * push;
            const bool east = speed > 0;
            float leaving = east ? ew : ee;
            if constexpr (Lively)
                leaving += east ? lean(w, i, w - 1, moved) : lean(i, w, i + 1, moved);
            const float deep = passage(hw, ew, he, ee, east ? hw : he, leaving);
            next[i] = deep > kDryM ? speed : 0.F;
            flow[i] = deep > kDryM ? speed * deep : 0.F;
        }
        if (!m_grid.round && first == 0)
            next[0] = flow[0] = 0;
        return;
    }
    for (int t = fromTile, end = t; row > 0 && t < toTile; t = end)
    {
        const bool open = awake(t, row - 1);
        for (end = t + 1; end < toTile && awake(end, row - 1) == open;)
            ++end;
        if (!open)
            continue;
        const float dx = static_cast<float>(m_grid.edgeM[j]);
        const float below = static_cast<float>(m_grid.middleM[j - 1]), above = static_cast<float>(m_grid.middleM[j]);
        const float turn = (below - above) / (dy * dx), area = dx * dy;
        const float low = static_cast<float>(m_grid.edgeM[j - 1]), high = static_cast<float>(m_grid.edgeM[j + 1]);
        float *__restrict next = &m_nextV[at(0, row)], *__restrict flow = &m_nextQv[at(0, row)];
        const float *nextU = &m_nextU[at(0, row)];
        SEPARATE_ARRAYS
        for (int k = t * kTile; k < std::min(end * kTile, columns()); ++k)
        {
            const std::ptrdiff_t i = k, b = i - s;
            const float hs = depth(b), hn = depth(i), es = surface(b), en = surface(i);
            const float cross = 0.25F * (nextU[b] + nextU[b + 1] + nextU[i] + nextU[i + 1]);
            float push = (kG * (es - en) + (pressure[b] - pressure[i]) * perDensity) * perDy -
                         0.5F * (spin[b] + spin[i]) * cross;
            const float moved = Lively ? std::min(std::abs(v[i]) * dt * perDy, 1.F) : 0.F;
            if constexpr (Lively)
            {
                const float mass = 0.5F * (hs + hn) * area;
                const float fromS = 0.5F * (qv[b] * low + qv[i] * dx), toN = 0.5F * (qv[i] * dx + qv[i + s] * high);
                const float fromW = 0.5F * (qu[b] + qu[i]) * dy, toE = 0.5F * (qu[b + 1] + qu[i + 1]) * dy;
                const float momentum = carried(v + i, s, fromS, toN, 0.5F * (1 - moved)) + carried(v + i, 1, fromW, toE, 0.5F) +
                                       (shove(v + b, s, hs) - shove(v + i, s, hn)) * dx;
                const float moving = std::max(mass, dt * (coming(fromS, toN) + coming(fromW, toE)));
                push += (mass > kDryM * area ? momentum / moving : 0.F) - turn * cross * cross;
            }
            const float speed = v[i] + dt * push;
            const bool north = speed > 0;
            float leaving = north ? es : en;
            if constexpr (Lively)
                leaving += north ? lean(b, i, b - s, moved) : lean(i, b, i + s, moved);
            const float deep = passage(hs, es, hn, en, north ? hs : hn, leaving);
            next[i] = deep > kDryM ? speed : 0.F;
            flow[i] = deep > kDryM ? speed * deep : 0.F;
        }
    }
}

// Towards the poles of the grid, cells get so narrow that waves would cross them in much less time than anywhere else.
// Groups of them are given their average, which makes them act as one wider cell and lets the whole globe take longer
// steps. Shallow water is left as it is. For speeds on faces, `west` or `south` is 1 and `flows` is what they carry.
// That follows from the average speed: averaging it on its own would make waves grow where the bottom is rough.
void ShallowWater::gather(Floats &values, Floats *flows, int row, int west, int south)
{
    const int count = m_together[static_cast<std::size_t>(row)];
    const float *rest = &m_rest[at(0, row)];
    float *value = &values[at(0, row)], *flow = flows ? &(*flows)[at(0, row)] : nullptr;
    const std::ptrdiff_t other = west + south * static_cast<std::ptrdiff_t>(m_stride);
    for (int first = 0; count > 1 && first < columns(); first += count)
    {
        const int t = first / kTile;
        if (!awake(t, row) || (west && first % kTile == 0 && !awake(t - 1, row)))
            continue;
        // The slope between two groups falls on the west face of the first cell, so the faces around that one share it.
        const int from = first - west * count / 2;
        const auto each = [&](auto act) {
            for (int k = from; k < from + count; ++k)
                if (const int i = k < 0 ? k + columns() : k; rest[i] > kDeepM && rest[i - other] > kDeepM)
                    act(i);
        };
        float sum = 0, found = 0, depths = 0, moving = 0;
        each([&](int i) {
            sum += value[i], ++found;
            if (flow && value[i] != 0)
                depths += flow[i] / value[i], ++moving;
        });
        if (found == 0)
            continue;
        const float among = west ? static_cast<float>(count) : found, mean = sum / among;
        const float carried = moving > 0 ? mean * depths / moving * found / among : 0;
        each([&](int i) {
            value[i] = mean;
            if (flow)
                flow[i] = carried;
        });
    }
}

// The narrow cells that `gather` leaves alone are shallow or land, within a few hundred kilometres of the grid's poles.
// Water crosses no more than half of one of them in a step. Without this, a film of water racing over them would hold up
// the whole globe.
void ShallowWater::hem(int row, float dt)
{
    const std::size_t j = static_cast<std::size_t>(row);
    if (m_together[j] <= 1)
        return;
    const float most = 0.5F * static_cast<float>(m_grid.middleM[j]) / dt, *rest = &m_rest[at(0, row)];
    float *u = &m_nextU[at(0, row)], *qu = &m_nextQu[at(0, row)];
    for (int i = 0; i < columns(); ++i)
        if (const float fast = std::abs(u[i]); fast > most && !(rest[i] > kDeepM && rest[i - 1] > kDeepM))
            qu[i] *= most / fast, u[i] *= most / fast;
}

// Manning's law for friction on the bottom: g n2 |u| u / h^(4/3), worked out from the speed after rubbing so that it
// can stop the water but never turn it round.
void ShallowWater::rub(Floats &speeds, Floats &flows, int row, int from, int to, float dt)
{
    const float drag = static_cast<float>(m_drag) * dt;
    float *__restrict speed = &speeds[at(0, row)], *__restrict flow = &flows[at(0, row)];
    SEPARATE_ARRAYS
    for (int i = from; i < to; ++i)
    {
        const float fast = std::abs(speed[i]);
        const float root = inverseCubeRoot(std::max(std::abs(flow[i]) / (fast + 1e-20F), kDryM)); // of the depth
        const float kept = 1 / (0.5F + std::sqrt(0.25F + drag * fast * root * root * root * root));
        speed[i] *= kept;
        flow[i] *= kept;
    }
}

void ShallowWater::fade(Floats &speeds, Floats &flows, int row, int from, int to, bool west, float dt)
{
    float *__restrict speed = &speeds[at(0, row)], *__restrict flow = &flows[at(0, row)];
    const float *__restrict here = &m_loss[at(0, row)], *__restrict beside = west ? here - 1 : here - m_stride;
    SEPARATE_ARRAYS
    for (int i = from; i < to; ++i)
    {
        const float kept = 1 / (1 + 0.5F * dt * (here[i] + beside[i]));
        speed[i] *= kept;
        flow[i] *= kept;
    }
}

// No cell may lose more water than it holds. Whatever crosses a face comes out of one cell only, so rows can go in any
// order.
void ShallowWater::limit(int row, float dt)
{
    const auto s = static_cast<std::ptrdiff_t>(m_stride);
    const std::size_t j = static_cast<std::size_t>(row);
    const float dy = static_cast<float>(m_grid.rowM), perArea = dt / static_cast<float>(m_area[j]);
    const float low = static_cast<float>(m_grid.edgeM[j]), high = static_cast<float>(m_grid.edgeM[j + 1]);
    const float *rest = &m_rest[at(0, row)], *change = &m_change[at(0, row)];
    float *qu = &m_nextQu[at(0, row)], *qv = &m_nextQv[at(0, row)];
    const auto lost = [=](std::ptrdiff_t i) {
        return perArea * ((std::max(qu[i + 1], 0.F) - std::min(qu[i], 0.F)) * dy + std::max(qv[i + s], 0.F) * high -
                          std::min(qv[i], 0.F) * low);
    };
    const Tile *rowTiles = &m_tiles[static_cast<std::size_t>(row * m_across)];
    for (int t = 0; t < m_across; ++t)
    {
        if (!rowTiles[t].awake)
            continue;
        const int first = t * kTile, last = std::min(first + kTile, columns());
        int over = 0;
        for (int i = first; i < last; ++i)
            over += lost(i) > rest[i] + change[i];
        if (!over)
            continue;
        for (int k = first; k < last; ++k)
        {
            const std::ptrdiff_t i = k;
            const float gone = lost(i), held = std::max(rest[i] + change[i], 0.F);
            if (!(gone > held))
                continue;
            const float share = held / gone;
            if (qu[i] < 0)
                qu[i] *= share;
            if (qu[i + 1] > 0)
                qu[i + 1] *= share;
            if (qv[i] < 0)
                qv[i] *= share;
            if (qv[i + s] > 0)
                qv[i + s] *= share;
            // The first face is also the last.
            if (m_grid.round && k == 0)
                qu[columns()] = qu[0];
            if (m_grid.round && k == columns() - 1)
                qu[0] = qu[columns()];
        }
    }
}

// New depths.
void ShallowWater::settle(int row, float dt)
{
    const auto s = static_cast<std::ptrdiff_t>(m_stride);
    const std::size_t j = static_cast<std::size_t>(row);
    const float dy = static_cast<float>(m_grid.rowM), perArea = dt / static_cast<float>(m_area[j]);
    const float low = static_cast<float>(m_grid.edgeM[j]), high = static_cast<float>(m_grid.edgeM[j + 1]);
    const float *rest = &m_rest[at(0, row)], *u = &m_nextU[at(0, row)], *v = &m_nextV[at(0, row)];
    const float *qu = &m_nextQu[at(0, row)], *qv = &m_nextQv[at(0, row)];
    float *__restrict change = &m_change[at(0, row)];
    float *__restrict peak = &m_peak[at(0, row)], *__restrict peakTime = &m_peakTime[at(0, row)];
    float *__restrict arrival = &m_arrival[at(0, row)], *__restrict arrivalSize = &m_arrivalSize[at(0, row)];
    const float now = static_cast<float>(m_seconds + dt);
    // Positive numbers sort the same way when their bits are read as whole numbers, and the compiler can look for the
    // largest of several of those at a time.
    const auto bits = [](float x) { return std::bit_cast<std::int32_t>(x); };
    Tile *rowTiles = &m_tiles[static_cast<std::size_t>(row * m_across)];
    const auto updateStats = [&](int t, int from, int to) {
        SEPARATE_ARRAYS
        for (int i = from; i < to; ++i)
        {
            const float c = change[i];
            peakTime[i] = c > peak[i] ? now : peakTime[i];
            peak[i] = std::max(peak[i], c);
            const float size = arrivalSize[i], came = arrival[i];
            const float most = came >= now - kFirstWaveS ? 0 : 10 * size;
            arrival[i] = most > 0 && std::abs(c) > most ? now : came;
            arrivalSize[i] = std::abs(c) > std::max(most, size) ? std::abs(c) : size;
        }
        std::int32_t moved = 0, east = 0, north = 0, deepest = 0;
        for (int i = from; i < to; ++i)
        {
            moved = std::max(moved, bits(std::abs(change[i])));
            east = std::max(east, bits(std::abs(u[i])));
            north = std::max(north, bits(std::abs(v[i])));
            deepest = std::max(deepest, bits(rest[i] + change[i]));
        }
        Tile &a = rowTiles[t];
        a.moved = std::bit_cast<float>(moved);
        a.fastest = std::bit_cast<float>(std::max(east, north));
        a.eastward = std::bit_cast<float>(east);
        a.deepest = std::bit_cast<float>(deepest);
    };
    if (m_together[j] <= 1)
    {
        // Fused pass when no polar cell grouping is needed (~85% of rows): keeps change[i] hot in L1D.
        for (int t = 0; t < m_across; ++t)
        {
            if (!rowTiles[t].awake)
                continue;
            const int first = t * kTile, last = std::min(first + kTile, columns());
            SEPARATE_ARRAYS
            for (int i = first; i < last; ++i)
                change[i] += perArea * ((qu[i] - qu[i + 1]) * dy + qv[i] * low - qv[i + s] * high);
            updateStats(t, first, last);
        }
    }
    else
    {
        for (int t = 0; t < m_across; ++t)
        {
            if (!rowTiles[t].awake)
                continue;
            const int first = t * kTile, last = std::min(first + kTile, columns());
            SEPARATE_ARRAYS
            for (int i = first; i < last; ++i)
                change[i] += perArea * ((qu[i] - qu[i + 1]) * dy + qv[i] * low - qv[i + s] * high);
        }
        gather(m_change, nullptr, row, 0, 0);
        for (int t = 0; t < m_across; ++t)
        {
            if (!rowTiles[t].awake)
                continue;
            const int from = t * kTile, to = std::min(from + kTile, columns());
            updateStats(t, from, to);
        }
    }
    wrap(m_change, row);
}

double ShallowWater::depth(int column, int row) const
{
    return std::max(0.0, double(m_rest[at(column, row)]) + m_change[at(column, row)]);
}

double ShallowWater::surface(int column, int row) const
{
    return double(m_datum[at(column, row)]) + m_change[at(column, row)];
}

double ShallowWater::change(int column, int row) const
{
    return m_change[at(column, row)];
}

double ShallowWater::eastMps(int column, int row) const
{
    return 0.5 * (m_u[at(column, row)] + m_u[at(column + 1, row)]);
}

double ShallowWater::northMps(int column, int row) const
{
    return 0.5 * (m_v[at(column, row)] + m_v[at(column, row + 1)]);
}

void ShallowWater::addWater(int column, int row, double metres)
{
    float &c = m_change[at(column, row)];
    c = std::max(c + static_cast<float>(metres), -m_rest[at(column, row)]);
    Tile &t = m_tiles[tile(column / kTile, row)];
    t.moved = std::max(t.moved, std::abs(c));
    t.deepest = std::max(t.deepest, m_rest[at(column, row)] + c);
    wrap(m_change, row);
}

void ShallowWater::moveGround(int column, int row, double metres)
{
    m_datum[at(column, row)] += static_cast<float>(metres);
    Tile &t = m_tiles[tile(column / kTile, row)];
    t.moved = std::max(t.moved, static_cast<float>(std::abs(metres)));
    wrap(m_datum, row);
}

void ShallowWater::push(int column, int row, double eastMps, double northMps)
{
    const float east = static_cast<float>(eastMps / 2), north = static_cast<float>(northMps / 2);
    m_u[at(column, row)] += east;
    m_u[at(column + 1, row)] += east;
    if (row > 0) // nothing crosses the poles or the ends of a channel
        m_v[at(column, row)] += north;
    if (row + 1 < rows())
        m_v[at(column, row + 1)] += north;
    if (m_grid.round && column == 0)
        m_u[at(columns(), row)] = m_u[at(0, row)];
    if (m_grid.round && column == columns() - 1)
        m_u[at(0, row)] = m_u[at(columns(), row)];
    wrap(m_u, row);
    wrap(m_v, row);
    Tile &t = m_tiles[tile(column / kTile, row)];
    t.eastward = std::max({t.eastward, std::abs(m_u[at(column, row)]), std::abs(m_u[at(column + 1, row)])});
    t.fastest = std::max({t.fastest, t.eastward, std::abs(m_v[at(column, row)]), std::abs(m_v[at(column, row + 1)])});
}

void ShallowWater::hold(int column, int row)
{
    for (Floats *f : {&m_u, &m_qu})
        (*f)[at(column, row)] = (*f)[at(column + 1, row)] = 0;
    for (Floats *f : {&m_v, &m_qv})
        (*f)[at(column, row)] = (*f)[at(column, row + 1)] = 0;
    if (m_grid.round && column == columns() - 1)
        m_u[at(0, row)] = m_qu[at(0, row)] = 0;
    wrap(m_u, row);
    wrap(m_qu, row);
    wrap(m_v, row);
    wrap(m_qv, row);
}

void ShallowWater::setPressure(int column, int row, const float *pascals, int count)
{
    std::copy_n(pascals, count, &m_pressure[at(column, row)]);
    constexpr float invWeight = static_cast<float>(1.0 / (kDensity * kGravity));
    if (column / kTile == (column + count - 1) / kTile)
    {
        float peak = 0.F;
        for (int i = 0; i < count; ++i)
            peak = std::max(peak, std::abs(pascals[i]));
        Tile &t = m_tiles[tile(column / kTile, row)];
        t.moved = std::max(t.moved, peak * invWeight);
    }
    else
    {
        for (int i = 0; i < count; ++i)
        {
            Tile &t = m_tiles[tile((column + i) / kTile, row)];
            t.moved = std::max(t.moved, std::abs(pascals[i]) * invWeight);
        }
    }
    if (column < kPad || column + count > columns() - kPad)
        wrap(m_pressure, row);
}

double ShallowWater::volume() const
{
    const int threads =
        m_threads > 0 ? m_threads : std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 1);
    std::vector<double> perRow(static_cast<std::size_t>(rows()), 0.0);
    parallel(
        threads, rows(),
        [&](int from, int to) {
            for (int j = from; j < to; ++j)
            {
                const float *rest = &m_rest[at(0, j)], *chg = &m_change[at(0, j)];
                double metres = 0;
                for (int i = 0; i < columns(); ++i)
                    metres += static_cast<double>(rest[i]) + chg[i];
                perRow[static_cast<std::size_t>(j)] = metres * area(j);
            }
        },
        16);
    double sum = 0;
    for (const double v : perRow)
        sum += v;
    return sum;
}

WaterEnergy ShallowWater::energy() const
{
    const int threads =
        m_threads > 0 ? m_threads : std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 1);
    std::vector<WaterEnergy> perRow(static_cast<std::size_t>(rows()));
    parallel(
        threads, rows(),
        [&](int from, int to) {
            for (int j = from; j < to; ++j)
            {
                const double edge = m_grid.edgeM[static_cast<std::size_t>(j)] * m_grid.rowM;
                const double rowArea = area(j);
                const std::size_t base = at(0, j);
                WaterEnergy rowE;
                for (int i = 0; i < columns(); ++i)
                {
                    const std::size_t c = base + static_cast<std::size_t>(i);
                    const double d = static_cast<double>(m_rest[c]) + m_change[c], u = m_u[c], v = m_v[c];
                    if (u != 0)
                        rowE.kineticJ +=
                            0.5 * kDensity * rowArea * u * u * 0.5 * (d + m_rest[c - 1] + m_change[c - 1]);
                    if (v != 0)
                        rowE.kineticJ += 0.5 * kDensity * edge * v * v * 0.5 *
                                         (d + m_rest[c - m_stride] + m_change[c - m_stride]);
                    rowE.potentialJ +=
                        kDensity * kGravity * rowArea * m_change[c] * (static_cast<double>(m_datum[c]) + 0.5 * m_change[c]);
                }
                perRow[static_cast<std::size_t>(j)] = rowE;
            }
        },
        16);
    WaterEnergy e;
    for (const WaterEnergy &r : perRow)
        e.kineticJ += r.kineticJ, e.potentialJ += r.potentialJ;
    return e;
}
} // namespace impact
