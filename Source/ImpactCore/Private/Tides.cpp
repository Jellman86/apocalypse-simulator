// The sea is ShallowWater.h, as for the tsunamis. The Moon pulls it as a pressure would push it: where the pull lifts the level
// that still water seeks by a metre, the air could as well weigh a metre of water less.
//
// [Agnew]    Agnew (2007), Earth Tides, Treatise on Geophysics 3.06: the pull, Eq. 4, and how much of it the sea feels on ground
//            that follows the pull too, "the diminishing factor".
// [IERS]     Petit & Luzum (2010), IERS Conventions 2010, sections 6.2 and 7.1: how the rock gives way to the third wave.
// [Allen]    Allen (1976), Astrophysical Quantities, 3rd edition, section 66: the brightness of the Moon by its phase, as given by
//            Krisciunas & Schaefer (1991), Publications of the Astronomical Society of the Pacific 103, 1033-1039, Eq. 9.
// [USNO]     Janiczek & DeYoung (1987), Computer programs for Sun and Moon illuminance, US Naval Observatory Circular 171,
//            as in https://github.com/bluegreen-labs/skylight.
// [JSL]      Jayne & St Laurent (2001), Geophysical Research Letters 28, 811-814: what the tide loses to waves inside the sea.
#include "ImpactCore/Tides.h"

#include "ImpactCore/Bake.h"
#include "ImpactCore/ShallowWater.h"
#include "BakeIO.h"
#include "OwnPull.h"
#include "Parallel.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>
#include <utility>

