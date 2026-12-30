// Tsunamis from an impact. ShallowWater.cpp moves the water. This lays the grid over the globe, disturbs the sea, keeps
// a record, and estimates the waves that are too short for the grid. Assumptions of our own are marked as such.
//
// [C05] Collins, Melosh & Marcus (2005), Meteoritics & Planetary Science 40(6), 817-840.
// [G84] Green's law for waves entering shallower water, as used by the Pacific Tsunami Warning Center for its coastal
//       forecasts: TsuCAT v4.4 guide, https://www.weather.gov/media/itic-car/tsucat/TsuCAT_v4.4_aug24.pdf, page 7.
// [R20] Ringer et al. (2020), https://arxiv.org/abs/2009.14272, Eq. 5, from Bryant (2014), Tsunami, Eq. 2.15.
// [R17] Rumpf, Lewis & Atkinson (2017), https://arxiv.org/abs/1702.05798.
// [W10] Wuennemann, Collins & Weiss (2010), Reviews of Geophysics 48, RG4006.
#include "ImpactCore/Sea.h"
#include "ImpactCore/Bake.h"
#include "BakeIO.h"
#include "Parallel.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <queue>
#include <tuple>
#include <utility>

namespace impact
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kRad = kPi / 180;
constexpr double kHalfWay = kPi * kEarthRadiusM;
constexpr double kEarthTurn = 7.2921e-5; // rad/s
constexpr double kGrowth = 0.36;         // cavity radius grows as time^0.36, as in Simulation.cpp
constexpr double kFloodedRock = 2700.0;  // kg/m3, rock under water in Simulation.cpp

struct Vec
{
    double x = 0, y = 0, z = 0;
};
double dot(const Vec &a, const Vec &b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Vec cross(const Vec &a, const Vec &b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Vec direction(double latitude, double longitude) // radians
{
    return {std::cos(latitude) * std::cos(longitude), std::cos(latitude) * std::sin(longitude), std::sin(latitude)};
}
double angleBetween(const Vec &a, const Vec &b)
{
    const Vec c = cross(a, b);
    return std::atan2(std::sqrt(dot(c, c)), dot(a, b));
}

// Seconds that rock thrown out at 45 degrees takes to come down this far away, and its speed along the ground: a throw
// over flat ground, which is within 10% of [C05, Eqs. 49-52] for distances up to 2000 km.
double flightSeconds(double distanceM)
{
    return std::sqrt(2 * distanceM / kGravity);
}
double landingSpeed(double distanceM)
{
    return std::sqrt(distanceM * kGravity / 2);
}

double ramp(double x)
{
    return std::clamp(x, 0.0, 1.0);
}

// Height of a wave once shoaling has raised it to the depth of the water it is in, where it breaks. Green's law [G84]
// says height goes with depth^(-1/4). Setting the depth equal to the height gives height^(4/5) depth^(1/5).
double ashore(double heightM, double depthM)
{
    return heightM >= depthM ? heightM : std::pow(heightM, 0.8) * std::pow(depthM, 0.2);
}
// The other way round: how high it has to be out there.
double before(double shoreM, double depthM)
{
    return shoreM >= depthM ? shoreM : std::pow(shoreM / std::pow(depthM, 0.2), 1.25);
}

// An explosion at ground zero, with the gas solver and the units of Air.cpp: the air averaged from the ground to space,
// starting from 0 degrees C and one atmosphere. All of the energy starts as heat in the middle three rings.
void explode(SeaSource &out, double energyJ)
{
    constexpr double gas = 287.05, columnK = kGravity * 8000 / gas, columnKg = 101325 / kGravity,
                     columnPa = columnKg * gas * columnK;
    // The blast is strong as far as its energy outweighs the push of the air it has crossed. With eight rings across
    // that distance the pressure further out is within a tenth or so of what finer rings give.
    const double strongM = std::sqrt(energyJ / (kPi * columnPa));
    const int rings = static_cast<int>(std::clamp(8 * kHalfWay / std::max(strongM, 1.0), 1000.0, 4000.0));
    if (strongM < 4 * kHalfWay / rings)
        return; // too narrow. It would move the sea by a few centimetres at most: see the Hunga Tonga check.
    struct Blast
    {
        GasRings air;
        double seconds = 0;
    };
    const auto blast = std::make_shared<Blast>(Blast{GasRings(0, kHalfWay, rings, 9.0 / 7, kEarthRadiusM)});
    const double wide = kHalfWay / rings;
    for (int i = 0; i < rings; ++i)
        blast->air.set(i, {columnKg, 0, columnPa + (i < 3 ? energyJ / (kPi * 9 * wide * wide) * 2 / 7 : 0)});
    out.pressureSeconds = 24 * 3600;
    out.pressure = [=](double r, double t) {
        while (blast->seconds < t)
            blast->seconds += blast->air.step(t - blast->seconds, 0);
        const double place = std::clamp(r / wide - 0.5, 0.0, rings - 1.0);
        const int i = std::min(static_cast<int>(place), rings - 2);
        const auto over = [&](int k) { return (blast->air.gas(k).density - columnKg) * kGravity; };
        return over(i) + (place - i) * (over(i + 1) - over(i));
    };
}

// How far it runs in over flat ground [R20], in metres. The roughness 0.03 is that of open or built-up land.
double runsInland(double heightM)
{
    return 0.06 * std::pow(heightM, 1.33) / (0.03 * 0.03);
}
} // namespace

// The grid's poles stand on the ice sheets of Greenland and Antarctica, 3.0 and 2.7 km above the sea. No other pair of
// opposite places on land lets a wave model take longer steps, because nowhere near them is the sea both close and
// deep. The cells there are narrow, but dry.
struct Sea::Chart
{
    int columns, rows;
    Vec east, north, up; // axes of the grid, in ordinary coordinates
    std::vector<double> sinLat, cosLat; // cell centres along rows
    std::vector<Vec> lonDir;            // cos(lon) * east + sin(lon) * north along columns
    std::vector<float> ground, depth;
    std::vector<bool> sea;    // cell by cell
    std::vector<bool> coarse; // the same for the recording, which has cells twice as wide

    void initAxes(int across)
    {
        columns = across;
        rows = across / 2;
        up = direction(74 * kRad, -40 * kRad);
        north = {-std::sin(-40 * kRad), std::cos(-40 * kRad), 0};
        east = cross(north, up);
        sinLat.resize(static_cast<std::size_t>(rows)), cosLat.resize(static_cast<std::size_t>(rows));
        for (int j = 0; j < rows; ++j)
        {
            const double lat = ((j + 0.5) / rows - 0.5) * kPi;
            sinLat[static_cast<std::size_t>(j)] = std::sin(lat);
            cosLat[static_cast<std::size_t>(j)] = std::cos(lat);
        }
        lonDir.resize(static_cast<std::size_t>(columns));
        for (int i = 0; i < columns; ++i)
        {
            const double lon = (i + 0.5) / columns * 2 * kPi, c = std::cos(lon), s = std::sin(lon);
            lonDir[static_cast<std::size_t>(i)] = {c * east.x + s * north.x, c * east.y + s * north.y,
                                                   c * east.z + s * north.z};
        }
    }

    Chart() = default;

    Chart(int across, const Relief &relief)
    {
        initAxes(across);
        const std::size_t cells = static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows);
        ground.resize(cells), depth.resize(cells), sea.resize(cells);
        coarse.resize(cells / 4);
        // Sampled finely enough to touch every cell of the relief map. Precompute sub-cell sin/cos and run rows in parallel.
        const int n = std::max(2, static_cast<int>(std::ceil(1.5 * relief.columns() / columns)));
        std::vector<double> subSinLat(static_cast<std::size_t>(rows * n)), subCosLat(static_cast<std::size_t>(rows * n));
        for (int r = 0; r < rows * n; ++r)
        {
            const double lat = ((r + 0.5) / (rows * n) - 0.5) * kPi;
            subSinLat[static_cast<std::size_t>(r)] = std::sin(lat);
            subCosLat[static_cast<std::size_t>(r)] = std::cos(lat);
        }
        std::vector<Vec> subLonDir(static_cast<std::size_t>(columns * n));
        for (int col = 0; col < columns * n; ++col)
        {
            const double lon = (col + 0.5) / (columns * n) * 2 * kPi, c = std::cos(lon), s = std::sin(lon);
            subLonDir[static_cast<std::size_t>(col)] = {c * east.x + s * north.x, c * east.y + s * north.y,
                                                        c * east.z + s * north.z};
        }
        std::vector<std::uint8_t> seaByte(cells, 0);
        const double invTwoPi = 1.0 / (2 * kPi), invPi = 1.0 / kPi;
        const int rCols = relief.columns(), rRows = relief.rows();
        const int threads = std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 1);
        parallel(
            threads, rows,
            [&](int from, int to) {
                for (int j = from; j < to; ++j)
                {
                    const int baseY = j * n;
                    for (int i = 0; i < columns; ++i)
                    {
                        const int baseX = i * n;
                        double sum[2] = {};
                        int count[2] = {};
                        for (int ky = 0; ky < n; ++ky)
                        {
                            const double sLat = subSinLat[static_cast<std::size_t>(baseY + ky)];
                            const double cLat = subCosLat[static_cast<std::size_t>(baseY + ky)];
                            const double uz = sLat * up.z, ux = sLat * up.x, uy = sLat * up.y;
                            for (int kx = 0; kx < n; ++kx)
                            {
                                const Vec &ld = subLonDir[static_cast<std::size_t>(baseX + kx)];
                                const double vx = cLat * ld.x + ux, vy = cLat * ld.y + uy, vz = cLat * ld.z + uz;
                                const double turns = std::atan2(vy, vx) * invTwoPi + 0.5,
                                             rise = std::asin(std::clamp(vz, -1.0, 1.0)) * invPi + 0.5;
                                const Place p = relief.cell(static_cast<int>(turns * rCols), static_cast<int>(rise * rRows));
                                sum[p.ocean] += p.heightM;
                                ++count[p.ocean];
                            }
                        }
                        const bool wet = count[1] >= count[0];
                        const std::size_t c = index(i, j);
                        seaByte[c] = wet ? 1 : 0;
                        // Low ground stays dry behind its dykes and dunes until the sea rises above its normal level.
                        const double height = wet ? std::min(sum[1] / count[1], -1.0) : std::max(sum[0] / count[0], 0.0);
                        ground[c] = static_cast<float>(height);
                        depth[c] = wet ? -ground[c] : 0.F;
                    }
                }
            },
            8);
        for (std::size_t c = 0; c < cells; ++c)
            sea[c] = seaByte[c] != 0;
        fillPockets();
        for (int j = 0; j < rows; ++j)
            for (int i = 0; i < columns; ++i)
                if (sea[index(i, j)])
                    coarse[static_cast<std::size_t>(j / 2) * static_cast<std::size_t>(columns / 2) +
                           static_cast<std::size_t>(i / 2)] = true;
    }

    // Bays that open to the sea through a strait narrower than a cell would never see a wave from outside. The smallest
    // are made land, so that places on them look to the open coast instead.
    void fillPockets()
    {
        std::vector<bool> seen(sea.size());
        for (std::size_t start = 0; start < sea.size(); ++start)
        {
            if (!sea[start] || seen[start])
                continue;
            std::vector<std::size_t> body{start};
            seen[start] = true;
            for (std::size_t k = 0; k < body.size(); ++k)
            {
                const int i = static_cast<int>(body[k] % static_cast<std::size_t>(columns)),
                          j = static_cast<int>(body[k] / static_cast<std::size_t>(columns));
                for (const auto &[x, y] : {std::pair{(i + 1) % columns, j}, std::pair{(i + columns - 1) % columns, j},
                                           std::pair{i, std::min(j + 1, rows - 1)}, std::pair{i, std::max(j - 1, 0)}})
                    if (const std::size_t n = index(x, y); sea[n] && !seen[n])
                        seen[n] = true, body.push_back(n);
            }
            if (body.size() < 20)
                for (const std::size_t c : body)
                    sea[c] = false, ground[c] = depth[c] = 0;
        }
    }

    std::size_t index(int i, int j) const
    {
        return static_cast<std::size_t>(j) * static_cast<std::size_t>(columns) + static_cast<std::size_t>(i);
    }

    std::size_t bytes() const
    {
        return ground.size() * sizeof(float) + depth.size() * sizeof(float) + (sea.size() + coarse.size()) / 8 +
               lonDir.size() * sizeof(Vec) + (sinLat.size() + cosLat.size()) * sizeof(double);
    }

    Vec center(int i, int j) const
    {
        const double cLat = cosLat[static_cast<std::size_t>(j)], sLat = sinLat[static_cast<std::size_t>(j)];
        const Vec &ld = lonDir[static_cast<std::size_t>(i)];
        return {cLat * ld.x + sLat * up.x, cLat * ld.y + sLat * up.y, cLat * ld.z + sLat * up.z};
    }

    // From columns and rows, counted from the corner of the grid, to a direction from Earth's centre, and back.
    Vec point(double x, double y) const
    {
        const Vec v = direction((y / rows - 0.5) * kPi, x / columns * 2 * kPi);
        return {v.x * east.x + v.y * north.x + v.z * up.x, v.x * east.y + v.y * north.y + v.z * up.y,
                v.x * east.z + v.y * north.z + v.z * up.z};
    }
    std::pair<double, double> find(const Vec &v) const
    {
        const double around = std::atan2(dot(v, north), dot(v, east)) / (2 * kPi);
        return {(around < 0 ? around + 1 : around) * columns,
                (std::asin(std::clamp(dot(v, up), -1.0, 1.0)) / kPi + 0.5) * rows};
    }
    std::pair<double, double> find(double latitudeDeg, double longitudeDeg) const
    {
        return find(direction(std::clamp(latitudeDeg, -90.0, 90.0) * kRad, longitudeDeg * kRad));
    }
    // The nearest cell of sea to a point on the grid, looking a few cells around it.
    std::optional<std::pair<int, int>> nearestSea(const Vec &from, double x, double y) const
    {
        std::optional<std::pair<int, int>> best;
        double bestDot = -2.0; // maximizing dot(unit, unit) is exact equivalent of minimizing angle
        for (int reach = 1; reach <= 16 && !best; reach *= 2)
            for (int j = std::max(static_cast<int>(y) - reach, 0); j <= std::min(static_cast<int>(y) + reach, rows - 1);
                 ++j)
                for (int k = static_cast<int>(x) - reach; k <= static_cast<int>(x) + reach; ++k)
                {
                    const int i = (k % columns + columns) % columns;
                    if (!sea[index(i, j)])
                        continue;
                    const double d = dot(from, center(i, j));
                    if (d > bestDot)
                        bestDot = d, best = {i, j};
                }
        return best;
    }
    std::optional<std::pair<int, int>> nearestSea(double x, double y) const
    {
        return nearestSea(point(x, y), x, y);
    }

    // Blends the four cells around a point, using only sea or only land, whichever the point is on.
    template <class Get>
    static double blend(double x, double y, int across, int down, const std::vector<bool> &wet, const Get &get)
    {
        const auto cell = [&](int i, int j) {
            return static_cast<std::size_t>(std::clamp(j, 0, down - 1)) * static_cast<std::size_t>(across) +
                   static_cast<std::size_t>((i % across + across) % across);
        };
        const std::size_t here = cell(static_cast<int>(x), static_cast<int>(y));
        if (!wet[here])
            return get(here);
        const int left = static_cast<int>(std::floor(x - 0.5)), below = static_cast<int>(std::floor(y - 0.5));
        const double right = x - 0.5 - left, above = y - 0.5 - below;
        double sum = 0, weight = 0;
        for (int k = 0; k < 4; ++k)
        {
            const std::size_t c = cell(left + k % 2, below + k / 2);
            const double share = (k % 2 ? right : 1 - right) * (k / 2 ? above : 1 - above);
            if (wet[c])
                sum += share * get(c), weight += share;
        }
        return sum / weight;
    }
    // Height of the sea or depth of a flood. `recorded` gives the height in a cell of the recording.
    template <class Get>
    double height(double x, double y, const Estimate *estimate, double now, const Get &recorded) const;
};

