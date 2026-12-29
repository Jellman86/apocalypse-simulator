// Earthquakes. Formulas of others carry their source, and assumptions of our own are marked as such.
//
// [A12] Allen, Wald & Worden (2012), Journal of Seismology 16, 409-433: intensity in active crust.
// [AH]  Allen & Hayes (2017), Bull. Seismol. Soc. Am. 107, 1240-1253: size of earthquakes between plates.
// [AN]  Anderson (1951), The Dynamics of Faulting: slopes of new faults.
// [BCH] Abrahamson, Gregor & Addo (2016), Earthquake Spectra 32, 23-44: shaking of earthquakes between plates.
// [GR]  Gutenberg & Richter (1956), Annali di Geofisica 9, 1-15: energy of the waves.
// [HK]  Hanks & Kanamori (1979), J. Geophys. Res. 84, 2348-2350: moment magnitude.
// [IA]  Kennett & Engdahl (1991), Geophys. J. Int. 105, 429-465: speeds of waves, model iasp91.
// [JW]  Jaiswal & Wald (2010), Earthquake Spectra 26, 1017-1037: deaths. The numbers are those of USGS PAGER, version 2.2.
// [O85] Okada (1985), Bull. Seismol. Soc. Am. 75, 1135-1154: how a slipping fault moves the ground.
// [RJ]  Reasenberg & Jones (1989), Science 243, 1173-1176: aftershocks.
// [S99] Somerville et al. (1999), Seismol. Res. Lett. 70, 59-80: how long the slip takes.
// [T17] Thingbaijam, Mai & Goda (2017), Bull. Seismol. Soc. Am. 107, 2225-2246: size of faults.
// [W12] Worden et al. (2012), Bull. Seismol. Soc. Am. 102, 204-221: intensity from acceleration.
#include "ImpactCore/Quake.h"

#include "Contour.h"
#include "Parallel.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <thread>
#include <vector>

