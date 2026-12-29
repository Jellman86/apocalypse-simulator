// The fall of volcanic ash. Formulas of others carry their source, and assumptions of our own are marked as such.
//
// [C14] Costa et al. (2014), Frontiers in Earth Science 2, 16: the ash of Toba, 74,000 years ago.
// [M16] Mastin et al. (2016), Atmospheric Chemistry and Physics 16, 9399: how ash clumps, from four eruptions.
// [WH]  Wilson & Huang (1979), Earth and Planetary Science Letters 44, 311: how fast grains of ash fall, as given in [M16].
#include "ImpactCore/Ash.h"

#include "ImpactCore/Shock.h"
#include "Parallel.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <fstream>
#include <mutex>
#include <thread>
#include <vector>

namespace impact
{
namespace
{
constexpr double kAshPi = 3.14159265358979323846, kAshRad = kAshPi / 180;
constexpr int kWeatherMonths = 12, kWeatherRows = 36, kWeatherColumns = 72;
constexpr double kWindStep = 0.75;

// Air by height, every 250 m up to 60 km.
struct Column
{
    static constexpr double kStep = 250, kTop = 60000;
    struct Air
    {
        double density = 0.0, sticky = 0.0, free = 0.0; // kg/m3, viscosity in Pa s, and how far its molecules fly, m
    };
    std::vector<Air> layers;
    Column()
    {
        const StillAir air = StillAir::standard();
        for (double z = 0; z <= kTop; z += kStep)
        {
            const double p = air.pressure(z), density = air.density(z), kelvin = p / (287.05 * density);
            const double sticky = 1.458e-6 * std::pow(kelvin, 1.5) / (kelvin + 110.4); // Sutherland, as in the standard atmosphere
            layers.push_back({density, sticky, sticky / p * std::sqrt(kAshPi * 287.05 * kelvin / 2)});
        }
    }
    Air at(double z) const
    {
        const double x = std::clamp(z / kStep, 0.0, static_cast<double>(layers.size()) - 1.001);
        const std::size_t i = static_cast<std::size_t>(x);
        const double t = x - static_cast<double>(i);
        const Air &a = layers[i], &b = layers[i + 1];
        return {a.density + (b.density - a.density) * t, a.sticky + (b.sticky - a.sticky) * t, a.free + (b.free - a.free) * t};
    }
};
const Column &column()
{
    static const Column c;
    return c;
}

struct Vector
{
    double x = 0.0, y = 0.0, z = 0.0;
    Vector operator+(const Vector &o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vector operator*(double s) const { return {x * s, y * s, z * s}; }
    double dot(const Vector &o) const { return x * o.x + y * o.y + z * o.z; }
    Vector unit() const { return *this * (1 / std::max(std::sqrt(dot(*this)), 1e-12)); }
};
Vector place(double latitudeDeg, double longitudeDeg)
{
    const double lat = latitudeDeg * kAshRad, lon = longitudeDeg * kAshRad;
    return {std::cos(lat) * std::cos(lon), std::cos(lat) * std::sin(lon), std::sin(lat)};
}
double latitudeOf(const Vector &p) { return std::asin(std::clamp(p.z, -1.0, 1.0)) / kAshRad; }
double longitudeOf(const Vector &p) { return std::atan2(p.y, p.x) / kAshRad; }
Vector eastOf(const Vector &p) { return Vector{-p.y, p.x, 0}.unit(); }
Vector northOf(const Vector &p, const Vector &east) { return {p.y * east.z - p.z * east.y, p.z * east.x - p.x * east.z, p.x * east.y - p.y * east.x}; }
void carry(Vector &p, const Weather::Wind &by, double seconds)
{
    const Vector east = eastOf(p), north = northOf(p, east);
    p = (p + (east * by.east + north * by.north) * (seconds / kEarthRadiusM)).unit();
}

// A row of random numbers for each grain, the same on every computer.
struct Dice
{
    std::uint64_t state;
    explicit Dice(std::uint64_t seed) : state(seed * 0x9E3779B97F4A7C15u + 0x1234567u) {}
    double next() // above 0 and below 1
    {
        std::uint64_t z = state += 0x9E3779B97F4A7C15u; // SplitMix64
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9u;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBu;
        return (static_cast<double>((z ^ (z >> 31)) >> 11) + 0.5) / 9007199254740992.0;
    }
    double bell() { return std::sqrt(-2 * std::log(next())) * std::cos(2 * kAshPi * next()); }
};

// The sizes of the grains, as powers of two: 2^-phi mm. [C14] Table 1 has two bells for Toba, taken here to weigh the same.
// All below 1/16 mm and some of those up to 1/4 mm stick together as clumps. [M16] Sect. 3.2
constexpr double kCoarse = 1, kFine = 6, kSpread = 2;
double clumped(double phi) { return std::clamp((phi - 2) / 2, 0.0, 1.0); }
struct Clump
{
    double phi, spread, density;
};
constexpr Clump kClumps[] = {{2.4, 0.1, 600}, {2.5, 0, 200}}; // [M16], then [C14]
constexpr double kLongGrain = 0.44;                          // shape of a grain of pumice or glass. [M16] Sect. 3.1
// Large grains are full of bubbles. The straight line from 2 mm to 1/8 mm is our choice.
double densityOf(double phi) { return 1000 + 1500 * std::clamp((phi + 1) / 4, 0.0, 1.0); }

constexpr double kSuzuki = 8;        // most of the ash leaves the column near its top. [M16] Table 1; [C14] has 9
constexpr double kStiff = 0.02;      // buoyancy frequency of the stratosphere, 1/s
constexpr double kPush = 0.2;        // the front of the flat cloud, from simulations of Pinatubo quoted in [C14]
constexpr double kDays = 10;         // followed for no longer than this
double scaleOfRing(double metres) { return std::log1p(metres / AshFall::kNearestM); }
const double kRingStep = scaleOfRing(kAshPi * kEarthRadiusM) / AshFall::kRings;
double edgeOfRing(int i) { return AshFall::kNearestM * std::expm1(i * kRingStep); }
double areaOfRing(int i) { return 2 * kAshPi * kEarthRadiusM * kEarthRadiusM * (std::cos(edgeOfRing(i) / kEarthRadiusM) - std::cos(edgeOfRing(i + 1) / kEarthRadiusM)); }
} // namespace

// ---------------------------------------------------------------- weather

std::optional<Weather> Weather::load(const std::string &path)
{
    std::ifstream file(path, std::ios::binary);
    const std::vector<char> data{std::istreambuf_iterator<char>(file), {}};
    return read(data.data(), data.size());
}

std::optional<Weather> Weather::read(const void *data, std::size_t bytes)
{
    const char *next = static_cast<const char *>(data);
    const auto take = [&](void *to, std::size_t count) {
        if (count > bytes)
            return false;
        std::memcpy(to, next, count);
        next += count, bytes -= count;
        return true;
    };
    char name[4];
    std::uint16_t size[4];
    float hours = 0;
    if (!take(name, 4) || std::memcmp(name, "WE01", 4) || !take(size, sizeof size) || !take(&hours, 4))
        return std::nullopt;
    if (size[0] != kWeatherMonths || size[1] < 2 || size[1] > 100 || size[2] != kWeatherRows || size[3] != kWeatherColumns || !(hours > 0))
        return std::nullopt;
    Weather w;
    w.m_levels = size[1], w.m_hours = static_cast<double>(hours);
    std::vector<float> levels(size[1]);
    if (!take(levels.data(), levels.size() * 4))
        return std::nullopt;
    // The height at which the standard atmosphere has this pressure.
    const StillAir air = StillAir::standard();
    for (const float hPa : levels)
    {
        double low = 0, high = 60000;
        for (int i = 0; i < 40; ++i)
        {
            const double middle = (low + high) / 2;
            (air.pressure(middle) > static_cast<double>(hPa) * 100 ? low : high) = middle;
        }
        w.m_heights.push_back(low);
    }
    const std::size_t cells = kWeatherMonths * kWeatherRows * kWeatherColumns, belts = static_cast<std::size_t>(kWeatherMonths * w.m_levels * kWeatherRows);
    w.m_warmth.resize(cells);
    for (std::vector<std::int8_t> *v : {&w.m_east, &w.m_north})
        v->resize(cells * static_cast<std::size_t>(w.m_levels));
    for (std::vector<std::int8_t> *v : {&w.m_eastScatter, &w.m_northScatter})
        v->resize(belts);
    bool whole = take(w.m_warmth.data(), cells * 2);
    for (std::vector<std::int8_t> *v : {&w.m_east, &w.m_north, &w.m_eastScatter, &w.m_northScatter})
        whole = whole && take(v->data(), v->size());
    return whole ? std::optional(std::move(w)) : std::nullopt;
}

namespace
{
// Two neighbours and how far it is towards the second.
struct Pair
{
    int first = 0, second = 0;
    double share = 0.0;
};
Pair around(double x, int count) // on a ring
{
    const double low = std::floor(x);
    const int i = ((static_cast<int>(low) % count) + count) % count;
    return {i, (i + 1) % count, x - low};
}
Pair along(double x, int count) // on a line with ends
{
    const double at = std::clamp(x, 0.0, count - 1.0);
    const int i = std::min(static_cast<int>(at), count - 2);
    return {i, i + 1, at - i};
}
Pair among(const std::vector<double> &steps, double x)
{
    const int count = static_cast<int>(steps.size());
    const int i = std::clamp(static_cast<int>(std::upper_bound(steps.begin(), steps.end(), x) - steps.begin()) - 1, 0, count - 2);
    const double low = steps[static_cast<std::size_t>(i)], high = steps[static_cast<std::size_t>(i + 1)];
    return {i, i + 1, std::clamp((x - low) / (high - low), 0.0, 1.0)};
}
} // namespace

Weather::Wind Weather::wind(double month, double latitudeDeg, double longitudeDeg, double heightM) const
{
    const Pair m = around(month - 0.5, kWeatherMonths), z = among(m_heights, heightM), y = along((latitudeDeg + 87.5) / 5, kWeatherRows), x = around((longitudeDeg + 177.5) / 5, kWeatherColumns);
    Wind out;
    for (int corner = 0; corner < 16; ++corner)
    {
        const auto pick = [corner](const Pair &p, int bit, double &share) { const bool other = corner >> bit & 1; share *= other ? p.share : 1 - p.share; return other ? p.second : p.first; };
        double share = kWindStep;
        const int month1 = pick(m, 0, share), level = pick(z, 1, share), row = pick(y, 2, share), column1 = pick(x, 3, share);
        const std::size_t i = static_cast<std::size_t>(((month1 * m_levels + level) * kWeatherRows + row) * kWeatherColumns + column1);
        out.east += share * m_east[i], out.north += share * m_north[i];
    }
    return out;
}

Weather::Wind Weather::scatter(double month, double latitudeDeg, double heightM) const
{
    const Pair m = around(month - 0.5, kWeatherMonths), z = among(m_heights, heightM), y = along((latitudeDeg + 87.5) / 5, kWeatherRows);
    Wind out;
    for (int corner = 0; corner < 8; ++corner)
    {
        const double share = kWindStep / 3 * (corner & 1 ? m.share : 1 - m.share) * (corner & 2 ? z.share : 1 - z.share) * (corner & 4 ? y.share : 1 - y.share);
        const std::size_t i = static_cast<std::size_t>(((corner & 1 ? m.second : m.first) * m_levels + (corner & 2 ? z.second : z.first)) * kWeatherRows + (corner & 4 ? y.second : y.first));
        out.east += share * m_eastScatter[i], out.north += share * m_northScatter[i];
    }
    return out;
}

double Weather::celsius(double month, double latitudeDeg, double longitudeDeg) const
{
    const Pair m = around(month - 0.5, kWeatherMonths), y = along((latitudeDeg + 87.5) / 5, kWeatherRows), x = around((longitudeDeg + 177.5) / 5, kWeatherColumns);
    double out = 0;
    for (int corner = 0; corner < 8; ++corner)
    {
        const double share = (corner & 1 ? m.share : 1 - m.share) * (corner & 2 ? y.share : 1 - y.share) * (corner & 4 ? x.share : 1 - x.share);
        out += share * 0.01 * m_warmth[static_cast<std::size_t>(((corner & 1 ? m.second : m.first) * kWeatherRows + (corner & 2 ? y.second : y.first)) * kWeatherColumns + (corner & 4 ? x.second : x.first))];
    }
    return out;
}

// ---------------------------------------------------------------- grains and the flat cloud

double fallSpeed(double diameterM, double densityKgM3, double shape, double heightM)
{
    // Weight equals drag, with the drag coefficient 24 / Re shape^-0.828 + 2 (1.07 - shape)^0.5 of [WH], is a quadratic
    // equation for the speed. High up, where molecules fly further than a grain is wide, the first part is less (Cunningham).
    const Column::Air air = column().at(heightM);
    const double slip = 1 + 2.5 * air.free / diameterM;
    const double slow = 18 * air.sticky * std::pow(shape, -0.828) / (diameterM * diameterM * slip), fast = 0.75 * air.density * 2 * std::sqrt(1.07 - shape) / diameterM;
    const double weight = densityKgM3 * 9.80665;
    return 2 * weight / (slow + std::sqrt(slow * slow + 4 * fast * weight));
}

Umbrella::Umbrella(const Eruption &eruption, double latitudeDeg)
    : seconds(eruption.scenario().hours * 3600), turning(2 * 7.2921e-5 * std::abs(std::sin(latitudeDeg * kAshRad))), heightM((1 - 1 / kSuzuki) * eruption.columnM())
{
    // The usual scaling for columns, with the constant from the rate that [C14] gives for Toba: 5e12 m3/s for 1.75e11 kg/s.
    m3PerSecond = 138 * std::pow(eruption.kgPerSecond(), 0.75) / std::pow(kStiff, 1.25);
}
double Umbrella::volumeM3(double at) const { return m3PerSecond * std::clamp(at, 0.0, seconds); }

// Under its own weight the cloud spreads as R^2 dR/dt = push N V / pi. While the eruption goes on that is Eq. 4 of [C14].
// Air that spreads over a turning Earth is turned aside, until a lens is left that turns the other way and is held together by
// that: its thickness is then f R / N, and its volume 2/3 pi f R^3 / N. That limit follows from the balance of forces in a lens
// whose air came from its axis.
double Umbrella::radiusM(double at) const
{
    const double t = std::max(at, 0.0), during = std::min(t, seconds);
    const double spread = kPush * (2 * t - during), limit = turning > 0 ? 1 / turning : 1e30;
    return std::cbrt(3 * kStiff * volumeM3(t) / (2 * kAshPi) * std::min(spread, limit));
}
double Umbrella::thicknessM(double at) const
{
    const double r = radiusM(at);
    return r > 0 ? std::min(volumeM3(at) / (kAshPi * r * r), heightM) : 0;
}

// ---------------------------------------------------------------- the fall

namespace
{
// The number of the picture of the veil at a moment, with parts of a number in between.
constexpr double kFirstPicture = 300;
double pictureOf(double seconds, double last) { return std::log(std::max(seconds, 1.0) / kFirstPicture) / std::log(last / kFirstPicture) * (AshFall::kPictures - 1); }
double pictureAt(int i, double last) { return kFirstPicture * std::pow(last / kFirstPicture, i / (AshFall::kPictures - 1.0)); }
} // namespace

double AshFall::ringM(int ring) { return (edgeOfRing(ring) + edgeOfRing(ring + 1)) / 2; }
double AshFall::ringAt(double metres) { return scaleOfRing(metres) / kRingStep - 0.5; }
double AshFall::momentAt(int i) { return 1800 * std::pow(kDays * 48, i / (kMoments - 1.0)); }

AshFall::AshFall(const Eruption &eruption, double latitudeDeg, double longitudeDeg, const Weather &weather, int day, int grains, int threads, std::atomic<float> *progress, const std::atomic<bool> *stop)
    : m_latitude(latitudeDeg), m_longitude(longitudeDeg)
{
    const Umbrella cloud(eruption, latitudeDeg);
    const Vector vent = place(latitudeDeg, longitudeDeg);
    const double top = eruption.columnM(), month0 = eruption.scenario().month + 0.5, last = kDays * 86400 + cloud.seconds;
    const auto monthAt = [month0](double seconds) { return month0 + seconds / (365.25 / 12 * 86400); };
    // Once the eruption is over, the cloud drifts as a whole.
    constexpr double kDrift = 1800;
    std::vector<Vector> middle{vent};
    for (double t = cloud.seconds; t < last; t += kDrift)
    {
        Vector p = middle.back();
        carry(p, weather.wind(monthAt(t), latitudeOf(p), longitudeOf(p), cloud.heightM), kDrift);
        middle.push_back(p);
    }

    // How the winds differ from the average, in units of their usual scatter, as it changes from one stretch of time to the next.
    const auto luck = [&weather](Dice &dice, Weather::Wind now, double seconds) {
        const double keeps = std::exp(-seconds / (weather.lastsHours() * 3600)), fresh = std::sqrt(1 - keeps * keeps);
        const double east = dice.bell(), north = dice.bell();
        return Weather::Wind{keeps * now.east + fresh * east, keeps * now.north + fresh * north};
    };
    std::vector<Weather::Wind> shared; // by all grains, if it is one day
    if (day)
    {
        Dice dice(1000003u * static_cast<std::uint64_t>(day));
        shared.push_back(luck(dice, {}, 1e12));
        for (double t = 0; t < last + kDrift; t += kDrift)
            shared.push_back(luck(dice, shared.back(), kDrift));
    }

    constexpr std::size_t kCells = kMoments * kRings * kWays, kSeen = kPictures * kRings * kWays;
    m_last = last;
    m_flatM = cloud.heightM, m_topM = top;
    m_aloft.assign(kSeen, 0);
    constexpr std::size_t kSide = kPictures * kRings * kLevels;
    m_side.assign(kSide, 0);
    std::vector<int> aloftGrains(kPictures * kRings, 0); // that each ring of each picture was made of
    for (std::vector<float> &v : m_down)
        v.assign(kCells, 0);
    std::vector<float> &moreA = m_down[0], &moreB = m_down[1];
    const float each = static_cast<float>(eruption.ashKg() / grains);
    int landed = 0;
    std::mutex lock;
    std::atomic<int> done{0};
    const auto follow = [&](int from, int to) {
        std::array<std::vector<float>, 2> mine{std::vector<float>(kCells, 0), std::vector<float>(kCells, 0)};
        std::vector<float> seen(kSeen, 0);
        std::vector<float> seenAside(kSide, 0);
        std::vector<int> seenGrains(kPictures * kRings, 0);
        double shade = 0;
        int here = 0;
        for (int n = from; n < to; ++n)
        {
            if (stop && *stop)
                return;
            Dice dice(static_cast<std::uint64_t>(n));
            // Which kind of grain. Clumps count twice, half of them for each of the two sets of measurements.
            const double phi = (dice.next() < 0.5 ? kCoarse : kFine) + kSpread * dice.bell();
            const bool clump = dice.next() < clumped(phi);
            const int kind = clump ? n & 1 : 2;
            const Clump &c = kClumps[kind & 1];
            const double size = clump ? c.phi + c.spread * dice.bell() : phi, wide = 1e-3 * std::exp2(-size);
            const double density = clump ? c.density : densityOf(size), shape = clump ? 1.0 : kLongGrain;
            double high = 2; // below the top, as a share of the height: y exp(-A y), [M16] Eq. 1
            while (high > 1)
                high = -(std::log(dice.next()) + std::log(dice.next())) / kSuzuki;
            const double leaves = cloud.seconds * (n + 0.5) / grains;
            double z = top * (1 - high), t = leaves;
            Vector p = vent;
            Weather::Wind now = luck(dice, {}, 1e12);
            const double bearing = 2 * kAshPi * dice.next();
            const float hides = static_cast<float>(1.5 / (density * wide) * eruption.ashKg() / grains); // m2: its outline, for light much shorter than the grain
            shade += static_cast<double>(hides);
            int picture = std::max(0, static_cast<int>(std::ceil(pictureOf(t, last))));
            while (z > 0 && t < last)
            {
                // Short steps to begin with, for the flat cloud pushes a grain out fastest when that has just come into it.
                const double falls = fallSpeed(wide, density, shape, z), step = std::clamp(600 / falls, 20.0, std::min(1800.0, 60 + 0.5 * (t - leaves)));
                const Vector before = p;
                const double highBefore = z;
                const double lat = latitudeOf(p), lon = longitudeOf(p);
                Weather::Wind w = weather.wind(monthAt(t), lat, lon, z);
                const Weather::Wind s = weather.scatter(monthAt(t), lat, z);
                now = day ? shared[std::min(static_cast<std::size_t>(t / kDrift), shared.size() - 1)] : luck(dice, now, step);
                w.east += s.east * now.east, w.north += s.north * now.north;
                // Inside the flat cloud. New air in its middle pushes the rest out evenly, so the air further out than a grain
                // stays further out: 1 - (r/R)^2 goes down as the volume goes up.
                if (std::abs(z - cloud.heightM) < 0.5 * cloud.thicknessM(t))
                {
                    const std::size_t drift = static_cast<std::size_t>(std::max(0.0, t - cloud.seconds) / kDrift);
                    const Vector &c0 = middle[std::min(drift, middle.size() - 1)];
                    const double angle = std::acos(std::clamp(p.dot(c0), -1.0, 1.0)), r = angle * kEarthRadiusM, edge = cloud.radiusM(t);
                    if (r < edge || edge <= 0)
                    {
                        const double wider = cloud.radiusM(t + step), share = edge > 0 ? r / edge : 0;
                        const double turned = std::min(wider * std::sqrt(1 - (1 - share * share) * cloud.volumeM3(t) / cloud.volumeM3(t + step)), 0.98 * kAshPi * kEarthRadiusM) / kEarthRadiusM;
                        Vector way = p + c0 * -p.dot(c0);
                        if (r < 1)
                        {
                            const Vector east = eastOf(c0);
                            way = east * std::cos(bearing) + northOf(c0, east) * std::sin(bearing);
                        }
                        p = c0 * std::cos(turned) + way.unit() * std::sin(turned);
                    }
                }
                carry(p, w, step);
                z -= falls * step, t += step;
                for (; picture < kPictures && pictureAt(picture, last) <= t; ++picture)
                {
                    // Where it was on the way there at the time of the picture.
                    const double reached = std::clamp((pictureAt(picture, last) - t + step) / step, 0.0, 1.0), highThen = highBefore + (z - highBefore) * reached;
                    if (highThen <= 0)
                        break;
                    const Vector then = (before * (1 - reached) + p * reached).unit();
                    const Spot at = spotOf(latitudeOf(then), longitudeOf(then));
                    const Pair ring = along(at.ring, kRings), side = around(at.way, kWays), level = along(highThen / top * kLevels - 0.5, kLevels);
                    for (int corner = 0; corner < 4; ++corner)
                    {
                        const int row = picture * kRings + (corner & 1 ? ring.second : ring.first);
                        const double part = static_cast<double>(hides) * (corner & 1 ? ring.share : 1 - ring.share);
                        seen[static_cast<std::size_t>(row * kWays + (corner & 2 ? side.second : side.first))] += static_cast<float>(part * (corner & 2 ? side.share : 1 - side.share));
                        seenAside[static_cast<std::size_t>(row * kLevels + (corner & 2 ? level.second : level.first))] += static_cast<float>(part * (corner & 2 ? level.share : 1 - level.share));
                    }
                    ++seenGrains[static_cast<std::size_t>(picture * kRings + ring.first)];
                }
            }
            if (z > 0)
                continue;
            ++here;
            const double moment = std::log(std::max(t, 1.0) / 1800) / std::log(kDays * 48) * (kMoments - 1);
            const int when = std::clamp(static_cast<int>(std::ceil(moment)), 0, kMoments - 1);
            const Spot spot = spotOf(latitudeOf(p), longitudeOf(p));
            const Pair ring = along(spot.ring, kRings), side = around(spot.way, kWays);
            for (int corner = 0; corner < 4; ++corner)
            {
                const double share = (corner & 1 ? ring.share : 1 - ring.share) * (corner & 2 ? side.share : 1 - side.share);
                const std::size_t i = static_cast<std::size_t>((when * kRings + (corner & 1 ? ring.second : ring.first)) * kWays + (corner & 2 ? side.second : side.first));
                for (int k = 0; k < 2; ++k)
                    if (kind == 2 || kind == k)
                        mine[static_cast<std::size_t>(k)][i] += static_cast<float>(share) * each * (clump ? 2.F : 1.F);
            }
        }
        const std::lock_guard<std::mutex> hold(lock);
        for (std::size_t i = 0; i < kCells; ++i)
            moreA[i] += mine[0][i], moreB[i] += mine[1][i];
        for (std::size_t i = 0; i < kSeen; ++i)
            m_aloft[i] += seen[i];
        for (std::size_t i = 0; i < kSide; ++i)
            m_side[i] += seenAside[i];
        m_shade += shade / eruption.ashKg();
        for (std::size_t i = 0; i < aloftGrains.size(); ++i)
            aloftGrains[i] += seenGrains[i];
        landed += here;
        if (progress)
            *progress = static_cast<float>(done += to - from) / static_cast<float>(grains);
    };
    const int workers = threads > 0 ? threads : static_cast<int>(std::clamp(std::thread::hardware_concurrency(), 2u, 9u)) - 1;
    parallel(workers, grains, follow, std::max(128, grains / 40));
    m_landed = static_cast<double>(landed) / grains;
    // The cells around the vent are so small that a few grains more or less make mountains. There the ash is spread evenly over
    // as many rings as it takes to have this many grains.
    const auto spreadInside = [](float *cells, int rings) { // evenly
        double all = 0, disc = 0;
        for (int i = 0; i < rings * kWays; ++i)
            all += static_cast<double>(cells[i]);
        for (int ring = 0; ring < rings; ++ring)
            disc += areaOfRing(ring);
        for (int ring = 0; ring < rings; ++ring)
            for (int way = 0; way < kWays; ++way)
                cells[ring * kWays + way] = static_cast<float>(all * areaOfRing(ring) / disc / kWays);
    };
    constexpr double enough = 600;
    int inner = 0;
    for (double count = 0; inner < kRings && count < enough; ++inner)
        for (const std::vector<float> &v : m_down)
            for (int moment = 0; moment < kMoments; ++moment)
                for (int way = 0; way < kWays; ++way)
                    count += static_cast<double>(v[static_cast<std::size_t>((moment * kRings + inner) * kWays + way)] / each);
    if (inner < kRings)
        for (std::vector<float> &v : m_down)
            for (int moment = 0; moment < kMoments; ++moment)
                spreadInside(&v[static_cast<std::size_t>(moment * kRings * kWays)], inner);
    // The same for the ash in the air, for each picture by itself, and from square metres of shade to a depth.
    for (int picture = 0; picture < kPictures; ++picture)
    {
        float *cells = &m_aloft[static_cast<std::size_t>(picture * kRings * kWays)];
        int near = 0, grainsNear = 0;
        while (near < kRings && grainsNear < 300)
            grainsNear += aloftGrains[static_cast<std::size_t>(picture * kRings + near++)];
        if (near < kRings)
            spreadInside(cells, near);
        for (int ring = 0; ring < kRings; ++ring)
            for (int way = 0; way < kWays; ++way)
                cells[ring * kWays + way] /= static_cast<float>(areaOfRing(ring) / kWays);
        float *aside = &m_side[static_cast<std::size_t>(picture * kRings * kLevels)];
        // At each height the grains reach as far as they do: high up they spread with the flat cloud, and lower down they are
        // still close to the column. Spread evenly over a disc, their mean square distance is half the square of its radius.
        const std::vector<float> counted(aside, aside + kRings * kLevels);
        for (int level = 0; level < kLevels; ++level)
        {
            double all = 0, squares = 0, count = 0;
            for (int l = std::max(level - 2, 0); l <= std::min(level + 2, kLevels - 1); ++l)
                for (int ring = 0; ring < near; ++ring)
                {
                    const double here = static_cast<double>(counted[static_cast<std::size_t>(ring * kLevels + l)]);
                    count += here, squares += here * ringM(ring) * ringM(ring);
                    all += l == level ? here : 0;
                }
            const double reach = count > 0 ? std::sqrt(2 * squares / count) : 0;
            int wide = 1;
            while (wide < near && edgeOfRing(wide) < reach)
                ++wide;
            double disc = 0;
            for (int ring = 0; ring < wide; ++ring)
                disc += areaOfRing(ring);
            for (int ring = 0; ring < kRings; ++ring)
                aside[ring * kLevels + level] = static_cast<float>((ring >= near || near >= kRings ? static_cast<double>(counted[static_cast<std::size_t>(ring * kLevels + level)]) / areaOfRing(ring) : ring < wide ? all / disc : 0) / (top / kLevels));
        }
    }
    // From kilograms in each cell and stretch of time to kilograms a square metre up to each moment.
    for (std::vector<float> &v : m_down)
        for (int moment = 0; moment < kMoments; ++moment)
            for (int ring = 0; ring < kRings; ++ring)
                for (int way = 0; way < kWays; ++way)
                {
                    const std::size_t i = static_cast<std::size_t>((moment * kRings + ring) * kWays + way);
                    v[i] /= static_cast<float>(areaOfRing(ring) / kWays);
                    if (moment)
                        v[i] += v[i - kRings * kWays];
                }
    // The first few grains to come down in a ring would show as spots. Until there are enough of them, they are taken to lie as
    // all of the ash in that ring does in the end.
    constexpr double kPattern = 1500;
    for (std::vector<float> &v : m_down)
        for (int ring = 0; ring < kRings; ++ring)
        {
            const auto whole = [&](int moment) {
                double out = 0;
                for (int way = 0; way < kWays; ++way)
                    out += static_cast<double>(v[static_cast<std::size_t>((moment * kRings + ring) * kWays + way)]);
                return out;
            };
            const double ends = whole(kMoments - 1), cell = areaOfRing(ring) / kWays / static_cast<double>(each);
            for (int moment = 0; moment + 1 < kMoments && ends > 0; ++moment)
            {
                const double so = whole(moment), own = std::min(1.0, so * cell / std::min(kPattern, ends * cell));
                for (int way = 0; way < kWays; ++way)
                {
                    float &here = v[static_cast<std::size_t>((moment * kRings + ring) * kWays + way)];
                    here = static_cast<float>(own * static_cast<double>(here) + (1 - own) * so / ends * static_cast<double>(v[static_cast<std::size_t>(((kMoments - 1) * kRings + ring) * kWays + way)]));
                }
            }
        }
}

AshFall::Spot AshFall::spotOf(double latitudeDeg, double longitudeDeg) const
{
    const Vector vent = place(m_latitude, m_longitude), p = place(latitudeDeg, longitudeDeg), east = eastOf(vent), north = northOf(vent, east);
    const double far = std::acos(std::clamp(p.dot(vent), -1.0, 1.0)) * kEarthRadiusM, bearing = std::atan2(p.dot(east), p.dot(north));
    return {scaleOfRing(far) / kRingStep - 0.5, bearing / (2 * kAshPi) * kWays};
}

double AshFall::read(int kind, int moment, const Spot &spot) const
{
    const Pair ring = along(spot.ring, kRings), way = around(spot.way, kWays);
    double out = 0;
    for (int corner = 0; corner < 4; ++corner)
        out += (corner & 1 ? ring.share : 1 - ring.share) * (corner & 2 ? way.share : 1 - way.share) *
               static_cast<double>(m_down[static_cast<std::size_t>(kind)][static_cast<std::size_t>((moment * kRings + (corner & 1 ? ring.second : ring.first)) * kWays + (corner & 2 ? way.second : way.first))]);
    return out;
}

Range AshFall::kgPerM2(double latitudeDeg, double longitudeDeg, double seconds) const
{
    const Spot spot = spotOf(latitudeDeg, longitudeDeg);
    const double at = seconds <= 0 ? -1 : std::log(seconds / 1800) / std::log(kDays * 48) * (kMoments - 1);
    double v[2];
    for (int k = 0; k < 2; ++k)
        if (at >= kMoments - 1)
            v[k] = read(k, kMoments - 1, spot);
        else if (at <= 0)
            v[k] = read(k, 0, spot) * std::clamp(seconds / 1800, 0.0, 1.0);
        else
        {
            const int i = static_cast<int>(at);
            v[k] = read(k, i, spot) * (1 - at + i) + read(k, i + 1, spot) * (at - i);
        }
    return {std::min(v[0], v[1]), (v[0] + v[1]) / 2, std::max(v[0], v[1])};
}

double AshFall::secondsAt(double latitudeDeg, double longitudeDeg, double share) const
{
    const Spot spot = spotOf(latitudeDeg, longitudeDeg);
    const auto sum = [&](int moment) { return read(0, moment, spot) + read(1, moment, spot); };
    const double wanted = sum(kMoments - 1) * share;
    if (wanted <= 0)
        return 0;
    for (int i = 0; i < kMoments; ++i)
        if (const double now = sum(i); now >= wanted)
        {
            const double before = i ? sum(i - 1) : 0, from = i ? momentAt(i - 1) : 0;
            return from + (momentAt(i) - from) * (wanted - before) / (now - before);
        }
    return 0;
}

namespace
{
// Before the first picture the ash is that of the first one, but closer together, as Umbrella::radiusM grows with the power 2/3 of
// time while its mass grows evenly. After the last one it stays: a few of the finest grains.
void between(const std::vector<float> &pictures, double seconds, double last, std::size_t cells, std::vector<float> &out)
{
    out.assign(cells, 0);
    if (seconds <= 0)
        return;
    if (seconds < kFirstPicture)
    {
        const double age = std::max(seconds, 10.0) / kFirstPicture, closer = std::pow(age, -2.0 / 3), deeper = std::min(seconds, 10.0) / 10 * age * closer * closer;
        const std::size_t across = cells / AshFall::kRings;
        for (int ring = 0; ring < AshFall::kRings; ++ring)
        {
            const Pair from = along(AshFall::ringAt(AshFall::ringM(ring) * closer), AshFall::kRings);
            for (std::size_t i = 0; i < across; ++i)
                out[static_cast<std::size_t>(ring) * across + i] = static_cast<float>(deeper * ((1 - from.share) * static_cast<double>(pictures[static_cast<std::size_t>(from.first) * across + i]) + from.share * static_cast<double>(pictures[static_cast<std::size_t>(from.second) * across + i])));
        }
        return;
    }
    const Pair which = along(pictureOf(seconds, last), AshFall::kPictures);
    const float share = static_cast<float>(which.share);
    for (std::size_t i = 0; i < cells; ++i)
        out[i] = (1 - share) * pictures[static_cast<std::size_t>(which.first) * cells + i] + share * pictures[static_cast<std::size_t>(which.second) * cells + i];
}
} // namespace
void AshFall::veil(double seconds, std::vector<float> &depth) const { between(m_aloft, seconds, m_last, kRings * kWays, depth); }
void AshFall::side(double seconds, std::vector<float> &perMetre) const { between(m_side, seconds, m_last, kRings * kLevels, perMetre); }

// Nine tenths of what is scattered goes on forwards, on balance 0.8 of it. How fast it is swallowed on the way down is the
// diffusion of light, as in the two-stream approximation.
double lightThrough(double depth, double white)
{
    constexpr double kForwards = 0.8;
    return 2 / (2 + (1 - kForwards) * depth) * std::exp(-std::sqrt(3 * (1 - white) * (1 - kForwards * white)) * depth);
}

// Under a cloud one still sees the sky beyond its edge. A flat piece of ground gets h^2 / (a^2 + h^2) of the light of an even sky
// from beyond an edge at the distance a and the height h, on average over all ways round. That is geometry. The rest is our own
// estimate: 15% of daylight comes from the sky and not from the sun, and air dims light by 63% every 37 km. The latter gives the 5 lux
// or so of a total eclipse, 100 km from the edge of its shadow. Ash that falls through the air near the ground dims it much more.
namespace
{
constexpr double kFromSky = 0.15, kSeesM = 37e3, kNearGroundM = 3000;
constexpr int kLooks = 16, kPaces = 16;
double paceM(int i) { return 4000 * std::pow(1.4, i); } // out to 620 km
} // namespace

std::vector<AshFall::Spot> AshFall::spotsAround(double latitudeDeg, double longitudeDeg) const
{
    std::vector<Spot> out{spotOf(latitudeDeg, longitudeDeg)};
    const Vector here = place(latitudeDeg, longitudeDeg), east = eastOf(here), north = northOf(here, east);
    for (int look = 0; look < kLooks; ++look)
        for (int pace = 0; pace < kPaces; ++pace)
        {
            const double way = 2 * kAshPi * look / kLooks, angle = paceM(pace) / kEarthRadiusM;
            const Vector there = here * std::cos(angle) + (east * std::sin(way) + north * std::cos(way)) * std::sin(angle);
            out.push_back(spotOf(latitudeOf(there), longitudeOf(there)));
        }
    return out;
}

AshFall::Daylight AshFall::daylightAt(const std::vector<Spot> &spots, double seconds) const
{
    std::vector<float> depth, metre;
    veil(seconds, depth);
    side(seconds, metre);
    const auto deep = [&](const Spot &spot) {
        const Pair ring = along(spot.ring, kRings), way = around(spot.way, kWays);
        double out = 0;
        for (int corner = 0; corner < 4; ++corner)
            out += (corner & 1 ? ring.share : 1 - ring.share) * (corner & 2 ? way.share : 1 - way.share) *
                   static_cast<double>(depth[static_cast<std::size_t>((corner & 1 ? ring.second : ring.first) * kWays + (corner & 2 ? way.second : way.first))]);
        return out;
    };
    // How much a metre of the air near the ground dims light. `side` is an average all around the volcano, so it goes up or down
    // with how much ash there is above this place.
    const int low = std::max(1, static_cast<int>(kNearGroundM / m_topM * kLevels));
    const auto dims = [&](const Spot &spot, double over) {
        const std::size_t ring = static_cast<std::size_t>(std::clamp(static_cast<int>(std::lround(spot.ring)), 0, kRings - 1));
        double all = 0, usual = 0;
        for (int l = 0; l < low; ++l)
            all += static_cast<double>(metre[ring * kLevels + static_cast<std::size_t>(l)]) / low;
        for (std::size_t w = 0; w < kWays; ++w)
            usual += static_cast<double>(depth[ring * kWays + w]) / kWays;
        return usual > 0 ? all * std::min(over / usual, 10.0) : 0;
    };
    Daylight out;
    out.horizon = 0;
    const double here = deep(spots[0]);
    out.through = lightThrough(here);
    for (int look = 0; look < kLooks; ++look)
    {
        double at = 0, lost = 0;
        bool open = here < 1;
        for (int pace = 0; pace < kPaces && !open; ++pace)
        {
            const Spot &spot = spots[static_cast<std::size_t>(1 + look * kPaces + pace)];
            const double over = deep(spot), next = paceM(pace);
            open = over < 1;
            lost += (next - at) * (1 / kSeesM + dims(spot, over));
            at = next;
        }
        if (open)
            out.horizon += std::exp(-lost) / kLooks, out.aside += kFromSky / kLooks * m_flatM * m_flatM / (at * at + m_flatM * m_flatM) * std::exp(-lost);
    }
    return out;
}

AshFall::Daylight AshFall::daylight(double latitudeDeg, double longitudeDeg, double seconds) const { return daylightAt(spotsAround(latitudeDeg, longitudeDeg), seconds); }

std::pair<double, double> AshFall::darkness(double latitudeDeg, double longitudeDeg, double share) const
{
    const std::vector<Spot> spots = spotsAround(latitudeDeg, longitudeDeg);
    std::pair<double, double> out{0, 0};
    for (double t = 600; t < m_last; t *= 1.05)
    {
        if (daylightAt(spots, t).all() >= share)
            continue;
        if (out.second <= 0)
            out.first = t;
        out.second = t;
    }
    return out;
}

double AshFall::furthestM(double kgPerM2) const
{
    for (int ring = kRings - 1; ring >= 0; --ring)
        for (int way = 0; way < kWays; ++way)
        {
            const std::size_t i = static_cast<std::size_t>(((kMoments - 1) * kRings + ring) * kWays + way);
            if (static_cast<double>(m_down[0][i] + m_down[1][i]) / 2 >= kgPerM2)
                return edgeOfRing(ring + 1);
        }
    return 0;
}

double AshFall::areaM2(double kgPerM2) const
{
    double out = 0;
    for (int ring = 0; ring < kRings; ++ring)
        for (int way = 0; way < kWays; ++way)
        {
            const std::size_t i = static_cast<std::size_t>(((kMoments - 1) * kRings + ring) * kWays + way);
            if (static_cast<double>(m_down[0][i] + m_down[1][i]) / 2 >= kgPerM2)
                out += areaOfRing(ring) / kWays;
        }
    return out;
}
} // namespace impact