struct Sea::Raster
{
    int columns, rows;
    std::vector<float> x, y; // on the grid
};

// One moment, at half the detail of the grid in each direction. Cells are kept in runs of 32, a byte each, as the
// square root of their share of the run's largest, so that small waves beside a great one are still good to a few
// percent. Runs of still water take no room.
struct Sea::Snapshot
{
    static constexpr int kRun = 32;
    static constexpr float kStillM = 5e-4F;
    double seconds = 0;
    int columns = 0;
    std::vector<std::int32_t> first; // where each run begins in `codes`, or -1 if still
    std::vector<float> scale;
    std::vector<std::int8_t> codes;

    struct RowPack
    {
        std::vector<std::int32_t> first;
        std::vector<float> scale;
        std::vector<std::int8_t> codes;
    };
    static void packRow(const std::vector<float> &row, RowPack &out)
    {
        out.first.clear(), out.scale.clear(), out.codes.clear();
        for (std::size_t from = 0; from < row.size(); from += kRun)
        {
            const std::size_t to = std::min(from + kRun, row.size());
            float top = 0;
            for (std::size_t i = from; i < to; ++i)
                top = std::max(top, std::abs(row[i]));
            const bool still = !(top > kStillM);
            out.first.push_back(still ? -1 : static_cast<std::int32_t>(out.codes.size()));
            out.scale.push_back(still ? 0.F : top);
            if (!still)
            {
                const float invTop = 1.F / top;
                for (std::size_t i = from; i < to; ++i)
                    out.codes.push_back(static_cast<std::int8_t>(
                        std::lround(std::copysign(127 * std::sqrt(std::abs(row[i]) * invTop), row[i]))));
            }
        }
    }
    void append(const RowPack &pack, int rowColumns)
    {
        columns = rowColumns;
        const std::int32_t base = static_cast<std::int32_t>(codes.size());
        for (const std::int32_t f : pack.first)
            first.push_back(f < 0 ? -1 : base + f);
        scale.insert(scale.end(), pack.scale.begin(), pack.scale.end());
        codes.insert(codes.end(), pack.codes.begin(), pack.codes.end());
    }
    float get(std::size_t cell) const
    {
        const std::size_t across = static_cast<std::size_t>(columns), runs = (across + kRun - 1) / kRun;
        const std::size_t i = cell % across, run = cell / across * runs + i / kRun;
        if (first[run] < 0)
            return 0;
        const float code = static_cast<float>(codes[static_cast<std::size_t>(first[run]) + i % kRun]) / 127.F;
        return scale[run] * code * std::abs(code);
    }
    std::size_t bytes() const
    {
        return sizeof *this + first.capacity() * 4 + scale.capacity() * 4 + codes.capacity();
    }
};

struct Sea::Extremes // cell by cell
{
    std::vector<float> peak, peakTime, arrival;
};

// A wave too short for the grid: how high it still is after each distance, from a published law, and when it gets there
// over the real sea floor.
struct Sea::Estimate
{
    double cavityM = 0, depthM = 0,
           asteroidM = 0;                 // radius of the cavity, depth of the sea and diameter of the asteroid
    std::vector<float> seconds, distance; // of the quickest way there, cell by cell; negative if there is none
    std::vector<float>
        limit; // highest wave that gets through the shallows on the way, as it would be in the depth above
    std::vector<float> share; // of the wave that gets round capes and through straits, 0 to 1
    std::vector<bool> reached; // where the first of these is known