namespace impact
{
namespace
{
constexpr double kQuakePi = 3.14159265358979323846;
constexpr double kQuakeRad = kQuakePi / 180;
constexpr double kNowhere = kQuakePi * kEarthRadiusM;

// How stiff the rock is, Pa: the usual values for the crust and for the contact between plates (MacInnes et al. 2013).
constexpr double kCrustPa = 30e9, kPlatesPa = 40e9;
// [AH] Earthquakes between plates are never wider than this, however long.
constexpr double kWidestM = 196e3;
// The break spreads at 0.72 of the speed of shear waves: Geller (1976), Bull. Seismol. Soc. Am. 66, 1501-1523.
constexpr double kSpreadMps = 0.72 * 3520;

// [IA] The crust, on average, and what lies under it.
constexpr double kMohoM = 35e3;
struct Speeds
{
    double crust, mantle;
};
constexpr Speeds kFirstWaves{6080, 8040}, kStrongWaves{3520, 4470};

// Along the crust, or down to the mantle, which is faster, and along that.
double travel(double alongM, double deepM, const Speeds &v)
{
    if (deepM >= kMohoM)
        return std::hypot(alongM, deepM) / v.mantle;
    const double direct = std::hypot(alongM, deepM) / v.crust, sine = v.crust / v.mantle, cosine = std::sqrt(1 - sine * sine);
    const double through = 2 * kMohoM - deepM;
    return alongM < through * sine / cosine ? direct : std::min(direct, alongM / v.mantle + through * cosine / v.crust);
}

// The other way round: how far along the ground they are after this long.
double reached(double seconds, double deepM, const Speeds &v)
{
    const auto straight = [&](double speed) { return std::sqrt(std::max(speed * speed * seconds * seconds - deepM * deepM, 0.0)); };
    if (seconds <= 0)
        return 0;
    if (deepM >= kMohoM)
        return straight(v.mantle);
    const double sine = v.crust / v.mantle, cosine = std::sqrt(1 - sine * sine), through = 2 * kMohoM - deepM;
    const double below = (seconds - through * cosine / v.crust) * v.mantle;
    return below >= through * sine / cosine ? std::max(straight(v.crust), below) : straight(v.crust);
}

// [BCH] Table 2 and Eqs. 1-4 for places on the side of the trench, in the version of the paper with their central estimate
// for large magnitudes. Peak acceleration in g. The ground is of medium stiffness, as under most towns.
double accelerationNearPlates(double magnitude, double km)
{
    constexpr double groundMps = 400, linearMps = 865.1, b = -1.186, n = 1.18, c = 1.88;
    constexpr double t1 = 4.2203, t2 = -1.35, t3 = 0.1, t4 = 0.9, t6 = -0.0012, t9 = 0.4, t12 = 0.98, t13 = -0.0135, c4 = 10, larger = 7.8, shift = 0.2;
    const double size = t1 + t4 * shift + (magnitude > larger + shift ? 0 : t4 * (magnitude - larger - shift)) + t13 * (10 - magnitude) * (10 - magnitude);
    const double fade = (t2 + t3 * (magnitude - larger)) * std::log(km + c4 * std::exp((magnitude - 6) * t9)) + t6 * km;
    const double onRock = std::exp(size + fade + (t12 + b * n) * std::log(1000 / linearMps));
    const double v = groundMps / linearMps;
    return std::exp(size + fade + t12 * std::log(v) - b * std::log(onRock + c) + b * std::log(onRock + c * std::pow(v, n)));
}
// [W12] Eq. 3, from the peak acceleration.
double intensityOf(double accelerationG)
{
    const double x = std::log10(std::max(accelerationG * 980.665, 1e-9));
    return x < 1.57 ? 1.78 + 1.55 * x : -1.60 + 3.70 * x;
}
// The other way round, for the peak acceleration in cm/s2 and the peak speed in cm/s.
double accelerationOf(double intensity) { return std::pow(10, intensity < 1.78 + 1.55 * 1.57 ? (intensity - 1.78) / 1.55 : (intensity + 1.60) / 3.70); }
double speedOf(double intensity) { return std::pow(10, intensity < 3.78 + 1.47 * 0.53 ? (intensity - 3.78) / 1.47 : (intensity - 2.89) / 3.16); }
// [A12] Eqs. 2 and 3, by the distance to the fault. Close to it the formula falls again for the largest magnitudes, which
// is more than its data can tell, so there we take the worst of all magnitudes up to this one.
double intensityInCrust(double magnitude, double km)
{
    double most = 0;
    for (double m = magnitude; m >= std::min(magnitude, 6.5); m -= 0.1)
        most = std::max(most, 3.950 + 0.913 * m - 1.107 * std::log(std::hypot(km, 1 + 0.813 * std::exp(m - 5))));
    return most;
}
// [A12] Eq. 6. How far single places lie from that.
double scatter(double km) { return 0.72 + 0.23 / (1 + (km / 44.7) * (km / 44.7)); }

// The descriptions are those of the USGS for the Modified Mercalli scale. Its maps give a place the nearest whole number, so
// that 8 begins at 7.5, and so do the words for one place: shakingText().
constexpr struct
{
    double least;
    const char *name, *limit;
    bool main;
} kShaking[] = {
    {8.5, "Shaking wrecks solid buildings", "intensity 9 of 12", true},
    {7.5, "Shaking partly collapses buildings", "intensity 8 of 12", true},
    {6.5, "Shaking damages ordinary houses", "intensity 7 of 12", true},
    {5.5, "Shaking felt by all, slight damage", "intensity 6 of 12", true},
    {3.5, "Shaking felt indoors", "intensity 4 of 12", false},
};

// Reads numbers off a file and notices when there are none left.
struct Bytes
{
    const unsigned char *at, *end;
    bool ok = true;
    bool has(std::size_t n) { return ok = ok && static_cast<std::size_t>(end - at) >= n; }
    std::uint32_t whole(int bytes)
    {
        if (!has(static_cast<std::size_t>(bytes)))
            return 0;
        std::uint32_t v = 0;
        for (int i = 0; i < bytes; ++i)
            v |= static_cast<std::uint32_t>(*at++) << (8 * i);
        return v;
    }
    float real()
    {
        const std::uint32_t v = whole(4);
        float f;
        std::memcpy(&f, &v, 4);
        return f;
    }
    std::string text(std::size_t n)
    {
        if (!has(n))
            return {};
        std::string out(reinterpret_cast<const char *>(at), n);
        at += n;
        return out;
    }
};

std::vector<char> contents(const std::string &path)
{
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
} // namespace

// [O85] Eqs. 25 to 30, for equal elastic constants of Lame.
Shifts okada(double x, double y, double deep, double dip, double length, double width)
{
    const double s = std::sin(dip), c = std::abs(std::cos(dip)) < 1e-4 ? 0 : std::cos(dip), p = y * c + deep * s, q = y * s - deep * c;
    constexpr double stiff = 0.5; // mu / (lambda + mu)
    const double tiny = 1e-9 * (length + width);
    const auto corner = [&](double xi, double eta) {
        const double r = std::sqrt(xi * xi + eta * eta + q * q), wide = std::hypot(xi, q);
        const double yy = eta * c + q * s, dd = eta * s - q * c;
        // Straight ahead of an edge these have no value of their own, and nothing is added there.
        const bool onEta = r + eta < tiny, onXi = r + xi < tiny;
        const double byEta = onEta ? 0 : 1 / (r * (r + eta)), byXi = onXi ? 0 : 1 / (r * (r + xi));
        const double lnEta = onEta ? -std::log(std::max(r - eta, tiny)) : std::log(r + eta);
        const double turn = std::abs(q) < tiny ? 0 : std::atan(xi * eta / (q * r));
        double i1, i3, i4, i5;
        if (c == 0)
        {
            i1 = -stiff / 2 * xi * q / ((r + dd) * (r + dd));
            i3 = stiff / 2 * (eta / (r + dd) + yy * q / ((r + dd) * (r + dd)) - lnEta);
            i4 = -stiff * q / (r + dd);
            i5 = -stiff * xi * s / (r + dd);
        }
        else
        {
            i5 = std::abs(xi) < tiny ? 0 : stiff * 2 / c * std::atan((eta * (wide + q * c) + wide * (r + wide) * s) / (xi * (r + wide) * c));
            i4 = stiff / c * (std::log(r + dd) - s * lnEta);
            i3 = stiff * (yy / (c * (r + dd)) - lnEta) + s / c * i4;
            i1 = -stiff * xi / (c * (r + dd)) - s / c * i5;
        }
        const double i2 = -stiff * lnEta - i3;
        Shifts out;
        out.along = {xi * q * byEta + turn + i1 * s, yy * q * byEta + (onEta ? 0 : q * c / (r + eta)) + i2 * s, dd * q * byEta + (onEta ? 0 : q * s / (r + eta)) + i4 * s};
        out.up = {q / r - i3 * s * c, yy * q * byXi + c * turn - i1 * s * c, dd * q * byXi + s * turn - i5 * s * c};
        return out;
    };
    const Shifts a = corner(x, p), b = corner(x, p - width), d = corner(x - length, p), e = corner(x - length, p - width);
    const auto sum = [&](Shift Shifts::*of) {
        const auto one = [&](double Shift::*axis) { return -((a.*of).*axis - (b.*of).*axis - (d.*of).*axis + (e.*of).*axis) / (2 * kQuakePi); };
        return Shift{one(&Shift::x), one(&Shift::y), one(&Shift::z)};
    };
    return {sum(&Shifts::along), sum(&Shifts::up)};
}

std::optional<Faults> Faults::read(const void *data, std::size_t bytes)
{
    const auto *from = static_cast<const unsigned char *>(data);
    Bytes in{from, from + bytes};
    if (!data || in.text(4) != "SLAB")
        return std::nullopt;
    Faults out;
    const std::uint32_t count = in.whole(4);
    out.m_step = in.real();
    if (!in.ok || count > 1000 || !(out.m_step > 0))
        return std::nullopt;
    for (std::uint32_t i = 0; i < count; ++i)
    {
        Plate plate;
        in.text(4); // its name in Slab2
        plate.west = in.real(), plate.south = in.real();
        plate.columns = static_cast<int>(in.whole(2)), plate.rows = static_cast<int>(in.whole(2));
        if (!in.ok || plate.columns < 2 || plate.rows < 2)
            return std::nullopt;
        plate.depth.assign(static_cast<std::size_t>(plate.columns) * static_cast<std::size_t>(plate.rows), 0);
        for (std::size_t row = 0; row < static_cast<std::size_t>(plate.rows); ++row)
            for (std::uint32_t runs = in.whole(2); runs-- > 0 && in.ok;)
            {
                const std::size_t first = in.whole(2), length = in.whole(2);
                if (first + length > static_cast<std::size_t>(plate.columns) || !in.has(2 * length))
                    return std::nullopt;
                for (std::size_t k = 0; k < length; ++k)
                    plate.depth[row * static_cast<std::size_t>(plate.columns) + first + k] = static_cast<std::uint16_t>(in.whole(2) + 1);
            }
        out.m_plates.push_back(std::move(plate));
    }
    return in.ok && in.at == in.end ? std::optional(std::move(out)) : std::nullopt;
}

std::optional<Faults> Faults::load(const std::string &path)
{
    const std::vector<char> bytes = contents(path);
    return read(bytes.data(), bytes.size());
}

double Faults::Plate::at(double x, double y) const
{
    const int left = static_cast<int>(std::floor(x)), below = static_cast<int>(std::floor(y));
    if (left < -1 || below < -1 || left >= columns || below >= rows)
        return -1;
    // Its edge runs through the middle of cells. There the corners that have a depth stand in for those that do not.
    double sum = 0, weight = 0;
    for (int k = 0; k < 4; ++k)
    {
        const int i = left + k % 2, j = below + k / 2;
        const std::uint16_t v = i < 0 || j < 0 || i >= columns || j >= rows ? std::uint16_t{0} : depth[static_cast<std::size_t>(j) * static_cast<std::size_t>(columns) + static_cast<std::size_t>(i)];
        const double part = (k % 2 ? x - left : 1 - x + left) * (k / 2 ? y - below : 1 - y + below);
        if (v)
            sum += part * (v - 1) * 10, weight += part;
    }
    return weight >= 0.5 ? sum / weight : -1;
}

std::optional<Faults::Point> Faults::at(double latitudeDeg, double longitudeDeg) const
{
    std::optional<Point> out;
    for (const Plate &plate : m_plates)
    {
        const double x = (longitudeDeg - plate.west - 360 * std::floor((longitudeDeg - plate.west + 5) / 360)) / m_step, y = (latitudeDeg - plate.south) / m_step;
        const double here = plate.at(x, y);
        if (here < 0 || (out && out->depthM <= here))
            continue;
        // Its slope, from the depth on either side.
        const auto slope = [&](double dx, double dy) {
            const double a = plate.at(x - dx, y - dy), b = plate.at(x + dx, y + dy);
            return a >= 0 && b >= 0 ? (b - a) / 2 : a >= 0 ? here - a : b >= 0 ? b - here : 0;
        };
        const double metres = m_step * kQuakeRad * kEarthRadiusM;
        const double east = slope(1, 0) / (metres * std::cos(latitudeDeg * kQuakeRad)), north = slope(0, 1) / metres;
        const double down = std::atan2(east, north) / kQuakeRad;
        out = Point{here, std::fmod(down - 90 + 720, 360.0), std::atan(std::hypot(east, north)) / kQuakeRad};
    }
    return out;
}

std::optional<Position> Faults::nearest(double latitudeDeg, double longitudeDeg, double withinM) const
{
    const auto fine = [&](const Position &p) {
        const std::optional<Point> plate = at(p.latitudeDeg, p.longitudeDeg);
        return plate && plate->depthM <= kStuckM;
    };
    const Position here{latitudeDeg, longitudeDeg};
    if (fine(here))
        return here;
    for (double far = 10e3; far <= withinM; far += std::max(10e3, 0.05 * far))
        for (int k = 0; k < 72; ++k)
            if (const Position p = positionAt(latitudeDeg, longitudeDeg, far, 5 * k); fine(p))
                return p;
    return std::nullopt;
}

std::optional<PlateEdges> PlateEdges::read(const void *data, std::size_t bytes)
{
    const auto *from = static_cast<const unsigned char *>(data);
    Bytes in{from, from + bytes};
    if (!data || in.text(4) != "EDGE")
        return std::nullopt;
    PlateEdges out;
    const std::uint32_t count = in.whole(4);
    if (!in.ok || count == 0 || count > 100000)
        return std::nullopt;
    const auto direction = [&in] {
        const double longitude = in.real() * kQuakePi / 180, latitude = in.real() * kQuakePi / 180;
        return std::array<double, 3>{std::cos(latitude) * std::cos(longitude), std::cos(latitude) * std::sin(longitude), std::sin(latitude)};
    };
    for (std::uint32_t i = 0; i < count && in.ok; ++i)
    {
        Step s;
        s.from = direction(), s.to = direction();
        s.apart = in.real(), s.right = in.real();
        const std::uint32_t kind = in.whole(1);
        if (kind > static_cast<std::uint32_t>(Kind::Subduction))
            return std::nullopt;
        s.kind = static_cast<Kind>(kind);
        out.m_steps.push_back(s);
    }
    return in.ok && in.at == in.end ? std::optional(std::move(out)) : std::nullopt;
}

double PlateEdges::Near::greatest() const
{
    switch (kind)
    {
    case Kind::Rift: return 7.64;
    case Kind::Slide: return 8.01;
    case Kind::Collision: return 8.46;
    case Kind::CollisionAtSea: return 8.04;
    case Kind::Subduction: return 9.58;
    case Kind::Ridge:
    case Kind::SlideAtSea: return 0;
    }
    return 0;
}

std::optional<PlateEdges::Near> PlateEdges::nearest(double latitudeDeg, double longitudeDeg, double withinM) const
{
    using Vector = std::array<double, 3>;
    const auto dot = [](const Vector &a, const Vector &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    const double latitude = latitudeDeg * kQuakePi / 180, longitude = longitudeDeg * kQuakePi / 180;
    const Vector here{std::cos(latitude) * std::cos(longitude), std::cos(latitude) * std::sin(longitude), std::sin(latitude)};
    const Step *best = nullptr;
    double least = withinM / kEarthRadiusM; // the pieces are short enough to be taken for straight
    for (const Step &s : m_steps)
    {
        const Vector along{s.to[0] - s.from[0], s.to[1] - s.from[1], s.to[2] - s.from[2]}, away{here[0] - s.from[0], here[1] - s.from[1], here[2] - s.from[2]};
        const double part = std::clamp(dot(along, away) / std::max(dot(along, along), 1e-18), 0.0, 1.0);
        const Vector gap{away[0] - part * along[0], away[1] - part * along[1], away[2] - part * along[2]};
        if (const double apart = std::sqrt(dot(gap, gap)); apart < least)
            least = apart, best = &s;
    }
    if (!best)
        return std::nullopt;
    Near out;
    out.distanceM = least * kEarthRadiusM, out.apartMm = best->apart, out.rightMm = best->right, out.kind = best->kind;
    const Vector east{-std::sin(longitude), std::cos(longitude), 0}, north{-std::sin(latitude) * std::cos(longitude), -std::sin(latitude) * std::sin(longitude), std::cos(latitude)};
    const Vector along{best->to[0] - best->from[0], best->to[1] - best->from[1], best->to[2] - best->from[2]};
    out.strikeDeg = std::fmod(std::atan2(dot(along, east), dot(along, north)) * 180 / kQuakePi + 360, 360.0);
    return out;
}

std::optional<Countries> Countries::read(const void *data, std::size_t bytes)
{
    const auto *from = static_cast<const unsigned char *>(data);
    Bytes in{from, from + bytes};
    if (!data || in.text(4) != "LAND")
        return std::nullopt;
    Countries out;
    const std::uint32_t count = in.whole(4);
    if (!in.ok || count > 255)
        return std::nullopt;
    for (std::uint32_t i = 0; i < count; ++i)
    {
        Country c;
        c.code = in.text(2);
        c.middle = in.real(), c.width = in.real(), c.scatter = in.real();
        out.m_countries.push_back(std::move(c));
    }
    out.m_columns = static_cast<int>(in.whole(2)), out.m_rows = static_cast<int>(in.whole(2));
    const std::size_t cells = static_cast<std::size_t>(out.m_columns) * static_cast<std::size_t>(out.m_rows);
    while (in.ok && out.m_cells.size() < cells)
    {
        const std::uint32_t country = in.whole(1), length = in.whole(2);
        if (country > count || length == 0 || out.m_cells.size() + length > cells)
            return std::nullopt;
        out.m_cells.insert(out.m_cells.end(), length, static_cast<std::uint8_t>(country));
    }
    return in.ok && in.at == in.end && cells > 0 ? std::optional(std::move(out)) : std::nullopt;
}

std::optional<PlateEdges> PlateEdges::load(const std::string &path)
{
    const std::vector<char> bytes = contents(path);
    return read(bytes.data(), bytes.size());
}

std::optional<Countries> Countries::load(const std::string &path)
{
    const std::vector<char> bytes = contents(path);
    return read(bytes.data(), bytes.size());
}

const Countries::Country *Countries::at(double latitudeDeg, double longitudeDeg) const
{
    const double turns = longitudeDeg / 360 + 0.5;
    const int column = std::min(static_cast<int>((turns - std::floor(turns)) * m_columns), m_columns - 1);
    const int row = std::clamp(static_cast<int>((90 - latitudeDeg) / 180 * m_rows), 0, m_rows - 1);
    const std::uint8_t country = m_cells[static_cast<std::size_t>(row) * static_cast<std::size_t>(m_columns) + static_cast<std::size_t>(column)];
    return country ? &m_countries[country - 1U] : nullptr;
}

// [JW] Eq. 1. Below 5 nobody is counted.
double Countries::Country::killed(double intensity) const
{
    return intensity < 5 ? 0 : 0.5 * std::erfc(-std::log(intensity / middle) / width / std::sqrt(2.0));
}

const char *toString(FaultKind kind)
{
    switch (kind)
    {
    case FaultKind::Subduction: return "Plates";
    case FaultKind::Reverse: return "Push";
    case FaultKind::Normal: return "Pull";
    case FaultKind::StrikeSlip: return "Sideways";
    }
    return "";
}

QuakeScenario typicalQuake(FaultKind kind, double magnitude)
{
    QuakeScenario out;
    out.kind = kind, out.magnitude = magnitude;
    switch (kind) // [AN] for all but the first
    {
    case FaultKind::Subduction: out.dipDeg = 15, out.rakeDeg = 90, out.depthM = 25e3; break;
    case FaultKind::Reverse: out.dipDeg = 30, out.rakeDeg = 90; break;
    case FaultKind::Normal: out.dipDeg = 60, out.rakeDeg = -90; break;
    case FaultKind::StrikeSlip: break;
    }
    return out;
}

QuakeScenario usualQuake(const PlateEdges::Near &edge, const Relief *relief, double latitudeDeg, double longitudeDeg, std::optional<FaultKind> kind, double magnitude)
{
    const FaultKind here = std::abs(edge.rightMm) >= std::abs(edge.apartMm) ? FaultKind::StrikeSlip : edge.apartMm > 0 ? FaultKind::Normal : FaultKind::Reverse;
    QuakeScenario out = typicalQuake(kind.value_or(here), std::min(magnitude, greatestMagnitude(kind.value_or(here))));
    out.strikeDeg = edge.strikeDeg;
    if (out.kind == FaultKind::StrikeSlip)
        out.rakeDeg = edge.rightMm > 0 ? 180 : 0;
    if (out.kind == FaultKind::Reverse && relief)
    {
        double right = 0, left = 0;
        for (const double far : {40e3, 80e3, 120e3})
        {
            const Position a = positionAt(latitudeDeg, longitudeDeg, far, edge.strikeDeg + 90), b = positionAt(latitudeDeg, longitudeDeg, far, edge.strikeDeg - 90);
            right += relief->at(a.latitudeDeg, a.longitudeDeg).heightM, left += relief->at(b.latitudeDeg, b.longitudeDeg).heightM;
        }
        if (left > right)
            out.strikeDeg = std::fmod(edge.strikeDeg + 180, 360.0);
    }
    return out;
}

Swing swing(double intensity)
{
    const double speed = speedOf(intensity) / 100, acceleration = accelerationOf(intensity) / 100;
    return {speed * speed / acceleration, acceleration / speed / (2 * kQuakePi)};
}

// From the catalogue of the USGS: how many there were from 1976 to 2025, and of the strongest five since 1900.
double quakesPerYear(double magnitude)
{
    constexpr double at[][2] = {{5, 83464 / 50.0}, {5.5, 23558 / 50.0}, {6, 7030 / 50.0}, {6.5, 2191 / 50.0}, {7, 696 / 50.0}, {7.5, 218 / 50.0}, {8, 40 / 50.0}, {8.5, 6 / 50.0}, {9, 5 / 126.0}};
    constexpr std::size_t last = std::size(at) - 1;
    std::size_t i = 1;
    while (i < last && magnitude > at[i][0])
        ++i;
    const double share = (magnitude - at[i - 1][0]) / (at[i][0] - at[i - 1][0]); // beyond the ends it goes on as steeply
    return at[i - 1][1] * std::pow(at[i][1] / at[i - 1][1], share);
}

double greatestMagnitude(FaultKind kind)
{
    // The largest known of each kind, rounded up: Chile 1960 (9.5), Assam 1950 (8.6), Sanriku 1933 (8.4) and the Indian
    // Ocean 2012 (8.6).
    switch (kind)
    {
    case FaultKind::Subduction: return 9.6;
    case FaultKind::Reverse: return 8.7;
    case FaultKind::Normal: return 8.5;
    case FaultKind::StrikeSlip: return 8.7;
    }
    return 0;
}

std::string validate(const QuakeScenario &s)
{
    // Written as "not inside" so that NaN is rejected too.
    const auto outside = [](double v, double low, double high) { return !(v >= low && v <= high); };
    if (outside(s.magnitude, 5, greatestMagnitude(s.kind) + 1e-9)) return "Magnitude must be between 5 and the maximum for this fault type.";
    if (outside(s.depthM, 0, 70e3)) return "Depth must be between 0 and 70 km.";
    if (outside(s.strikeDeg, 0, 360)) return "Direction of the fault must be between 0 and 360 degrees.";
    if (outside(s.dipDeg, 1, 90)) return "Slope of the fault must be between 1 and 90 degrees.";
    if (outside(s.rakeDeg, -180, 180)) return "Direction of the slip must be between −180 and 180 degrees.";
    if (s.lengthM && outside(*s.lengthM, 1e3, 1600e3)) return "Length of the fault must be between 1 and 1,600 km.";
    if (outside(s.start, 0, 1)) return "The start must be on the fault.";
    return {};
}

double aftershocks(double mainMagnitude, double leastMagnitude, double fromSeconds, double toSeconds)
{
    // Eq. 1 with the values they found for California, added up over the time.
    constexpr double a = -1.67, b = 0.91, p = 1.08, c = 0.05;
    const auto until = [&](double seconds) { return std::pow(seconds / 86400 + c, 1 - p) / (1 - p); };
    return std::pow(10, a + b * (mainMagnitude - leastMagnitude)) * (until(toSeconds) - until(fromSeconds));
}

Quake::Quake(const QuakeScenario &scenario, double latitudeDeg, double longitudeDeg, const Faults *faults)
    : m_scenario(scenario), m_place{latitudeDeg, std::remainder(longitudeDeg, 360.0)}, m_depthM(scenario.depthM)
{
    // How large the part is that breaks, on average for its magnitude.
    const double m = scenario.magnitude;
    double length = 0, width = 0;
    switch (scenario.kind)
    {
    case FaultKind::Subduction: {
        // [AH] for the area, bilinear. [T17] for its shape.
        const double area = 1e6 * std::pow(10, m <= 8.63 ? -5.62 + 1.22 * m : 2.23 + 0.31 * m), shape = std::pow(10, -1.532 + 0.217 * m);
        width = std::min(std::sqrt(area / std::max(shape, 1.0)), kWidestM), length = area / width;
        break;
    }
    // [T17] Table 1.
    case FaultKind::Reverse: length = std::pow(10, -2.693 + 0.614 * m + 3), width = std::pow(10, -1.669 + 0.435 * m + 3); break;
    case FaultKind::Normal: length = std::pow(10, -1.722 + 0.485 * m + 3), width = std::pow(10, -0.829 + 0.323 * m + 3); break;
    case FaultKind::StrikeSlip: length = std::pow(10, -2.943 + 0.681 * m + 3), width = std::pow(10, -0.543 + 0.261 * m + 3); break;
    }
    if (scenario.lengthM) // the same area
        width = length * width / *scenario.lengthM, length = *scenario.lengthM;
    if (scenario.kind == FaultKind::Subduction)
        width = std::min(width, kWidestM);
    m_lengthM = length, m_widthM = width;
    m_rows = 4;
    m_columns = std::clamp(static_cast<int>(std::lround(length / (width / m_rows))), 4, 40);
    if (faults && scenario.kind == FaultKind::Subduction)
        slab(*faults);
    if (!m_known)
        plane();
}

double Quake::momentNm() const { return std::pow(10, 1.5 * m_scenario.magnitude + 9.1); }  // [HK] in SI units
double Quake::energyJ() const { return std::pow(10, 1.5 * m_scenario.magnitude + 4.8); }   // [GR]
double Quake::mostSlipM() const
{
    double most = 0;
    for (const FaultPatch &p : m_patches)
        most = std::max(most, p.slipM);
    return most;
}

// One flat piece of ground, broken into smaller ones.
void Quake::plane()
{
    const double dip = m_scenario.dipDeg * kQuakeRad, strike = m_scenario.strikeDeg;
    // It starts in the middle of the slope, unless the upper edge would then stick out of the ground.
    const double above = std::min(m_widthM / 2, m_depthM / std::sin(dip));
    for (int i = 0; i < m_columns; ++i)
        for (int j = 0; j < m_rows; ++j)
        {
            const double along = ((i + 0.5) / m_columns - m_scenario.start) * m_lengthM, down = (j + 0.5) / m_rows * m_widthM - above;
            FaultPatch p;
            p.middle = positionAt(m_place.latitudeDeg, m_place.longitudeDeg, std::hypot(along, down * std::cos(dip)), strike + std::atan2(down * std::cos(dip), along) / kQuakeRad);
            p.depthM = m_depthM + down * std::sin(dip);
            p.strikeDeg = strike, p.dipDeg = m_scenario.dipDeg;
            p.lengthM = m_lengthM / m_columns, p.widthM = m_widthM / m_rows;
            m_patches.push_back(p);
        }
    share(m_depthM - above * std::sin(dip) < 1000);
}

// Along the real shape of the plate.
void Quake::slab(const Faults &faults)
{
    using Point = Faults::Point;
    const auto plate = [&](const Position &p) { return faults.at(p.latitudeDeg, p.longitudeDeg); };
    const std::optional<Point> start = plate(m_place);
    if (!start || start->depthM > Faults::kStuckM)
        return;

    // The slope through a place, from where the plate goes under to where it no longer sticks, in steps down its surface.
    constexpr double kStep = 2500;
    struct Slope
    {
        std::vector<Position> at;
        std::vector<Point> plate;
        std::size_t here = 0;
        double wide() const { return static_cast<double>(at.size()) * kStep; }
    };
    const auto slope = [&](const Position &from) {
        Slope out;
        for (const int way : {-1, 1})
        {
            Position p = from;
            for (std::optional<Point> here = plate(p); here && here->depthM <= Faults::kStuckM && out.at.size() < 400; here = plate(p))
            {
                if (way < 0 || p.latitudeDeg != from.latitudeDeg || p.longitudeDeg != from.longitudeDeg)
                    out.at.push_back(p), out.plate.push_back(*here);
                p = positionAt(p.latitudeDeg, p.longitudeDeg, kStep * std::cos(here->dipDeg * kQuakeRad), here->strikeDeg + 90 * way);
            }
            if (way < 0)
            {
                std::reverse(out.at.begin(), out.at.end()), std::reverse(out.plate.begin(), out.plate.end());
                out.here = out.at.empty() ? 0 : out.at.size() - 1;
            }
        }
        return out;
    };
    const Slope middle = slope(m_place);
    // What does not fit in width has to be made up for in length.
    const double area = m_lengthM * m_widthM, room = std::max(middle.wide(), 4 * kStep), wide = std::min(m_widthM, room);
    if (!m_scenario.lengthM)
        m_lengthM = area / wide;
    m_columns = std::clamp(static_cast<int>(std::lround(m_lengthM / (wide / m_rows))), 4, 40);
    const double top = std::clamp((static_cast<double>(middle.here) + 0.5) * kStep - wide / 2, 0.0, room - wide);
    const double from = top / room, to = (top + wide) / room; // the same part of the slope everywhere

    // Along the plate at the same depth, both ways, as far as it goes.
    const double each = m_lengthM / m_columns;
    const auto walk = [&](Position &p, double far, int way) {
        const int steps = std::max(1, static_cast<int>(std::ceil(far / 5000)));
        for (int k = 0; k < steps; ++k)
        {
            const std::optional<Point> here = plate(p);
            if (!here)
                return false;
            p = positionAt(p.latitudeDeg, p.longitudeDeg, far / steps, here->strikeDeg + (way > 0 ? 0 : 180));
            const std::optional<Point> there = plate(p);
            if (!there)
                return false;
            const double off = std::clamp((start->depthM - there->depthM) / std::max(std::tan(there->dipDeg * kQuakeRad), 0.02), -5000.0, 5000.0);
            const Position back = positionAt(p.latitudeDeg, p.longitudeDeg, std::abs(off), there->strikeDeg + (off > 0 ? 90 : -90));
            if (plate(back))
                p = back;
        }
        return true;
    };
    struct Side
    {
        Position at;
        std::vector<Position> columns;
        bool ended = false;
    };
    Side sides[2] = {{m_place, {}}, {m_place, {}}}; // back along the fault, and forwards
    const int back = static_cast<int>(std::lround(m_scenario.start * m_columns));
    const auto go = [&](int side, std::size_t count) {
        Side &s = sides[side];
        while (!s.ended && s.columns.size() < count)
        {
            s.ended = !walk(s.at, s.columns.empty() ? each / 2 : each, side ? 1 : -1);
            if (!s.ended)
                s.columns.push_back(s.at);
        }
    };
    const auto all = static_cast<std::size_t>(m_columns);
    go(0, static_cast<std::size_t>(back));
    go(1, all - sides[0].columns.size());
    go(0, all - sides[1].columns.size());
    std::vector<Position> columns(sides[0].columns.rbegin(), sides[0].columns.rend());
    columns.insert(columns.end(), sides[1].columns.begin(), sides[1].columns.end());
    if (columns.size() < 2)
        return;

    m_columns = static_cast<int>(columns.size()), m_lengthM = each * m_columns, m_widthM = 0;
    for (const Position &column : columns)
    {
        const Slope here = slope(column);
        const double width = (to - from) * here.wide() / m_rows;
        m_widthM += width * m_rows / m_columns;
        for (int j = 0; j < m_rows; ++j)
        {
            const double place = (from + (to - from) * (j + 0.5) / m_rows) * static_cast<double>(here.at.size());
            const std::size_t k = std::min(static_cast<std::size_t>(place), here.at.size() - 1);
            FaultPatch p;
            p.middle = here.at[k];
            p.dipDeg = std::max(here.plate[k].dipDeg, 1.0), p.strikeDeg = here.plate[k].strikeDeg;
            p.lengthM = each, p.widthM = width;
            p.depthM = std::max(here.plate[k].depthM, width / 2 * std::sin(p.dipDeg * kQuakeRad));
            m_patches.push_back(p);
        }
    }
    m_known = true, m_depthM = start->depthM;
    share(top < kStep);
}

// The slip of a crack that lets go of the same stress everywhere (Eshelby 1957): most in the middle and none at the edges.
// One that reaches the surface is the lower half of such a crack. Taking the two directions apart is ours.
void Quake::share(bool open)
{
    double sum = 0, area = 0;
    for (std::size_t k = 0; k < m_patches.size(); ++k)
    {
        FaultPatch &p = m_patches[k];
        const auto column = static_cast<double>(k / static_cast<std::size_t>(m_rows)), row = static_cast<double>(k % static_cast<std::size_t>(m_rows));
        const double u = 2 * (column + 0.5) / m_columns - 1, down = (row + 0.5) / m_rows, v = open ? down : 2 * down - 1;
        p.slipM = std::sqrt((1 - u * u) * (1 - v * v));
        sum += p.slipM * p.lengthM * p.widthM, area += p.lengthM * p.widthM;
        const Bearing b = bearingTo(m_place.latitudeDeg, m_place.longitudeDeg, p.middle.latitudeDeg, p.middle.longitudeDeg);
        p.seconds = std::hypot(b.distanceM, p.depthM - m_depthM) / kSpreadMps;
    }
    const double amount = momentNm() / (m_scenario.kind == FaultKind::Subduction ? kPlatesPa : kCrustPa);
    for (FaultPatch &p : m_patches)
        p.slipM *= amount / sum;
    m_slipM = amount / area;
}

namespace
{
double slipSeconds(double momentNm) { return 2.03e-9 * std::cbrt(momentNm * 1e7); } // [S99] Eq. 9, in dyne centimetres

// From a place on the ground to the nearest point of one piece.
struct ToPatch
{
    double metres, along; // through the rock, and of that along the ground
};
ToPatch toPatch(const FaultPatch &p, const Bearing &b)
{
    const double turn = (b.degrees - p.strikeDeg) * kQuakeRad, dip = p.dipDeg * kQuakeRad, s = std::sin(dip), c = std::cos(dip);
    const double x = b.distanceM * std::cos(turn), y = b.distanceM * std::sin(turn); // to the right, where it slopes down
    const double out = std::max(std::abs(x) - p.lengthM / 2, 0.0), down = std::max(std::abs(y * c - p.depthM * s) - p.widthM / 2, 0.0), off = y * s + p.depthM * c;
    const double metres = std::sqrt(out * out + down * down + off * off);
    return {metres, std::sqrt(std::max(metres * metres - p.depthM * p.depthM, 0.0))};
}
} // namespace

double Quake::seconds() const
{
    double last = 0;
    for (const FaultPatch &p : m_patches)
        last = std::max(last, p.seconds);
    return last + slipSeconds(momentNm());
}

Range Quake::intensity(double faultM) const
{
    const double km = faultM / 1000, m = m_scenario.magnitude;
    const double best = m_scenario.kind == FaultKind::Subduction ? intensityOf(accelerationNearPlates(m, km)) : intensityInCrust(m, km), off = scatter(km);
    const auto whole = [](double v) { return std::clamp(v, 1.0, 10.0); };
    return {whole(best - off), whole(best), whole(best + off)};
}

double Quake::killed(const Countries::Country &country, double faultM) const
{
    const double middle = intensity(faultM).best, off = scatter(faultM / 1000);
    double sum = 0, weight = 0;
    for (double z = -3; z < 3.1; z += 0.25)
    {
        const double share = std::exp(-0.5 * z * z);
        sum += share * country.killed(std::min(middle + z * off, 10.0)), weight += share;
    }
    return sum / weight;
}

double Quake::reachOf(double least) const
{
    if (m_patches.empty() || intensity(0).best < least)
        return 0;
    double in = 0, out = kNowhere;
    for (int k = 0; k < 50; ++k)
    {
        const double half = 0.5 * (in + out);
        (intensity(half).best >= least ? in : out) = half;
    }
    return in;
}

QuakeHere Quake::at(double latitudeDeg, double longitudeDeg) const
{
    QuakeHere out = shaking(latitudeDeg, longitudeDeg);
    out.moved = moved(latitudeDeg, longitudeDeg);
    return out;
}

QuakeHere Quake::shaking(double latitudeDeg, double longitudeDeg) const
{
    QuakeHere out;
    if (m_patches.empty())
        return out;
    out.alongGroundM = bearingTo(m_place.latitudeDeg, m_place.longitudeDeg, latitudeDeg, longitudeDeg).distanceM;
    std::vector<ToPatch> to;
    out.faultM = 1e12, out.firstSeconds = out.strongSeconds = 1e12;
    for (const FaultPatch &p : m_patches)
    {
        to.push_back(toPatch(p, bearingTo(p.middle.latitudeDeg, p.middle.longitudeDeg, latitudeDeg, longitudeDeg)));
        out.faultM = std::min(out.faultM, to.back().metres);
        out.firstSeconds = std::min(out.firstSeconds, p.seconds + travel(to.back().along, p.depthM, kFirstWaves));
    }
    out.intensity = intensity(out.faultM);
    // The strong shaking comes from the pieces near enough to be felt within two steps of the strongest. That is ours.
    const double least = out.intensity.best - 2, slip = slipSeconds(momentNm());
    for (std::size_t k = 0; k < to.size(); ++k)
        if (intensity(to[k].metres).best >= least)
        {
            const double comes = m_patches[k].seconds + travel(to[k].along, m_patches[k].depthM, kStrongWaves);
            out.strongSeconds = std::min(out.strongSeconds, comes), out.endSeconds = std::max(out.endSeconds, comes + slip);
        }
    return out;
}

Moved Quake::moved(double latitudeDeg, double longitudeDeg, double seconds) const
{
    Moved out;
    const double slip = slipSeconds(momentNm()), rake = m_scenario.rakeDeg * kQuakeRad;
    for (const FaultPatch &p : m_patches)
    {
        const double done = std::clamp((seconds - p.seconds) / slip, 0.0, 1.0);
        if (done <= 0)
            continue;
        const Bearing b = bearingTo(p.middle.latitudeDeg, p.middle.longitudeDeg, latitudeDeg, longitudeDeg);
        const double turn = (b.degrees - p.strikeDeg) * kQuakeRad, dip = p.dipDeg * kQuakeRad, strike = p.strikeDeg * kQuakeRad;
        const Shifts one = okada(b.distanceM * std::cos(turn) + p.lengthM / 2, p.widthM / 2 * std::cos(dip) - b.distanceM * std::sin(turn), p.depthM + p.widthM / 2 * std::sin(dip), dip, p.lengthM, p.widthM);
        const double along = p.slipM * std::cos(rake) * done, up = p.slipM * std::sin(rake) * done;
        const double x = along * one.along.x + up * one.up.x, y = along * one.along.y + up * one.up.y;
        out.eastM += x * std::sin(strike) - y * std::cos(strike), out.northM += x * std::cos(strike) + y * std::sin(strike);
        out.upM += along * one.along.z + up * one.up.z;
    }
    return out;
}

std::vector<double> Quake::front(bool strong, double seconds, int directions) const
{
    std::vector<double> out(static_cast<std::size_t>(std::max(directions, 0)), 0.0);
    for (const FaultPatch &p : m_patches)
    {
        const double far = reached(seconds - p.seconds, p.depthM, strong ? kStrongWaves : kFirstWaves);
        if (far <= 0)
            continue;
        const Bearing to = bearingTo(m_place.latitudeDeg, m_place.longitudeDeg, p.middle.latitudeDeg, p.middle.longitudeDeg);
        const double away = to.distanceM / kEarthRadiusM, alongM = p.lengthM / 2, downM = p.widthM / 2 * std::cos(p.dipDeg * kQuakeRad);
        for (std::size_t k = 0; k < out.size(); ++k)
        {
            // The waves set out from the edge of the piece, and from far away that adds its size as seen from there. Where
            // the way from the start leaves the circle around the piece is by the cosine rule on a sphere.
            const double way = 2 * kQuakePi * static_cast<double>(k) / static_cast<double>(out.size()), turn = way - to.degrees * kQuakeRad, across = way - p.strikeDeg * kQuakeRad;
            const double c = std::cos(std::min((far + alongM * std::abs(std::cos(across)) + downM * std::abs(std::sin(across))) / kEarthRadiusM, kQuakePi));
            const double a = std::cos(away), b = std::sin(away) * std::cos(turn), size = std::hypot(a, b);
            if (std::abs(c) <= size)
                out[k] = std::max(out[k], std::min(std::atan2(b, a) + std::acos(c / size), kQuakePi) * kEarthRadiusM);
            else if (c < 0)
                out[k] = kQuakePi * kEarthRadiusM; // nearly all of the Earth
        }
    }
    return out;
}

Line Quake::outline() const
{
    Line out;
    const auto corner = [&](int column, int row, double along, double down) {
        const FaultPatch &p = m_patches[static_cast<std::size_t>(column * m_rows + row)];
        const double x = along * p.lengthM / 2, y = down * p.widthM / 2 * std::cos(p.dipDeg * kQuakeRad);
        out.push_back(positionAt(p.middle.latitudeDeg, p.middle.longitudeDeg, std::hypot(x, y), p.strikeDeg + std::atan2(y, x) / kQuakeRad));
    };
    const int columns = m_patches.empty() ? 0 : m_columns;
    for (int i = 0; i < columns; ++i)
        corner(i, 0, -1, -1), corner(i, 0, 1, -1);
    for (int i = columns - 1; i >= 0; --i)
        corner(i, m_rows - 1, 1, 1), corner(i, m_rows - 1, -1, 1);
    if (!out.empty())
        out.push_back(out.front());
    return out;
}

double Quake::seaFloorM(const Relief &relief) const
{
    double most = 0;
    for (const FaultPatch &p : m_patches)
        for (const double along : {-0.5, 0.0, 0.5})
            for (const double down : {-1.0, -0.5, 0.0, 0.5, 1.0})
            {
                const double x = along * p.lengthM, y = down * p.widthM;
                const Position at = positionAt(p.middle.latitudeDeg, p.middle.longitudeDeg, std::hypot(x, y), p.strikeDeg + std::atan2(y, x) / kQuakeRad);
                if (relief.at(at.latitudeDeg, at.longitudeDeg).ocean)
                    most = std::max(most, std::abs(moved(at.latitudeDeg, at.longitudeDeg).upM));
            }
    return most;
}

SeaSource Quake::sea() const
{
    SeaSource out;
    const auto self = std::make_shared<const Quake>(*this);
    double far = 0;
    for (const FaultPatch &p : m_patches)
        far = std::max(far, bearingTo(m_place.latitudeDeg, m_place.longitudeDeg, p.middle.latitudeDeg, p.middle.longitudeDeg).distanceM);
    out.ground = [self](double distanceM, double bearingRad, double seconds) {
        const Position p = positionAt(self->m_place.latitudeDeg, self->m_place.longitudeDeg, distanceM, bearingRad / kQuakeRad);
        return self->moved(p.latitudeDeg, p.longitudeDeg, seconds).upM;
    };
    out.groundReachM = far + 2 * m_widthM, out.groundSeconds = seconds();
    return out;
}

Quake::Reach Quake::reach(const People *people, const Countries *countries, Work *work) const
{
    Reach out;
    if (m_patches.empty())
        return out;
    // The distance to the fault on a map around the place where it starts, true to scale from there.
    struct Map
    {
        double half = 0;
        int size = 0;
        std::vector<float> metres;
        double at(double column, double row) const
        {
            const int i = std::clamp(static_cast<int>(column), 0, size - 2), j = std::clamp(static_cast<int>(row), 0, size - 2);
            const double x = column - i, y = row - j;
            const auto v = [&](int a, int b) { return static_cast<double>(metres[static_cast<std::size_t>(b) * static_cast<std::size_t>(size) + static_cast<std::size_t>(a)]); };
            return (v(i, j) * (1 - x) + v(i + 1, j) * x) * (1 - y) + (v(i, j + 1) * (1 - x) + v(i + 1, j + 1) * x) * y;
        }
    };
    double far = 0;
    for (const FaultPatch &p : m_patches)
        far = std::max(far, bearingTo(m_place.latitudeDeg, m_place.longitudeDeg, p.middle.latitudeDeg, p.middle.longitudeDeg).distanceM + std::hypot(p.lengthM, p.widthM));
    const int crew = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 2, 1, 6);
    const auto draw = [&](double half) {
        Map map{std::min(half, 0.98 * kNowhere), 240, {}};
        map.metres.resize(static_cast<std::size_t>(map.size) * static_cast<std::size_t>(map.size));
        parallel(crew, map.size, [&](int fromRow, int toRow) {
            for (int row = fromRow; row < toRow; ++row)
                for (int column = 0; column < map.size; ++column)
                {
                    const double x = (2.0 * column / (map.size - 1) - 1) * map.half, y = (2.0 * row / (map.size - 1) - 1) * map.half;
                    const Position p = positionAt(m_place.latitudeDeg, m_place.longitudeDeg, std::min(std::hypot(x, y), kNowhere), std::atan2(x, y) / kQuakeRad);
                    double least = 1e12;
                    for (const FaultPatch &patch : m_patches)
                        least = std::min(least, toPatch(patch, bearingTo(patch.middle.latitudeDeg, patch.middle.longitudeDeg, p.latitudeDeg, p.longitudeDeg)).metres);
                    map.metres[static_cast<std::size_t>(row) * static_cast<std::size_t>(map.size) + static_cast<std::size_t>(column)] = static_cast<float>(least);
                }
        }, 4);
        return map;
    };
    std::vector<double> least; // the weakest shaking that counts for each ring
    double shallow = 1e12;
    for (const FaultPatch &p : m_patches)
        shallow = std::min(shallow, p.depthM);
    Map widest;
    for (const auto &level : kShaking)
    {
        const double reach = reachOf(level.least);
        if (reach <= shallow)
            continue;
        StrikeRing ring;
        ring.zone = {ZoneKind::Shaking, level.name, level.limit, std::sqrt(reach * reach - shallow * shallow), 0, level.main};
        ring.zone.seconds = travel(ring.zone.radiusM, shallow, kStrongWaves);
        Map map = draw(far + 1.05 * reach);
        for (const std::vector<GridPoint> &points : contours(map.size, map.size, [&](int column, int row) { return reach - map.metres[static_cast<std::size_t>(row) * static_cast<std::size_t>(map.size) + static_cast<std::size_t>(column)]; }))
        {
            Line line;
            for (const GridPoint &p : points)
            {
                const double x = (2 * p.column / (map.size - 1) - 1) * map.half, y = (2 * p.row / (map.size - 1) - 1) * map.half;
                line.push_back(positionAt(m_place.latitudeDeg, m_place.longitudeDeg, std::hypot(x, y), std::atan2(x, y) / kQuakeRad));
            }
            ring.edge.push_back(std::move(line));
        }
        out.rings.push_back(std::move(ring)), least.push_back(level.least);
        widest = std::move(map);
        if (work)
            work->done = 0.08F * static_cast<float>(out.rings.size());
        if (work && work->stop)
            return out;
    }
    if (!people || out.rings.empty())
        return out;

    const double cell = 2 * widest.half / (widest.size - 1);
    // The chance of dying falls off with distance in the same way everywhere in a country.
    std::map<const Countries::Country *, std::vector<double>> chances;
    constexpr int kSteps = 200;
    const auto chance = [&](const Countries::Country *country, double metres) {
        std::vector<double> &table = chances[country];
        if (table.empty())
            for (int i = 0; i <= kSteps; ++i)
                table.push_back(killed(*country, 1000 * std::expm1(i * 0.04)));
        const double place = std::min(std::log1p(metres / 1000) / 0.04, kSteps - 1.0);
        const auto i = static_cast<std::size_t>(place);
        return table[i] + (place - static_cast<double>(i)) * (table[i + 1] - table[i]);
    };
    double low = 0, high = 0;
    const double everybody = std::max(people->within(m_place.latitudeDeg, m_place.longitudeDeg, widest.half), 1.0);
    double seen = 0;
    people->visit(m_place.latitudeDeg, m_place.longitudeDeg, widest.half, [&](double lat, double lon, double distanceM, double number) {
        if (work && work->stop)
            return;
        const double turn = bearingTo(m_place.latitudeDeg, m_place.longitudeDeg, lat, lon).degrees * kQuakeRad;
        double metres = widest.at((distanceM * std::sin(turn) / widest.half + 1) / 2 * (widest.size - 1), (distanceM * std::cos(turn) / widest.half + 1) / 2 * (widest.size - 1));
        if (metres < 6 * cell) // the map is too coarse here
        {
            metres = 1e12;
            for (const FaultPatch &p : m_patches)
                metres = std::min(metres, toPatch(p, bearingTo(p.middle.latitudeDeg, p.middle.longitudeDeg, lat, lon)).metres);
        }
        const double here = intensity(metres).best;
        const Countries::Country *country = countries ? countries->at(lat, lon) : nullptr;
        const double dead = country ? number * chance(country, metres) : 0;
        for (std::size_t k = 0; k < out.rings.size(); ++k)
            if (here >= least[k])
                out.rings[k].people += number, out.rings[k].killed += dead;
        out.deaths.killed.best += dead, out.deaths.shaken += here >= 6 ? number : 0;
        if (country)
            low += dead * std::exp(-country->scatter), high += dead * std::exp(country->scatter);
        seen += number;
        if (work)
            work->done = 0.4F + 0.59F * static_cast<float>(std::min(seen / everybody, 1.0));
    });
    out.deaths.killed.low = low, out.deaths.killed.high = std::min(high, out.deaths.shaken);
    for (StrikeRing &ring : out.rings)
    {
        ring.killedByDay = ring.killed;
        ring.share = ring.shareByDay = ring.people >= 1 ? ring.killed / ring.people : 0;
    }
    if (work)
        work->done = 1;
    return out;
}
} // namespace impact
