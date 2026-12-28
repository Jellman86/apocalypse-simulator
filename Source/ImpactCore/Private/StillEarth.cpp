#include "ImpactCore/StillEarth.h"

#include "ImpactCore/People.h"
#include "Parallel.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <queue>
#include <thread>
#include <vector>

namespace impact
{
namespace
{
constexpr double kPi = std::numbers::pi, kRad = kPi / 180;
constexpr double kRadius = 6371000;
constexpr double kSpin = 7.292115e-5;                 // turns against the stars, in radians per second
constexpr double kYearHours = 365.25636 * 24;         // against the stars
constexpr double kSeaWater = 1025, kEarth = 5514;     // kg/m3
constexpr int kDegrees = 60;
constexpr double kStillYearS = 365.25 * 86400;

int crew() { return std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 2, 1, 6); }

// US Standard Atmosphere 1976, as a share of the pressure at the sea.
double thinner(double metres)
{
    if (metres < 11000)
        return std::pow(1 - std::max(metres, -5000.0) / 44330.77, 5.255877);
    return 0.223361 * std::exp(-(metres - 11000) / 6341.62);
}
} // namespace

std::string validate(const Slowing &s)
{
    // Written as "not inside" so that NaN is rejected too.
    if (!(s.turning >= 0 && s.turning <= 0.99))
        return "It must turn at between 0% and 99% of today's speed in the end.";
    if (!s.sudden && !(s.years >= 1 && s.years <= 200)) // the sea needs weeks to follow, and the rock begins to flow after centuries
        return "It must take between 1 and 200 years.";
    return "";
}

double Slowing::at(double seconds) const { return sudden ? (seconds > 0 ? turning : 1.0) : std::lerp(1.0, turning, std::clamp(seconds / (years * kStillYearS), 0.0, 1.0)); }

double Slowing::secondsAt(double then) const { return then >= 1 || sudden ? 0 : then < turning ? -1 : (1 - then) / (1 - turning) * years * kStillYearS; }

double Slowing::turned(double seconds) const
{
    if (sudden)
        return kSpin / (2 * kPi) * turning * std::max(seconds, 0.0);
    const double all = years * kStillYearS, t = std::max(seconds, 0.0), slows = std::min(t, all);
    return kSpin / (2 * kPi) * (slows - (1 - turning) * slows * slows / (2 * all) + turning * (t - slows));
}

const std::vector<ImaginedStop> &imaginedStops()
{
    static const std::vector<ImaginedStop> stops = {
        {"still", "The Earth stands still", "It turns more and more slowly for ten years, until one day lasts a whole year.", {0, 10}},
        {"slow", "A day of 30 hours", "The Earth turns only a fifth more slowly. The sea still leaves the equator and drowns land in the north.", {StillEarth::turning(30), 5}},
        {"sudden", "The Earth stops at once", "The ground stands still from one moment to the next. The sea and the air go on, at 1,670 km/h on the equator.", {0, 10, true}},
    };
    return stops;
}

double StillEarth::loadFactor(int degree)
{
    // Farrell 1972, table A2: -h and -nk for a load on the Gutenberg-Bullen Earth, as it gives way at once.
    static constexpr struct
    {
        double n, h, nk;
    } table[] = {{1, .290, 0}, {2, 1.001, .615}, {3, 1.052, .585}, {4, 1.053, .528}, {5, 1.088, .516}, {6, 1.147, .535}, {8, 1.291, .604}, {10, 1.433, .682}, {18, 1.893, .952}, {32, 2.379, 1.240}, {56, 2.753, 1.402}, {100, 3.058, 1.461}};
    const double n = std::clamp(static_cast<double>(degree), 1.0, 100.0);
    int i = 0;
    while (table[i + 1].n < n)
        ++i;
    const double part = std::log(n / table[i].n) / std::log(table[i + 1].n / table[i].n);
    const double h = std::lerp(table[i].h, table[i + 1].h, part), nk = std::lerp(table[i].nk, table[i + 1].nk, part);
    return 1 - nk / n + h;
}