    Estimate() = default;
    Estimate(const Chart &chart, const WaterGrid &grid, const Vec &zero, double cavity, double sea, double asteroid)
        : cavityM(cavity), depthM(sea), asteroidM(asteroid)
    {
        // The front reaches each cell from the neighbours it has already passed. Fast marching: Sethian (1996), PNAS
        // 93(4), 1591-1595. The distance is carried along the same path.
        const std::size_t cells = chart.sea.size();
        seconds.assign(cells, -1.F), distance.assign(cells, -1.F), limit.assign(cells, 0.F);
        // A wave breaks where it is as high as the water is deep. Green's law [G84] gives its height in other depths.
        const auto passes = [&](std::size_t c) {
            return static_cast<float>(chart.depth[c] * std::pow(chart.depth[c] / depthM, 0.25));
        };
        std::vector<bool> done(cells);
        using Entry = std::pair<float, std::size_t>;
        std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> next;
        const auto slow = [&](std::size_t c) { return 1 / std::sqrt(kGravity * chart.depth[c]); }; // seconds per metre
        const auto [x0, y0] = chart.find(zero);
        for (int j = std::max(static_cast<int>(y0) - 3, 0); j <= std::min(static_cast<int>(y0) + 3, chart.rows - 1);
             ++j)
            for (int k = static_cast<int>(x0) - 3; k <= static_cast<int>(x0) + 3; ++k)
            {
                const int i = (k % chart.columns + chart.columns) % chart.columns;
                const std::size_t c = chart.index(i, j);
                const double away = kEarthRadiusM * angleBetween(zero, chart.point(i + 0.5, j + 0.5));
                if (!chart.sea[c] || away > 2 * grid.rowM)
                    continue;
                seconds[c] = static_cast<float>(std::max(away - cavityM, 0.0) *
                                                slow(c)); // it sets off from the edge of the cavity
                distance[c] = static_cast<float>(away);
                limit[c] = passes(c);
                next.push({seconds[c], c});
            }
        while (!next.empty())
        {
            const auto [when, c] = next.top();
            next.pop();
            if (done[c])
                continue;
            done[c] = true;
            const int i0 = static_cast<int>(c % static_cast<std::size_t>(chart.columns)),
                      j0 = static_cast<int>(c / static_cast<std::size_t>(chart.columns));
            const auto beside = [&](int i, int j) { return chart.index((i + chart.columns) % chart.columns, j); };
            for (const auto &[di, dj] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}})
            {
                const int i = i0 + di, j = j0 + dj;
                if (j < 0 || j >= chart.rows)
                    continue;
                const std::size_t n = beside(i, j);
                if (done[n] || !chart.sea[n])
                    continue;
                // The earlier of the two neighbours along each axis.
                const auto earlier = [&](std::size_t a, std::size_t b) {
                    return done[a] && (!done[b] || seconds[a] < seconds[b]) ? a : done[b] ? b : cells;
                };
                const std::size_t a = earlier(beside(i + 1, j), beside(i - 1, j));
                const std::size_t b = earlier(j + 1 < chart.rows ? beside(i, j + 1) : n, j > 0 ? beside(i, j - 1) : n);
                const double s = slow(n), dx = grid.middleM[static_cast<std::size_t>(j)], dy = grid.rowM;
                double t = 1e30, d = 0, most = 0;
                if (a < cells)
                    t = seconds[a] + s * dx, d = distance[a] + dx, most = limit[a];
                if (b < cells && seconds[b] + s * dy < t)
                    t = seconds[b] + s * dy, d = distance[b] + dy, most = limit[b];
                if (a < cells && b < cells)
                {
                    const double ta = seconds[a], tb = seconds[b], wa = 1 / (dx * dx), wb = 1 / (dy * dy);
                    const double inside = s * s * (wa + wb) - wa * wb * (ta - tb) * (ta - tb);
                    if (inside >= 0)
                    {
                        const double both = (wa * ta + wb * tb + std::sqrt(inside)) / (wa + wb);
                        if (both >= std::max(ta, tb) && both < t)
                        {
                            const double pa = wa * (both - ta), pb = wb * (both - tb);
                            t = both, d = (s + pa * distance[a] + pb * distance[b]) / (pa + pb);
                            most = (pa * limit[a] + pb * limit[b]) / (pa + pb);
                        }
                    }
                }
                if (seconds[n] < 0 || t < seconds[n])
                {
                    seconds[n] = static_cast<float>(t);
                    distance[n] = static_cast<float>(d);
                    limit[n] = std::min(passes(n), static_cast<float>(most));
                    next.push({seconds[n], n});
                }
            }
        }
        reached.resize(cells);
        for (std::size_t c = 0; c < cells; ++c)
            reached[c] = seconds[c] >= 0;
    }

    // The law is for open sea. To see how much gets past the land, a low wave long enough for a grid half as fine runs
    // over the real sea, and again over an even and endless one, in rings. Shorter waves bend round corners less, so
    // this lets through too much rather than too little. Our own method.
    void shelter(const Chart &chart, const std::shared_ptr<const Relief> &relief, const Vec &zero, double until,
                 const std::atomic<bool> &cancel)
    {
        const auto halfPtr = Sea::chartFor(chart.columns / 2, relief);
        const Chart &half = *halfPtr;
        const WaterGrid grid = WaterGrid::globe(half.columns, half.rows);
        WaterGrid rings = WaterGrid::flat(3, 2 * half.rows, grid.rowM); // far enough for the longest way round
        for (std::size_t j = 0; j < rings.middleM.size(); ++j)
            rings.middleM[j] = grid.rowM * (static_cast<double>(j) + 0.5),
            rings.edgeM[j + 1] = grid.rowM * (static_cast<double>(j) + 1);
        rings.edgeM[0] = 0;
        const std::size_t cells = 3 * rings.middleM.size();
        ShallowWater real(grid, half.ground, half.depth);
        ShallowWater even(rings, std::vector<float>(cells, static_cast<float>(-depthM)),
                          std::vector<float>(cells, static_cast<float>(depthM)), 0);
        const double wide = std::max(cavityM, 2.5 * grid.rowM);
        const auto hump = [&](double away) { return 0.1 * std::exp(-away * away / (wide * wide)); };
        for (int j = 0; j < half.rows; ++j)
        {
            for (int i = 0; i < half.columns; ++i)
                if (const double away = kEarthRadiusM * angleBetween(zero, half.center(i, j));
                    half.sea[half.index(i, j)] && away < 4 * wide)
                    real.addWater(i, j, hump(away));
            for (int i = 0; i < 3 && (j + 0.5) * grid.rowM < 4 * wide; ++i)
                even.addWater(i, j, hump((j + 0.5) * grid.rowM));
        }
        while (!cancel && real.seconds() < until + 3600)
            real.step(600);
        while (!cancel && even.seconds() < 3600 + rings.rows * grid.rowM / std::sqrt(kGravity * depthM))
            even.step(1e9);

        share.assign(chart.sea.size(), 0.F);
        const int threads = std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 1);
        const double invDepthM = 1.0 / depthM;
        parallel(
            threads, chart.rows,
            [&](int fromRow, int toRow) {
                for (int j = fromRow; j < toRow; ++j)
                    for (int i = 0; i < chart.columns; ++i)
                    {
                        const std::size_t c = chart.index(i, j);
                        if (!(seconds[c] >= 0 && seconds[c] < until))
                            continue;
                        const auto cell = half.nearestSea(chart.center(i, j), (i + 0.5) / 2, (j + 0.5) / 2);
                        if (!cell)
                            continue;
                        const double open =
                            even.peak(1, std::min(static_cast<int>(distance[c] / grid.rowM), rings.rows - 1));
                        const double here =
                            real.peak(cell->first, cell->second) *
                            std::pow(half.depth[half.index(cell->first, cell->second)] * invDepthM, 0.25);
                        share[c] = static_cast<float>(std::clamp(here / std::max(open, 1e-9), 0.0, 1.0));
                    }
            },
            16);
    }

    // [W10] gives an upper bound, Eq. 7, which [R17, Eq. 37] uses, and the waves from the rim and the collapse of the
    // cavity, Eqs. 9 and 10. The best estimate is half way, as a ratio, between the bound and the rim wave. That is our
    // own choice. For asteroids wider than the sea is deep the rim wave ends up above the bound, and waves simulated on
    // fine grids lie between the two.
    Range height(std::size_t cell, double depthHereM) const
    {
        if (seconds[cell] < 0)
            return {};
        const double r = std::max<double>(distance[cell], cavityM), ratio = asteroidM / depthM;
        const double bound = std::min(0.28 * cavityM, depthM) * cavityM / r;
        const double rim =
            std::min(0.14 * cavityM, depthM) * std::pow(cavityM / r, std::min(1.2, 0.5 + 2 * std::exp(-1.75 * ratio)));
        const double collapse =
            0.06 * std::min(cavityM / 3, depthM) * std::pow(5 * cavityM / r, 3 * std::exp(-0.8 * ratio));
        // The collapse wave only exists where the sea is deeper than two asteroid diameters.
        const double low = std::min({bound, rim, ratio < 0.5 ? collapse : rim});
        const auto here = [&](double a) {
            return std::min<double>(a * share[cell], limit[cell]) * std::pow(depthM / depthHereM, 0.25);
        };
        return {here(low), here(std::sqrt(bound * rim)), here(std::max(rim, bound))};
    }
    double period() const
    {
        return 4 * cavityM / std::sqrt(kGravity * depthM);
    } // wavelength of two cavities [R17, Eq. 40]
    // The law gives only the height. The shape, one crest and one trough, is our own assumption.
    double shape(double sinceSeconds) const
    {
        const double turns = sinceSeconds / period();
        return turns > 0 && turns < 1 ? std::sin(2 * kPi * turns) : 0;
    }
};

template <class Get>
double Sea::Chart::height(double x, double y, const Estimate *estimate, double now, const Get &recorded) const
{
    const std::size_t c = index(std::min(static_cast<int>(x), columns - 1), std::min(static_cast<int>(y), rows - 1));
    const double level = blend(x / 2, y / 2, columns / 2, rows / 2, coarse, recorded);
    if (!sea[c])
    {
        const std::size_t half =
            static_cast<std::size_t>(y / 2) * static_cast<std::size_t>(columns / 2) + static_cast<std::size_t>(x / 2);
        return coarse[std::min(half, coarse.size() - 1)] ? std::max(level - ground[c], 0.0) : level;
    }
    if (!estimate || !estimate->reached[c])
        return level;
    // Between the cells, because the wave can be narrower than one of them.
    const double when = blend(x, y, columns, rows, estimate->reached, [&](std::size_t k) { return estimate->seconds[k]; });
    const double shape = estimate->shape(now - when);
    return shape == 0 ? level
                      : level + shape * blend(x, y, columns, rows, estimate->reached,
                                              [&](std::size_t k) { return estimate->height(k, depth[k]).best; });
}

// Everything that happens near ground zero.
struct Sea::Source
{
    static constexpr int kFine = 3; // points across a cell
    struct Cell
    {
        int i, j;
        double distance, bearing, east, north; // the last two point outwards along the grid
        double fine[kFine * kFine];            // distances
        double raised = 0, fallen = 0;
        SeaSource::Fallen falling; // from start to end
        double risen = 0;          // where the ground is to be next
        double share = 0, landed = 0; // of the water from the cavity: how much lands here, and how much of that has
    };
    const SeaSource &from;
    std::vector<Cell> cells;
    double aloftM3 = 0; // water in the air
    double until = 0;

    Source(const Chart &chart, const SeaSource &source, const Vec &zero, ShallowWater &water, bool fits) : from(source)
    {
        const double cavity = fits ? from.cavityRadiusM : 0;
        // Water from the cavity lands with a depth that falls as 1 / distance^3, like rock [C05, Eq. 47]. This holds
        // 90%.
        const double reach = std::max(
            {10 * cavity, fits && from.ground ? from.groundReachM : 0, fits && from.debris ? from.debrisReachM : 0});
        if (!(reach > 0))
            return;
        until = std::max({cavity > 0 ? from.openingSeconds * 2 + flightSeconds(10 * cavity) : 0,
                          from.ground ? from.groundSeconds : 0, from.debris ? from.debrisSeconds : 0});
        const Vec pole{0, 0, 1};
        Vec e = cross(pole, zero);
        const double flat = std::sqrt(dot(e, e));
        e = flat > 1e-9 ? Vec{e.x / flat, e.y / flat, 0} : Vec{0, 1, 0};
        const Vec n = cross(zero, e);
        const double reachRad = reach / kEarthRadiusM;
        const double cosReach = reachRad >= kPi ? -2.0 : std::cos(reachRad) - 1e-9;
        double total = 0;
        for (int j = 0; j < chart.rows; ++j)
            for (int i = 0; i < chart.columns; ++i)
            {
                const Vec v = chart.center(i, j);
                if (dot(zero, v) < cosReach)
                    continue;
                Cell c{};
                c.i = i, c.j = j;
                c.distance = kEarthRadiusM * angleBetween(zero, v);
                if (c.distance > reach)
                    continue;
                c.bearing = std::atan2(dot(v, e), dot(v, n));
                const Vec x = cross(chart.up, v), y = cross(v, x); // along the row and up the column, equally long
                c.east = -dot(zero, x), c.north = -dot(zero, y);
                if (const double size = std::hypot(c.east, c.north); size > 1e-12)
                    c.east /= size, c.north /= size;
                for (int k = 0; k < kFine * kFine; ++k)
                    c.fine[k] = kEarthRadiusM * angleBetween(zero, chart.point(i + (k % kFine + 0.5) / kFine,
                                                                               j + (k / kFine + 0.5) / kFine));
                if (cavity > 0 && c.distance > cavity)
                    c.share = water.area(j) / std::pow(c.distance, 3);
                total += c.share;
                cells.push_back(c);
            }
        for (Cell &c : cells)
            c.share /= total > 0 ? total : 1;
        m_cavity = cavity;
        m_ground = fits && from.ground, m_debris = fits && from.debris;
        if (m_debris)
            each([this](Cell &c) { c.falling = from.debris(c.distance, c.bearing); });
    }

    double longestStep(double now) const
    {
        if (now >= until)
            return 1e9;
        return m_cavity > 0 && now < from.openingSeconds ? from.openingSeconds / 20 : 10;
    }