namespace impact
{
namespace
{
constexpr double kPi = std::numbers::pi, kDeg = kPi / 180;
constexpr double kSpin = 7.292115e-5; // of the Earth against the stars, radians a second
constexpr double kYearDays = 365.2422;
constexpr double kEarthGm = 3.986004e14, kMoonShare = 0.0123000371, kSunShare = 332946; // m3/s2, and masses against the Earth's
constexpr double kSunM = 1.495979e11, kSunRadiusM = 6.957e8;
constexpr double kEarthRho = 5514, kMoonRho = 3344, kWaterRho = ShallowWater::kDensity;
constexpr double kInertia = 8.034e37;                         // of the Earth about its axis, kg m2: IERS
constexpr double kFelt[] = {0, 0, 0.6948, 1 + 0.093 - 0.292, 0.87}; // [Agnew], [IERS], and our own guess
constexpr double kGivesWay[] = {0.6032, 0.292, 0.18};         // how far the ground rises, against the pull: [Agnew], [IERS], and about what is usual for the fourth wave
constexpr float kDry = -1e6F;
constexpr double kStep = 300;      // s at most
constexpr double kKeepS = 1800;    // between two moments kept
constexpr double kWetM = 1;

struct Vec
{
    double x = 0, y = 0, z = 0;
};
Vec direction(double latitudeRad, double longitudeRad) { return {std::cos(latitudeRad) * std::cos(longitudeRad), std::cos(latitudeRad) * std::sin(longitudeRad), std::sin(latitudeRad)}; }
double dot(const Vec &a, const Vec &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec cross(const Vec &a, const Vec &b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

// Metres that the level of still water rises for a cosine of the angle from the body overhead [Agnew, Eq. 4].
struct Pulling
{
    std::array<double, 3> of{}; // the second, third and fourth wave
    Vec from;
    double operator()(double x) const
    {
        const double y = x * x;
        return of[0] * 0.5 * (3 * y - 1) + of[1] * 0.5 * x * (5 * y - 3) + of[2] * 0.125 * (y * (35 * y - 30) + 3);
    }
    double slope(double x) const { return of[0] * 3 * x + of[1] * 0.5 * (15 * x * x - 3) + of[2] * 0.125 * x * (140 * x * x - 60); }
};
std::array<double, 3> strength(double massShare, double distanceM, bool felt)
{
    std::array<double, 3> s{};
    for (int n = 2; n <= 4; ++n)
        s[static_cast<std::size_t>(n - 2)] = kEarthRadiusM * massShare * std::pow(kEarthRadiusM / distanceM, n + 1) * (felt ? kFelt[n] : 1);
    return s;
}

// Along the yearly path of the Sun, as seen from the Earth among the stars: x to the point of spring, z to the north pole.
Vec onPath(double alongRad, double tiltDeg) { return {std::cos(alongRad), std::sin(alongRad) * std::cos(tiltDeg * kDeg), std::sin(alongRad) * std::sin(tiltDeg * kDeg)}; }
double sunAlong(double day) { return 2 * kPi * (day - 80) / kYearDays; } // a circle: at most 2 degrees from the truth
// The direction about which the Moon goes round, from the ground.
Vec poleOfPath(const NearMoon &m, double seconds)
{
    const Vec first = onPath(sunAlong(m.startsDay), m.tiltDeg);
    const double ground = std::atan2(first.y, first.x) + kSpin * seconds, tilt = m.tiltDeg * kDeg;
    return {-std::sin(tilt) * std::sin(ground), -std::sin(tilt) * std::cos(ground), std::cos(tilt)};
}

// 16 bits: a height to the nearest centimetre near zero and to the metre at some kilometres.
constexpr std::int16_t kNone = -32768;
std::int16_t packHeight(float m) { return m <= kDry ? kNone : static_cast<std::int16_t>(std::copysign(std::min(std::sqrt(std::abs(m) * 100000.F), 32767.F), m)); }
float unpackHeight(std::int16_t p) { return p == kNone ? kDry : static_cast<float>(p) * std::abs(static_cast<float>(p)) / 100000.F; }
std::int16_t packSpeed(double v) { return static_cast<std::int16_t>(std::clamp(std::lround(v * 100), -32767L, 32767L)); }
} // namespace

double NearMoon::distance(double seconds) const { return kTodayM * std::pow(distanceM / kTodayM, comesDays > 0 ? std::clamp(seconds / (comesDays * 86400), 0.0, 1.0) : 1.0); }

double NearMoon::turned(double seconds) const
{
    const double today = 2 * kPi / monthS(kTodayM), then = 2 * kPi / monthS(distanceM);
    if (seconds <= 0)
        return today * seconds;
    const double comes = comesDays * 86400, during = std::min(seconds, comes), grows = std::log(then / today) / std::max(comes, 1.0);
    const double until = std::abs(grows * comes) < 1e-9 ? today * during : today * std::expm1(grows * during) / grows;
    return until + then * std::max(seconds - comes, 0.0);
}

double NearMoon::monthS(double distanceM) { return 2 * kPi * std::sqrt(distanceM * distanceM * distanceM / (kEarthGm * (1 + kMoonShare))); }

double NearMoon::apartM() { return 2.44 * kEarthRadiusM * std::cbrt(kEarthRho / kMoonRho); }

NearMoon::Overhead NearMoon::moon(double seconds) const
{
    const Vec at = onPath(sunAlong(startsDay) + kPi + turned(seconds), tiltDeg);
    const Vec first = onPath(sunAlong(startsDay), tiltDeg);
    const double ground = std::atan2(first.y, first.x) + kSpin * seconds; // where the meridian of Greenwich points
    return {std::asin(std::clamp(at.z, -1.0, 1.0)) / kDeg, std::remainder(std::atan2(at.y, at.x) - ground, 2 * kPi) / kDeg};
}

NearMoon::Overhead NearMoon::sunAt(double seconds) const
{
    const Vec at = onPath(sunAlong(startsDay + seconds / 86400), tiltDeg), first = onPath(sunAlong(startsDay), tiltDeg);
    const double ground = std::atan2(first.y, first.x) + kSpin * seconds;
    return {std::asin(std::clamp(at.z, -1.0, 1.0)) / kDeg, std::remainder(std::atan2(at.y, at.x) - ground, 2 * kPi) / kDeg};
}

double NearMoon::passesS() const { return 2 * kPi / (kSpin - 2 * kPi / monthS(distanceM)); }

double NearMoon::widthDeg(double distanceM, double latitudeDeg)
{
    const double away = std::sqrt(distanceM * distanceM + kEarthRadiusM * kEarthRadiusM - 2 * distanceM * kEarthRadiusM * std::cos(latitudeDeg * kDeg));
    return 2 * std::asin(kRadiusM / away) / kDeg;
}

double NearMoon::phaseRad(double seconds) const { return std::abs(std::remainder(turned(seconds) - (sunAlong(startsDay + seconds / 86400) - sunAlong(startsDay)), 2 * kPi)); }

double NearMoon::lit(double seconds) const { return 0.5 * (1 + std::cos(phaseRad(seconds))); }

// [Allen]. It says that even the new Moon sends us some light, so beyond 150 degrees the crescent gets darker as that of a ball
// that is matt all over does. Where one takes over is our own.
double NearMoon::dims(double phaseRad)
{
    constexpr double kThin = 150;
    const auto measured = [](double a) { return std::pow(10, -0.4 * (0.026 * a + 4e-9 * a * a * a * a)); };
    const auto matt = [](double x) { return (std::sin(x) + (kPi - x) * std::cos(x)) / kPi; };
    const double x = std::min(std::abs(phaseRad), kPi), a = x / kDeg;
    return a < kThin ? measured(a) : measured(kThin) * std::max(matt(x), 0.0) / matt(kThin * kDeg);
}

double NearMoon::hides(double latitudeDeg, double longitudeDeg, double seconds) const
{
    const Overhead m = moon(seconds), s = sunAt(seconds);
    const Vec up = direction(latitudeDeg * kDeg, longitudeDeg * kDeg), bright = direction(s.latitudeDeg * kDeg, s.longitudeDeg * kDeg), to = direction(m.latitudeDeg * kDeg, m.longitudeDeg * kDeg);
    if (dot(up, bright) <= 0)
        return 0;
    const double d = distance(seconds) / kEarthRadiusM;
    const Vec from{to.x * d - up.x, to.y * d - up.y, to.z * d - up.z};
    const double away = std::sqrt(dot(from, from)), a = std::asin(kSunRadiusM / kSunM), b = std::asin(kRadiusM / (away * kEarthRadiusM));
    const double apart = std::acos(std::clamp(dot(from, bright) / away, -1.0, 1.0));
    if (apart >= a + b)
        return 0;
    if (apart <= std::abs(a - b))
        return std::min(1.0, b * b / (a * a));
    // Two discs that slide over each other.
    const double x = (apart * apart + a * a - b * b) / (2 * apart), y = std::sqrt(std::max(a * a - x * x, 0.0));
    return (a * a * std::acos(std::clamp(x / a, -1.0, 1.0)) + b * b * std::acos(std::clamp((apart - x) / b, -1.0, 1.0)) - apart * y) / (kPi * a * a);
}

double clearAir(double highDeg) // [USNO]
{
    constexpr double thick = 753.66156; // the radius of the Earth, in thicknesses of the air
    const double h = std::clamp(highDeg, -18.0, 90.0) * kDeg, up = std::sin(h), s = std::asin(thick * std::cos(h) / (thick + 1));
    const double air = thick * (std::cos(s) - up) + std::cos(s);
    return std::exp(-0.21 * air) * up + 0.0289 * std::exp(-0.042 * air) * (1 + (highDeg + 90) * up * kDeg);
}

NearMoon::Pull NearMoon::pull(double distanceM)
{
    const Pulling p{strength(kMoonShare, distanceM, true), {}};
    Pull out;
    for (int i = -100; i <= 100; ++i)
        out.highM = std::max(out.highM, p(i / 100.0)), out.lowM = std::min(out.lowM, p(i / 100.0));
    return out;
}

double NearMoon::rockM(double distanceM)
{
    Pulling p{strength(kMoonShare, distanceM, false), {}};
    for (std::size_t n = 0; n < 3; ++n)
        p.of[n] *= kGivesWay[n];
    double high = p(1), low = high;
    for (int i = -100; i <= 100; ++i)
        high = std::max(high, p(i / 100.0)), low = std::min(low, p(i / 100.0));
    return high - low;
}

std::string validate(const NearMoon &m)
{
    // Written as "not inside" so that NaN is rejected too.
    if (!(m.distanceM >= NearMoon::kNearestM && m.distanceM <= NearMoon::kTodayM))
        return "The Moon must end up between 20,000 and 384,400 km away.";
    if (!(m.comesDays >= 0 && m.comesDays <= 30 && m.days > m.comesDays && m.days <= 60))
        return "The Moon must take between 0 and 30 days to arrive.";
    return "";
}

const std::vector<ImaginedMoon> &imaginedMoons()
{
    static const std::vector<ImaginedMoon> moons = [] {
        const auto at = [](double km) {
            NearMoon m;
            m.distanceM = km * 1000;
            return m;
        };
        return std::vector<ImaginedMoon>{
            {"quarter", "A quarter of the distance", "The Moon moves to 100,000 km. It looks four times as wide, and pulls at the sea more than fifty times as hard.", at(100000)},
            {"hangs", "The Moon hangs still", "At 42,300 km it orbits as fast as the Earth turns. It never sets over one half of the world, and never rises over the other.", at(42336)},
            {"near", "As near as it can be", "At 20,000 km the Moon orbits in less than eight hours. Any nearer and the Earth would pull it to pieces.", at(20000)},
        };
    }();
    return moons;
}

// A globe of rows and columns about an axis through Greenland and the land across from it in Antarctica, so that no sea lies
// where the columns meet.
struct TideChart
{
    int columns = 0, rows = 0;
    Vec x, y, z; // the axes of the grid, in those of the globe: to 0 N 0 E, 0 N 90 E, and the north pole
    std::vector<float> ground, depth, latitude, longitude;
    std::vector<char> sea;
    std::vector<double> area; // by row

    std::size_t index(int i, int j) const { return static_cast<std::size_t>(j) * static_cast<std::size_t>(columns) + static_cast<std::size_t>(i); }
    Vec point(double i, double j) const
    {
        const Vec p = direction((j / rows - 0.5) * kPi, (i / columns - 0.5) * 2 * kPi);
        return {p.x * x.x + p.y * y.x + p.z * z.x, p.x * x.y + p.y * y.y + p.z * z.y, p.x * x.z + p.y * y.z + p.z * z.z};
    }
    // Where a place lies on it, in cells.
    std::pair<double, double> spot(double latitudeDeg, double longitudeDeg) const
    {
        const Vec p = direction(latitudeDeg * kDeg, longitudeDeg * kDeg);
        const double turn = std::atan2(dot(p, y), dot(p, x)) / (2 * kPi) + 0.5, up = std::asin(std::clamp(dot(p, z), -1.0, 1.0)) / kPi + 0.5;
        return {std::clamp(turn, 0.0, 1.0) * columns, std::clamp(up, 0.0, 1.0) * rows};
    }
    // The four blocks of two by two cells around a place, and their shares.
    struct Between
    {
        std::array<std::size_t, 4> block{};
        std::array<float, 4> share{};
    };
    Between between(double latitudeDeg, double longitudeDeg) const
    {
        const auto [i, j] = spot(latitudeDeg, longitudeDeg);
        const int wide = columns / 2, high = rows / 2;
        const double a = i / 2 - 0.5, b = std::clamp(j / 2 - 0.5, 0.0, high - 1.0);
        const int left = static_cast<int>(std::floor(a)), below = std::min(static_cast<int>(b), high - 2);
        const float u = static_cast<float>(a - left), v = static_cast<float>(b - below);
        const auto at = [&](int m, int n) { return static_cast<std::size_t>(n * wide + (m + wide) % wide); };
        return {{at(left, below), at(left + 1, below), at(left, below + 1), at(left + 1, below + 1)}, {(1 - u) * (1 - v), u * (1 - v), (1 - u) * v, u * v}};
    }
};

namespace
{
// The level of the water between the blocks that have some.
template <typename Get> float level(const TideChart::Between &at, const Get &get)
{
    float sum = 0, share = 0;
    for (std::size_t k = 0; k < 4; ++k)
        if (const float s = get(at.block[k]); s > kDry)
            sum += at.share[k] * s, share += at.share[k];
    return share > 0.02F ? sum / share : kDry;
}

// Waves between the layers of the sea can only run where they are quicker than half a day of the stars, divided by the sine of the
// latitude. The Moon raises one tide twice every time it passes and, as its path is tilted, one that comes once a day. This is the
// latitude, in degrees, up to which the quicker of the two makes such waves: 74 for the Moon of today.
double makesWavesTo(double distanceM)
{
    const double passes = std::abs(1 - 2 * kPi / NearMoon::monthS(distanceM) / kSpin);
    return std::asin(std::min(std::max(passes, 0.5), 1.0)) / kDeg;
}

std::shared_ptr<const TideChart> draw(const Relief &relief, int columns, double wavesTo, std::vector<float> &loss)
{
    const auto c = std::make_shared<TideChart>();
    c->columns = columns, c->rows = columns / 2;
    c->z = direction(75 * kDeg, -45 * kDeg), c->x = direction(-15 * kDeg, -45 * kDeg);
    c->y = {c->z.y * c->x.z - c->z.z * c->x.y, c->z.z * c->x.x - c->z.x * c->x.z, c->z.x * c->x.y - c->z.y * c->x.x};
    const std::size_t count = static_cast<std::size_t>(columns) * static_cast<std::size_t>(c->rows);
    // Sea or land, whichever fills more of the cell, with the average height of that part.
    struct Sum
    {
        double sea = 0, floor = 0, floor2 = 0, land = 0, height = 0;
    };
    std::vector<Sum> sums(count);
    for (int j = 0; j < relief.rows(); ++j)
        for (int i = 0; i < relief.columns(); ++i)
        {
            const double la = -90 + 180 * (j + 0.5) / relief.rows(), lo = -180 + 360 * (i + 0.5) / relief.columns(), w = std::cos(la * kDeg);
            const Place p = relief.cell(i, j);
            const auto [a, b] = c->spot(la, lo);
            Sum &s = sums[c->index(std::min(static_cast<int>(a), columns - 1), std::min(static_cast<int>(b), c->rows - 1))];
            if (p.ocean)
                s.sea += w, s.floor += w * p.heightM, s.floor2 += w * p.heightM * p.heightM;
            else
                s.land += w, s.height += w * p.heightM;
        }
    c->ground.resize(count), c->depth.assign(count, 0), c->sea.resize(count), c->latitude.resize(count), c->longitude.resize(count);
    loss.assign(count, 0);
    for (int j = 0; j < c->rows; ++j)
    {
        c->area.push_back(2 * kPi / columns * kEarthRadiusM * kEarthRadiusM * (std::sin(kPi * ((j + 1.0) / c->rows - 0.5)) - std::sin(kPi * (static_cast<double>(j) / c->rows - 0.5))));
        for (int i = 0; i < columns; ++i)
        {
            const std::size_t k = c->index(i, j);
            const Vec p = c->point(i + 0.5, j + 0.5);
            const double la = std::asin(std::clamp(p.z, -1.0, 1.0)) / kDeg, lo = std::atan2(p.y, p.x) / kDeg;
            c->latitude[k] = static_cast<float>(la), c->longitude[k] = static_cast<float>(lo);
            const Sum &s = sums[k];
            const Place middle = relief.at(la, lo); // where the cells are finer than the relief
            const bool any = s.sea + s.land > 0, sea = any ? s.sea > s.land : middle.ocean;
            const double ground = !any ? middle.heightM : sea ? s.floor / s.sea : s.height / s.land;
            c->sea[k] = sea;
            c->ground[k] = static_cast<float>(sea ? std::min(ground, -5.0) : std::max(ground, 1.0)); // land below the sea behind its dykes and hills would fill up
            if (!sea)
                continue;
            const double deep = -static_cast<double>(c->ground[k]);
            c->depth[k] = static_cast<float>(deep);
            // [JSL], Eq. 2: half of the wave number, times the square of the roughness of the floor, times how strongly the water
            // is layered down there.
            constexpr double kWave = 2 * kPi / 10000, kLayered = 5.24e-3, kFallsM = 1300; // their numbers
            const double rough2 = s.sea > 0 ? std::max(0.0, s.floor2 / s.sea - ground * ground) : 0;
            if (std::abs(la) < wavesTo)
                loss[k] = static_cast<float>(0.5 * kWave * rough2 * kLayered * std::exp(-deep / kFallsM) / deep);
        }
    }
    return c;
}
} // namespace

struct Tides::Snapshot
{
    double seconds = 0;
    std::vector<std::int16_t> level, east, north; // of blocks of two by two cells
    Whole whole;
};

Tides::Tides(std::shared_ptr<const Relief> relief, const NearMoon &moon, const TideSettings &settings) : m_relief(std::move(relief)), m_moon(moon), m_settings(settings)
{
    m_settings.columns = std::clamp(m_settings.columns, 128, 4096) / 32 * 32;
    m_progress.until = m_moon.days * 86400;
    m_thread = std::thread([this] { work(); });
}

Tides::~Tides()
{
    m_cancel = true;
    if (m_thread.joinable())
        m_thread.join();
}

Tides::Progress Tides::progress() const
{
    const std::lock_guard hold(m_lock);
    return m_progress;
}

void Tides::work()
{
    const auto began = std::chrono::steady_clock::now();
    const int threads = m_settings.threads > 0 ? m_settings.threads : std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 3, 1, 8);
    std::vector<float> loss;
    const std::shared_ptr<const TideChart> chart = draw(*m_relief, m_settings.columns, makesWavesTo(m_moon.distanceM), loss);
    const int columns = chart->columns, rows = chart->rows;
    const std::size_t count = chart->ground.size(), wide = static_cast<std::size_t>(columns);
    {
        const std::lock_guard hold(m_lock);
        m_chart = chart;
    }
    ShallowWater water(WaterGrid::globe(columns, rows), chart->ground, chart->depth);
    water.setThreads(threads), water.setLoss(loss);
    std::vector<Vec> points(count);
    double landAll = 0;
    {
        std::vector<float> spin(count);
        for (int j = 0; j < rows; ++j)
            for (int i = 0; i < columns; ++i)
            {
                const std::size_t k = chart->index(i, j);
                points[k] = chart->point(i + 0.5, j + 0.5), spin[k] = static_cast<float>(2 * kSpin * points[k].z);
                landAll += chart->sea[k] ? 0 : chart->area[static_cast<std::size_t>(j)];
            }
        water.setSpin(spin);
    }
    const auto each = [&](const auto &work) {
        parallel(threads, rows, [&](int from, int to) {
            for (int j = from; j < to; ++j)
                work(j);
        }, 8);
    };

    // The pull of the water on itself changes slowly from place to place, so blocks of four by four cells do.
    constexpr int kBlock = 4;
    const int wideOwn = columns / kBlock, highOwn = rows / kBlock;
    const OwnPull own(wideOwn, highOwn, 30);
    std::vector<double> moved(static_cast<std::size_t>(wideOwn * highOwn)), lifts(moved.size(), 0.0);
    const auto weigh = [&] {
        parallel(threads, highOwn, [&](int from, int to) {
            for (int y = from; y < to; ++y)
                for (int x = 0; x < wideOwn; ++x)
                {
                    double sum = 0;
                    for (int k = 0; k < kBlock * kBlock; ++k)
                        sum += water.change(x * kBlock + k % kBlock, y * kBlock + k / kBlock);
                    moved[static_cast<std::size_t>(y * wideOwn + x)] = sum / (kBlock * kBlock);
                }
        }, 8);
        own.rise(moved, lifts, threads);
    };
    // The level that still water would seek now, from the Moon, the Sun and the moved water, as a pressure.
    const auto tug = [&](double seconds) {
        const auto towards = [](const NearMoon::Overhead &o) { return direction(o.latitudeDeg * kDeg, o.longitudeDeg * kDeg); };
        const Pulling moon{strength(kMoonShare, m_moon.distance(seconds), true), towards(m_moon.moon(seconds))};
        const Pulling sun{m_moon.sun ? strength(kSunShare, kSunM, true) : std::array<double, 3>{}, towards(m_moon.sunAt(seconds))};
        each([&](int j) {
            std::vector<float> row(wide);
            const double b = std::clamp((j + 0.5) / kBlock - 0.5, 0.0, highOwn - 1.0);
            const int below = std::min(static_cast<int>(b), highOwn - 2);
            for (int i = 0; i < columns; ++i)
            {
                const std::size_t k = chart->index(i, j);
                const double a = (i + 0.5) / kBlock - 0.5, u = a - std::floor(a), v = b - below;
                const int left = (static_cast<int>(std::floor(a)) + wideOwn) % wideOwn, right = (left + 1) % wideOwn;
                const auto lift = [&](int m, int n) { return lifts[static_cast<std::size_t>(n * wideOwn + m)]; };
                const double self = std::lerp(std::lerp(lift(left, below), lift(right, below), u), std::lerp(lift(left, below + 1), lift(right, below + 1), u), v);
                row[static_cast<std::size_t>(i)] = static_cast<float>(-kWaterRho * kGravity * (moon(dot(points[k], moon.from)) + sun(dot(points[k], sun.from)) + self));
            }
            water.setPressure(0, j, row.data(), columns);
        });
    };

    Extremes worst;
    worst.m_chart = chart;
    const int wideHalf = columns / 2, highHalf = rows / 2;
    const std::size_t blocks = static_cast<std::size_t>(wideHalf * highHalf);
    worst.m_highest.assign(blocks, kDry), worst.m_lowest.assign(blocks, -kDry);
    std::vector<char> everWet(count, 0);
    // The level of the water in a block: the average of the cells that have some.
    const auto levelOf = [&](int x, int y) {
        double sum = 0;
        int wet = 0;
        for (int k = 0; k < 4; ++k)
            if (const int i = 2 * x + k % 2, j = 2 * y + k / 2; water.depth(i, j) > kWetM)
                sum += water.surface(i, j), ++wet;
        return wet ? static_cast<float>(sum / wet) : kDry;
    };
    // The Moon pulls at the water that it has piled up. That turns the Earth more slowly or faster about its axis, and drives the
    // Moon along its path or holds it back.
    struct Couple
    {
        double axis = 0, path = 0;
    };
    std::vector<Couple> couples(static_cast<std::size_t>(rows));
    double spins = 0, drives = 0, counted = 0; // J that the turning of the Earth has lost and the path of the Moon has gained, and in how many seconds
    const double settled = std::min(m_moon.comesDays + 1, 0.5 * (m_moon.comesDays + m_moon.days)) * 86400;
    const auto watch = [&](double during) { // for how long it counts for the couples
        const double seconds = water.seconds(), round = 2 * kPi / NearMoon::monthS(m_moon.distance(seconds));
        const NearMoon::Overhead o = m_moon.moon(seconds);
        const Vec moonwards = direction(o.latitudeDeg * kDeg, o.longitudeDeg * kDeg), onwards = cross(poleOfPath(m_moon, seconds), moonwards);
        const Pulling moon{strength(kMoonShare, m_moon.distance(seconds), true), moonwards};
        each([&](int j) {
            Couple sum;
            for (int i = 0; i < columns; ++i)
            {
                const std::size_t k = chart->index(i, j);
                everWet[k] |= !chart->sea[k] && water.depth(i, j) > kWetM;
                if (during <= 0)
                    continue;
                const Vec &p = points[k];
                const double pull = water.change(i, j) * moon.slope(dot(p, moonwards));
                sum.axis += pull * (p.x * moonwards.y - p.y * moonwards.x), sum.path += pull * dot(p, onwards);
            }
            const double area = chart->area[static_cast<std::size_t>(j)];
            couples[static_cast<std::size_t>(j)] = {sum.axis * area, sum.path * area};
        });
        if (during > 0)
        {
            Couple all;
            for (const Couple &c : couples)
                all.axis += c.axis, all.path += c.path;
            counted += during;
            spins -= during * kSpin * kWaterRho * kGravity * all.axis, drives += during * round * kWaterRho * kGravity * all.path;
        }
        parallel(threads, highHalf, [&](int from, int to) {
            for (int y = from; y < to; ++y)
                for (int x = 0; x < wideHalf; ++x)
                {
                    const std::size_t k = static_cast<std::size_t>(y * wideHalf + x);
                    const float at = levelOf(x, y);
                    if (at <= kDry)
                        continue;
                    worst.m_highest[k] = std::max(worst.m_highest[k], at), worst.m_lowest[k] = std::min(worst.m_lowest[k], at);
                }
        }, 8);
    };
    const auto keep = [&] {
        const auto s = std::make_shared<Snapshot>();
        s->seconds = water.seconds();
        s->level.resize(blocks), s->east.resize(blocks), s->north.resize(blocks);
        parallel(threads, highHalf, [&](int from, int to) {
            for (int y = from; y < to; ++y)
                for (int x = 0; x < wideHalf; ++x)
                {
                    const std::size_t k = static_cast<std::size_t>(y * wideHalf + x);
                    s->level[k] = packHeight(levelOf(x, y));
                    double across = 0, up = 0;
                    for (int n = 0; n < 4; ++n)
                        across += 0.25 * water.eastMps(2 * x + n % 2, 2 * y + n / 2), up += 0.25 * water.northMps(2 * x + n % 2, 2 * y + n / 2);
                    // From the axes of the grid to true east and north.
                    const Vec p = chart->point(2 * x + 1, 2 * y + 1), h = {chart->z.x, chart->z.y, chart->z.z};
                    const double flat = std::max(std::hypot(p.x, p.y), 1e-6);
                    const Vec east = {-p.y / flat, p.x / flat, 0}, north = {-p.z * p.x / flat, -p.z * p.y / flat, flat};
                    const double a = dot(h, east), b = dot(h, north), l = std::max(std::hypot(a, b), 1e-6); // towards the north of the grid
                    s->east[k] = packSpeed((across * b + up * a) / l), s->north[k] = packSpeed((up * b - across * a) / l);
                }
        }, 8);
        double wet = 0, ever = 0;
        for (int j = 0; j < rows; ++j)
            for (int i = 0; i < columns; ++i)
                if (const std::size_t k = chart->index(i, j); !chart->sea[k])
                    wet += water.depth(i, j) > kWetM ? chart->area[static_cast<std::size_t>(j)] : 0, ever += everWet[k] ? chart->area[static_cast<std::size_t>(j)] : 0;
        s->whole.landWet = wet / landAll, s->whole.movingJ = water.energy().kineticJ;
        worst.landWet = ever / landAll;
        if (counted > 0)
            worst.spinWatts = spins / counted, worst.moonWatts = drives / counted, worst.rounds = std::abs(counted / m_moon.passesS());
        const auto known = std::make_shared<const Extremes>(worst);
        const std::lock_guard hold(m_lock);
        m_snapshots.push_back(s);
        m_extremes = known;
        m_progress.seconds = s->seconds;
        m_progress.workSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    };
    watch(0);
    keep();
    const double until = m_moon.days * 86400;
    double next = kKeepS;
    bool cut = false;
    while (!m_cancel && !cut && water.seconds() < until)
    {
        weigh();
        tug(water.seconds());
        const double from = water.seconds();
        water.step(kStep);
        watch(from > settled ? water.seconds() - from : 0);
        cut = m_finish && water.seconds() < until;
        if (cut || water.seconds() >= next || water.seconds() >= until)
            keep(), next = water.seconds() + kKeepS;
    }
    const std::lock_guard hold(m_lock);
    m_progress.finished = !m_cancel;
    m_progress.cut = cut;
    if (cut)
        m_progress.until = water.seconds();
    m_progress.seconds = std::max(m_progress.seconds, m_progress.finished ? m_progress.until : 0);
}

Tides::Pair Tides::around(double seconds) const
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

Tides::Here Tides::at(double latitudeDeg, double longitudeDeg, double seconds) const
{
    const Pair two = around(seconds);
    std::shared_ptr<const TideChart> chart;
    {
        const std::lock_guard hold(m_lock);
        chart = m_chart;
    }
    Here h;
    const Place place = m_relief->at(latitudeDeg, longitudeDeg);
    h.groundM = place.ocean ? place.heightM : std::max(place.heightM, 0.0);
    if (!two.before || !chart)
        return h;
    const TideChart::Between spot = chart->between(latitudeDeg, longitudeDeg);
    const auto of = [&](const Snapshot &s) { return static_cast<double>(level(spot, [&](std::size_t k) { return unpackHeight(s.level[k]); })); };
    const double a = of(*two.before), b = of(*two.after), dry = static_cast<double>(kDry);
    // Water that has only just come, or is about to go, comes and goes from the level of the ground.
    const double x = a > dry ? a : std::min(b, h.groundM), y = b > dry ? b : std::min(a, h.groundM);
    h.wet = a > dry || b > dry;
    if (!h.wet)
        return h;
    h.seaM = std::lerp(x, y, two.part);
    h.waterM = std::max(0.0, h.seaM - h.groundM);
    if (!two.before->east.empty() && !two.after->east.empty())
        for (std::size_t k = 0; k < 4; ++k)
        {
            const std::size_t c = spot.block[k];
            const double share = static_cast<double>(spot.share[k]) / 100;
            h.eastMps += share * std::lerp(static_cast<double>(two.before->east[c]), static_cast<double>(two.after->east[c]), two.part);
            h.northMps += share * std::lerp(static_cast<double>(two.before->north[c]), static_cast<double>(two.after->north[c]), two.part);
        }
    return h;
}

Tides::Story Tides::story(double latitudeDeg, double longitudeDeg) const
{
    std::vector<double> times;
    const bool land = !m_relief->at(latitudeDeg, longitudeDeg).ocean;
    std::shared_ptr<const TideChart> chart;
    std::shared_ptr<const Extremes> ext;
    {
        const std::lock_guard hold(m_lock);
        chart = m_chart;
        ext = m_extremes;
        for (const auto &s : m_snapshots)
            times.push_back(s->seconds);
    }
    Story out;
    bool wet = false;
    double since = 0, under = 0, last = 0;
    bool everWetHere = false;
    for (double t : times)
    {
        const Here h = at(latitudeDeg, longitudeDeg, t);
        const bool now = land && h.waterM > kWetM;
        if (now && out.comesS < 0)
            out.comesS = t;
        out.floods += now && !wet;
        wet = now;
        if (land && h.waterM > out.deepestM)
            out.deepestM = h.waterM, out.deepestS = t;
        if (t > m_moon.comesDays * 86400)
            since += t - last, under += now ? t - last : 0;
        if (h.wet)
            out.highestM = std::max(out.highestM, h.seaM), out.lowestM = std::min(out.lowestM, h.seaM);
        if (h.waterM > kWetM)
        {
            everWetHere = true;
            out.fastestMps = std::max(out.fastestMps, std::hypot(h.eastMps, h.northMps));
        }
        last = t;
    }
    if (everWetHere && out.fastestMps == 0 && chart && ext && ext->m_fastest.size() == static_cast<std::size_t>(chart->columns / 2) * static_cast<std::size_t>(chart->rows / 2))
    {
        const TideChart::Between spot = chart->between(latitudeDeg, longitudeDeg);
        double fast = 0;
        for (std::size_t k = 0; k < 4; ++k)
            fast += static_cast<double>(spot.share[k]) * static_cast<double>(ext->m_fastest[spot.block[k]]);
        out.fastestMps = fast;
    }
    out.under = since > 0 ? under / since : 0;
    return out;
}

void Tides::waters(double seconds, int columns, int rows, std::vector<float> &surfaceM) const
{
    const Pair two = around(seconds);
    surfaceM.assign(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows), kDry);
    std::shared_ptr<const TideChart> chart;
    {
        const std::lock_guard hold(m_lock);
        chart = m_chart;
    }
    if (!two.before || !chart)
        return;
    // Where water has only just come or gone, it is taken to be there for half of the time.
    const float part = static_cast<float>(two.part);
    std::vector<float> now(two.before->level.size());
    for (std::size_t k = 0; k < now.size(); ++k)
    {
        const float a = unpackHeight(two.before->level[k]), b = unpackHeight(two.after->level[k]);
        now[k] = a > kDry && b > kDry ? std::lerp(a, b, part) : part < 0.5F ? a : b;
    }
    parallel(4, rows, [&](int from, int to) {
        for (int y = from; y < to; ++y)
            for (int x = 0; x < columns; ++x)
                surfaceM[static_cast<std::size_t>(y) * static_cast<std::size_t>(columns) + static_cast<std::size_t>(x)] =
                    level(chart->between(-90 + 180 * (y + 0.5) / rows, -180 + 360 * (x + 0.5) / columns), [&](std::size_t k) { return now[k]; });
    }, 16);
}

Tides::Whole Tides::whole(double seconds) const
{
    const Pair two = around(seconds);
    if (!two.before)
        return {};
    return {std::lerp(two.before->whole.landWet, two.after->whole.landWet, two.part), std::lerp(two.before->whole.movingJ, two.after->whole.movingJ, two.part)};
}

std::shared_ptr<const Tides::Extremes> Tides::extremes() const
{
    const std::lock_guard hold(m_lock);
    return m_extremes;
}

double Tides::Extremes::highestM(double latitudeDeg, double longitudeDeg) const
{
    return static_cast<double>(level(m_chart->between(latitudeDeg, longitudeDeg), [&](std::size_t k) { return m_highest[k]; }));
}

double Tides::Extremes::lowestM(double latitudeDeg, double longitudeDeg) const
{
    return static_cast<double>(level(m_chart->between(latitudeDeg, longitudeDeg), [&](std::size_t k) { return m_lowest[k] < -kDry ? m_lowest[k] : kDry; }));
}

Tides::Toll Tides::toll(const Extremes &extremes, const Relief &relief, const People &people, const std::atomic<bool> *stop)
{
    Toll t;
    people.visit(0, 0, kPi * kEarthRadiusM * 1.01, [&](double latitude, double longitude, double, double count) {
        if (stop && *stop)
            return;
        const Place p = relief.at(latitude, longitude);
        const double deep = extremes.deepestM(latitude, longitude, p.ocean ? 0 : std::max(p.heightM, 0.0));
        t.flooded += deep >= 2 ? count : 0, t.wet += deep >= 1 ? count : 0;
    });
    double all = 0;
    for (int j = 0; j < relief.rows() && !(stop && *stop); ++j)
        for (int i = 0; i < relief.columns(); ++i)
            if (const Place p = relief.cell(i, j); !p.ocean)
            {
                const double latitude = -90 + 180 * (j + 0.5) / relief.rows(), w = std::cos(latitude * kDeg);
                all += w, t.land += extremes.deepestM(latitude, -180 + 360 * (i + 0.5) / relief.columns(), std::max(p.heightM, 0.0)) >= kWetM ? w : 0;
            }
    t.land /= std::max(all, 1e-9);
    return t;
}

Tides::Braking Tides::braking(const Extremes &extremes, double distanceM, double share)
{
    constexpr double seaKg = 1.335e18 * kWaterRho, warms = 3990; // NOAA's volume of the sea, m3, and J/kg/K
    constexpr double year = kYearDays * 86400, day = 2 * kPi / kSpin, moonKg = kMoonShare * kEarthGm / 6.6743e-11;
    // The energy of the spin is half the inertia times its square, and that of the path half the Earth's pull on the Moon times the distance.
    const bool stays = std::abs(NearMoon{.distanceM = distanceM}.passesS()) > year;
    return {day * share * extremes.spinWatts * year / (kInertia * kSpin * kSpin), 2 * distanceM * distanceM * share * extremes.moonWatts * year / (kEarthGm * moonKg), share * extremes.watts() * year / (seaKg * warms), stays || extremes.rounds >= 1, stays};
}

Tides::Wave Tides::wave(double latitudeDeg, double longitudeDeg, double periodS, int periods) const
{
    std::vector<double> times;
    {
        const std::lock_guard hold(m_lock);
        for (const auto &s : m_snapshots)
            times.push_back(s->seconds);
    }
    if (times.size() < 3)
        return {};
    // The least squares of a level, a cosine and a sine.
    double sums[3][4] = {};
    for (double t : times)
        if (t >= times.back() - periods * periodS)
        {
            const double turn = 2 * kPi * t / periodS, row[4] = {1, std::cos(turn), std::sin(turn), at(latitudeDeg, longitudeDeg, t).seaM};
            for (int a = 0; a < 3; ++a)
                for (int b = 0; b < 4; ++b)
                    sums[a][b] += row[a] * row[b];
        }
    for (int a = 0; a < 3; ++a)
        for (int b = 0; b < 3; ++b)
            if (b != a && sums[a][a] != 0)
                for (int c = 3; c >= a; --c)
                    sums[b][c] -= sums[b][a] / sums[a][a] * sums[a][c];
    const double c = sums[1][3] / sums[1][1], s = sums[2][3] / sums[2][2];
    return {std::hypot(c, s), std::atan2(s, c)};
}

bool BakeStore::saveTides(const Relief &relief, const Tides &tides, const std::optional<Tides::Toll> &toll,
                          int level) const
{
    using namespace bakeio;
    std::shared_ptr<const TideChart> chart;
    std::shared_ptr<const Tides::Extremes> ext;
    std::vector<std::shared_ptr<const Tides::Snapshot>> snaps;
    Tides::Progress prog;
    {
        const std::lock_guard hold(tides.m_lock);
        if (!tides.m_progress.finished || tides.m_progress.cut || !tides.m_chart || !tides.m_extremes || tides.m_snapshots.empty())
            return false;
        chart = tides.m_chart;
        ext = tides.m_extremes;
        snaps = tides.m_snapshots;
        prog = tides.m_progress;
    }

    const int cols = chart->columns, rows = chart->rows;
    const std::size_t blocks = static_cast<std::size_t>(cols / 2) * static_cast<std::size_t>(rows / 2);
    if (blocks == 0 || ext->m_highest.size() != blocks || ext->m_lowest.size() != blocks)
        return false;
    for (const auto &s : snaps)
        if (!s || s->level.size() != blocks || s->east.size() != blocks || s->north.size() != blocks)
            return false;

    BinWriter w;
    w.i32(cols);
    w.i32(rows);
    w.f64(prog.seconds);
    w.f64(prog.until);
    w.f64(ext->landWet);
    w.f64(ext->spinWatts);
    w.f64(ext->moonWatts);
    w.f64(ext->rounds);
    w.u8(toll.has_value() ? 1u : 0u);
    if (toll)
    {
        w.f64(toll->flooded);
        w.f64(toll->wet);
        w.f64(toll->land);
    }

    w.shuffledF32(ext->m_highest.data(), blocks);
    w.shuffledF32(ext->m_lowest.data(), blocks);

    // Mask of blocks that are ever wet across the run (skips ~30% always-dry land blocks).
    const std::size_t maskBytes = (blocks + 7) / 8;
    std::vector<std::uint8_t> activeMask(maskBytes, 0);
    std::vector<std::uint8_t> everWet(blocks, 0);
    for (const auto &s : snaps)
        for (std::size_t b = 0; b < blocks; ++b)
            if (s->level[b] != kNone)
                everWet[b] = 1;
    std::vector<std::size_t> active;
    active.reserve(blocks);
    for (std::size_t b = 0; b < blocks; ++b)
        if (everWet[b])
        {
            activeMask[b >> 3] |= static_cast<std::uint8_t>(1u << (b & 7));
            active.push_back(b);
        }
    w.bytes(activeMask.data(), maskBytes);

    // Thin long-period tides (|passesS| >= 12 h) to hourly (and hangs to 2 h after day 4); keep fast orbits (near) at 30 min for days 0-2 and hourly after.
    std::vector<std::size_t> keep;
    const double absPass = std::abs(tides.m_moon.passesS());
    const bool thinHourly = snaps.size() > 150 && absPass >= 12.0 * 3600.0;
    const bool hangsSlow = thinHourly && absPass > 30.0 * 86400.0;
    const bool thinNear = snaps.size() > 150 && !thinHourly;
    for (std::size_t i = 0; i < snaps.size(); ++i)
    {
        const double t = snaps[i]->seconds;
        const std::size_t stride = hangsSlow && t > 4.0 * 86400.0 ? 4
                                 : thinHourly || (thinNear && t > 2.0 * 86400.0) ? 2
                                 : 1;
        if ((i % stride == 0) || i + 1 == snaps.size())
            keep.push_back(i);
    }
    const std::size_t K = keep.size();

    w.u32(static_cast<std::uint32_t>(K));
    for (std::size_t idx : keep)
    {
        const auto &s = snaps[idx];
        w.f64(s->seconds);
        w.f64(s->whole.landWet);
        w.f64(s->whole.movingJ);
    }

    const std::size_t A = active.size();
    if (A > 0)
    {
        // Peak flow speed across ALL live snapshots per active block (used by story().fastestMps; ~100 KB vs ~35 MB per-frame vectors).
        std::vector<std::uint16_t> fastest16(A, 0);
        for (std::size_t a = 0; a < A; ++a)
        {
            const std::size_t b = active[a];
            float peak = 0.f;
            for (const auto &s : snaps)
                if (s->level[b] != kNone)
                    peak = std::max(peak, std::hypot(static_cast<float>(s->east[b]), static_cast<float>(s->north[b])) * 0.01f);
            fastest16[a] = f32ToF16(peak);
        }
        w.shuffledU16(fastest16.data(), A);

        const int levelStep = tides.m_moon.distanceM <= 30000e3 ? 16 : 8;
        const int halfStep = levelStep / 2;
        w.u8(static_cast<std::uint8_t>(levelStep));

        const std::size_t KA = K * A;
        const std::size_t wetBytes = (KA + 7) / 8;
        std::vector<std::uint8_t> wetBits(wetBytes, 0);
        std::vector<std::int16_t> p1L(A, 0), p2L(A, 0);
        std::vector<std::uint16_t> dL(KA);
        const auto qLevel = [levelStep, halfStep](std::int16_t v) -> std::int16_t {
            const int x = v;
            return static_cast<std::int16_t>(x >= 0 ? (x + halfStep) / levelStep : (x - halfStep) / levelStep);
        };
        for (std::size_t k = 0; k < K; ++k)
        {
            const Tides::Snapshot &s = *snaps[keep[k]];
            for (std::size_t a = 0; a < A; ++a)
            {
                const std::size_t b = active[a];
                const std::size_t idx = k * A + a;
                const bool wet = s.level[b] != kNone;
                if (wet)
                    wetBits[idx >> 3] |= static_cast<std::uint8_t>(1u << (idx & 7));
                // 2nd-order linear prediction along the smooth tidal cycle shrinks residuals ~4x.
                const std::int16_t predL = k >= 2 ? static_cast<std::int16_t>(2 * p1L[a] - p2L[a]) : p1L[a];
                const std::int16_t curL = wet ? qLevel(s.level[b]) : p1L[a];
                dL[idx] = zigzag16(static_cast<std::int16_t>(curL - predL));
                p2L[a] = p1L[a], p1L[a] = curL;
            }
        }
        w.bytes(wetBits.data(), wetBytes);
        w.shuffledU16(dL.data(), KA);
    }
    return saveRaw(tidesKey(relief, tides.m_moon, tides.m_settings), w.buf.data(), w.buf.size(), level);
}

std::optional<BakedTides> BakeStore::loadTides(const std::shared_ptr<const Relief> &relief, const NearMoon &moon,
                                               const TideSettings &settings) const
{
    using namespace bakeio;
    if (!relief)
        return std::nullopt;
    TideSettings aligned = settings;
    aligned.columns = std::clamp(aligned.columns, 128, 4096) / 32 * 32;
    std::vector<std::uint8_t> raw;
    if (!loadRaw(tidesKey(*relief, moon, aligned), 256ull * 1024 * 1024, raw))
        return std::nullopt;
    BinReader r(raw.data(), raw.size());

    const int cols = r.i32(), rows = r.i32();
    if (!r.ok() || cols != aligned.columns || rows != cols / 2)
        return std::nullopt;
    const std::size_t blocks = static_cast<std::size_t>(cols / 2) * static_cast<std::size_t>(rows / 2);

    Tides::Progress prog;
    prog.seconds = r.f64();
    prog.until = r.f64();
    prog.finished = true;
    prog.cut = false;
    auto ext = std::make_shared<Tides::Extremes>();
    ext->landWet = r.f64();
    ext->spinWatts = r.f64();
    ext->moonWatts = r.f64();
    ext->rounds = r.f64();
    const std::uint8_t hasToll = r.u8();
    if (!r.ok() || hasToll > 1 ||
        !allFinite(prog.seconds, prog.until, ext->landWet, ext->spinWatts, ext->moonWatts, ext->rounds))
        return std::nullopt;

    std::optional<Tides::Toll> toll;
    if (hasToll != 0)
    {
        Tides::Toll t;
        t.flooded = r.f64();
        t.wet = r.f64();
        t.land = r.f64();
        if (!r.ok() || !allFinite(t.flooded, t.wet, t.land))
            return std::nullopt;
        toll = t;
    }

    ext->m_highest.resize(blocks);
    ext->m_lowest.resize(blocks);
    if (!r.shuffledF32(ext->m_highest.data(), blocks) || !r.shuffledF32(ext->m_lowest.data(), blocks))
        return std::nullopt;
    for (std::size_t b = 0; b < blocks; ++b)
        if (!allFinite(ext->m_highest[b], ext->m_lowest[b]))
            return std::nullopt;

    const std::size_t maskBytes = (blocks + 7) / 8;
    std::vector<std::uint8_t> activeMask(maskBytes);
    if (!r.readBytes(activeMask.data(), maskBytes))
        return std::nullopt;
    std::vector<std::size_t> active;
    active.reserve(blocks);
    for (std::size_t b = 0; b < blocks; ++b)
        if ((activeMask[b >> 3] & (1u << (b & 7))) != 0)
            active.push_back(b);

    std::size_t K = 0;
    if (!r.readCount(K, 4000, 24) || K == 0)
        return std::nullopt;
    std::vector<std::shared_ptr<Tides::Snapshot>> snaps(K);
    for (std::size_t k = 0; k < K; ++k)
    {
        auto s = std::make_shared<Tides::Snapshot>();
        s->seconds = r.f64();
        s->whole.landWet = r.f64();
        s->whole.movingJ = r.f64();
        if (!r.ok() || !allFinite(s->seconds, s->whole.landWet, s->whole.movingJ) ||
            (k > 0 && s->seconds < snaps[k - 1]->seconds))
            return std::nullopt;
        s->level.assign(blocks, kNone);
        snaps[k] = std::move(s);
    }

    const std::size_t A = active.size();
    ext->m_fastest.assign(blocks, 0.f);
    if (A > 0)
    {
        if (K > std::numeric_limits<std::size_t>::max() / A)
            return std::nullopt;
        const std::size_t KA = K * A;
        const std::size_t wetBytes = (KA + 7) / 8;
        if (r.remaining() != A * 2 + 1 + wetBytes + KA * 2)
            return std::nullopt;
        std::vector<std::uint16_t> fastest16(A);
        if (!r.shuffledU16(fastest16.data(), A))
            return std::nullopt;
        const int levelStep = r.u8();
        if (!r.ok() || levelStep < 1 || levelStep > 32)
            return std::nullopt;
        std::vector<std::uint8_t> wetBits(wetBytes);
        std::vector<std::uint16_t> dL(KA);
        if (!r.readBytes(wetBits.data(), wetBytes) || !r.shuffledU16(dL.data(), KA))
            return std::nullopt;
        for (std::size_t a = 0; a < A; ++a)
            ext->m_fastest[active[a]] = f16ToF32(fastest16[a]);

        std::vector<std::int16_t> p1L(A, 0), p2L(A, 0);
        for (std::size_t k = 0; k < K; ++k)
        {
            Tides::Snapshot &s = *snaps[k];
            for (std::size_t a = 0; a < A; ++a)
            {
                const std::size_t b = active[a];
                const std::size_t idx = k * A + a;
                const bool wet = (wetBits[idx >> 3] & (1u << (idx & 7))) != 0;

                const std::int16_t predL = k >= 2 ? static_cast<std::int16_t>(2 * p1L[a] - p2L[a]) : p1L[a];
                const std::int16_t curL = static_cast<std::int16_t>(predL + unzigzag16(dL[idx]));
                p2L[a] = p1L[a], p1L[a] = curL;
                if (wet)
                    s.level[b] = static_cast<std::int16_t>(std::clamp<int>(curL * levelStep, -32767, 32767));
            }
        }
    }
    if (!r.atEnd())
        return std::nullopt;

    // Only the grid axes are needed for runtime queries after work() finishes.
    auto chart = std::make_shared<TideChart>();
    chart->columns = cols;
    chart->rows = rows;
    chart->z = direction(75 * kDeg, -45 * kDeg);
    chart->x = direction(-15 * kDeg, -45 * kDeg);
    chart->y = {chart->z.y * chart->x.z - chart->z.z * chart->x.y, chart->z.z * chart->x.x - chart->z.x * chart->x.z,
                chart->z.x * chart->x.y - chart->z.y * chart->x.x};
    ext->m_chart = chart;

    std::shared_ptr<Tides> out(new Tides);
    out->m_relief = relief;
    out->m_moon = moon;
    out->m_settings = aligned;
    out->m_chart = std::move(chart);
    out->m_extremes = std::move(ext);
    out->m_snapshots.reserve(K);
    for (auto &s : snaps)
        out->m_snapshots.push_back(std::move(s));
    out->m_progress = prog;
    return BakedTides{std::move(out), toll};
}
} // namespace impact