double StillEarth::turning(double dayHours)
{
    constexpr double today = 1.0 / 24 + 1 / kYearHours; // turns against the stars in an hour: one more a year than there are days
    if (!(dayHours < 0.5 * kYearHours))
        return 0;
    return (1 / std::max(dayHours, 24.0) + 1 / kYearHours) / today;
}

double StillEarth::dayHours(double turning)
{
    constexpr double today = 1.0 / 24 + 1 / kYearHours;
    const double turns = std::clamp(turning, 0.0, 1.0) * today - 1 / kYearHours;
    return std::abs(turns) < 1e-9 ? 1e9 : 1 / turns;
}

std::shared_ptr<const StillEarth> StillEarth::make(const Relief &relief, Work *work) { return make(relief, work, Rock()); }

std::shared_ptr<const StillEarth> StillEarth::make(const Relief &relief, Work *work, const Rock &rock)
{
    const auto stopped = [&] { return work && work->stop; };
    const auto done = [&](double share) { if (work) work->done = static_cast<float>(share); };
    std::shared_ptr<StillEarth> e(new StillEarth);
    const int columns = e->m_columns = relief.columns(), rows = e->m_rows = relief.rows();
    e->m_ground.resize(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows));
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < columns; ++x)
            e->m_ground[e->index(x, y)] = relief.cell(x, y);

    // Spherical harmonics on a grid of one degree, normalized so that the average of their squares is 1.
    constexpr int terms = (kDegrees + 1) * (kDegrees + 2) / 2;
    const auto term = [](int n, int m) { return static_cast<std::size_t>(n * (n + 1) / 2 + m); };
    const auto cell = [](int x, int y) { return static_cast<std::size_t>(y * kWide + x); };
    std::vector<double> legendre(static_cast<std::size_t>(kHigh * terms)), turns(static_cast<std::size_t>(2 * kWide * (kDegrees + 1)));
    for (int y = 0; y < kHigh; ++y)
    {
        double *const p = &legendre[static_cast<std::size_t>(y * terms)];
        const double sine = std::sin((y + 0.5 - 90) * kRad), cosine = std::sqrt(1 - sine * sine);
        p[0] = 1;
        for (int m = 1; m <= kDegrees; ++m)
            p[term(m, m)] = std::sqrt((2.0 * m + 1) / (2.0 * m) * (m == 1 ? 2 : 1)) * cosine * p[term(m - 1, m - 1)];
        for (int m = 0; m < kDegrees; ++m)
            p[term(m + 1, m)] = std::sqrt(2.0 * m + 3) * sine * p[term(m, m)];
        for (int m = 0; m <= kDegrees; ++m)
            for (int n = m + 2; n <= kDegrees; ++n)
            {
                const double a = std::sqrt((2.0 * n + 1) * (2.0 * n - 1) / ((n - m) * static_cast<double>(n + m)));
                const double b = std::sqrt((2.0 * n + 1) * (n + m - 1.0) * (n - m - 1.0) / ((n - m) * static_cast<double>(n + m) * (2.0 * n - 3)));
                p[term(n, m)] = a * sine * p[term(n - 1, m)] - b * p[term(n - 2, m)];
            }
    }
    for (int m = 0; m <= kDegrees; ++m)
        for (int x = 0; x < kWide; ++x)
        {
            const double angle = m * (x + 0.5) * 2 * kPi / kWide;
            turns[static_cast<std::size_t>(2 * (m * kWide + x))] = std::cos(angle);
            turns[static_cast<std::size_t>(2 * (m * kWide + x) + 1)] = std::sin(angle);
        }
    double area = 0;
    for (int y = 0; y < kHigh; ++y)
        area += kWide * std::cos((y + 0.5 - 90) * kRad);
    // How far the moved water lifts the sea by its own pull, seen from the ground that it presses down: Farrell and Clark 1976.
    const auto pull = [&](const std::vector<double> &water, std::vector<double> &rise) {
        std::vector<double> parts(static_cast<std::size_t>(2 * terms), 0.0);
        std::vector<double> rowParts(static_cast<std::size_t>(2 * kHigh * (kDegrees + 1)));
        parallel(crew(), kHigh, [&](int from, int to) {
            for (int y = from; y < to; ++y)
                for (int m = 0; m <= kDegrees; ++m)
                {
                    double c = 0, s = 0;
                    const double *turn = &turns[static_cast<std::size_t>(2 * m * kWide)];
                    for (int x = 0; x < kWide; ++x)
                        c += water[cell(x, y)] * turn[2 * x], s += water[cell(x, y)] * turn[2 * x + 1];
                    rowParts[static_cast<std::size_t>(2 * (y * (kDegrees + 1) + m))] = c;
                    rowParts[static_cast<std::size_t>(2 * (y * (kDegrees + 1) + m) + 1)] = s;
                }
        }, 4);
        for (int y = 0; y < kHigh; ++y)
        {
            const double share = std::cos((y + 0.5 - 90) * kRad) / area;
            const double *const p = &legendre[static_cast<std::size_t>(y * terms)];
            for (int n = 1; n <= kDegrees; ++n)
                for (int m = 0; m <= n; ++m)
                    for (int k = 0; k < 2; ++k)
                        parts[2 * term(n, m) + static_cast<std::size_t>(k)] += share * p[term(n, m)] * rowParts[static_cast<std::size_t>(2 * (y * (kDegrees + 1) + m) + k)];
        }
        for (int n = 1; n <= kDegrees; ++n)
            for (int m = 0; m <= n; ++m)
                for (int k = 0; k < 2; ++k)
                    parts[2 * term(n, m) + static_cast<std::size_t>(k)] *= 3 * kSeaWater / (kEarth * (2 * n + 1)) * (rock.rigid ? 1 : loadFactor(n));
        parallel(crew(), kHigh, [&](int from, int to) {
            for (int y = from; y < to; ++y)
            {
                const double *const p = &legendre[static_cast<std::size_t>(y * terms)];
                for (int x = 0; x < kWide; ++x)
                    rise[cell(x, y)] = 0;
                for (int m = 0; m <= kDegrees; ++m)
                {
                    double c = 0, s = 0;
                    for (int n = std::max(m, 1); n <= kDegrees; ++n)
                        c += parts[2 * term(n, m)] * p[term(n, m)], s += parts[2 * term(n, m) + 1] * p[term(n, m)];
                    const double *turn = &turns[static_cast<std::size_t>(2 * m * kWide)];
                    for (int x = 0; x < kWide; ++x)
                        rise[cell(x, y)] += c * turn[2 * x] + s * turn[2 * x + 1];
                }
            }
        }, 4);
    };

    // The water on each cell of one degree, from the finer relief.
    const int fine = std::max(1, columns / kWide);
    const auto fill = [&](const std::vector<double> &rise, double lift, std::vector<double> *water) {
        std::vector<double> sums(kHigh, 0.0);
        parallel(crew(), kHigh, [&](int from, int to) {
            for (int y = from; y < to; ++y)
                for (int x = 0; x < kWide; ++x)
                {
                    double depth = 0;
                    const double sea = rise[cell(x, y)] + lift;
                    for (int j = 0; j < fine; ++j)
                        for (int i = 0; i < fine; ++i)
                        {
                            const Place &g = e->m_ground[e->index(x * fine + i, y * fine + j)];
                            if (g.ocean || sea > std::max(g.heightM, 0.0)) // low land by itself does not fill
                                depth += std::max(0.0, sea - g.heightM);
                        }
                    depth /= fine * fine;
                    if (water)
                        (*water)[cell(x, y)] = depth;
                    sums[static_cast<std::size_t>(y)] += depth * std::cos((y + 0.5 - 90) * kRad);
                }
        }, 4);
        double sum = 0;
        for (double s : sums)
            sum += s;
        return sum / area;
    };

    const std::size_t cells = static_cast<std::size_t>(kWide * kHigh);
    std::vector<double> level(cells, 0.0), before(cells), water(cells), moved(cells), lift(cells, 0.0);
    const double all = fill(level, 0, &before); // metres, spread over the whole globe
    const double swell = 0.5 * std::pow(kSpin * 6378137, 2) / 9.80665; // from the speed of the ground at the equator, in metres
    e->m_rise[0].assign(cells, 0.f);
    double height = 0;
    for (int step = 1; step <= kSteps; ++step)
    {
        const double lost = static_cast<double>(step) / kSteps;
        // The pull of the moved water changes where it moves to, a little less each time round.
        for (int round = 0; round < 6; ++round)
        {
            if (stopped())
                return nullptr;
            for (int y = 0; y < kHigh; ++y)
            {
                const double c = std::cos((y + 0.5 - 90) * kRad);
                for (int x = 0; x < kWide; ++x)
                    level[cell(x, y)] = -rock.spin * lost * swell * (c * c - 2.0 / 3) + lift[cell(x, y)];
            }
            double low = height - 8000, high = height + 8000;
            for (int i = 0; i < 24; ++i)
            {
                height = 0.5 * (low + high);
                (fill(level, height, nullptr) < all ? low : high) = height;
            }
            fill(level, height, &water);
            for (std::size_t i = 0; i < cells; ++i)
                moved[i] = water[i] - before[i];
            if (rock.pulls)
                pull(moved, lift);
            done((step - 1 + (round + 1) / 6.0) / kSteps * 0.9);
        }
        auto &rise = e->m_rise[step];
        rise.resize(cells);
        for (std::size_t i = 0; i < cells; ++i)
            rise[i] = static_cast<float>(level[i] + height);
    }
    e->flood();
    // The air spreads over the new level as the sea does, and none of it is lost.
    std::vector<double> columnsOf(kSteps + 1, 0.0);
    parallel(std::min(crew(), kSteps + 1), kSteps + 1, [&](int from, int to) {
        for (int step = from; step < to; ++step)
            for (int y = 0; y < rows; y += 3)
                for (int x = 0; x < columns; x += 3)
                {
                    const double latitude = (y + 0.5) * 180 / rows - 90, longitude = (x + 0.5) * 360 / columns - 180;
                    const Place &g = e->m_ground[e->index(x, y)];
                    const double sea = e->riseOn(e->m_rise[step], latitude, longitude);
                    const bool wet = g.ocean ? sea > g.heightM : e->m_changes[e->index(x, y)] < static_cast<float>(step) / kSteps;
                    columnsOf[static_cast<std::size_t>(step)] += std::cos(latitude * kRad) * thinner(wet ? 0 : g.heightM - sea);
                }
    }, 1);
    for (int step = 0; step <= kSteps; ++step)
        e->m_air[step] = 101.325 * columnsOf[0] / columnsOf[static_cast<std::size_t>(step)];
    done(1);
    return stopped() ? nullptr : e;
}