    void act(ShallowWater &water, double now)
    {
        if (now > until + 60 || cells.empty())
            return;
        // The cavity pushes the water out of the way: nothing may stand above its walls.
        const bool opening = m_cavity > 0 && now <= from.openingSeconds;
        const double growth = opening ? std::pow(now / from.openingSeconds, kGrowth) : 1;
        double thrown = 0;
        // The debris of the largest asteroids covers half the globe, so whatever takes time is shared between threads.
        if (m_ground)
        {
            const double t = std::min(now, from.groundSeconds);
            from.ground(0, 0, t);
            each([this, t](Cell &c) {
                c.risen = 0;
                for (double r : c.fine)
                    c.risen += from.ground(r, c.bearing, t) / (kFine * kFine);
            });
        }
        for (Cell &c : cells)
        {
            if (m_ground && c.risen != c.raised)
            {
                water.moveGround(c.i, c.j, c.risen - c.raised);
                c.raised = c.risen;
            }
            if (opening && c.distance < m_cavity * growth + water.grid().rowM)
            {
                const double floor = water.surface(c.i, c.j) - water.depth(c.i, c.j);
                double kept = 0;
                int inside = 0;
                for (double r : c.fine)
                {
                    const double x = r / (m_cavity * growth);
                    inside += x < 1;
                    kept += (x < 1 ? std::clamp(-from.cavityDepthM * growth * (1 - x * x) - floor, 0.0,
                                                water.depth(c.i, c.j))
                                   : water.depth(c.i, c.j)) /
                            (kFine * kFine);
                }
                const double gone = water.depth(c.i, c.j) - kept;
                if (inside > 0 && gone > 0)
                {
                    water.addWater(c.i, c.j, -gone);
                    thrown += gone * water.area(c.j);
                }
                if (2 * inside > kFine * kFine)
                    water.hold(c.i, c.j);
            }
            if (m_debris)
            {
                const SeaSource::Fallen &f = c.falling;
                const double fallen = f.kgM2 * ramp((now - f.firstSeconds) / (f.lastSeconds - f.firstSeconds));
                strike(water, c, fallen - c.fallen, f.outwardMps);
                c.fallen = fallen;
            }
        }
        aloftM3 += thrown;
        if (!(aloftM3 > 0))
            return;
        // Water lands after the same flight as rock, over the time the cavity took to open. Each cell takes its part of
        // what is still in the air, so that all of it comes down.
        double waiting = 0;
        for (const Cell &c : cells)
            waiting += c.share * (1 - c.landed);
        double down = 0;
        for (Cell &c : cells)
        {
            const double by = now >= until ? 1 : ramp((now - flightSeconds(c.distance)) / from.openingSeconds);
            if (!(by > c.landed) || !(c.share > 0))
                continue;
            const double volume = aloftM3 * c.share * (by - c.landed) / waiting, metres = volume / water.area(c.j);
            strike(water, c, ShallowWater::kDensity * metres, landingSpeed(c.distance));
            water.addWater(c.i, c.j, metres);
            c.landed = by;
            down += volume;
        }
        aloftM3 -= down;
    }

  private:
    template <class Do> void each(const Do &work)
    {
        parallel(
            std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 1), static_cast<int>(cells.size()),
            [&](int first, int last) {
                for (int k = first; k < last; ++k)
                    work(cells[static_cast<std::size_t>(k)]);
            },
            512);
    }

    // Debris gives the sea its speed along the ground, less what it has already lost to the air it came down through,
    // which it sweeps up along a slope of 45 degrees. Thick sheets of it hardly notice the air, thin ones arrive with
    // no speed left. Our own assumption, as is the sharing of the push through the whole depth of water.
    static void strike(ShallowWater &water, const Cell &c, double kgM2, double outwardMps)
    {
        const double deep = water.depth(c.i, c.j);
        if (!(kgM2 > 0) || deep < 1)
            return;
        const double air = 101325 / kGravity * std::sqrt(2.0);
        const double already = water.eastMps(c.i, c.j) * c.east + water.northMps(c.i, c.j) * c.north;
        const double all = c.fallen + kgM2; // the sheet comes down together
        const double change =
            kgM2 * (outwardMps * all / (all + air) - already) / (ShallowWater::kDensity * deep + kgM2);
        if (change > 0)
            water.push(c.i, c.j, change * c.east, change * c.north);
    }

    double m_cavity = 0;
    bool m_ground = false, m_debris = false;
};

SeaSource SeaSource::fromLaws(const Simulation &impact, std::shared_ptr<const Air> air)
{
    const Summary &m = impact.summary();
    const Scenario &s = impact.scenario();
    SeaSource out;
    if (m.outcome == Outcome::Crater && s.waterDepthM > 0)
    {
        // The hole in the water has the proportions of any fresh crater [C05, Eq. 25], and like one in rock takes as
        // long to open as something takes to fall that far.
        out.cavityRadiusM = m.waterCraterDiameterM / 2;
        out.cavityDepthM = m.waterCraterDiameterM / (2 * std::sqrt(2.0));
        out.openingSeconds = std::sqrt(2 * out.cavityDepthM / kGravity);
        out.craterRadiusM = out.cavityRadiusM;
    }
    if (m.craterDiameterM.best > 0)
    {
        const double rim = m.craterDiameterM.best / 2, opening = m.excavationSeconds;
        out.craterRadiusM = std::max(out.craterRadiusM, rim);
        // As far as the debris is a metre thick [C05, Eq. 47].
        const double reach = std::min(std::cbrt(std::pow(m.transientDiameterM.best, 4) / 112), kHalfWay / 2);
        out.groundReachM = out.debrisReachM = std::max(reach, 2 * rim);
        out.debrisSeconds = flightSeconds(out.debrisReachM) + opening;
        out.groundSeconds = std::max(m.settledSeconds, out.debrisSeconds);

        const auto shared = std::make_shared<const Simulation>(impact);
        const auto landed = [opening](double r, double t) { return ramp((t - flightSeconds(r)) / opening); };
        struct Profile
        {
            double seconds = -1;
            std::vector<double> at, height;
        };
        const auto now = std::make_shared<Profile>();
        constexpr int kPoints = 600;
        for (int i = 0; i < kPoints; ++i)
            now->at.push_back(out.groundReachM * i / (kPoints - 1));
        out.ground = [=, across = out.groundReachM](double r, double, double t) {
            if (t != now->seconds)
                now->height = shared->groundProfile(now->at, t), now->seconds = t;
            const double place = std::min(r / across, 1.0) * (kPoints - 1);
            const std::size_t i = std::min(static_cast<std::size_t>(place), static_cast<std::size_t>(kPoints - 2));
            const double h = now->height[i] + (place - static_cast<double>(i)) * (now->height[i + 1] - now->height[i]);
            return r < rim ? h : h * landed(r, t); // beyond the crater the ground rises only as debris lands on it
        };
        const double density = s.waterDepthM > 0 ? kFloodedRock : s.targetDensityKgM3;
        out.debris = [=](double r, double) {
            const double first = flightSeconds(r);
            return Fallen{shared->effectsAt(r).ejectaThicknessM * density, landingSpeed(r), first, first + opening};
        };
    }

    if (air)
    {
        struct Ring
        {
            double seconds = -1;
            std::vector<AirRing> rings;
        };
        const auto now = std::make_shared<Ring>();
        out.pressureSeconds = air->until();
        out.pressure = [=](double r, double t) {
            if (t != now->seconds)
                now->rings = air->rings(t), now->seconds = t;
            const std::vector<AirRing> &all = now->rings;
            if (all.size() < 2)
                return 0.0;
            // Inside the first ring is the flying rock. The air there is taken to press as hard as at its edge.
            const double place = std::clamp((r - all[0].distanceM) / (all[1].distanceM - all[0].distanceM), 0.0,
                                            static_cast<double>(all.size() - 1));
            const std::size_t i = std::min(static_cast<std::size_t>(place), all.size() - 2);
            return all[i].overpressurePa +
                   (place - static_cast<double>(i)) * (all[i + 1].overpressurePa - all[i].overpressurePa);
        };
        return out;
    }
    // The air takes what the asteroid lost on its way down and part of the rest. In our own simulation of the flying
    // rock that part is close to nine times the weight of the air over the weight of the asteroid, each on its own
    // square metre, times the square of the sine of the angle: within a factor of 1.7 in eight runs from 10 to 100 km
    // across, 20 to 90 degrees and 12 to 40 km/s. Our own assumption is that smaller asteroids follow the same rule.
    const double ratio = 101325 / kGravity / (s.densityKgM3 * s.diameterM), steep = std::sin(s.angleDeg * kRad);
    explode(out, m.entryEnergyJ - m.surfaceEnergyJ + std::min(1.0, 9 * ratio * steep * steep) * m.surfaceEnergyJ);
    return out;
}

namespace
{
// The air blast over the grid. Pressure depends only on distance, so it is looked up in one table for each step, and
// stretches where nothing is happening are passed over.
class Pressure
{
  public:
    Pressure(const std::function<double(double, double)> &from, const std::function<double(int, int)> &distance,
             const std::vector<bool> &sea, int columns, int rows)
        : m_from(from), m_columns(columns), m_place(sea.size()), m_table(kPoints + 1), m_loudest(kPoints / kBlock),
          m_rowRuns(static_cast<std::size_t>(rows))
    {
        const int threads = std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 1);
        parallel(
            threads, rows,
            [&](int fromRow, int toRow) {
                for (int j = fromRow; j < toRow; ++j)
                {
                    std::vector<Run> &out = m_rowRuns[static_cast<std::size_t>(j)];
                    for (int first = 0; first < columns; first += kRun)
                    {
                        Run run{j, first, std::min(first + kRun, columns), kPoints, 0, false};
                        bool wet = false;
                        for (int i = first; i < run.last; ++i)
                        {
                            const std::size_t c = static_cast<std::size_t>(j) * static_cast<std::size_t>(columns) +
                                                  static_cast<std::size_t>(i);
                            m_place[c] = static_cast<float>(std::min(distance(i, j) / kStep, kPoints - 1.0));
                            run.nearest = std::min(run.nearest, static_cast<int>(m_place[c]));
                            run.farthest = std::max(run.farthest, static_cast<int>(m_place[c]));
                            wet |= sea[c];
                        }
                        if (wet)
                            out.push_back(run);
                    }
                }
            },
            16);
    }

    void act(ShallowWater &water, double now, double until)
    {
        for (int i = 0; i <= kPoints; ++i)
            m_table[static_cast<std::size_t>(i)] = now < until ? static_cast<float>(m_from(i * kStep, now)) : 0.F;
        for (std::size_t b = 0; b < m_loudest.size(); ++b)
        {
            float peak = 0;
            for (std::size_t i = b * kBlock; i <= (b + 1) * kBlock; ++i)
                peak = std::max(peak, std::abs(m_table[i]));
            m_loudest[b] = peak;
        }
        const int threads = std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 1);
        parallel(
            threads, static_cast<int>(m_rowRuns.size()),
            [&](int fromRow, int toRow) {
                float values[kRun];
                const float *table = m_table.data(), *loudest = m_loudest.data();
                for (int row = fromRow; row < toRow; ++row)
                {
                    std::vector<Run> &runs = m_rowRuns[static_cast<std::size_t>(row)];
                    if (runs.empty())
                        continue;
                    const float *place = &m_place[static_cast<std::size_t>(row) * static_cast<std::size_t>(m_columns)];
                    for (Run &run : runs)
                    {
                        bool loud = false;
                        const int bEnd = run.farthest / kBlock;
                        for (int b = run.nearest / kBlock; b <= bEnd; ++b)
                            if (loudest[b] > kQuietPa)
                            {
                                loud = true;
                                break;
                            }
                        if (!loud && !run.loud)
                            continue;
                        run.loud = loud;
                        const int count = run.last - run.first;
                        if (loud)
                        {
                            for (int i = run.first; i < run.last; ++i)
                            {
                                const float p = place[i];
                                const int k = static_cast<int>(p);
                                const float low = table[k];
                                values[i - run.first] = low + (p - static_cast<float>(k)) * (table[k + 1] - low);
                            }
                        }
                        else
                            std::fill_n(values, count, 0.F);
                        water.setPressure(run.first, run.row, values, count);
                    }
                }
            },
            16);
    }

  private:
    static constexpr int kPoints = 4096, kBlock = 16, kRun = 32;
    static constexpr double kStep = kHalfWay / kPoints;
    static constexpr float kQuietPa = 0.5F; // a twentieth of a millimetre of water
    struct Run
    {
        int row, first, last, nearest, farthest;
        bool loud;
    };
    const std::function<double(double, double)> &m_from;
    int m_columns;
    std::vector<float> m_place, m_table, m_loudest;
    std::vector<std::vector<Run>> m_rowRuns;
};
} // namespace

