#include "ImpactCore/Nuclear.h"
#include "ImpactCore/Shock.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <numeric>

// [GD], [B87] and [H80] are listed in Nuclear.h. The fits are kept in the units of their source (feet, psi, kilotons,
// yards, rad, statute miles, hours), so they can be checked against the page. Everything public is SI.
namespace impact
{
namespace
{
constexpr double kNukePi = 3.14159265358979323846;
constexpr double kNukeFootM = 0.3048;
constexpr double kNukeYardM = 0.9144;
constexpr double kNukeMileM = 1609.344;
constexpr double kNukeAirPsi = 14.696;
constexpr double kNukeAirDensity = 1.225;   // kg/m3
constexpr double kNukeLeastPsi = 0.01;      // [B87] p. 60: the free-air fit is 20% high here
constexpr double kNukeLeastR = 0.1;         // thousands of feet at 1 kt. Closer in is inside the fireball at any yield
constexpr double kNukeGlowEndsK = 800;      // where glowColour() turns black
constexpr double kNukeAirK = 288;           // the air around, which the fireball cannot cool below
constexpr double kNukeDoseMaxKt = 20000;    // [GD] Figs. 8.130b and 8.132 end here
constexpr double kNukeCloudStableS = 600;   // [GD] Table 2.12
constexpr double kNukeEvenAirKt = 10000;    // from there to 100 Mt the simulated blast takes over from the fits

double nukeUnit(double x) { return std::clamp(x, 0.0, 1.0); }

// Straight lines between table entries. Carries the end slopes on past both ends.
template <std::size_t N> double nukeLine(const double (&xs)[N], const double (&ys)[N], double x)
{
    std::size_t i = 1;
    while (i + 1 < N && x > xs[i])
        ++i;
    return ys[i - 1] + (ys[i] - ys[i - 1]) * (x - xs[i - 1]) / (xs[i] - xs[i - 1]);
}

// The same on log scales, for curves read off log-log charts.
template <std::size_t N> double nukeLogLine(const double (&xs)[N], const double (&ys)[N], double x)
{
    std::size_t i = 1;
    while (i + 1 < N && x > xs[i])
        ++i;
    return ys[i - 1] * std::pow(ys[i] / ys[i - 1], std::log(x / xs[i - 1]) / std::log(xs[i] / xs[i - 1]));
}

// Furthest distance at which reached(distance) still holds, for something that only fades with distance.
template <class Reached> double nukeFurthest(Reached reached)
{
    constexpr double kHalfWorldM = kNukePi * kEarthRadiusM;
    if (!reached(0.0))
        return 0;
    double inside = 0, outside = 1;
    while (reached(outside))
    {
        inside = outside;
        outside *= 2;
        if (outside >= kHalfWorldM)
            return kHalfWorldM;
    }
    for (int i = 0; i < 60 && outside - inside > 1e-6 * outside; ++i)
    {
        const double middle = 0.5 * (inside + outside);
        (reached(middle) ? inside : outside) = middle;
    }
    return 0.5 * (inside + outside);
}

// ---------------------------------------------------------------- blast. x, y, r in thousands of feet at 1 kt, psi

// Peak pressure on the ground at distance x from a burst at height y. [B87] Eq. 62.
double nukePeakPsi(double x, double y)
{
    const double r = std::hypot(x, y), z = std::min(y / x, 100.0);
    const double z2 = z * z, z3 = z2 * z, z5 = z3 * z2, z17 = std::pow(z, 17), z18 = z17 * z;
    const double y2 = y * y, y4 = y2 * y2;
    const double a = 1.22 - 3.908 * z2 / (1 + 810.2 * z5);
    const double b = 2.321 + 6.195 * z18 / (1 + 1.113 * z18) - 0.03831 * z17 / (1 + 0.02415 * z17) + 0.6692 / (1 + 4164 * z5 * z3);
    const double c = 4.153 - 1.149 * z18 / (1 + 1.641 * z18) - 1.1 / (1 + 2.771 * std::pow(z, 2.5));
    const double d = -4.166 + 25.76 * std::pow(z, 1.75) / (1 + 1.382 * z18) + 8.257 * z / (1 + 3.219 * z);
    const double e = 1 - 0.004642 * z18 / (1 + 0.003886 * z18);
    const double f = 0.6096 + 2.879 * std::pow(z, 9.25) / (1 + 2.359 * std::pow(z, 14.5)) - 17.15 * z2 / (1 + 71.66 * z3);
    const double g = 1.83 + 5.361 * z2 / (1 + 0.3139 * z3 * z3);
    const double h = 8.808 * std::pow(z, 1.5) / (1 + 154.5 * std::pow(z, 3.5)) - (0.2905 + 64.67 * z5) / (1 + 441.5 * z5) -
                     1.389 * z / (1 + 49.03 * z5) +
                     1.094 * r * r / ((781.2 - 123.4 * r + 37.98 * std::pow(r, 1.5) + r * r) * (1 + 2 * y));
    const double j = 0.000629 * y4 / (3.493e-9 + y4) - 2.67 * y2 / (1 + 1e7 * std::pow(y, 4.3));
    const double k = 5.18 + 0.2803 * std::pow(y, 3.5) / (3.788e-6 + y4);
    return 10.47 / std::pow(r, a) + b / std::pow(r, c) + d * e / (1 + f * std::pow(r, g)) + h + j / std::pow(r, k);
}

// Where to read the fits for distance x. Straight under the burst Eq. 62 ripples, because its angle term is cut off, so
// it is read a little to the side. Never closer to the burst than kNukeLeastR.
double nukeAside(double x, double y)
{
    const double least = y < kNukeLeastR ? std::sqrt(kNukeLeastR * kNukeLeastR - y * y) : y / 80;
    return std::max(x, least);
}

// A burst on the ground: the free-air blast [B87] Eq. 33 of twice the energy, as in Eq. 34.
double nukeGroundPsi(double r)
{
    const double f = r / 1.259921049894873, q = std::pow(10 * f, 4);
    return 2 / f + 3 / std::pow(f, 1.5) + 1.6 / (f * f * f) * (1 + 105 * q / (1 + 12920 * q * q));
}

// Scaled height at which Eq. 62 gives 1 psi straight below. From higher up it is 1 psi or more nowhere.
double nukeOnePsiHeight()
{
    static const double height = [] {
        double low = 4, high = 8;
        for (int i = 0; i < 50; ++i)
        {
            const double middle = 0.5 * (low + high);
            (nukePeakPsi(middle / 80, middle) > 1 ? low : high) = middle;
        }
        return low;
    }();
    return height;
}

// Peak horizontal dynamic pressure. [B87] Eq. 64.
double nukeDynamicPsi(double x, double y)
{
    const double joinX = 63.5 * std::pow(y, 7.26) / (1 + 67.11 * std::pow(y, 4.746)) + 0.6953 * std::pow(y, 0.808);
    const double at = std::max(x, joinX), r = std::hypot(at, y), t = joinX / at;
    const double a = -236.1 + 17.72 * std::pow(t, 0.593) / (1 + 10.4 * std::pow(t, 3.124));
    const double b = 12.27 - 21.69 * std::pow(t, 2.24) / (1 + 6.976 * std::pow(t, 0.484));
    const double c = 20.26 + 14.7 * t * t / (1 + 0.08747 * std::pow(t, 3.05));
    const double d = -1.137 - 0.5606 * std::pow(t, 0.895) / (1 + 3.046 * std::pow(t, 7.48));
    const double e = 1.731 + 10.84 * std::pow(t, 1.12) / (1 + 12.26 * std::pow(t, 0.0014));
    const double f = 2.84 + 0.855 * std::pow(t, 0.9) / (1 + 1.05 * std::pow(t, 2.84));
    const double q = a * std::pow(r, d) / (1 + b * std::pow(r, e)) + c / std::pow(r, f);
    if (x >= joinX)
        return q;
    const double l = std::log10(joinX / x);
    const double g = 50 - 1843 * std::pow(y, 2.153) / (1 + 3.95 * std::pow(y, 5.08));
    const double h = 0.294 + 71.56 * std::pow(y, 8.7) / (1 + 115.3 * std::pow(y, 6.186));
    const double i = std::abs(-3.324 + 987.5 * std::pow(y, 4.77) / (1 + 211.8 * std::pow(y, 5.166)));
    const double j = 1.955 + 169.7 * std::pow(y, 9.317) / (1 + 97.36 * std::pow(y, 6.513));
    const double k = 8.123e-6 + 0.001613 * std::pow(y, 6.428) / (1 + 60.26 * std::pow(y, 7.358));
    const double li = std::pow(l, i), lj = std::pow(l, j);
    return q * std::exp(g * li / (1 + 649 * li) - 4.01 * lj / (1 + h * lj) + 7.67e-6 * (1 / (k + std::pow(l, 3.22)) - 1 / k));
}

// Dynamic pressure of a single shock front of the given overpressure. [GD] Eq. 3.55.1.
double nukeShockPsi(double p) { return 2.5 * p * p / (7 * kNukeAirPsi + p); }

// Arrival time in ms at 1 kt. [B87] Eq. 63: u for the direct wave, w for the Mach wave further out.
double nukeArrivalMs(double x, double y)
{
    const auto u = [](double r) {
        const double r2 = r * r, r4 = r2 * r2, r8 = r4 * r4;
        return (0.543 - 21.8 * r + 386 * r2 + 2383 * r2 * r) * r8 /
               (2.99e-14 - 1.91e-10 * r2 + 1.032e-6 * r4 - 4.43e-6 * r4 * r2 + (1.028 + 2.087 * r + 2.69 * r2) * r8);
    };
    const auto v = [](double r) {
        const double r2 = r * r, r4 = r2 * r2, r8 = r4 * r4;
        return (1.086 - 34.605 * r + 486.3 * r2 + 2383 * r2 * r) * r8 /
               (3.0137e-13 - 1.2128e-9 * r2 + 4.128e-6 * r4 - 1.116e-5 * r4 * r2 + (1.632 + 2.629 * r + 2.69 * r2) * r8);
    };
    const double yFt = 1000 * y;
    const double machX = (170 * yFt / (1 + 60 * std::pow(yFt, 0.25)) + 2.89 * std::pow(yFt / 100, 2.5)) / 1000;
    const double r = std::hypot(x, y);
    if (x <= machX)
        return u(r);
    const double machR = std::hypot(machX, y);
    return u(machR) + v(r) - v(machR);
}

// How long the overpressure lasts, in ms at 1 kt. [B87] Eq. 63, t = arrival.
double nukeDurationMs(double x, double y, double t)
{
    const double h = y * 10, h35 = 15.18 * std::pow(h, 3.5); // h in hundreds of feet
    const double s2 = 1 - h35 / (1 + h35) - 0.02441 * (y / 1000) * (y / 1000) / (1 + 9000 * std::pow(h, 7)) * 1e10 / (0.441 + std::pow(x * 10, 10));
    const double t15 = std::pow(t, 1.5);
    return (1640700 + 24629 * t + 416.15 * t * t) / (10880 + 619.76 * t + t * t) *
           (0.4 + 0.001204 * t15 / (1 + 0.001559 * t15) +
            (0.6126 + 0.5486 * std::pow(t, 0.25) / (1 + 0.00357 * t15) - 3.47 * std::pow(t, 0.637) / (1 + 5.696 * std::pow(t, 0.645))) * s2);
}

// ---------------------------------------------------------------- blast of the giants

// What the real air does to a very large blast. The fits above are for even air. A blast that is wider than the air is high leaves through
// the top, runs ahead up there and comes back down: near the explosion it makes little difference, and far away the push is stronger than
// they say and lasts longer. Tools/giant_blast.cpp simulates both cases and Docs/NUCLEAR.md says how well that does. The table holds one
// over the other, as natural logarithms: kGiantPush of the peak pressure, kGiantLonger of how long it lasts.
#include "GiantBlast.inc"

struct NukeThin
{
    double push = 1, longer = 1;
};

NukeThin nukeThinAir(double kt, double heightM, double groundM)
{
    constexpr int yields = static_cast<int>(std::size(kGiantLogKt)), heights = static_cast<int>(std::size(kGiantKm)), far = kGiantFar;
    const auto place = [](const auto &xs, int n, double x) {
        int i = 0;
        while (i + 2 < n && x > xs[i + 1])
            ++i;
        return std::pair{i, nukeUnit((x - xs[i]) / (xs[i + 1] - xs[i]))};
    };
    const auto [w, dw] = place(kGiantLogKt, yields, std::log10(kt));
    const auto [z, dz] = place(kGiantKm, heights, heightM / 1000);
    const double along = std::clamp(std::log(std::max(groundM, 1.0) / 1000 / kGiantFirstKm) / std::log(kGiantStep), 0.0, far - 1.0);
    const int d = std::min(static_cast<int>(along), far - 2);
    const double dd = along - d;
    const auto read = [&](const auto &table) {
        double sum = 0;
        for (int i = 0; i < 8; ++i)
            sum += (i & 1 ? dw : 1 - dw) * (i & 2 ? dz : 1 - dz) * (i & 4 ? dd : 1 - dd) * table[w + (i & 1)][z + (i >> 1 & 1)][d + (i >> 2 & 1)];
        return std::exp(0.01 * sum);
    };
    return {read(kGiantPush), read(kGiantLonger)};
}

// Distances of the profiles that a giant keeps.
constexpr int kNukeFar = 160;
constexpr double kNukeFarFirstM = 1000, kNukeFarLastM = 1e7;
double nukeFarM(int i) { return kNukeFarFirstM * std::pow(kNukeFarLastM / kNukeFarFirstM, i / (kNukeFar - 1.0)); }

// Straight lines between them on log scales, or plain ones next to nothing at all.
double nukeFar(const std::vector<double> &values, double groundM)
{
    const double at = std::clamp(std::log(std::max(groundM, 1.0) / kNukeFarFirstM) / std::log(kNukeFarLastM / kNukeFarFirstM), 0.0, 1.0) * (kNukeFar - 1);
    const std::size_t i = std::min(static_cast<std::size_t>(at), values.size() - 2);
    const double part = at - static_cast<double>(i), a = values[i], b = values[i + 1];
    return a > 0 && b > 0 ? a * std::pow(b / a, part) : a + (b - a) * part;
}

// ---------------------------------------------------------------- fireball and heat

// Radius (feet) and surface temperature (Celsius) of a 20 kt fireball in free air. Read off [GD] Figs. 2.121, 2.123.
constexpr double kNukeBallS[] = {1.5e-4, 3e-4, 5.5e-4, 1.5e-3, 3e-3, 5.5e-3, 0.015, 0.03, 0.055, 0.15, 0.3, 0.55, 0.85};
constexpr double kNukeBallFt[] = {60, 77, 97, 143, 186, 237, 344, 433, 512, 643, 710, 744, 763};
constexpr double kNukeGlowS[] = {1.2e-4, 1.5e-4, 2.2e-4, 3.3e-4, 5.5e-4, 8.5e-4, 1.2e-3, 1.5e-3, 2.2e-3, 3e-3, 3.7e-3, 4.5e-3, 5.5e-3, 6.5e-3,
                                 8.5e-3, 0.012,  0.03,   0.055,  0.085,  0.12,   0.17,   0.3,    0.55,   0.85, 1.5,    3};
constexpr double kNukeGlowC[] = {237855, 184125, 119121, 74740, 41628, 25218, 17099, 13224, 8696, 6104, 4853, 4139, 3683, 3456,
                                 3217,   3069,   3565,   4857,  6473,  7534,  7801,  5900,  4191, 3250, 2310, 1498};

double nukeBrightestAir(double kt) { return 0.0417 * std::pow(kt, 0.44); } // [GD] Sec. 7.85, [B87] Eq. 76

// Fireball surface temperature. Time runs in step with the flash, whose length follows yield^0.44. Cooling after the
// end of the figure carries on at its last slope.
double nukeGlowK(double seconds, double brightestSeconds)
{
    constexpr std::size_t n = std::size(kNukeGlowS);
    const double t = std::max(seconds / brightestSeconds * nukeBrightestAir(20), kNukeGlowS[0]);
    if (t < kNukeGlowS[n - 1])
        return 273.15 + nukeLogLine(kNukeGlowS, kNukeGlowC, t);
    const double lastK = 273.15 + kNukeGlowC[n - 1], slope = std::log(lastK / (273.15 + kNukeGlowC[n - 2])) / std::log(kNukeGlowS[n - 1] / kNukeGlowS[n - 2]);
    return std::max(kNukeAirK, lastK * std::pow(t / kNukeGlowS[n - 1], slope));
}

double nukeFadedSeconds(double brightestSeconds)
{
    double low = kNukeGlowS[std::size(kNukeGlowS) - 1] / nukeBrightestAir(20) * brightestSeconds, high = 100 * low;
    for (int i = 0; i < 40; ++i)
    {
        const double middle = 0.5 * (low + high);
        (nukeGlowK(middle, brightestSeconds) > kNukeGlowEndsK ? low : high) = middle;
    }
    return low;
}

// Power in the main flash over its peak, t in units of the time of the peak. [B87] Eq. 75.
double nukePower(double t) { return 2 * t * t / (1 + t * t * t * t); }

// Integral of x^2 / (1 + x^4), the shape of [B87] Eq. 78.
double nukeFlash(double t)
{
    const double root = std::sqrt(2.0), a = root * t;
    return (std::atan(a - 1) + std::atan(a + 1)) / (2 * root) + std::log((t * t - a + 1) / (t * t + a + 1)) / (4 * root);
}

// Share of the heat sent by time t: 80% by ten times the peak time ([GD] Sec. 7.86), and the rest as the tail of Eq. 75.
double nukeHeatSent(double t) { return t <= 0 ? 0 : t < 10 ? 0.8 * nukeFlash(t) / nukeFlash(10) : 1 - 2 / t; }

// Share of the yield sent out as heat by an air burst, [GD] Table 7.88. From 100,000 to 160,000 ft it is about 0.6 (Sec. 7.90), and between
// 100,000 and 130,000 ft the flash changes from two pulses into one (Sec. 7.89): that the share goes up over the same stretch is ours.
double nukeAirPartition(double kt, double heightKft)
{
    constexpr double logKt[] = {0, 1, 2, 3, 4}, kft[] = {15, 20, 30, 40, 50, 60, 70, 80, 90, 100, 130};
    constexpr double at[std::size(kft)][5] = {{0.35, 0.35, 0.35, 0.35, 0.35}, {0.35, 0.36, 0.39, 0.41, 0.43}, {0.35, 0.36, 0.39, 0.41, 0.43}, {0.35, 0.36, 0.38, 0.40, 0.42},
                                              {0.35, 0.36, 0.38, 0.40, 0.42}, {0.35, 0.37, 0.38, 0.40, 0.42}, {0.36, 0.37, 0.39, 0.40, 0.42}, {0.37, 0.38, 0.39, 0.41, 0.43},
                                              {0.38, 0.39, 0.40, 0.41, 0.43}, {0.40, 0.40, 0.41, 0.42, 0.45}, {0.60, 0.60, 0.60, 0.60, 0.60}};
    const double l = std::clamp(std::log10(kt), 0.0, 4.0);
    double column[std::size(kft)];
    for (std::size_t i = 0; i < std::size(kft); ++i)
        column[i] = nukeLine(logKt, at[i], l);
    return nukeLine(kft, column, std::clamp(heightKft, 15.0, 130.0));
}

// Share of the heat that gets through haze. [GD] Fig. 7.98 for 12 miles visibility, as one curve against the length of
// the path at ground level, in thousands of feet.
double nukeTransmittance(double kft)
{
    constexpr double path[] = {0, 4.6, 9.1, 15.6, 21.9, 30.0, 38.4, 50.5, 62.7, 87.1, 168};
    constexpr double logShare[] = {0, -0.105361, -0.223144, -0.356675, -0.510826, -0.693147, -0.916291, -1.203973, -1.609438, -2.302585, -4.605170};
    return std::exp(nukeLine(path, logShare, kft));
}

// How much air there is at a height, over that at the ground.
double nukeAirLeft(double heightM)
{
    static const StillAir air = StillAir::standard();
    return air.density(heightM) / air.density(0);
}

// Haze on the way from a point on the ground to one above the ground some way off, as metres of path at ground level. The haze is the layer
// of the constructor, and the ground is round. Less than zero if the point is below the horizon.
double nukeHazeM(double groundM, double heightM)
{
    constexpr double layerM = 6200 * kNukeFootM;
    constexpr int parts = 24;
    const double angle = groundM / kEarthRadiusM, across = (kEarthRadiusM + heightM) * std::sin(angle), up = (kEarthRadiusM + heightM) * std::cos(angle) - kEarthRadiusM;
    if (up < 0)
        return -1;
    double sum = 0;
    for (int i = 0; i < parts; ++i) // shorter ones near the ground, where the haze is
    {
        const double s = (i + 0.5) / parts, along = s * s, high = std::hypot(across * along, kEarthRadiusM + up * along) - kEarthRadiusM;
        sum += 2 * s / parts * std::exp(-high / layerM);
    }
    return sum * std::hypot(across, up);
}

// Heat for an even chance of a burn to bare skin, cal/cm2. Straight lines in log yield, [GD] Fig. 12.65. Not carried
// below 1 kt, where the figure ends. It ends at 10 Mt as well: from there on it takes as much heat as goes with the same burn when it comes more
// slowly. What counts is the time multiplied by the power to 4/3, as for heat that goes on for minutes (Deaths.cpp), so that the heat goes with the
// fourth root of the time, and that with the yield to 0.44.
double nukeBurnCal(NuclearBurn burn, double kt)
{
    constexpr double logKt[] = {0, 1, 2, 3, 4};
    constexpr double first[] = {2.0, 2.4, 2.8, 3.2, 3.65}, second[] = {4.0, 4.7, 5.5, 6.2, 7.0}, third[] = {6.0, 7.2, 8.5, 9.7, 11.0};
    const double l = std::clamp(std::log10(kt), 0.0, 4.0), slower = std::pow(std::max(kt / 1e4, 1.0), 0.44 / 4);
    return slower * nukeLine(logKt, burn == NuclearBurn::First ? first : burn == NuclearBurn::Second ? second : third, l);
}

// [GD] Tables 7.35 and 7.40: heat that sets things alight at 35 kt, 1.4 Mt and 20 Mt, cal/cm2. Above that it grows with the yield to 1/6, as
// Collins et al. (2005) take it to do in their Eq. 39.
const char *nukeIgnition(double cal, double kt)
{
    struct Fuel
    {
        const char *text;
        double cal[3];
    };
    constexpr Fuel fuels[] = {{"White cotton clothing catches fire, and everything that burns more easily", {32, 48, 85}},
                              {"Blue denim clothing, dry leaves and paper catch fire", {12, 27, 44}},
                              {"Dry pine needles, leaves and paper catch fire", {10, 16, 21}},
                              {"Newspaper and dry leaves catch fire", {6, 8, 15}},
                              {"Dry leaves and rotten wood catch fire", {4, 6, 8}}};
    constexpr double logKt[] = {1.544068, 3.146128, 4.301030};
    const double l = std::clamp(std::log10(kt), logKt[0], logKt[2]), slower = std::pow(std::max(kt / 2e4, 1.0), 1.0 / 6);
    for (const Fuel &fuel : fuels)
        if (cal >= slower * nukeLine(logKt, fuel.cal, l))
            return fuel.text;
    return "Too weak to set dry leaves alight";
}

// ---------------------------------------------------------------- prompt radiation

// Dose in rad for each kiloton, against slant range in yards, in air of 0.9 times sea-level density. Read off [GD]
// Figs. 8.123a, 8.123b, 8.127a, 8.127b (400 to 4000 yards) and 8.130a (800 to 6000 yards), every 200 yards.
constexpr double kNeutronLow[] = {7490,  1480,  337,    84.4,   23.3,    6.63,    2.09,     0.707,   0.252,    0.0904,
                                  0.0333, 0.0124, 0.00471, 0.00182, 0.000712, 0.00028, 0.000111, 4.56e-5, 1.9e-5};
constexpr double kNeutronHigh[] = {26400, 5270,   1220,   325,    92.6,   28.2,    9.15,    3.03,     1.07,    0.401,
                                   0.155, 0.0596, 0.0232, 0.00907, 0.00358, 0.00144, 0.000577, 0.000236, 9.81e-5};
constexpr double kNeutronFusion[] = {15400, 3470,   879,   254,    81.7,    27.2,    9.58,     3.41,     1.25,   0.442,
                                     0.175, 0.0683, 0.027, 0.0108, 0.00439, 0.00177, 0.000716, 0.000286, 0.00012};
constexpr double kGammaLow[] = {1520,   325,    91,     31,      11.5,    4.35,    1.69,    0.728,   0.332,   0.153,
                                0.0722, 0.0343, 0.0165, 0.00801, 0.00394, 0.00198, 0.00101, 0.00051, 0.000258};
constexpr double kGammaHigh[] = {8030,  1660,  473,   162,    61.4,   25.4,  11,      4.98,    2.28,   1.08,
                                 0.555, 0.277, 0.136, 0.0672, 0.0336, 0.017, 0.00866, 0.00456, 0.00245};
constexpr double kGammaFusion[] = {5260,  1310,  401,   136,    50.5,   20.1,   8.55,    3.87,    1.81,  0.868,
                                   0.419, 0.205, 0.101, 0.0505, 0.0254, 0.0129, 0.00665, 0.00345, 0.0018};
constexpr double kFissionProducts[] = {193,     29.3,    5.09,     0.949,   0.182,   0.0355,  0.00717, 0.0015, 0.000331,
                                       7.66e-5, 1.77e-5, 3.92e-6, 8.99e-7, 2e-7}; // every 400 yards

// Read a curve between its points as a straight line in log(dose x range^2), and carry that on past the ends.
template <std::size_t N> double nukeCurve(const double (&rad)[N], double first, double step, double yards)
{
    const double at = (yards - first) / step;
    const int i = std::clamp(static_cast<int>(std::floor(at)), 0, static_cast<int>(N) - 2);
    const double r0 = first + step * i, r1 = r0 + step, part = at - i;
    const double l0 = std::log(rad[i] * r0 * r0), l1 = std::log(rad[i + 1] * r1 * r1);
    return std::exp(l0 + part * (l1 - l0)) / (yards * yards);
}

// How much the blast, by clearing the air away, strengthens the gamma rays of the fission products: the "effective
// yield" in kt against range. [GD] Fig. 8.130b for air bursts and Fig. 8.132 for bursts on the ground. Where a curve
// starts further out, the first value plotted is repeated; doses there are hundreds of times fatal.
constexpr double kEffectiveKt[] = {1, 3, 7, 14, 30, 70, 140, 300, 700, 1400, 3000, 7000, 14000, 19000};
constexpr double kEffectiveYards[] = {500, 1000, 2000, 3000, 4000, 5000, 6000};
constexpr double kEffectiveAir[14][7] = {{1, 1, 1, 1, 1, 1, 1},
                                         {3.5, 3.5, 3.5, 3.5, 3.5, 3.5, 3.5},
                                         {8.4, 10.5, 10.5, 10.5, 10.5, 10.5, 10.5},
                                         {17, 25.1, 27.5, 27.5, 27.5, 27.5, 27.5},
                                         {35.7, 65.6, 79.3, 79.3, 79.3, 79.3, 79.3},
                                         {76, 190, 260, 289, 289, 289, 289},
                                         {129, 434, 698, 807, 807, 807, 807},
                                         {1000, 1000, 2440, 3170, 3980, 3980, 3980},
                                         {2400, 2400, 1e4, 1.61e4, 2.19e4, 2.19e4, 2.19e4},
                                         {3.08e4, 3.08e4, 3.08e4, 6.38e4, 8.8e4, 1.12e5, 1.12e5},
                                         {9.46e4, 9.46e4, 9.46e4, 3.15e5, 7.42e5, 1.1e6, 1.4e6},
                                         {1.85e6, 1.85e6, 1.85e6, 1.85e6, 5e6, 9.51e6, 1.45e7},
                                         {7.81e6, 7.81e6, 7.81e6, 7.81e6, 3.5e7, 8.71e7, 1.65e8},
                                         {1.46e7, 1.46e7, 1.46e7, 1.46e7, 7.96e7, 2.4e8, 5.5e8}};
constexpr double kEffectiveGround[14][7] = {{1, 1, 1, 1, 1, 1, 1},
                                            {3.6, 3.6, 3.6, 3.6, 3.6, 3.6, 3.6},
                                            {9.2, 11, 11, 11, 11, 11, 11},
                                            {20, 27.8, 27.8, 27.8, 27.8, 27.8, 27.8},
                                            {48, 81, 81, 81, 81, 81, 81},
                                            {118, 254, 292, 292, 292, 292, 292},
                                            {243, 646, 950, 950, 950, 950, 950},
                                            {533, 1770, 4000, 4000, 4000, 4000, 4000},
                                            {1240, 5000, 1.8e4, 2.41e4, 2.74e4, 2.74e4, 2.74e4},
                                            {2420, 1.14e4, 6.3e4, 1.14e5, 1.5e5, 1.5e5, 1.5e5},
                                            {5000, 2.58e4, 2.54e5, 6.76e5, 1.17e6, 1.45e6, 1.45e6},
                                            {1.09e4, 6.04e4, 1e6, 5e6, 1.29e7, 2.23e7, 3.1e7},
                                            {2e4, 1.17e5, 2.45e6, 2.51e7, 9.44e7, 2.23e8, 3.76e8},
                                            {2.78e4, 1.57e5, 3.49e6, 5e7, 2.28e8, 6.24e8, 1e9}};

double nukeEffectiveYield(const double (&table)[14][7], double kt, double yards)
{
    if (kt <= 1)
        return kt;
    int i = 1;
    while (i < 13 && kt > kEffectiveKt[i])
        ++i;
    const double at = std::clamp(yards, kEffectiveYards[0], kEffectiveYards[6]);
    const double part = std::log(kt / kEffectiveKt[i - 1]) / std::log(kEffectiveKt[i] / kEffectiveKt[i - 1]);
    return std::pow(nukeLogLine(kEffectiveYards, table[i - 1], at), 1 - part) * std::pow(nukeLogLine(kEffectiveYards, table[i], at), part);
}

// ---------------------------------------------------------------- crater and cloud

// Mean density of the air between the ground and a height, over that at the ground. Standard atmosphere.
double nukeMeanDensity(double heightM)
{
    const double lost = 2.25577e-5 * heightM;
    return lost < 1e-9 ? 1 : (1 - std::pow(1 - lost, 5.2559)) / (5.2559 * lost);
}

// Crater of a 1 kt burst this many feet above the ground, in feet. [GD] Figs. 6.72a and b up to 20 ft, then down to
// nothing at 57 ft, since Sec. 2.21 gives 450 ft as the limit for 1 Mt.
constexpr double kCraterFt[] = {0, 1, 2, 3, 5, 7, 10, 15, 20, 57};
constexpr double kCraterRadius[3][10] = {{49, 42.4, 37.4, 33.6, 25.9, 19.3, 11.9, 0.5, 0, 0},
                                         {61, 53, 47, 43, 36, 31.1, 23.9, 14.6, 7.8, 0},
                                         {82, 69.6, 61.4, 57, 50, 44.1, 36.8, 26.5, 18, 0}};
constexpr double kCraterDepth[3][10] = {{22, 20.4, 18.5, 16.5, 13, 9.6, 5.6, 0, 0, 0},
                                        {28, 26, 24.4, 22.8, 20, 17.2, 13.5, 7.5, 2.3, 0},
                                        {31, 28.9, 27.5, 25.8, 23, 20.5, 17.1, 12.2, 8, 0}};

Range nukeCrater(const double (&table)[3][10], double kt, double heightM)
{
    const double scale = std::pow(kt, 0.3), ft = heightM / kNukeFootM / scale;
    if (ft >= 57)
        return {};
    const auto size = [&](int ground) { return nukeLine(kCraterFt, table[ground], ft) * scale * kNukeFootM; };
    return {size(0), size(1), size(2)};
}

// Stable cloud. Up to 100 kt its top and bottom are fits to US tests, in metres above the burst: Norment (1977), DNA
// 4320F, Eqs. 13 and 14, https://archive.org/details/DTIC_ADA047372. Of the 53 tests only three are above 200 kt, and
// they lie below the fit. So from 1 Mt it is [GD] Fig. 9.96, in thousands of feet above the ground, which the large US
// tests agree with. The way from one to the other is ours. The radius is [GD] Fig. 2.16.
double nukeCloudTop(double kt) { return 3914 * std::pow(kt, 0.270); }
double nukeCloudBase(double kt) { return 1971 * std::pow(kt, 0.307); }
constexpr double kCloudKt[] = {1, 1.5, 3, 5, 14, 30, 50, 140, 300, 500, 1400, 3000, 5000, 14000, 20000, 30000};
constexpr double kCloudTop[] = {9.3, 10.5, 13.0, 15.1, 21.2, 27.3, 32.1, 43.1, 51.6, 57.4, 68.9, 77.8, 84.6, 103.7, 112.9, 125};
constexpr double kCloudBase[] = {5.2, 5.9, 7.5, 8.8, 11.8, 14.3, 16.2, 20.9, 25.4, 29.0, 38.2, 46.8, 53.2, 69.5, 76.8, 87};
constexpr double kCloudWideKt[] = {1, 1.5, 14, 70, 140, 300, 700, 1400, 3000, 7000, 14000, 22000, 30000};
constexpr double kCloudWide[] = {1.1, 1.3, 4.0, 7.8, 10.8, 15.6, 23.9, 34.2, 51.6, 88.6, 146.1, 215, 300};

#include "GiantCloud.inc"

// How high the cloud of a giant bomb gets, and its radius after ten minutes. Below 100 Mt as at 100 Mt.
std::array<double, 3> nukeGiantCloud(double kt, double heightM)
{
    constexpr std::size_t yields = std::size(kGiantCloudMt), heights = std::size(kGiantCloudBurstKm);
    std::size_t w = 0, z = 0;
    while (w + 2 < yields && kt / 1000 > kGiantCloudMt[w + 1])
        ++w;
    while (z + 2 < heights && heightM / 1000 > kGiantCloudBurstKm[z + 1])
        ++z;
    const double dw = nukeUnit(std::log(kt / 1000 / kGiantCloudMt[w]) / std::log(kGiantCloudMt[w + 1] / kGiantCloudMt[w]));
    const double dz = nukeUnit((heightM / 1000 - kGiantCloudBurstKm[z]) / (kGiantCloudBurstKm[z + 1] - kGiantCloudBurstKm[z]));
    const auto read = [&](std::size_t which) {
        const auto at = [&](std::size_t i) { return std::lerp(std::log(kGiantCloud[i][z][which]), std::log(kGiantCloud[i][z + 1][which]), dz); };
        return 1000 * std::exp(std::lerp(at(w), at(w + 1), dw));
    };
    return {read(0), read(1), read(2)};
}

// Share of the climb done after a time. [GD] Table 2.12 for 1 Mt, over its final height. Used for every yield: how
// long a buoyant cloud climbs is set by the layering of the air, not by its size.
double nukeClimb(double seconds)
{
    constexpr double t[] = {0, 18, 42, 66, 150, 228, kNukeCloudStableS}, share[] = {0, 0.162, 0.324, 0.486, 0.810, 0.972, 1};
    return seconds >= kNukeCloudStableS ? 1 : nukeLine(t, share, std::max(0.0, seconds));
}

double nukeNormal(double x) { return 0.5 * std::erfc(-x / std::sqrt(2.0)); }
} // namespace

std::string validate(const NuclearScenario &scenario)
{
    // Written as "not inside" so that NaN is rejected too.
    const auto outside = [](double v, double low, double high) { return !(v >= low && v <= high); };
    if (outside(scenario.yieldKt, 0.01, kNuclearMostKt)) return "Explosive power must be between 0.01 kt and 10,000 Mt.";
    if (outside(scenario.burstHeightM, 0, kNuclearGiantBurstM)) return "Height of the explosion must be between 0 m and 45 km.";
    if (scenario.burstHeightM > highestBurstM(scenario.yieldKt)) return "Only bombs of more than 100 Mt can explode higher than 12 km here.";
    if (scenario.fissionShare && outside(*scenario.fissionShare, 0, 1)) return "Fission share must be between 0 and 1.";
    if (outside(scenario.visibilityM, 1000, 100000)) return "Visibility must be between 1 and 100 km.";
    if (outside(scenario.windMps, 0, 50)) return "Wind speed must be between 0 and 180 km/h (50 m/s).";
    if (outside(scenario.windToDeg, 0, 360)) return "Wind direction must be between 0 and 360 degrees.";
    if (outside(scenario.windShearMpsPerKm, 0, 5)) return "Wind shear must be between 0 and 5 m/s per km.";
    return {};
}

double typicalFissionShare(double yieldKt)
{
    return 1 - 0.5 * nukeUnit(std::log(yieldKt / 20) / std::log(5.0)); // 1 up to 20 kt, 0.5 from 100 kt
}

// The height at which something reaches furthest, for a giant: tried from one kilometre to the next, and then between the best ones.
template <class Reach> double nukeBestHeight(double yieldKt, Reach reach)
{
    NuclearScenario one;
    one.yieldKt = yieldKt;
    double best = 0, most = -1;
    const auto tryAll = [&](double from, double to, double step) {
        for (double h = std::max(from, 0.0); h <= std::min(to, highestBurstM(yieldKt)) + 1; h += step)
        {
            one.burstHeightM = std::min(h, highestBurstM(yieldKt));
            if (const double far = reach(Nuclear(one)); far > most)
                most = far, best = one.burstHeightM;
        }
    };
    tryAll(0, 1e9, 1000);
    tryAll(best - 900, best + 900, 100);
    return best;
}

double furthestBurnsBurstHeight(double yieldKt)
{
    return nukeBestHeight(yieldKt, [](const Nuclear &bomb) { return bomb.radiusOfBurn(NuclearBurn::Third); });
}

double furthestReachBurstHeight(double yieldKt, double overpressurePa)
{
    if (yieldKt > kNukeEvenAirKt)
        return nukeBestHeight(yieldKt, [&](const Nuclear &bomb) { return bomb.radiusOfOverpressure(overpressurePa); });
    // Blast heights and distances both grow as the cube root of the yield, so this is solved once at 1 kt.
    const auto reach = [&](double heightM) {
        NuclearScenario one;
        one.yieldKt = 1;
        one.burstHeightM = heightM;
        return Nuclear(one).radiusOfOverpressure(overpressurePa);
    };
    constexpr double kGolden = 0.6180339887498949;
    double low = 0, high = reach(0) + 1; // the best height is always well below the reach of a ground burst
    double a = high - kGolden * (high - low), b = low + kGolden * (high - low), atA = reach(a), atB = reach(b);
    while (high - low > 0.002 * high)
    {
        if (atA > atB)
        {
            high = b, b = a, atB = atA;
            atA = reach(a = high - kGolden * (high - low));
        }
        else
        {
            low = a, a = b, atA = atB;
            atB = reach(b = low + kGolden * (high - low));
        }
    }
    return std::min(0.5 * (low + high) * std::cbrt(yieldKt), kNuclearMaxBurstM);
}

double Nuclear::groundHeight(double distanceM, double seconds) const
{
    if (m.craterRadiusM.best <= 0 || seconds <= 0)
        return 0;
    // It opens as the craters of impacts do, see Simulation.cpp.
    const double open = std::pow(std::min(1.0, seconds / m.craterSeconds), 0.36);
    const double x = distanceM / (open * m.craterRadiusM.best);
    const double shape = x < 1.1 ? x * x - 1 : 0.21 * std::pow(1.1 / x, 4);
    return open * m.craterDepthM.best * shape;
}

const std::vector<NuclearPreset> &nuclearPresets()
{
    // Sources of every number are in Docs/NUCLEAR.md.
    static const std::vector<NuclearPreset> list = [] {
        const auto event = [](double kt, double heightM, std::optional<double> fission, double windMps = 6.7) {
            NuclearScenario scenario;
            scenario.yieldKt = kt;
            scenario.burstHeightM = heightM;
            scenario.fissionShare = fission;
            scenario.windMps = windMps;
            return scenario;
        };
        const auto typical = [&](double kt) { return event(kt, std::round(furthestReachBurstHeight(kt)), std::nullopt); };
        return std::vector<NuclearPreset>{
            {"hiroshima", "Hiroshima 1945", event(16, 600, 1.0), 34.3946, 132.4548},
            {"nagasaki", "Nagasaki 1945", event(21, 503, 1.0), 32.7738, 129.8633},
            {"castle_bravo", "Castle Bravo 1954", event(15000, 2.1, 0.67, 10), 11.6972, 165.2719},
            {"tsar_bomba", "Tsar Bomba 1961", event(50000, 4000, 0.03), 73.85, 54.50},
            // Never built, and nobody said where or how high. Over the American test site in Nevada they are our choice, one on the ground and one where its
            // heat goes furthest.
            {"gnomon", "Gnomon, 1,000 Mt", event(1e6, 0, std::nullopt), 37.1, -116.05},
            {"sundial", "Sundial, 10,000 Mt", event(1e7, kNuclearGiantBurstM, std::nullopt), 37.1, -116.05},
            {"ru100", "Russia: Yars or Bulava, 100 kt", typical(100), std::nullopt, std::nullopt},
            {"ru800", "Russia: Topol-M, 800 kt", typical(800), std::nullopt, std::nullopt},
            {"us8", "US: Trident, 8 kt", typical(8), std::nullopt, std::nullopt},
            {"us90", "US: Trident, 90 kt", typical(90), std::nullopt, std::nullopt},
            {"us300", "US: Minuteman, 300 kt", typical(300), std::nullopt, std::nullopt},
            {"us455", "US: Trident, 455 kt", typical(455), std::nullopt, std::nullopt},
            {"uk100", "UK: Trident, 100 kt", typical(100), std::nullopt, std::nullopt},
            {"fr100", "France: M51, 100 kt", typical(100), std::nullopt, std::nullopt},
            {"cn425", "China: DF-41, 425 kt", typical(425), std::nullopt, std::nullopt},
            {"cn4500", "China: DF-5, 4.5 Mt", typical(4500), std::nullopt, std::nullopt},
            {"kp250", "North Korea: 2017 test, 250 kt", typical(250), std::nullopt, std::nullopt},
        };
    }();
    return list;
}

const char *radiationEffect(double doseGy) // [GD] Table 12.108, with the two lowest levels from Secs. 8.31 and 12.219
{
    if (doseGy >= 50) return "Fatal within two days";
    if (doseGy >= 10) return "Fatal within two weeks";
    if (doseGy >= 6) return "Severe radiation sickness, and nine in ten or more die within weeks";
    if (doseGy >= 2) return "Radiation sickness. Up to nine in ten die within 2 to 12 weeks";
    if (doseGy >= 1) return "Some nausea and vomiting, with recovery expected";
    if (doseGy >= 0.25) return "No illness, only changes in the blood";
    if (doseGy >= 0.0009) return "No noticeable effect, with a slightly higher risk of cancer later";
    return "Less than a year of natural background radiation";
}

const char *toString(NuclearBurn burn)
{
    switch (burn)
    {
    case NuclearBurn::First: return "First-degree burns";
    case NuclearBurn::Second: return "Second-degree burns";
    case NuclearBurn::Third: return "Third-degree burns";
    default: return "No burns";
    }
}

double FalloutPoint::rateGyH(double seconds) const
{
    return seconds < arrivalSeconds ? 0 : rateAtOneHourGyH * std::pow(seconds / 3600, -1.2); // [GD] Sec. 9.146
}

double FalloutPoint::doseGy(double fromSeconds, double toSeconds, double protectionFactor) const
{
    const double from = std::max(fromSeconds, arrivalSeconds) / 3600, to = toSeconds / 3600;
    if (!(to > from))
        return 0;
    return 5 * rateAtOneHourGyH * (std::pow(from, -0.2) - std::pow(to, -0.2)) / std::max(1.0, protectionFactor);
}

double blastLengthM(double yieldKt, double groundDistanceM)
{
    const double larger = std::cbrt(std::max(yieldKt, 1e-9)); // than a kiloton: distances and times grow by this much
    const double x = std::max(groundDistanceM / (1000 * kNukeFootM * larger), 0.1);
    return nukeDurationMs(x, 0, nukeArrivalMs(x, 0)) / 1000 * larger * 340.3;
}

Nuclear::Nuclear(const NuclearScenario &scenario) : s(scenario)
{
    const double kt = s.yieldKt, heightFt = s.burstHeightM / kNukeFootM, kt04 = std::pow(kt, 0.4), root = std::cbrt(kt);
    m.energyJ = kt * kJoulesPerKt;
    giant = nukeUnit(std::log10(kt / kNukeEvenAirKt)), giant *= giant * (3 - 2 * giant);
    const double airLeft = nukeAirLeft(s.burstHeightM);
    m.fissionShare = s.fissionShare.value_or(typicalFissionShare(kt));

    // Blast. Eq. 62 ends at 1 psi. Further out the pressure follows a burst on the ground, and what is left of the
    // gain or loss from the burst height at 1 psi fades as 1 / distance. This join is ours.
    blastUnitM = 1000 * kNukeFootM * root;
    y = scaled(s.burstHeightM);
    if (const double top = nukeOnePsiHeight(); y < top)
    {
        double low = 0, high = 9; // 1 psi reaches 7.5 at most
        for (int i = 0; i < 40; ++i)
        {
            const double middle = 0.5 * (low + high);
            (nukePeakPsi(nukeAside(middle, y), y) > 1 ? low : high) = middle;
        }
        faint.x = low;
        faint.r = std::hypot(low, y);
        faint.over = 1 / nukeGroundPsi(faint.r);
        faint.dynamic = nukeDynamicPsi(nukeAside(low, y), y) / nukeShockPsi(1);
    }
    else
    {
        faint.x = -1;
        faint.r = y;
        faint.over = 1 / nukeGroundPsi(top);
        faint.dynamic = 0; // no sideways wind straight below
    }

    // From "on the ground" (within 5 W^0.3 ft, [GD] Sec. 2.127) to "in free air" (above 180 W^0.4 ft, Eq. 2.128.1).
    // Sources give the two ends for the fireball; the straight line between them is ours.
    const double groundFt = 5 * std::pow(kt, 0.3), airFt = 180 * kt04;
    contact = 1 - nukeUnit((heightFt - groundFt) / (airFt - groundFt));
    m.falloutBelowM = airFt * kNukeFootM;
    m.makesFallout = s.burstHeightM < m.falloutBelowM;
    m.spreadsFallout = m.makesFallout && kt > kNuclearGiantKt;
    m.nearFalloutLimit = m.makesFallout && s.burstHeightM > 0.7 * m.falloutBelowM; // [GD] Sec. 2.128: good to 30%

    // Fireball at its largest. In air 763 ft at 20 kt ([GD] Fig. 2.121) and 2850 ft at 1 Mt (Sec. 2.05), with a straight
    // line through both on logarithmic scales. Below 20 kt sizes go as W^0.4 (Sec. 2.127). A burst on the ground counts
    // as twice the yield, also Sec. 2.127. That section's rough guide, twice the size at breakaway, is a third too large
    // for Castle Bravo.
    const double ballKt = kt * (1 + contact), ballPower = ballKt < 20 ? 0.4 : std::log(2850.0 / 763) / std::log(50.0);
    m.fireballRadiusM = 763 * std::pow(ballKt / 20, ballPower) * kNukeFootM;
    m.fireballTouchesGround = m.fireballRadiusM >= s.burstHeightM;
    // In thin air it gets larger. The test Teak, of 3.8 Mt at 77 km, had one of 18 miles ([GD] Sec. 2.56), ten and a half times what the line
    // above gives, in air 40,000 times as thin: that is the power -0.22. It grows upwards then. That it leaves a fifth of its height free
    // below it is ours.
    if (giant > 0 && !m.fireballTouchesGround)
        m.fireballRadiusM = std::max(m.fireballRadiusM, std::min(m.fireballRadiusM * std::pow(airLeft, -0.22 * giant), 0.8 * s.burstHeightM));
    // Time of the peak: [B87] Eqs. 76 and 91, and above 15,000 ft [GD] Sec. 7.85, eased in over 12,000 to 18,000 ft.
    const double thin = nukeUnit((heightFt - 12000) / 6000);
    const double air = (1 - thin) * nukeBrightestAir(kt) + thin * 0.038 * std::pow(kt, 0.44) * std::pow(airLeft, 0.36);
    burnKt = giant > 0 ? kt * std::pow(air / nukeBrightestAir(kt), giant / 0.44) : kt;
    m.brightestSeconds = air + contact * (0.0419 * std::pow(kt, 0.464) - nukeBrightestAir(kt));
    m.heatSeconds = 10 * m.brightestSeconds;
    m.fadedSeconds = nukeFadedSeconds(m.brightestSeconds);
    // [GD] Table 7.101 runs from 0.18 on the ground to the air burst's value. All of it lies within 0.03 of this line.
    const double low = nukeUnit((heightFt / root - 10) / 190);
    m.heatEnergyJ = m.energyJ * (0.18 + low * (nukeAirPartition(kt, heightFt / 1000) - 0.18));

    // Haze lies low: an exponential layer 6,200 ft deep brings [GD] Fig. 7.98 for all burst heights onto one curve.
    const double layers = heightFt / 6200;
    pathShare = (layers < 1e-6 ? 1 : (1 - std::exp(-layers)) / layers) * 19312 / s.visibilityM;
    doseDensity = std::min(1.0, nukeMeanDensity(s.burstHeightM) / 0.9);

    m.craterRadiusM = nukeCrater(kCraterRadius, kt, s.burstHeightM);
    m.craterDepthM = nukeCrater(kCraterDepth, kt, s.burstHeightM);
    // Above 3.2 km the walls of a crater slide in and its floor comes up, which makes it wider and shallower: Collins et al. (2005), Eqs. 27 and 28.
    // Their 2.56 km is where that begins for the crater before it does so. The two are joined here without a step.
    const auto slump = [](double &radiusM, double &depthM) {
        if (const double wideKm = 2 * radiusM / 1000; wideKm > 2.56)
            radiusM *= std::pow(wideKm / 2.56, 0.13), depthM = std::min(depthM, 400 * std::pow(2 * radiusM / 1000, 0.3));
    };
    slump(m.craterRadiusM.low, m.craterDepthM.low), slump(m.craterRadiusM.best, m.craterDepthM.best), slump(m.craterRadiusM.high, m.craterDepthM.high);
    m.craterSeconds = std::sqrt(2 * m.craterDepthM.best / kGravity);

    const double kft = 1000 * kNukeFootM, large = nukeUnit(std::log10(kt / 100));
    const auto cloud = [&](double small, const double (&chart)[std::size(kCloudKt)]) {
        return std::pow(small, 1 - large) * std::pow(nukeLogLine(kCloudKt, chart, kt) * kft, large) + (1 - large) * s.burstHeightM;
    };
    const double top = cloud(nukeCloudTop(kt), kCloudTop);
    m.cloudTopM = std::max(top, s.burstHeightM + 2 * m.fireballRadiusM);
    m.cloudBaseM = m.cloudTopM - (top - cloud(nukeCloudBase(kt), kCloudBase));
    m.cloudRadiusM = m.cloudHighestRadiusM = nukeLogLine(kCloudWideKt, kCloudWide, kt) * kft;
    m.cloudStableSeconds = kNukeCloudStableS;
    // The chart ends at 30 Mt. The clouds of larger bombs run into thinner and thinner air, and out of it from about 300 Mt on. Their size is that of the
    // simulation in Cloud.h, worked out in advance by Tools/giant_cloud.cpp. How one takes over from the other between 30 and 100 Mt is our choice.
    if (kt > 30000)
    {
        const auto [topM, thenM, wideM] = nukeGiantCloud(kt, s.burstHeightM);
        const double base = m.cloudBaseM / m.cloudTopM, take = nukeUnit(std::log(kt / 30000) / std::log(100.0 / 30));
        m.cloudTopM *= std::pow(std::max(topM / m.cloudTopM, 1e-3), take), m.cloudBaseM = base * m.cloudTopM;
        m.cloudRadiusM = std::pow(kCloudWide[std::size(kCloudWide) - 1] * kft, 1 - take) * std::pow(wideM, take);
        m.cloudHighestRadiusM = std::min(std::lerp(m.cloudRadiusM, thenM, take), m.cloudRadiusM);
        m.cloudLeaves = m.cloudTopM > 100e3, m.cloudThin = s.burstHeightM > 20e3;
    }

    if (m.makesFallout && kt >= 1 && kt <= kNuclearGiantKt)
    {
        // WSEG-10. Miles, hours, megatons, thousands of feet. Numbers are the equations of [H80].
        const double mt = kt / 1000, logMt = std::log(mt), k = logMt + 2.42;
        w.windMph = s.windMps * 3600 / kNukeMileM;
        w.shear = s.windShearMpsPerKm * 3600 / kNukeMileM * kNukeFootM; // mph per 1000 ft
        w.cloudKft = 44 + 6.1 * logMt - 0.205 * std::abs(k) * k;        // (1)
        w.sigma0 = std::exp(0.7 + logMt / 3 - 3.25 / (4 + (logMt + 5.4) * (logMt + 5.4))); // (3)
        const double h = w.cloudKft;
        w.hours = 1.0573203 * (12 * (h / 60) - 2.5 * (h / 60) * (h / 60)) * (1 - 0.5 * std::exp(-(h / 25) * (h / 25))); // (8)
        w.l0 = w.windMph * w.hours; // (5)
        const double l2 = w.l0 * w.l0, o2 = w.sigma0 * w.sigma0;
        w.sigmaX2 = o2 * (l2 + 8 * o2) / (l2 + 2 * o2);                      // (6)
        w.l = std::sqrt(l2 + 2 * w.sigmaX2);                                 // (10)
        w.n = (l2 + w.sigmaX2) / (l2 + 0.5 * w.sigmaX2);                     // (15)
        w.alpha = 0.001 * h * w.windMph / w.sigma0;                          // in (21) and (24)
        w.scale = mt * 2e6 * m.fissionShare / (w.l * std::tgamma(1 + 1 / w.n)); // (22) with the front of (18)
    }

    if (giant > 0)
        prepareGiant();

    if (kt < 1) m.notes.push_back("Below 1 kt, the width of the cloud is an estimate, burn levels use the figures for 1 kt, and fallout is not simulated.");
    if (kt > 10000) m.notes.push_back("Above 10 Mt, burn levels are estimated beyond the test data.");
    if (kt > kNukeDoseMaxKt) m.notes.push_back("Above 20 Mt, there are no published figures for radiation in the first minute, so it is left out. Blast and heat reach much further.");
    if (kt > kNuclearGiantKt) m.notes.push_back("No bomb of more than 50 Mt has ever been tested. Above 100 Mt, blast and cloud come from simulations made for this app, and heat and crater from formulas for smaller bombs.");
    else if (kt > 30000) m.notes.push_back("The formula for the size of the mushroom cloud ends at 30 Mt. Above that it comes from our own simulation.");
    if (m.spreadsFallout) m.notes.push_back("Fallout is not shown above 100 Mt. Most of the dust would leave the lower air and come down all around the world, over months and years. Nobody can say how much of it would fall nearby.");
    if (m.makesFallout && kt >= 1 && heightFt > groundFt)
        m.notes.push_back("Fallout shown is for a ground burst. At this height there would be less, and almost none if the fireball stays clear of the ground.");
}

// The profiles of a giant, from far away to near. Where the simulation has a stretch in which the push is weaker than farther out, the table has
// the average, so that what fades with distance only fades. The same is done here, for what lies between two of its rows.
void Nuclear::prepareGiant()
{
    farPsi.resize(kNukeFar), farLonger.resize(kNukeFar), farJm2.resize(kNukeFar);
    double least = 0;
    for (std::size_t i = kNukeFar; i-- > 0;)
    {
        const double d = nukeFarM(static_cast<int>(i));
        const NukeThin air = nukeThinAir(s.yieldKt, s.burstHeightM, d);
        // The table ends at 2000 km. The pressure waves of the largest explosions fade as the distance to the power 0.684 out there: Diaz & Rigby
        // (2022), Shock Waves 32, 553, from the records of the Tsar Bomba. The fits have it fade as the distance itself.
        const double beyond = std::pow(std::max(d / kGiantLastM, 1.0), 1 - 0.684);
        farPsi[i] = least = std::max(least, evenPsi(scaled(d)) * std::pow(air.push * beyond, giant));
        farLonger[i] = std::pow(air.longer, giant);
        const double plain = exposure(d), hazy = exposureInHaze(d);
        farJm2[i] = plain > 0 && hazy > 0 ? std::pow(plain, 1 - giant) * std::pow(hazy, giant) : giant * hazy;
    }
}

double Nuclear::overpressurePsi(double x) const { return farPsi.empty() ? evenPsi(x) : std::max(nukeFar(farPsi, x * blastUnitM), x * blastUnitM < kNukeFarFirstM ? evenPsi(x) : 0); }

double Nuclear::evenPsi(double x) const
{
    if (x <= faint.x)
        return nukePeakPsi(nukeAside(x, y), y);
    const double r = std::max(std::hypot(x, y), kNukeLeastR);
    return nukeGroundPsi(r) * (1 + (faint.over - 1) * faint.r / r);
}

double Nuclear::dynamicPsi(double x, double overPsi) const
{
    if (!farPsi.empty()) // a front that is stronger has stronger wind behind it
    {
        const double even = evenPsi(x);
        return evenDynamicPsi(x, even) * nukeShockPsi(overPsi) / nukeShockPsi(even);
    }
    return evenDynamicPsi(x, overPsi);
}

double Nuclear::evenDynamicPsi(double x, double overPsi) const
{
    if (x <= faint.x)
        return std::max(0.0, nukeDynamicPsi(nukeAside(x, y), y));
    const double r = std::max(std::hypot(x, y), kNukeLeastR);
    return nukeShockPsi(overPsi) * (1 + (faint.dynamic - 1) * faint.r / r);
}

// Share of the fireball's disc above the horizon, seen from the ground at this angle around the Earth. The idea of
// Eqs. 36 and 37 of Collins et al. (2005), extended to a fireball above the ground.
double Nuclear::visibleShare(double angle) const
{
    if (angle >= kNukePi / 2)
        return 0;
    const auto above = [&](double heightM) {
        const double d = std::clamp((heightM - s.burstHeightM) / m.fireballRadiusM, -1.0, 1.0);
        return (std::acos(d) - d * std::sqrt(1 - d * d)) / kNukePi;
    };
    return above(kEarthRadiusM * (1 / std::cos(angle) - 1)) / above(0);
}

double Nuclear::slantRange(double groundDistanceM) const
{
    const double half = std::sin(0.5 * groundDistanceM / kEarthRadiusM), h = s.burstHeightM;
    return std::sqrt(h * h + 4 * kEarthRadiusM * (kEarthRadiusM + h) * half * half);
}

// The same for a giant, whose fireball is so tall that its top is seen above the haze and over the horizon while its foot is not. So the light
// comes from level strips of its disc, each with a path of its own, and the ground is round.
double Nuclear::exposureInHaze(double groundDistanceM) const
{
    constexpr int strips = 48;
    double seen = 0, all = 0;
    const double foot = std::max(-1.0, -s.burstHeightM / m.fireballRadiusM); // of what is above the ground
    for (int i = 0; i < strips; ++i)
    {
        const double at = foot + (1 - foot) * (i + 0.5) / strips, high = s.burstHeightM + at * m.fireballRadiusM, wide = std::sqrt(1 - at * at);
        all += wide;
        if (const double path = nukeHazeM(groundDistanceM, high); path >= 0)
            seen += wide * nukeTransmittance(path * 19312 / s.visibilityM / (1000 * kNukeFootM));
    }
    const double slant = std::max(slantRange(groundDistanceM), m.fireballRadiusM);
    return m.heatEnergyJ * seen / all / (4 * kNukePi * slant * slant);
}

double Nuclear::exposure(double groundDistanceM) const // [GD] Eq. 7.96.1
{
    if (farJm2.size() == kNukeFar && farJm2.front() > 0) // once all of it is there
        return nukeFar(farJm2, groundDistanceM);
    const double slant = std::max(slantRange(groundDistanceM), m.fireballRadiusM);
    const double through = nukeTransmittance(slant * pathShare / (1000 * kNukeFootM));
    return m.heatEnergyJ * through * visibleShare(groundDistanceM / kEarthRadiusM) / (4 * kNukePi * slant * slant);
}

// The spread is the source's reliability factor: 0.5 to 2 for fission, 0.25 to 1.5 at half fission or less. In between
// we blend the two sets of curves.
Range Nuclear::neutrons(double slantM) const
{
    const double yards = std::max(slantM / kNukeYardM * doseDensity, 100.0), fusion = nukeUnit(2 * (1 - m.fissionShare));
    const double fission = std::sqrt(nukeCurve(kNeutronLow, 400, 200, yards) * nukeCurve(kNeutronHigh, 400, 200, yards));
    const double each = std::pow(fission, 1 - fusion) * std::pow(nukeCurve(kNeutronFusion, 400, 200, yards), fusion);
    const double raised = 0.5 + 0.5 * nukeUnit(s.burstHeightM / kNukeFootM / 300); // [GD] Sec. 8.124
    const double gray = 0.01 * s.yieldKt * raised * each * doseDensity * doseDensity;
    return {gray * (0.5 - 0.25 * fusion), gray, gray * (2 - 0.5 * fusion)};
}

Range Nuclear::gammas(double slantM) const
{
    const double yards = std::max(slantM / kNukeYardM, 100.0), dense = std::max(yards * doseDensity, 100.0), fusion = nukeUnit(2 * (1 - m.fissionShare));
    const double fission = std::sqrt(nukeCurve(kGammaLow, 400, 200, dense) * nukeCurve(kGammaHigh, 400, 200, dense));
    const double each = std::pow(fission, 1 - fusion) * std::pow(nukeCurve(kGammaFusion, 400, 200, dense), fusion);
    const double lifted = nukeUnit(s.burstHeightM / kNukeFootM / 300);
    const double effective = std::pow(nukeEffectiveYield(kEffectiveAir, s.yieldKt, yards), lifted) * std::pow(nukeEffectiveYield(kEffectiveGround, s.yieldKt, yards), 1 - lifted);
    const double products = m.fissionShare * effective * nukeCurve(kFissionProducts, 800, 400, dense);
    const double gray = 0.01 * (s.yieldKt * (0.5 + 0.5 * lifted) * each + products) * doseDensity * doseDensity;
    return {gray * (0.5 - 0.25 * fusion), gray, gray * (2 - 0.5 * fusion)};
}

NuclearEffects Nuclear::effectsAt(double groundDistanceM) const
{
    NuclearEffects e;
    e.groundDistanceM = groundDistanceM;
    e.slantRangeM = slantRange(groundDistanceM);
    e.insideFireball = e.slantRangeM <= m.fireballRadiusM;

    const double x = scaled(groundDistanceM), p = overpressurePsi(x);
    if (p >= kNukeLeastPsi)
    {
        NuclearBlast b;
        const double at = nukeAside(x, y), stretch = std::cbrt(s.yieldKt) / 1000;
        const double arrival = nukeArrivalMs(at, y), q = dynamicPsi(x, p);
        b.overpressurePa = p * kPascalPerPsi;
        b.dynamicPressurePa = q * kPascalPerPsi;
        // Air density behind the front, [GD] Sec. 3.55; the wind follows from the dynamic pressure.
        const double dense = kNukeAirDensity * (7 + 6 * p / kNukeAirPsi) / (7 + p / kNukeAirPsi);
        b.windMps = std::sqrt(2 * b.dynamicPressurePa / dense);
        b.arrivalSeconds = arrival * stretch;
        b.seconds = nukeDurationMs(at, y, arrival) * stretch * (farLonger.empty() ? 1 : nukeFar(farLonger, groundDistanceM));
        b.damage = blastDamage(b.overpressurePa);
        e.blast = b;
    }

    NuclearHeat &h = e.heat;
    h.exposureJm2 = exposure(groundDistanceM);
    h.seconds = m.heatSeconds;
    h.peakWm2 = h.exposureJm2 * 0.4 / (nukeFlash(10) * m.brightestSeconds); // Eq. 75 holding 80% by ten peak times
    h.visibleShare = visibleShare(groundDistanceM / kEarthRadiusM);
    h.fireballDeg = h.visibleShare > 0 ? 360 / kNukePi * std::asin(std::min(1.0, m.fireballRadiusM / std::max(e.slantRangeM, 1.0))) : 0;
    const double cal = h.exposureCalCm2();
    for (const NuclearBurn burn : {NuclearBurn::First, NuclearBurn::Second, NuclearBurn::Third})
        if (cal >= nukeBurnCal(burn, burnKt))
            h.burn = burn;
    h.ignition = nukeIgnition(cal, burnKt);

    if (s.yieldKt <= kNukeDoseMaxKt)
    {
        NuclearDose d;
        d.neutronGy = neutrons(e.slantRangeM);
        d.gammaGy = gammas(e.slantRangeM);
        d.totalGy = {d.neutronGy.low + d.gammaGy.low, d.neutronGy.best + d.gammaGy.best, d.neutronGy.high + d.gammaGy.high};
        d.effect = radiationEffect(d.totalGy.best);
        e.dose = d;
    }
    return e;
}

double Nuclear::radiusOfOverpressure(double pa) const
{
    const double psi = std::max(pa / kPascalPerPsi, kNukeLeastPsi);
    return nukeFurthest([&](double d) { return overpressurePsi(scaled(d)) >= psi; });
}

double Nuclear::radiusOfHeat(double jm2) const
{
    const double least = std::max(jm2, 1.0);
    return nukeFurthest([&](double d) { return exposure(d) >= least; });
}

double Nuclear::radiusOfBurn(NuclearBurn burn) const
{
    return radiusOfHeat(heatOfBurn(burn));
}

double Nuclear::heatOfBurn(NuclearBurn burn) const { return burn == NuclearBurn::None ? 0 : nukeBurnCal(burn, burnKt) * kJm2PerCalCm2; }

std::optional<double> Nuclear::radiusOfDose(double gray) const
{
    if (s.yieldKt > kNukeDoseMaxKt)
        return std::nullopt;
    const double least = std::max(gray, 1e-6);
    return nukeFurthest([&](double d) {
        const double slant = slantRange(d);
        return neutrons(slant).best + gammas(slant).best >= least;
    });
}

std::optional<FalloutPoint> Nuclear::falloutAt(double downwindM, double crosswindM) const
{
    if (!m.makesFallout || s.yieldKt < 1 || s.yieldKt > kNuclearGiantKt)
        return std::nullopt;
    const double x = downwindM / kNukeMileM, across = crosswindM / kNukeMileM; // miles
    const double sigmaX = std::sqrt(w.sigmaX2), ahead = x + 2 * sigmaX, o2 = w.sigma0 * w.sigma0;
    const double sheared = w.hours * 0.18 * w.cloudKft * w.shear; // (4)
    const double a = sigmaX * sheared / w.l, b = ahead * w.l0 * sheared / (w.l * w.l);
    const double sigmaY2 = o2 * std::min(4.0, 1 + 8 * std::abs(ahead) / w.l) + 2 * a * a + b * b; // (9), capped as in the listing
    const double landed = nukeNormal(w.l0 / w.l * x * (1 + w.alpha) / sigmaX);                     // (19) and (21)
    const double calm = w.windMph > 0 ? 1 - nukeNormal(2 * x / w.windMph) : 0;
    const double alpha2 = 1 / (1 + w.alpha * calm); // (24)
    const double along = w.scale * landed * std::exp(-std::pow(std::abs(x) / w.l, w.n)); // (18), (22)
    const double wide = std::exp(-0.5 * across * across / (alpha2 * alpha2 * sigmaY2)) / std::sqrt(2 * kNukePi * sigmaY2); // (23)
    // (26) as in the listing; the printed equation has the square in the wrong place.
    const double spread = w.l0 * w.l0 + 0.5 * w.sigmaX2, moved = w.l0 * ahead * w.hours / w.l;
    const double hours = std::sqrt(0.25 + (moved * moved + 2 * w.sigmaX2) / spread);
    return FalloutPoint{0.01 * along * wide, 3600 * hours}; // 100 roentgen taken as 1 Gy
}

std::optional<FalloutPoint> Nuclear::falloutToward(double distanceM, double bearingDeg) const
{
    const double turn = (bearingDeg - s.windToDeg) * kNukePi / 180;
    return falloutAt(distanceM * std::cos(turn), distanceM * std::sin(turn));
}

std::optional<double> Nuclear::falloutReach(double rateAtOneHourGyH) const
{
    if (!falloutAt(0, 0))
        return std::nullopt;
    // The rate rises for a few miles downwind and then falls. Start from its peak.
    const double least = std::max(rateAtOneHourGyH, 1e-9);
    double peakM = 0, peak = 0;
    for (double d = 0; d <= 4 * w.l * kNukeMileM; d += 0.02 * w.l * kNukeMileM)
        if (const double rate = falloutAt(d, 0)->rateAtOneHourGyH; rate > peak)
            peak = rate, peakM = d;
    if (peak < least)
        return 0.0;
    return peakM + nukeFurthest([&](double d) { return falloutAt(peakM + d, 0)->rateAtOneHourGyH >= least; });
}

double Nuclear::fireballRadius(double seconds) const
{
    // Sizes and times both grow as yield^0.4 ([GD] Sec. 2.127). A burst on the ground makes a larger one.
    const double scale = std::pow(s.yieldKt / 20, 0.4);
    const double feet = seconds <= 0 ? 0 : nukeLogLine(kNukeBallS, kNukeBallFt, std::min(seconds / scale, 0.85)) * scale;
    const double radius = std::min(feet * kNukeFootM * (1 + 35.0 / 110 * contact), m.fireballRadiusM);
    // No fireball outruns its own shock wave. Early on the two are one, and its size is that of a strong shock: Taylor (1950), Proc. R. Soc. Lond. A
    // 201, 159, with 0.89 for air so hot that its heats have a ratio of 1.2. A burst on the ground counts as twice the yield.
    const double shock = 0.89 * std::pow(s.yieldKt * kJoulesPerKt * (1 + contact) * seconds * seconds / (kNukeAirDensity * nukeAirLeft(s.burstHeightM)), 0.2);
    return std::min(radius, shock);
}

NuclearFrame Nuclear::frameAt(double seconds) const
{
    NuclearFrame f;
    const double t = std::max(0.0, seconds), beat = t / m.brightestSeconds;
    f.fireballRadiusM = fireballRadius(t);
    f.fireballK = nukeGlowK(t, m.brightestSeconds);
    f.lightShare = nukePower(beat);
    f.heatSent = nukeHeatSent(beat);

    const double ms = 1000 * t / std::cbrt(s.yieldKt);
    if (ms >= nukeArrivalMs(nukeAside(0, y), y))
        f.blastRadiusM = nukeFurthest([&](double d) { return nukeArrivalMs(nukeAside(scaled(d), y), y) <= ms; });

    // The climb and the final size are data. The swelling on the way there and the stem are for looks.
    const double climb = nukeClimb(t), ball = f.fireballRadiusM;
    f.cloudTopM = std::max(s.burstHeightM + ball, s.burstHeightM + climb * (m.cloudTopM - s.burstHeightM));
    f.cloudBaseM = std::max(0.0, f.cloudTopM - (1 - climb) * 2 * ball - climb * (m.cloudTopM - m.cloudBaseM));
    f.cloudRadiusM = ball + climb * (m.cloudRadiusM - ball);
    f.fireballHeightM = f.cloudTopM - ball;
    // [GD] Sec. 2.17: the stem is half as wide as the cloud up to 20 kt, and a fifth to a tenth for megatons.
    f.stemRadiusM = f.cloudRadiusM * (0.5 - 0.35 * nukeUnit(std::log(s.yieldKt / 20) / std::log(50.0)));
    return f;
}
} // namespace impact