// When the sea comes to each piece of land: not before it stands as high, and not before it has got over all that lies between.
void StillEarth::flood()
{
    m_changes.assign(m_ground.size(), 2.f);
    struct Next
    {
        float when;
        int x, y;
        bool operator>(const Next &o) const { return when > o.when; }
    };
    std::priority_queue<Next, std::vector<Next>, std::greater<>> shore;
    std::vector<bool> reached(m_ground.size(), false);
    const auto latitude = [&](int y) { return (y + 0.5) * 180 / m_rows - 90; };
    const auto longitude = [&](int x) { return (x + 0.5) * 360 / m_columns - 180; };
    // The first time that the sea stands higher than the ground, or lower.
    const auto crosses = [&](int x, int y, bool rises) {
        const double ground = m_ground[index(x, y)].heightM;
        double last = rises ? -std::max(ground, 0.0) : -ground;
        for (int step = 1; step <= kSteps; ++step)
        {
            const double now = riseOn(m_rise[step], latitude(y), longitude(x)) - (rises ? std::max(ground, 0.0) : ground);
            if (rises ? now > 0 : now < 0)
                return static_cast<float>((step - 1 + std::clamp(last / (last - now), 0.0, 1.0)) / kSteps);
            last = now;
        }
        return 2.f;
    };
    parallel(crew(), m_rows, [&](int from, int to) {
        for (int y = from; y < to; ++y)
            for (int x = 0; x < m_columns; ++x)
                m_changes[index(x, y)] = crosses(x, y, !m_ground[index(x, y)].ocean);
    }, 8);
    for (int y = 0; y < m_rows; ++y)
        for (int x = 0; x < m_columns; ++x)
            if (m_ground[index(x, y)].ocean)
            {
                reached[index(x, y)] = true;
                if (m_changes[index(x, y)] > 1) // it stays sea all the time
                    shore.push({0.f, x, y});
            }
    while (!shore.empty())
    {
        const Next at = shore.top();
        shore.pop();
        for (int side = 0; side < 4; ++side)
        {
            const int x = (at.x + (side == 0) - (side == 1) + m_columns) % m_columns, y = at.y + (side == 2) - (side == 3);
            if (y < 0 || y >= m_rows || reached[index(x, y)])
                continue;
            reached[index(x, y)] = true;
            float &when = m_changes[index(x, y)];
            when = std::max(when, at.when);
            if (when <= 1)
                shore.push({when, x, y});
        }
    }
    for (std::size_t i = 0; i < m_ground.size(); ++i)
        if (!reached[i])
            m_changes[i] = 2.f;
}