Sea::Sea(const Scenario &scenario, double latitudeDeg, double longitudeDeg, std::shared_ptr<const Relief> relief,
         const SeaSource &source, const SeaSettings &settings)
    : m_scenario(scenario), m_latitudeDeg(latitudeDeg), m_longitudeDeg(longitudeDeg), m_relief(std::move(relief)),
      m_source(source), m_settings(settings)
{
    m_settings.columns = std::clamp(settings.columns, 128, 8192) / 32 * 32; // whole tiles, even at half the detail
    m_settings.snapshotSeconds = std::max(settings.snapshotSeconds, 1.0);
    m_progress.until = std::max(settings.hours, 0.0) * 3600;
    m_progress.cellM = 2 * kHalfWay / m_settings.columns;
    m_thread = std::thread([this] { work(); });
}

Sea::~Sea()
{
    m_cancel = true;
    if (m_thread.joinable())
        m_thread.join();
}

SeaProgress Sea::progress() const
{
    const std::lock_guard<std::mutex> hold(m_lock);
    return m_progress;
}

struct Sea::ChartCache
{
    static std::shared_ptr<const Chart> loadChartFromBake(const BakeStore &store, int across, const Relief &relief)
    {
        std::vector<std::uint8_t> raw;
        if (!store.loadRaw(BakeStore::seaChartKey(across, relief), 64 * 1024 * 1024, raw))
            return nullptr;
        bakeio::BinReader r(raw.data(), raw.size());
        const int cols = r.i32(), rws = r.i32();
        if (!r.ok() || cols != across || rws != across / 2 || cols <= 0 || cols > 8192)
            return nullptr;
        const std::size_t cells = static_cast<std::size_t>(cols) * static_cast<std::size_t>(rws);
        const std::size_t bitBytes = (cells + 7) / 8;
        std::vector<std::uint8_t> bits(bitBytes);
        if (!r.readBytes(bits.data(), bitBytes))
            return nullptr;
        auto chart = std::make_shared<Chart>();
        chart->initAxes(cols);
        chart->ground.resize(cells);
        if (!r.shuffledF32(chart->ground.data(), cells) || !r.atEnd())
            return nullptr;
        chart->sea.resize(cells);
        chart->depth.resize(cells);
        chart->coarse.assign(cells / 4, false);
        for (std::size_t c = 0; c < cells; ++c)
        {
            if (!std::isfinite(chart->ground[c]))
                return nullptr;
            const bool wet = ((bits[c >> 3] >> (c & 7)) & 1u) != 0;
            chart->sea[c] = wet;
            chart->depth[c] = wet ? -chart->ground[c] : 0.F;
        }
        for (int j = 0; j < rws; ++j)
            for (int i = 0; i < cols; ++i)
                if (chart->sea[chart->index(i, j)])
                    chart->coarse[static_cast<std::size_t>(j / 2) * static_cast<std::size_t>(cols / 2) +
                                  static_cast<std::size_t>(i / 2)] = true;
        return chart;
    }

    static bool saveChartToBake(const BakeStore &store, const Chart &chart, const Relief &relief, int level)
    {
        const std::size_t cells = chart.ground.size();
        const std::size_t bitBytes = (cells + 7) / 8;
        std::vector<std::uint8_t> bits(bitBytes, 0);
        for (std::size_t c = 0; c < cells; ++c)
            if (chart.sea[c])
                bits[c >> 3] |= static_cast<std::uint8_t>(1u << (c & 7));
        bakeio::BinWriter w;
        w.i32(chart.columns);
        w.i32(chart.rows);
        w.bytes(bits.data(), bits.size());
        w.shuffledF32(chart.ground.data(), cells);
        return store.saveRaw(BakeStore::seaChartKey(chart.columns, relief), w.buf.data(), w.buf.size(), level);
    }

    struct Entry
    {
        int columns = 0;
        const Relief *raw = nullptr;
        std::weak_ptr<const Relief> owner;
        std::weak_ptr<const Chart> chart;
        bool building = false;
    };
    struct Held
    {
        int columns = 0;
        const Relief *raw = nullptr;
        std::weak_ptr<const Relief> owner;
        std::shared_ptr<const Chart> chart;
        std::size_t bytes = 0;
    };

    std::mutex lock;
    std::condition_variable cv;
    std::vector<Entry> entries;
    std::vector<Held> held;
    std::size_t heldBytes = 0;
    std::size_t budget = 32 * 1024 * 1024;

    void pruneLocked()
    {
        std::erase_if(entries, [](const Entry &e) { return e.owner.expired() || (!e.building && e.chart.expired()); });
        std::erase_if(held, [this](const Held &h) {
            if (!h.owner.expired())
                return false;
            heldBytes -= h.bytes;
            return true;
        });
    }

    void trimLocked()
    {
        while (heldBytes > budget && !held.empty())
        {
            heldBytes -= held.front().bytes;
            held.erase(held.begin());
        }
    }

    void touchLocked(int columns, const std::shared_ptr<const Relief> &relief, const std::shared_ptr<const Chart> &chart)
    {
        for (auto it = held.begin(); it != held.end(); ++it)
            if (it->columns == columns && it->raw == relief.get() && it->owner.lock() == relief)
            {
                Held moved = std::move(*it);
                held.erase(it);
                held.push_back(std::move(moved));
                trimLocked();
                return;
            }
        const std::size_t size = chart->bytes();
        if (size <= budget)
        {
            held.push_back({columns, relief.get(), relief, chart, size});
            heldBytes += size;
            trimLocked();
        }
    }

    std::shared_ptr<const Chart> get(int columns, const std::shared_ptr<const Relief> &relief)
    {
        const Relief *raw = relief.get();
        std::unique_lock<std::mutex> hold(lock);
        while (true)
        {
            pruneLocked();
            bool waiting = false;
            for (const Entry &e : entries)
                if (e.columns == columns && e.raw == raw && e.owner.lock() == relief)
                {
                    if (e.building)
                    {
                        waiting = true;
                        break;
                    }
                    if (auto hit = e.chart.lock())
                    {
                        touchLocked(columns, relief, hit);
                        return hit;
                    }
                }
            if (waiting)
            {
                cv.wait(hold);
                continue;
            }
            entries.push_back({columns, raw, relief, {}, true});
            break;
        }
        hold.unlock();

        auto built = loadChartFromBake(BakeStore::global(), columns, *relief);
        if (!built)
        {
            built = std::make_shared<const Chart>(columns, *relief);
            const auto &store = BakeStore::global();
            if (!store.cacheDir().empty() && !store.hasInReadOnly(BakeStore::seaChartKey(columns, *relief)))
                saveChartToBake(store, *built, *relief, 3);
        }

        hold.lock();
        for (Entry &e : entries)
            if (e.building && e.columns == columns && e.raw == raw && e.owner.lock() == relief)
            {
                e.chart = built;
                e.building = false;
                break;
            }
        touchLocked(columns, relief, built);
        cv.notify_all();
        return built;
    }

    void setBudget(std::size_t bytes)
    {
        const std::lock_guard<std::mutex> hold(lock);
        budget = bytes;
        pruneLocked();
        trimLocked();
    }

    void clear()
    {
        const std::lock_guard<std::mutex> hold(lock);
        held.clear();
        heldBytes = 0;
        pruneLocked();
    }
};

Sea::ChartCache &Sea::chartCache()
{
    static ChartCache &cache = *new ChartCache;
    return cache;
}

std::shared_ptr<const Sea::Chart> Sea::chartFor(int columns, const std::shared_ptr<const Relief> &relief)
{
    return chartCache().get(columns, relief);
}

void Sea::setChartCacheBytes(std::size_t bytes) { chartCache().setBudget(bytes); }
void Sea::clearChartCache() { chartCache().clear(); }

bool bakeSeaChart(const BakeStore &store, int columns, const std::shared_ptr<const Relief> &relief, int level)
{
    if (!relief || columns <= 0 || columns % 2 != 0)
        return false;
    const auto chart = Sea::chartFor(columns, relief);
    return Sea::ChartCache::saveChartToBake(store, *chart, *relief, level);
}

void Sea::work()
{
    using Clock = std::chrono::steady_clock;
    const Clock::time_point begin = Clock::now();
    const auto chart = chartFor(m_settings.columns, m_relief);
    const int columns = chart->columns, rows = chart->rows;
    const Vec zero = direction(std::clamp(m_latitudeDeg, -90.0, 90.0) * kRad, m_longitudeDeg * kRad);
    const WaterGrid grid = WaterGrid::globe(columns, rows);
    const bool fits = m_source.craterRadiusM <= 0 || m_source.craterRadiusM >= m_settings.cellsPerRadius * grid.rowM;
    std::shared_ptr<Estimate> estimate;
    if (!fits && m_source.cavityRadiusM > 0)
    {
        estimate = std::make_shared<Estimate>(*chart, grid, zero, m_source.cavityRadiusM,
                                              std::max(m_scenario.waterDepthM, 1.0), m_scenario.diameterM);
        estimate->shelter(*chart, m_relief, zero, m_progress.until, m_cancel);
    }
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        m_chart = chart;
        m_estimate = estimate;
        if (m_source.cavityRadiusM > 0)
            m_progress.craterWave = fits ? CraterWave::Simulated : CraterWave::Estimated;
    }

    const auto each = [threads = std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 1)](int lines, const std::function<void(int)> &work) {
        parallel(
            threads, lines,
            [&](int from, int to) {
                for (int j = from; j < to; ++j)
                    work(j);
            },
            8);
    };
    ShallowWater water(grid, chart->ground, chart->depth);
    {
        std::vector<float> spin(chart->sea.size());
        each(rows, [&](int j) {
            for (int i = 0; i < columns; ++i)
                spin[chart->index(i, j)] = static_cast<float>(2 * kEarthTurn * chart->center(i, j).z);
        });
        water.setSpin(spin);
    }
    Source source(*chart, m_source, zero, water, fits);
    std::optional<Pressure> pressure;
    if (m_source.pressure)
        pressure.emplace(
            m_source.pressure,
            [&](int i, int j) { return kEarthRadiusM * angleBetween(zero, chart->center(i, j)); },
            chart->sea, columns, rows);
    const double until = m_progress.until, startM3 = water.volume();

    int count = 0;
    std::vector<std::vector<float>> half(static_cast<std::size_t>(rows / 2), std::vector<float>(static_cast<std::size_t>(columns / 2)));
    std::vector<Snapshot::RowPack> packedRows(static_cast<std::size_t>(rows / 2));
    const auto record = [&](bool last) {
        auto snapshot = std::make_shared<Snapshot>();
        snapshot->seconds = water.seconds();
        each(rows / 2, [&](int j) {
            std::vector<float> &row = half[static_cast<std::size_t>(j)];
            for (int i = 0; i < columns / 2; ++i)
            {
                double sum = 0;
                int cells = 0;
                const bool wet = chart->coarse[static_cast<std::size_t>(j) * row.size() + static_cast<std::size_t>(i)];
                for (int k = 0; k < 4; ++k)
                    if (const int x = 2 * i + k % 2, y = 2 * j + k / 2; chart->sea[chart->index(x, y)] == wet)
                        sum += wet ? water.surface(x, y) : water.depth(x, y), ++cells;
                row[static_cast<std::size_t>(i)] = static_cast<float>(sum / cells);
            }
            Snapshot::packRow(row, packedRows[static_cast<std::size_t>(j)]);
        });
        const int halfCols = columns / 2;
        for (const Snapshot::RowPack &pack : packedRows)
            snapshot->append(pack, halfCols);
        snapshot->codes.shrink_to_fit();
        // Taking stock reads the whole globe, so not every time.
        const bool stock = count++ % 5 == 0 || last;
        std::shared_ptr<Extremes> extremes;
        double energyJ = 0, errorM3 = 0;
        if (stock)
        {
            extremes = std::make_shared<Extremes>();
            for (std::vector<float> *f : {&extremes->peak, &extremes->peakTime, &extremes->arrival})
                f->resize(chart->sea.size());
            each(rows, [&](int j) {
                for (int i = 0; i < columns; ++i)
                {
                    const std::size_t c = chart->index(i, j);
                    extremes->peak[c] = static_cast<float>(water.peak(i, j));
                    extremes->peakTime[c] = static_cast<float>(water.peakSeconds(i, j));
                    extremes->arrival[c] = static_cast<float>(water.arrival(i, j));
                }
            });
            energyJ = water.energy().sum();
            errorM3 = water.volume() + source.aloftM3 - startM3;
        }
        const std::lock_guard<std::mutex> hold(m_lock);
        m_progress.seconds = water.seconds();
        m_progress.bytes += snapshot->bytes();
        m_progress.finished = last;
        m_progress.workSeconds = std::chrono::duration<double>(Clock::now() - begin).count();
        m_snapshots.push_back(std::move(snapshot));
        if (stock)
        {
            m_extremes = std::move(extremes);
            m_progress.waterM3 = startM3;
            m_progress.waterErrorM3 = errorM3;
            m_progress.energyJ = energyJ;
            m_progress.greatestEnergyJ = std::max(m_progress.greatestEnergyJ, energyJ);
        }
    };

    record(false);
    double next = m_settings.snapshotSeconds;
    const bool idle = !pressure && source.cells.empty(); // only an estimate to show
    while (!m_cancel && !idle && water.seconds() < until)
    {
        const double now = water.seconds();
        source.act(water, now);
        if (pressure && now < m_source.pressureSeconds + 60)
            pressure->act(water, now, m_source.pressureSeconds);
        water.step(std::min({source.longestStep(now), until - now, m_settings.snapshotSeconds}));
        if (water.seconds() >= next && water.seconds() < until)
        {
            record(false);
            next += m_settings.snapshotSeconds;
        }
    }
    if (!m_cancel)
        record(true);
    if (idle)
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        m_progress.seconds = until;
    }
}

std::shared_ptr<const Sea::Raster> Sea::raster(int columns, int rows) const
{
    std::shared_ptr<const Chart> chart;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        if (m_raster && m_raster->columns == columns && m_raster->rows == rows)
            return m_raster;
        chart = m_chart;
    }
    if (!chart)
        return nullptr;
    auto out = std::make_shared<Raster>(Raster{columns, rows, {}, {}});
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < columns; ++i)
        {
            const auto [x, y] = chart->find(((j + 0.5) / rows - 0.5) * 180, ((i + 0.5) / columns - 0.5) * 360);
            // Rounding to float must not carry a point over the edge.
            out->x.push_back(std::min(static_cast<float>(x), std::nextafter(static_cast<float>(chart->columns), 0.F)));
            out->y.push_back(std::min(static_cast<float>(y), std::nextafter(static_cast<float>(chart->rows), 0.F)));
        }
    const std::lock_guard<std::mutex> hold(m_lock);
    m_raster = out;
    return out;
}

namespace
{
// The two moments either side of a time, and how far it is from the first to the second.
template <class List> auto around(const List &list, double seconds)
{
    const auto after =
        std::upper_bound(list.begin(), list.end(), seconds, [](double t, const auto &s) { return t < s->seconds; });
    const auto b = after == list.end() ? list.back() : *after;
    const auto a = after == list.begin() ? b : *(after - 1);
    const double gap = b->seconds - a->seconds;
    return std::tuple(a, b, gap > 0 ? (seconds - a->seconds) / gap : 0.0);
}
} // namespace

double Sea::heightAt(double latitudeDeg, double longitudeDeg, double seconds) const
{
    std::shared_ptr<const Chart> chart;
    std::shared_ptr<const Estimate> estimate;
    std::shared_ptr<const Snapshot> a, b;
    double share = 0;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        if (m_snapshots.empty() || !(seconds > 0))
            return 0;
        chart = m_chart, estimate = m_estimate;
        std::tie(a, b, share) = around(m_snapshots, seconds);
    }
    const auto [x, y] = chart->find(latitudeDeg, longitudeDeg);
    return chart->height(x, y, estimate.get(), seconds,
                         [&](std::size_t c) { return a->get(c) + share * (b->get(c) - a->get(c)); });
}

void Sea::heights(double seconds, int columns, int rows, std::vector<float> &out, bool withCrest) const
{
    out.assign(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows), 0.F);
    const std::shared_ptr<const Raster> map = raster(columns, rows);
    std::shared_ptr<const Chart> chart;
    std::shared_ptr<const Estimate> estimate;
    std::shared_ptr<const Snapshot> a, b;
    double share = 0;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        if (m_snapshots.empty() || !(seconds > 0))
            return;
        chart = m_chart, estimate = withCrest ? m_estimate : nullptr;
        std::tie(a, b, share) = around(m_snapshots, seconds);
    }
    std::vector<float> now(chart->coarse.size());
    for (std::size_t c = 0; c < now.size(); ++c)
        now[c] = static_cast<float>((1 - share) * a->get(c) + share * b->get(c));
    for (std::size_t p = 0; p < out.size(); ++p)
        out[p] = static_cast<float>(
            chart->height(map->x[p], map->y[p], estimate.get(), seconds, [&](std::size_t c) { return now[c]; }));
}

Sea::Crest Sea::crest(int columns, int rows) const
{
    Crest out;
    const std::shared_ptr<const Raster> map = raster(columns, rows);
    std::shared_ptr<const Chart> chart;
    std::shared_ptr<const Estimate> estimate;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        chart = m_chart, estimate = m_estimate;
    }
    if (!estimate || !map)
        return out;
    out.periodSeconds = estimate->period();
    const std::size_t points = map->x.size();
    out.seconds.assign(points, -1.F), out.metres.assign(points, 0.F);
    for (std::size_t p = 0; p < points; ++p)
        if (const std::size_t c = chart->index(static_cast<int>(map->x[p]), static_cast<int>(map->y[p]));
            estimate->reached[c])
        {
            const auto between = [&](const auto &get) {
                return static_cast<float>(
                    Chart::blend(map->x[p], map->y[p], chart->columns, chart->rows, estimate->reached, get));
            };
            out.seconds[p] = between([&](std::size_t k) { return estimate->seconds[k]; });
            out.metres[p] = between([&](std::size_t k) { return estimate->height(k, chart->depth[k]).best; });
        }
    return out;
}

void Sea::peaks(int columns, int rows, std::vector<float> &peakM, std::vector<float> &arrivalSeconds) const
{
    peakM.assign(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows), 0.F);
    arrivalSeconds.assign(peakM.size(), -1.F);
    const std::shared_ptr<const Raster> map = raster(columns, rows);
    std::shared_ptr<const Chart> chart;
    std::shared_ptr<const Estimate> estimate;
    std::shared_ptr<const Extremes> extremes;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        chart = m_chart, estimate = m_estimate, extremes = m_extremes;
    }
    if (!extremes || !map)
        return;
    for (std::size_t p = 0; p < peakM.size(); ++p)
    {
        const std::size_t c = chart->index(static_cast<int>(map->x[p]), static_cast<int>(map->y[p]));
        peakM[p] = static_cast<float>(Chart::blend(map->x[p], map->y[p], chart->columns, chart->rows, chart->sea,
                                                   [&](std::size_t k) { return extremes->peak[k]; }));
        arrivalSeconds[p] = extremes->arrival[c];
        if (const double crater = estimate && chart->sea[c] ? estimate->height(c, chart->depth[c]).best : 0;
            crater > 0.01)
        {
            if (arrivalSeconds[p] < 0 || estimate->seconds[c] < arrivalSeconds[p] || peakM[p] < 0.1 * crater)
                arrivalSeconds[p] = estimate->seconds[c];
            peakM[p] = std::max(peakM[p], static_cast<float>(crater));
        }
    }
}

std::vector<float> Sea::shores(int columns, int rows, const std::vector<float> &peakM) const
{
    std::vector<float> out(peakM.size(), -1.F);
    const std::shared_ptr<const Raster> map = raster(columns, rows);
    std::shared_ptr<const Chart> chart;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        chart = m_chart;
    }
    if (!chart || !map || map->x.size() != peakM.size())
        return out;
    const auto cell = [&](int i, int j) {
        const std::size_t p = static_cast<std::size_t>(j) * static_cast<std::size_t>(columns) + static_cast<std::size_t>((i + columns) % columns);
        return chart->index(static_cast<int>(map->x[p]), static_cast<int>(map->y[p]));
    };
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < columns; ++i)
        {
            const std::size_t p = static_cast<std::size_t>(j) * static_cast<std::size_t>(columns) + static_cast<std::size_t>(i), c = cell(i, j);
            bool land = false;
            for (int up = std::max(j - 1, 0); up <= std::min(j + 1, rows - 1) && !land; ++up)
                for (int side = i - 1; side <= i + 1 && !land; ++side)
                    land = !chart->sea[cell(side, up)];
            if (chart->sea[c] && land && peakM[p] > 0)
                out[p] = static_cast<float>(ashore(peakM[p], chart->depth[c]));
        }
    return out;
}