double StillEarth::riseOn(const std::vector<float> &grid, double latitudeDeg, double longitudeDeg) const
{
    const double turns = longitudeDeg / 360 + 0.5, x = (turns - std::floor(turns)) * kWide - 0.5, y = std::clamp(latitudeDeg + 90 - 0.5, 0.0, kHigh - 1.0);
    const int left = static_cast<int>(std::floor(x)), below = std::min(static_cast<int>(y), kHigh - 2);
    const double right = x - left, above = y - below;
    const auto value = [&](int i, int j) { return static_cast<double>(grid[static_cast<std::size_t>(j * kWide + (i + kWide) % kWide)]); };
    return std::lerp(std::lerp(value(left, below), value(left + 1, below), right), std::lerp(value(left, below + 1), value(left + 1, below + 1), right), above);
}

double StillEarth::riseAt(double latitudeDeg, double longitudeDeg, double lost) const
{
    const double at = std::clamp(lost, 0.0, 1.0) * kSteps;
    const int step = std::min(static_cast<int>(at), kSteps - 1);
    return std::lerp(riseOn(m_rise[step], latitudeDeg, longitudeDeg), riseOn(m_rise[step + 1], latitudeDeg, longitudeDeg), at - step);
}

double StillEarth::airAt(double lost) const
{
    const double at = std::clamp(lost, 0.0, 1.0) * kSteps;
    const int step = std::min(static_cast<int>(at), kSteps - 1);
    return std::lerp(m_air[step], m_air[step + 1], at - step);
}