SeaAt Sea::at(double latitudeDeg, double longitudeDeg) const
{
    SeaAt out;
    out.place = m_relief->at(latitudeDeg, longitudeDeg);
    out.coastLatitudeDeg = latitudeDeg, out.coastLongitudeDeg = longitudeDeg;
    const Vec here = direction(std::clamp(latitudeDeg, -90.0, 90.0) * kRad, longitudeDeg * kRad);
    if (!out.place.ocean)
    {
        // The nearest point of the nearest cell of sea on the relief map, looking further and further out.
        const double cell = 180.0 / m_relief->rows();
        double nearest = 1e9;
        for (double reach = 2; reach <= 128 && nearest > reach * kRad; reach *= 4)
            for (int j = static_cast<int>((latitudeDeg + 90 - reach) / cell);
                 j <= static_cast<int>((latitudeDeg + 90 + reach) / cell); ++j)
            {
                if (j < 0 || j >= m_relief->rows())
                    continue;
                const double lat = std::clamp(latitudeDeg, j * cell - 90, (j + 1) * cell - 90);
                const double wide = std::min(180.0, reach / std::max(std::cos(lat * kRad), 1e-3));
                for (int i = static_cast<int>(std::floor((longitudeDeg + 180 - wide) / cell));
                     i <= static_cast<int>(std::floor((longitudeDeg + 180 + wide) / cell)); ++i)
                    if (m_relief->cell(i, j).ocean)
                    {
                        const double lon = std::clamp(longitudeDeg, i * cell - 180, (i + 1) * cell - 180);
                        if (const double away = angleBetween(here, direction(lat * kRad, lon * kRad)); away < nearest)
                            nearest = away, out.coastLatitudeDeg = lat, out.coastLongitudeDeg = lon;
                    }
            }
        out.coastKm = nearest * kEarthRadiusM / 1000;
        out.coastLongitudeDeg -= 360 * std::floor(out.coastLongitudeDeg / 360 + 0.5);
    }

    std::shared_ptr<const Chart> chart;
    std::shared_ptr<const Estimate> estimate;
    std::shared_ptr<const Extremes> extremes;
    std::vector<std::shared_ptr<const Snapshot>> film;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        chart = m_chart, estimate = m_estimate, extremes = m_extremes;
        film.assign(m_snapshots.begin(), m_snapshots.end());
    }
    if (!extremes)
        return out;
    if (!out.place.ocean)
    {
        const auto [x, y] = chart->find(latitudeDeg, longitudeDeg);
        if (const std::size_t c = chart->index(static_cast<int>(x), std::min(static_cast<int>(y), chart->rows - 1));
            !chart->sea[c])
            out.floodM = extremes->peak[c];
    }
    const auto [x, y] = chart->find(out.coastLatitudeDeg, out.coastLongitudeDeg);
    const auto cell = chart->nearestSea(x, y);
    if (!cell)
        return out;
    const std::size_t c = chart->index(cell->first, cell->second);
    out.seaDepthM = chart->depth[c];
    const double peak = extremes->peak[c];
    out.peakM = {peak, peak, peak};
    if (extremes->arrival[c] >= 0)
        out.arrivalSeconds = extremes->arrival[c], out.peakSeconds = extremes->peakTime[c];
    const double enough = before(SeaAt::kHighM, out.seaDepthM);
    if (peak >= enough)
    {
        // The recording has half the detail, so it can miss a wave that only just gets this high.
        out.highSeconds = out.peakSeconds;
        const std::size_t half = static_cast<std::size_t>(cell->second / 2) * static_cast<std::size_t>(chart->columns / 2) +
                                 static_cast<std::size_t>(cell->first / 2);
        const auto first = std::find_if(film.begin(), film.end(), [&](const auto &s) { return s->get(half) >= enough; });
        if (chart->coarse[half] && first != film.end())
            out.highSeconds = std::min(out.highSeconds, (*first)->seconds);
    }
    if (const Range crater = estimate ? estimate->height(c, out.seaDepthM) : Range{}; crater.best > 0.01)
    {
        if (out.arrivalSeconds < 0 || estimate->seconds[c] < out.arrivalSeconds || peak < 0.1 * crater.best)
            out.arrivalSeconds = estimate->seconds[c];
        if (crater.best > peak)
            out.peakSeconds = estimate->seconds[c] + estimate->period() / 4;
        if (crater.best >= enough && (out.highSeconds < 0 || estimate->seconds[c] < out.highSeconds))
            out.highSeconds = estimate->seconds[c];
        out.peakM = {std::max(peak, crater.low), std::max(peak, crater.best), std::max(peak, crater.high)};
    }
    // Against the tsunami of 2011 the best estimate is 0.9 of what surveys found on open coasts, with a scatter of 1.6
    // times, which is the upper end here. In harbours the wave is hardly higher than at sea, which is the lower end.
    out.shoreM = {out.peakM.low, ashore(out.peakM.best, out.seaDepthM), 1.6 * ashore(out.peakM.high, out.seaDepthM)};
    out.inlandKm = runsInland(out.shoreM.best) / 1000;
    return out;
}

namespace
{
// Global log scale for tsunami wave snapshots: zero below 5 cm (shader floor is 10 cm), ~5% step up to km.
constexpr float kSeaSnapDeadM = 0.05f;
constexpr float kSeaSnapRefM = 0.08f;
constexpr float kSeaSnapGain = 20.f;

std::int16_t encodeSeaHeight(float h)
{
    const float a = std::abs(h);
    if (!(a >= kSeaSnapDeadM))
        return 0;
    const long q = std::lround(std::copysign(std::log1p((a - kSeaSnapDeadM) / kSeaSnapRefM) * kSeaSnapGain, h));
    return static_cast<std::int16_t>(std::clamp(q, -32767L, 32767L));
}

float decodeSeaHeight(std::int16_t q)
{
    if (q == 0)
        return 0.f;
    const float a = kSeaSnapDeadM + kSeaSnapRefM * std::expm1(std::abs(static_cast<float>(q)) / kSeaSnapGain);
    return q < 0 ? -a : a;
}
} // namespace

bool BakeStore::saveSea(const BakeKey &key, const Sea &sea, int level, bool thin) const
{
    using namespace bakeio;
    std::shared_ptr<const Sea::Chart> chart;
    std::shared_ptr<const Sea::Estimate> est;
    std::shared_ptr<const Sea::Extremes> ext;
    std::vector<std::shared_ptr<const Sea::Snapshot>> snaps;
    SeaProgress prog;
    {
        const std::lock_guard<std::mutex> hold(sea.m_lock);
        if (!sea.m_progress.finished || !sea.m_chart || !sea.m_extremes || sea.m_snapshots.empty())
            return false;
        chart = sea.m_chart;
        est = sea.m_estimate;
        ext = sea.m_extremes;
        snaps = sea.m_snapshots;
        prog = sea.m_progress;
    }

    const int cols = chart->columns, rows = chart->rows;
    const std::size_t cells = static_cast<std::size_t>(cols) * static_cast<std::size_t>(rows);
    const int halfCols = cols / 2, halfRows = rows / 2;
    if (ext->peak.size() != cells || ext->peakTime.size() != cells || ext->arrival.size() != cells)
        return false;

    BinWriter w;
    w.i32(cols);
    w.i32(rows);
    w.f64(prog.seconds);
    w.f64(prog.until);
    w.u8(static_cast<std::uint8_t>(prog.craterWave));
    w.f64(prog.cellM);
    w.f64(prog.waterM3);
    w.f64(prog.waterErrorM3);
    w.f64(prog.energyJ);
    w.f64(prog.greatestEnergyJ);

    // Extremes: only store cells with any wave activity (peak > 0 or arrival >= 0).
    const std::size_t maskBytes = (cells + 7) / 8;
    std::vector<std::uint8_t> extMask(maskBytes, 0);
    std::vector<std::size_t> activeExt;
    activeExt.reserve(cells);
    for (std::size_t c = 0; c < cells; ++c)
        if (ext->peak[c] > 0.f || ext->arrival[c] >= 0.f)
        {
            extMask[c >> 3] |= static_cast<std::uint8_t>(1u << (c & 7));
            activeExt.push_back(c);
        }
    w.bytes(extMask.data(), maskBytes);
    const std::size_t E = activeExt.size();
    std::vector<std::uint16_t> peak16(E), peakT16(E), arr16(E);
    const auto packTime = [](float s) -> std::uint16_t {
        if (!(s >= 0.f))
            return 65535u;
        return static_cast<std::uint16_t>(std::min<long>(std::lround(s * 0.5f), 65534L));
    };
    for (std::size_t i = 0; i < E; ++i)
    {
        const std::size_t c = activeExt[i];
        peak16[i] = f32ToF16(std::min(ext->peak[c], 65000.f));
        peakT16[i] = packTime(ext->peakTime[c]);
        arr16[i] = packTime(ext->arrival[c]);
    }
    w.shuffledU16(peak16.data(), E);
    w.shuffledU16(peakT16.data(), E);
    w.shuffledU16(arr16.data(), E);

    // Optional Estimate (crater wave too narrow for the grid).
    w.u8(est ? 1u : 0u);
    if (est)
    {
        if (est->reached.size() != cells || est->seconds.size() != cells || est->distance.size() != cells ||
            est->limit.size() != cells || est->share.size() != cells)
            return false;
        w.f64(est->cavityM);
        w.f64(est->depthM);
        w.f64(est->asteroidM);
        std::vector<std::uint8_t> reachMask(maskBytes, 0);
        std::vector<std::size_t> reachIdx;
        reachIdx.reserve(cells);
        for (std::size_t c = 0; c < cells; ++c)
            if (est->reached[c])
            {
                reachMask[c >> 3] |= static_cast<std::uint8_t>(1u << (c & 7));
                reachIdx.push_back(c);
            }
        w.bytes(reachMask.data(), maskBytes);
        const std::size_t R = reachIdx.size();
        std::vector<std::uint16_t> eSec(R), eDistKm(R), eLim(R), eShare(R);
        for (std::size_t i = 0; i < R; ++i)
        {
            const std::size_t c = reachIdx[i];
            eSec[i] = packTime(est->seconds[c]);
            eDistKm[i] = f32ToF16(est->distance[c] * 1e-3f);
            eLim[i] = f32ToF16(std::min(est->limit[c], 65000.f));
            eShare[i] = static_cast<std::uint16_t>(std::clamp<long>(std::lround(est->share[c] * 65535.f), 0L, 65535L));
        }
        w.shuffledU16(eSec.data(), R);
        w.shuffledU16(eDistKm.data(), R);
        w.shuffledU16(eLim.data(), R);
        w.shuffledU16(eShare.data(), R);
    }

    // Select snapshots: keep full early detail, thin gradually over 24 hours.
    std::vector<std::size_t> keep;
    if (!thin || snaps.size() <= 40)
    {
        keep.resize(snaps.size());
        for (std::size_t i = 0; i < snaps.size(); ++i)
            keep[i] = i;
    }
    else
    {
        double lastKeepT = -1e9;
        for (std::size_t i = 0; i < snaps.size(); ++i)
        {
            const double t = snaps[i]->seconds;
            const double step = t <= 3600.0 ? 180.0 : t <= 14400.0 ? 360.0 : 540.0;
            if (i == 0 || i + 1 == snaps.size() || t - lastKeepT >= step - 1.0)
            {
                keep.push_back(i);
                lastKeepT = t;
            }
        }
    }

    const std::size_t K = keep.size();
    // For fine desktop runs (cols >= 2304), downsample animation snapshots 2x2 to 576x288 (same map resolution as 1152)
    // while Extremes stay at full 2304 resolution for exact coastal heights and arrival times.
    const int ds = (thin && cols >= 2304 && halfCols % 2 == 0 && halfRows % 2 == 0) ? 2 : 1;
    const int snapCols = halfCols / ds, snapRows = halfRows / ds;
    const std::size_t snapCells = static_cast<std::size_t>(snapCols) * static_cast<std::size_t>(snapRows);
    const auto sampleSnap = [&](const Sea::Snapshot &s, std::size_t sc) -> float {
        if (ds == 1)
            return s.get(sc);
        const int x = static_cast<int>(sc % static_cast<std::size_t>(snapCols));
        const int y = static_cast<int>(sc / static_cast<std::size_t>(snapCols));
        float sum = 0.f;
        int wet = 0;
        for (int dy = 0; dy < 2; ++dy)
            for (int dx = 0; dx < 2; ++dx)
            {
                const std::size_t hc = static_cast<std::size_t>(2 * y + dy) * static_cast<std::size_t>(halfCols) +
                                       static_cast<std::size_t>(2 * x + dx);
                if (chart->coarse[hc])
                    sum += s.get(hc), ++wet;
            }
        return wet > 0 ? sum / static_cast<float>(wet) : 0.f;
    };

    const std::size_t snapMaskBytes = (snapCells + 7) / 8;
    std::vector<std::uint8_t> snapMask(snapMaskBytes, 0);
    std::vector<std::uint8_t> everActive(snapCells, 0);
    for (std::size_t idx : keep)
    {
        const Sea::Snapshot &s = *snaps[idx];
        for (std::size_t c = 0; c < snapCells; ++c)
            if (!everActive[c] && encodeSeaHeight(sampleSnap(s, c)) != 0)
                everActive[c] = 1;
    }
    std::vector<std::size_t> activeSnap;
    activeSnap.reserve(snapCells);
    for (std::size_t c = 0; c < snapCells; ++c)
        if (everActive[c])
        {
            snapMask[c >> 3] |= static_cast<std::uint8_t>(1u << (c & 7));
            activeSnap.push_back(c);
        }

    w.u8(static_cast<std::uint8_t>(ds));
    w.u32(static_cast<std::uint32_t>(K));
    for (std::size_t idx : keep)
        w.f64(snaps[idx]->seconds);
    w.bytes(snapMask.data(), snapMaskBytes);

    const std::size_t A = activeSnap.size();
    if (A > 0)
    {
        std::vector<std::int16_t> prev(A, 0);
        std::vector<std::uint16_t> del(K * A);
        for (std::size_t k = 0; k < K; ++k)
        {
            const Sea::Snapshot &s = *snaps[keep[k]];
            for (std::size_t a = 0; a < A; ++a)
            {
                const std::int16_t cur = encodeSeaHeight(sampleSnap(s, activeSnap[a]));
                del[k * A + a] = zigzag16(static_cast<std::int16_t>(cur - prev[a]));
                prev[a] = cur;
            }
        }
        w.shuffledU16(del.data(), K * A);
    }
    return saveRaw(key, w.buf.data(), w.buf.size(), level);
}

std::shared_ptr<Sea> BakeStore::loadSea(const BakeKey &key, const Scenario &scenario, double latitudeDeg,
                                        double longitudeDeg, const std::shared_ptr<const Relief> &relief,
                                        const SeaSettings &settings) const
{
    using namespace bakeio;
    if (!relief)
        return nullptr;
    std::vector<std::uint8_t> raw;
    if (!loadRaw(key, 512ull * 1024 * 1024, raw))
        return nullptr;
    BinReader r(raw.data(), raw.size());

    const int cols = r.i32(), rows = r.i32();
    if (!r.ok() || cols != settings.columns || cols <= 0 || cols > 8192 || cols % 4 != 0 || rows != cols / 2)
        return nullptr;
    const std::size_t cells = static_cast<std::size_t>(cols) * static_cast<std::size_t>(rows);
    const int halfCols = cols / 2, halfRows = rows / 2;

    SeaProgress prog;
    prog.seconds = r.f64();
    prog.until = r.f64();
    const std::uint8_t cw = r.u8();
    prog.cellM = r.f64();
    prog.waterM3 = r.f64();
    prog.waterErrorM3 = r.f64();
    prog.energyJ = r.f64();
    prog.greatestEnergyJ = r.f64();
    prog.finished = true;
    if (!r.ok() || cw > 2 ||
        !allFinite(prog.seconds, prog.until, prog.cellM, prog.waterM3, prog.waterErrorM3, prog.energyJ, prog.greatestEnergyJ))
        return nullptr;
    prog.craterWave = static_cast<CraterWave>(cw);

    const std::size_t maskBytes = (cells + 7) / 8;
    std::vector<std::uint8_t> extMask(maskBytes);
    if (!r.readBytes(extMask.data(), maskBytes))
        return nullptr;
    std::vector<std::size_t> activeExt;
    activeExt.reserve(cells);
    for (std::size_t c = 0; c < cells; ++c)
        if ((extMask[c >> 3] & (1u << (c & 7))) != 0)
            activeExt.push_back(c);
    const std::size_t E = activeExt.size();
    if (r.remaining() < E * 6)
        return nullptr;
    std::vector<std::uint16_t> peak16(E), peakT16(E), arr16(E);
    if (!r.shuffledU16(peak16.data(), E) || !r.shuffledU16(peakT16.data(), E) || !r.shuffledU16(arr16.data(), E))
        return nullptr;

    auto ext = std::make_shared<Sea::Extremes>();
    ext->peak.assign(cells, 0.f);
    ext->peakTime.assign(cells, -1.f);
    ext->arrival.assign(cells, -1.f);
    const auto unpackTime = [](std::uint16_t v) -> float { return v == 65535u ? -1.f : static_cast<float>(v) * 2.f; };
    for (std::size_t i = 0; i < E; ++i)
    {
        const std::size_t c = activeExt[i];
        const float pk = f16ToF32(peak16[i]);
        if (!std::isfinite(pk) || pk < 0.f)
            return nullptr;
        ext->peak[c] = pk;
        ext->peakTime[c] = unpackTime(peakT16[i]);
        ext->arrival[c] = unpackTime(arr16[i]);
    }

    std::shared_ptr<Sea::Estimate> est;
    const std::uint8_t hasEst = r.u8();
    if (!r.ok() || hasEst > 1)
        return nullptr;
    if (hasEst != 0)
    {
        est = std::make_shared<Sea::Estimate>();
        est->cavityM = r.f64();
        est->depthM = r.f64();
        est->asteroidM = r.f64();
        if (!r.ok() || !allFinite(est->cavityM, est->depthM, est->asteroidM))
            return nullptr;
        std::vector<std::uint8_t> reachMask(maskBytes);
        if (!r.readBytes(reachMask.data(), maskBytes))
            return nullptr;
        est->reached.assign(cells, false);
        std::vector<std::size_t> reachIdx;
        reachIdx.reserve(cells);
        for (std::size_t c = 0; c < cells; ++c)
            if ((reachMask[c >> 3] & (1u << (c & 7))) != 0)
            {
                est->reached[c] = true;
                reachIdx.push_back(c);
            }
        const std::size_t R = reachIdx.size();
        if (r.remaining() < R * 8)
            return nullptr;
        std::vector<std::uint16_t> eSec(R), eDistKm(R), eLim(R), eShare(R);
        if (!r.shuffledU16(eSec.data(), R) || !r.shuffledU16(eDistKm.data(), R) ||
            !r.shuffledU16(eLim.data(), R) || !r.shuffledU16(eShare.data(), R))
            return nullptr;
        est->seconds.assign(cells, -1.f);
        est->distance.assign(cells, -1.f);
        est->limit.assign(cells, 0.f);
        est->share.assign(cells, 0.f);
        for (std::size_t i = 0; i < R; ++i)
        {
            const std::size_t c = reachIdx[i];
            const float dk = f16ToF32(eDistKm[i]), lm = f16ToF32(eLim[i]);
            if (!allFinite(dk, lm) || dk < 0.f || lm < 0.f)
                return nullptr;
            est->seconds[c] = unpackTime(eSec[i]);
            est->distance[c] = dk * 1000.f;
            est->limit[c] = lm;
            est->share[c] = static_cast<float>(eShare[i]) / 65535.f;
        }
    }

    const int ds = r.u8();
    if (!r.ok() || (ds != 1 && ds != 2) || (ds == 2 && (halfCols % 2 != 0 || halfRows % 2 != 0)))
        return nullptr;
    const int snapCols = halfCols / ds, snapRows = halfRows / ds;
    const std::size_t snapCells = static_cast<std::size_t>(snapCols) * static_cast<std::size_t>(snapRows);

    std::size_t K = 0;
    if (!r.readCount(K, 4000, 8) || K == 0)
        return nullptr;
    std::vector<double> times(K);
    for (std::size_t k = 0; k < K; ++k)
    {
        times[k] = r.f64();
        if (!r.ok() || !std::isfinite(times[k]) || (k > 0 && times[k] < times[k - 1]))
            return nullptr;
    }

    const std::size_t snapMaskBytes = (snapCells + 7) / 8;
    std::vector<std::uint8_t> snapMask(snapMaskBytes);
    if (!r.readBytes(snapMask.data(), snapMaskBytes))
        return nullptr;
    std::vector<std::size_t> activeSnap;
    activeSnap.reserve(snapCells);
    for (std::size_t c = 0; c < snapCells; ++c)
        if ((snapMask[c >> 3] & (1u << (c & 7))) != 0)
            activeSnap.push_back(c);
    const std::size_t A = activeSnap.size();
    if (A > 0 && (K > std::numeric_limits<std::size_t>::max() / A || r.remaining() != K * A * 2))
        return nullptr;
    if (A == 0 && !r.atEnd())
        return nullptr;

    std::vector<std::uint16_t> del(K * A);
    if (A > 0 && !r.shuffledU16(del.data(), K * A))
        return nullptr;
    if (!r.atEnd())
        return nullptr;

    std::vector<std::vector<std::int16_t>> qFrames(K);
    if (A > 0)
    {
        std::vector<std::int16_t> acc(A, 0);
        for (std::size_t k = 0; k < K; ++k)
        {
            qFrames[k].resize(A);
            for (std::size_t a = 0; a < A; ++a)
            {
                acc[a] = static_cast<std::int16_t>(acc[a] + unzigzag16(del[k * A + a]));
                qFrames[k][a] = acc[a];
            }
        }
    }

    std::vector<std::shared_ptr<const Sea::Snapshot>> snaps(K);
    const int threads = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 1, 1, 8);
    parallel(threads, static_cast<int>(K), [&](int from, int to) {
        std::vector<float> coarseGrid(snapCells, 0.f);
        std::vector<float> rowBuf(static_cast<std::size_t>(halfCols));
        Sea::Snapshot::RowPack pack;
        for (int ki = from; ki < to; ++ki)
        {
            const std::size_t k = static_cast<std::size_t>(ki);
            auto s = std::make_shared<Sea::Snapshot>();
            s->seconds = times[k];
            s->columns = halfCols;
            if (A > 0)
            {
                for (std::size_t a = 0; a < A; ++a)
                    coarseGrid[activeSnap[a]] = decodeSeaHeight(qFrames[k][a]);
            }
            for (int y = 0; y < halfRows; ++y)
            {
                if (ds == 1)
                {
                    const float *src = &coarseGrid[static_cast<std::size_t>(y) * static_cast<std::size_t>(halfCols)];
                    rowBuf.assign(src, src + halfCols);
                }
                else
                {
                    const float fy = (static_cast<float>(y) + 0.5f) * 0.5f - 0.5f;
                    const int y0 = std::clamp(static_cast<int>(std::floor(fy)), 0, snapRows - 1);
                    const int y1 = std::min(y0 + 1, snapRows - 1);
                    const float wy = std::clamp(fy - static_cast<float>(y0), 0.f, 1.f);
                    const float *r0 = &coarseGrid[static_cast<std::size_t>(y0) * static_cast<std::size_t>(snapCols)];
                    const float *r1 = &coarseGrid[static_cast<std::size_t>(y1) * static_cast<std::size_t>(snapCols)];
                    for (int x = 0; x < halfCols; ++x)
                    {
                        const float fx = (static_cast<float>(x) + 0.5f) * 0.5f - 0.5f;
                        const int x0 = (static_cast<int>(std::floor(fx)) + snapCols) % snapCols;
                        const int x1 = (x0 + 1) % snapCols;
                        const float wx = fx - std::floor(fx);
                        const float top = r0[x0] * (1.f - wx) + r0[x1] * wx;
                        const float bot = r1[x0] * (1.f - wx) + r1[x1] * wx;
                        rowBuf[static_cast<std::size_t>(x)] = top * (1.f - wy) + bot * wy;
                    }
                }
                Sea::Snapshot::packRow(rowBuf, pack);
                s->append(pack, halfCols);
            }
            s->codes.shrink_to_fit();
            snaps[k] = std::move(s);
            if (A > 0)
                for (std::size_t a = 0; a < A; ++a)
                    coarseGrid[activeSnap[a]] = 0.f;
        }
    }, 1);

    std::size_t totalBytes = 0;
    for (const auto &s : snaps)
        totalBytes += s->bytes();
    prog.bytes = totalBytes;

    std::shared_ptr<Sea> out(new Sea);
    out->m_scenario = scenario;
    out->m_latitudeDeg = latitudeDeg;
    out->m_longitudeDeg = longitudeDeg;
    out->m_relief = relief;
    out->m_settings = settings;
    out->m_chart = Sea::chartFor(cols, relief);
    out->m_estimate = std::move(est);
    out->m_extremes = std::move(ext);
    out->m_snapshots = std::move(snaps);
    out->m_progress = prog;
    return out;
}
} // namespace impact