double StillEarth::seaRiseM(double latitudeDeg, double longitudeDeg, double turning) const { return riseAt(latitudeDeg, longitudeDeg, 1 - turning * turning); }

// Low land by the sea is under water as soon as that has risen by a few metres.
float StillEarth::changesIn(std::size_t cell, double latitudeDeg, double longitudeDeg, bool lived) const
{
    if (!lived || !m_ground[cell].ocean)
        return m_changes[cell];
    for (int step = 1; step <= kSteps; ++step)
        if (const double rise = riseOn(m_rise[step], latitudeDeg, longitudeDeg); rise > kShoreM)
        {
            const double before = riseOn(m_rise[step - 1], latitudeDeg, longitudeDeg);
            return static_cast<float>((step - 1 + std::clamp((kShoreM - before) / (rise - before), 0.0, 1.0)) / kSteps);
        }
    return 2.f;
}

StillEarth::Spot StillEarth::at(double latitudeDeg, double longitudeDeg, double turning, bool lived) const
{
    const double turns = longitudeDeg / 360 + 0.5, lost = 1 - turning * turning;
    const int x = std::min(static_cast<int>((turns - std::floor(turns)) * m_columns), m_columns - 1);
    const int y = std::clamp(static_cast<int>((latitudeDeg / 180 + 0.5) * m_rows), 0, m_rows - 1);
    Place ground = m_ground[index(x, y)];
    const bool changed = changesIn(index(x, y), latitudeDeg, longitudeDeg, lived) < lost;
    if (lived && ground.ocean)
        ground = {kShoreM, false};
    const double rise = riseAt(latitudeDeg, longitudeDeg, lost);
    Spot s;
    s.groundM = ground.heightM;
    s.aboveSeaM = ground.heightM - rise;
    s.water = changed != ground.ocean;
    s.airKPa = airAt(lost) * thinner(s.water ? 0 : s.aboveSeaM);
    const double c = std::cos(latitudeDeg * kRad);
    s.heavier = lost * kSpin * kSpin * 6378137 * c * c / 9.80665;
    return s;
}

std::optional<double> StillEarth::changesAt(double latitudeDeg, double longitudeDeg, bool lived) const
{
    const double turns = longitudeDeg / 360 + 0.5;
    const int x = std::min(static_cast<int>((turns - std::floor(turns)) * m_columns), m_columns - 1);
    const int y = std::clamp(static_cast<int>((latitudeDeg / 180 + 0.5) * m_rows), 0, m_rows - 1);
    const float when = changesIn(index(x, y), latitudeDeg, longitudeDeg, lived);
    if (when > 1)
        return std::nullopt;
    return std::sqrt(std::max(0.0, 1.0 - when));
}

StillEarth::Whole StillEarth::world(double turning) const
{
    const double lost = 1 - turning * turning, cellKm2 = 4 * kPi * kRadius * kRadius * 1e-6;
    Whole w;
    double sum = 0, land = 0, flooded = 0, dried = 0;
    for (int y = 0; y < m_rows; ++y)
    {
        const double share = std::cos(((y + 0.5) * 180 / m_rows - 90) * kRad);
        for (int x = 0; x < m_columns; ++x)
        {
            const bool ocean = m_ground[index(x, y)].ocean, changed = m_changes[index(x, y)] < lost;
            sum += share;
            land += ocean == changed ? share : 0;
            (ocean ? dried : flooded) += changed ? share : 0;
        }
    }
    w.landShare = land / sum;
    w.floodedKm2 = flooded / sum * cellKm2;
    w.driedKm2 = dried / sum * cellKm2;
    for (int y = 0; y < kHigh; ++y)
        for (int x = 0; x < kWide; ++x)
        {
            const double rise = riseAt(y + 0.5 - 90, x + 0.5 - 180, lost);
            w.highestRiseM = std::max(w.highestRiseM, rise);
            w.deepestFallM = std::min(w.deepestFallM, rise);
        }
    w.airAtSeaKPa = airAt(lost);
    return w;
}

StillEarth::Lives StillEarth::lives(const People &people, double turning) const
{
    Lives l;
    people.visit(0, 0, kPi * kRadius * 1.01, [&](double latitude, double longitude, double, double count) {
        const Spot s = at(latitude, longitude, turning, true);
        if (s.water)
            l.drowned += count;
        else if (s.airKPa < highestTownKPa)
            l.noAir += count;
    });
    return l;
}
} // namespace impact
