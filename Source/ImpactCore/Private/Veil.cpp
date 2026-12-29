// [T16] Toon, Bardeen & Garcia (2016), Atmospheric Chemistry and Physics 16, 13185: what an impact puts into the air.
// [H12] Hu, Seager & Bains (2012), Astrophysical Journal 761, 166, Table 2: how fast the air mixes, after Massie & Hunten (1981).
// [J94] Jacobson et al. (1994), Atmospheric Environment 28, 1327: clumping, in steps of any length and without losing mass.
// [SP] Seinfeld & Pandis (2006), Atmospheric Chemistry and Physics, 2nd ed., Table 13.1: how often grains meet. After Fuchs.
// [S11] Sorensen (2011), Aerosol Science and Technology 45, 765: fluffy soot, and how the air slows it.
// [B06] Bond & Bergstrom (2006), Aerosol Science and Technology 40, 27: soot takes up 7.5 m2/g of green light.
// [BH] Bohren & Huffman (1983), Absorption and Scattering of Light by Small Particles, Appendix A.
// [PW] Palmer & Williams (1975), Applied Optics 14, 208. [T77] Toon, Pollack & Sagan (1977), Icarus 30, 663: acid and granite in heat.
// [J76] Joseph, Wiscombe & Weinman (1976), Journal of the Atmospheric Sciences 33, 2452: light through a haze.
// [T20] Tabor et al. (2020), Geophysical Research Letters 47, e60121. [C13] Ciais et al. (2013), IPCC AR5 WG1, chapter 6.
// [M90] Melosh, Schneider, Zahnle & Latham (1990), Nature 343, 251. [A17] Artemieva et al. (2017), Geophysical Research Letters 44, 10180.
// [R25] Rodiouchkina et al. (2025), Nature Communications 16, 620.
#include "ImpactCore/Veil.h"
#include "ImpactCore/Reentry.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstddef>
#include <functional>
#include <future>
#include <numeric>

namespace impact
{
namespace
{
using std::size_t;
constexpr double kVeilPi = 3.14159265358979323846, kBoltzmann = 1.380649e-23, kGasPerKg = 287.053, kVeilDayS = 86400;
constexpr double kEarthM2 = 4 * kVeilPi * kEarthRadiusM * kEarthRadiusM;

// ---- The air ---------------------------------------------------------------------------------------------

struct Still // air at some height
{
    double kelvin, pascal, kgM3, stickiness, freePathM;
};
Still airAt(double heightM) // the US Standard Atmosphere of 1976
{
    static constexpr double from[] = {0, 11e3, 20e3, 32e3, 47e3, 51e3, 71e3}, slope[] = {-0.0065, 0, 0.001, 0.0028, 0, -0.0028, -0.002};
    double t = 288.15, p = 101325;
    for (size_t i = 0; i < 7 && heightM > from[i]; ++i)
    {
        const double up = (i < 6 ? std::min(heightM, from[i + 1]) : heightM) - from[i], next = t + slope[i] * up;
        p *= slope[i] == 0 ? std::exp(-kGravity * up / (kGasPerKg * t)) : std::pow(next / t, -kGravity / (kGasPerKg * slope[i]));
        t = next;
    }
    Still out{t, p, p / (kGasPerKg * t), 1.458e-6 * std::pow(t, 1.5) / (t + 110.4), 0};
    out.freePathM = 2 * out.stickiness / (p * std::sqrt(8 / (kVeilPi * kGasPerKg * t)));
    return out;
}

constexpr size_t kLayers = 30, kBins = 42;
constexpr double kBottomM = 13e3, kLayerM = 2e3; // what sinks out of this is rained out within days
double heightOf(size_t layer) { return kBottomM + (static_cast<double>(layer) + 0.5) * kLayerM; }

// m2/s. [H12]: 10 below 13.4 km, least at 17 km, and from there as one over the root of the density.
double mixingAt(double heightM)
{
    if (heightM < 17e3)
        return heightM < 13.4e3 ? 10 : 10 * std::pow(0.039, (heightM - 13.4e3) / 3.6e3);
    return std::min(11.0, 0.39 * std::sqrt(airAt(17e3).kgM3 / airAt(heightM).kgM3));
}

// ---- Light -----------------------------------------------------------------------------------------------

struct Murk
{
    double depth = 0, scattered = 0, forward = 0; // optical depth, and of it what is scattered, and that times how far ahead
};
struct Grain // what it does to light, as multiples of its cross-section
{
    double lost = 0, scattered = 0, forward = 0;
};
// [BH] for a sphere of size x = 2 pi r / wavelength.
Grain grain(double x, std::complex<double> index)
{
    using C = std::complex<double>;
    const int last = static_cast<int>(x + 4 * std::cbrt(x) + 2);
    const C y = x * index;
    const int start = std::max(last, static_cast<int>(std::abs(y))) + 15;
    std::vector<C> down(static_cast<size_t>(start) + 1);
    for (int n = start - 1; n > 0; --n)
    {
        const C r = (n + 1.0) / y;
        down[static_cast<size_t>(n)] = r - 1.0 / (down[static_cast<size_t>(n) + 1] + r);
    }
    double psi0 = std::cos(x), psi1 = std::sin(x), chi0 = -std::sin(x), chi1 = std::cos(x);
    C xi1(psi1, -chi1), a1, b1;
    Grain out;
    for (int n = 1; n <= last; ++n)
    {
        const double k = n, psi = (2 * k - 1) * psi1 / x - psi0, chi = (2 * k - 1) * chi1 / x - chi0;
        const C xi(psi, -chi), d = down[static_cast<size_t>(n)];
        const C a = ((d / index + k / x) * psi - psi1) / ((d / index + k / x) * xi - xi1), b = ((index * d + k / x) * psi - psi1) / ((index * d + k / x) * xi - xi1);
        out.scattered += (2 * k + 1) * (std::norm(a) + std::norm(b));
        out.lost += (2 * k + 1) * (a + b).real();
        out.forward += (2 * k + 1) / (k * (k + 1)) * (a * std::conj(b)).real() + (n > 1 ? (k - 1) * (k + 1) / k * (a1 * std::conj(a) + b1 * std::conj(b)).real() : 0);
        a1 = a, b1 = b, psi0 = psi1, psi1 = psi, chi0 = chi1, chi1 = chi, xi1 = C(psi1, -chi1);
    }
    const double scale = 2 / (x * x);
    out.lost *= scale, out.scattered *= scale, out.forward *= 2 * scale;
    return out;
}

// The middles of eight parts of sunlight with the same energy, for a black body as hot as the Sun. m
constexpr size_t kColours = 8;
const std::array<double, kColours> &colours()
{
    static const std::array<double, kColours> out = [] {
        const auto planck = [](double m) { return 1 / (std::pow(m, 5) * std::expm1(0.0143877688 / (m * 5772))); };
        constexpr int steps = 9800;
        const auto lengthAt = [](int i) { return (200 + i) * 1e-9; };
        double all = 0, sum = 0;
        for (int i = 0; i < steps; ++i)
            all += planck(lengthAt(i));
        std::array<double, kColours> middles{};
        size_t k = 0;
        for (int i = 0; i < steps && k < kColours; ++i)
            if ((sum += planck(lengthAt(i))) >= all * (static_cast<double>(k) + 0.5) / kColours)
                middles[k++] = lengthAt(i);
        return middles;
    }();
    return out;
}

// The same for the heat of a body at 255 kelvin, like the Earth from space, and what acid with a quarter of water [PW] and granite
// [T77] do to it on average.
struct Heat
{
    double lengthM;
    std::complex<double> acid, rock;
};
constexpr Heat kHeat[kColours] = {{7.32e-6, {1.34, 0.410}, {1.05, 0.484}}, {10.23e-6, {1.77, 0.439}, {2.46, 0.859}}, {12.44e-6, {1.78, 0.190}, {1.85, 0.252}},
    {14.78e-6, {1.60, 0.210}, {1.69, 0.352}}, {17.61e-6, {1.77, 0.421}, {1.69, 0.767}}, {21.47e-6, {1.84, 0.277}, {2.21, 1.157}},
    {27.86e-6, {1.93, 0.203}, {2.80, 0.560}}, {47.03e-6, {1.93, 0.200}, {2.46, 0.059}}};

struct Split // of the sunlight on top of it
{
    double down = 1, up = 0; // the first counts what comes down again after it was sent back
    double deep = 0.5;       // how far down in it the rest is taken in, on average, from 0 to 1
};
// Below are the clouds and the ground, which send back as much as the Earth does today. [J76]
constexpr double kBelow = 0.3;
Split split(const Murk &h, double cosine)
{
    constexpr double ground = kBelow;
    if (h.depth <= 0)
        return {1, ground, 0.5};
    const double g0 = h.scattered > 0 ? h.forward / h.scattered : 0, ahead = g0 * g0, w0 = h.scattered / h.depth;
    const double depth = h.depth * (1 - w0 * ahead), w = std::min(w0 * (1 - ahead) / (1 - w0 * ahead), 0.999999), g = g0 / (1 + g0);
    const double k = std::sqrt(3 * (1 - w) * (1 - w * g)), p = std::sqrt(3 * (1 - w) / (1 - w * g));
    double c = cosine;
    if (std::abs(1 - k * k * c * c) < 1e-6)
        c *= 1.0001; // the formula has a gap there
    const double alpha = 0.75 * w * c * c * (1 + g * (1 - w)) / (1 - k * k * c * c), beta = 0.75 * w * c * (1 + 3 * g * (1 - w) * c * c) / (1 - k * k * c * c);
    const double direct = std::exp(-std::min(depth / c, 500.0)), grows = std::exp(std::min(k * depth, 300.0));
    // Nothing diffuse comes in at the top, and at the bottom the ground returns its share.
    const double a1 = 1 + 2 * p / 3, b1 = 1 - 2 * p / 3, r1 = alpha + 2 * beta / 3;
    const double a2 = ((1 - ground) - (1 + ground) * 2 * p / 3) / grows, b2 = ((1 - ground) + (1 + ground) * 2 * p / 3) * grows;
    const double r2 = ((1 - ground) * alpha - (1 + ground) * 2 * beta / 3 + ground * c) * direct, det = a1 * b2 - b1 * a2;
    const double c1 = (r1 * b2 - b1 * r2) / det, c2 = (a1 * r2 - a2 * r1) / det;
    const double i0 = c1 / grows + c2 * grows - alpha * direct, i1 = p * (c1 / grows - c2 * grows) - beta * direct;
    const double fades = std::max(k * depth, 1e-3);
    return {std::clamp((i0 + 2 * i1 / 3 + c * direct) / c, 0.0, 1.0), std::clamp((c1 + c2 - alpha - 2 * (p * (c1 - c2) - beta) / 3) / c, 0.0, 1.0),
        fades < 0.01 ? 0.5 : 1 / fades - 1 / std::expm1(std::min(fades, 500.0))};
}

// ---- Grains ----------------------------------------------------------------------------------------------

// Acid, splinters of rock and condensed vapour share their grains, as compact balls. Soot has a column of its own, where it
// stays as fluffy as it grows.
enum Kind : size_t { Acid, Rock, Vapour, kKinds };
constexpr std::array<double, kKinds> kKgM3 = {1700, 2700, 3000}; // the acid with a quarter of water
const std::array<std::complex<double>, kKinds> kIndex = {std::complex<double>{1.43, 1e-8}, {1.53, 0.003}, {1.7, 0.03}}; // the last for rock with iron
constexpr double kSootKgM3 = 1800, kSpeckM = 25e-9; // the balls that fluffy soot is made of
constexpr double kSootM2Kg = 7500, kSootGreenM = 0.55e-6, kSootScatters = 0.2, kSootAhead = 0.6; // [B06]
constexpr double kAcidOfSulphur = 98.0 / 32 / 0.75;
constexpr double kAcidDays = 35; // sulphur dioxide turns into acid with this time after Pinatubo
// But the air can only make so much, because it runs out of the molecules (OH) that do it. The kilogrammes of sulphur a year are
// chosen such that the 325 Gt of [T20] last as long as there. Nobody has measured it. See Docs/DARK.md.
constexpr double kMostSulphurYear = 1e13;

double slip(double airOverSize) { return 1 + airOverSize * (1.257 + 0.4 * std::exp(-1.1 / airOverSize)); }

template <size_t Kinds> class Column
{
  public:
    using Mix = std::array<double, Kinds>; // m3 of each in a m3 of air
    explicit Column(bool fluffy) : m_grains(kLayers * kBins), m_meet(kLayers * kBins * kBins), m_falls(kLayers * kBins)
    {
        const double density = fluffy ? kSootKgM3 : 2000;
        for (size_t b = 0; b < kBins; ++b)
        {
            m_volume[b] = 4 * kVeilPi / 3 * 1.25e-25 * std::exp2(static_cast<double>(b)); // from 5 nm
            m_radius[b] = m_drag[b] = m_reach[b] = std::cbrt(3 * m_volume[b] / (4 * kVeilPi));
            const double specks = m_volume[b] / (4 * kVeilPi / 3 * kSpeckM * kSpeckM * kSpeckM);
            if (fluffy && specks > 1)
            {
                m_drag[b] = std::max(m_radius[b], kSpeckM * std::pow(specks, 0.46));                                         // [S11]
                m_reach[b] = std::max(m_drag[b], std::sqrt(3.78 / 1.78) * kSpeckM * std::pow(specks / 1.3, 1 / 1.78)); // its edge
            }
        }
        for (size_t k = 0; k < kLayers; ++k)
        {
            m_air[k] = airAt(heightOf(k));
            m_mixing[k] = mixingAt(kBottomM + static_cast<double>(k) * kLayerM);
            for (size_t b = 0; b < kBins; ++b)
                m_falls[k * kBins + b] = m_volume[b] * density * kGravity * slip(m_air[k].freePathM / m_drag[b]) / (6 * kVeilPi * m_air[k].stickiness * m_drag[b]);
            for (size_t i = 0; i < kBins; ++i)
                for (size_t j = 0; j < kBins; ++j)
                    m_meet[(k * kBins + i) * kBins + j] = meet(k, i, j, density);
        }
        for (size_t i = 0; i < kBins; ++i)
            for (size_t j = 0; j < kBins; ++j)
            {
                const double sum = m_volume[i] + m_volume[j];
                const size_t to = std::min(static_cast<size_t>(std::log2(sum / m_volume[0]) + 1e-12), kBins - 1);
                m_into[i * kBins + j] = to;
                m_share[i * kBins + j] = to + 1 < kBins ? (m_volume[to + 1] - sum) / (m_volume[to + 1] - m_volume[to]) * m_volume[to] / sum : 1;
            }
    }

    // Mass as compact balls around this radius, over these heights like the air itself.
    void add(size_t kind, double kg, double kgM3, double medianM, double spread, double fromM, double toM)
    {
        std::array<double, kBins> part{};
        for (size_t b = 0; b < kBins; ++b)
        {
            const double u = std::log(m_radius[b] / medianM) / std::log(spread);
            part[b] = std::exp(-u * u / 2) * m_volume[b];
        }
        const double all = std::accumulate(part.begin(), part.end(), 0.0);
        over(fromM, toM, [&](size_t k, double share) {
            for (size_t b = 0; b < kBins; ++b)
                m_grains[k * kBins + b][kind] += kg / kgM3 / (kEarthM2 * kLayerM) * share * part[b] / all;
        });
    }
    void addSulphur(double kg, double fromM, double toM)
    {
        over(fromM, toM, [&](size_t k, double share) { m_gas[k] += kg / (kEarthM2 * kLayerM) * share; });
    }

    void step(double seconds)
    {
        condense(seconds);
        clump(seconds);
        carry(seconds);
    }

    double volumeM3(size_t kind) const // of all grains in the world
    {
        double sum = 0;
        for (const Mix &m : m_grains)
            sum += m[kind];
        return sum * kLayerM * kEarthM2;
    }
    // Each kind as balls of its own, in the size of the grains that hold it. The colours of light, and then those of heat.
    Murk murkOf(size_t colour) const requires(Kinds == kKinds)
    {
        static const std::vector<std::array<Grain, kKinds>> table = [this] {
            std::vector<std::array<Grain, kKinds>> out;
            for (size_t c = 0; c < 2 * kColours; ++c)
                for (size_t b = 0; b < kBins; ++b)
                {
                    std::array<Grain, kKinds> grains;
                    for (size_t q = 0; q < kKinds; ++q)
                    {
                        const Heat &heat = kHeat[c % kColours];
                        const bool light = c < kColours;
                        grains[q] = grain(2 * kVeilPi * m_radius[b] / (light ? colours()[c] : heat.lengthM), light ? kIndex[q] : q == Acid ? heat.acid : heat.rock);
                    }
                    out.push_back(grains);
                }
            return out;
        }();
        Murk h;
        for (size_t b = 0; b < kBins; ++b)
            for (size_t q = 0; q < kKinds; ++q)
            {
                double volume = 0;
                for (size_t k = 0; k < kLayers; ++k)
                    volume += m_grains[k * kBins + b][q];
                const double area = volume * 0.75 / m_radius[b] * kLayerM;
                const Grain &one = table[colour * kBins + b][q];
                h.depth += area * one.lost, h.scattered += area * one.scattered, h.forward += area * one.forward;
            }
        return h;
    }

  private:
    template <class Each> void over(double fromM, double toM, Each each)
    {
        double all = 0;
        for (const bool give : {false, true})
            for (size_t k = 0; k < kLayers; ++k)
                if (const double z = heightOf(k); z > fromM && z < toM)
                {
                    if (give)
                        each(k, m_air[k].kgM3 / all);
                    else
                        all += m_air[k].kgM3;
                }
    }
    // How often two grains meet, m3/s: by jostling [SP], and because the larger one falls onto the smaller.
    double meet(size_t layer, size_t i, size_t j, double density) const
    {
        const Still &a = m_air[layer];
        struct Jostle
        {
            double spreads, speed, leap;
        };
        const auto of = [&](size_t b) {
            const double r = m_drag[b], d = 2 * m_reach[b], spreads = kBoltzmann * a.kelvin * slip(a.freePathM / r) / (6 * kVeilPi * a.stickiness * r), speed = std::sqrt(8 * kBoltzmann * a.kelvin / (kVeilPi * m_volume[b] * density));
            const double path = 8 * spreads / (kVeilPi * speed);
            return Jostle{spreads, speed, std::sqrt(2.0) * ((std::pow(d + path, 3) - std::pow(d * d + path * path, 1.5)) / (3 * d * path) - d)};
        };
        const Jostle one = of(i), two = of(j);
        const double d = 2 * (m_reach[i] + m_reach[j]), spreads = one.spreads + two.spreads, speed = std::hypot(one.speed, two.speed), leap = std::hypot(one.leap, two.leap);
        const double small = std::min(m_reach[i], m_reach[j]) / std::max(m_reach[i], m_reach[j]);
        const double falling = kVeilPi * d * d / 4 * 0.5 * small * small * std::abs(m_falls[layer * kBins + i] - m_falls[layer * kBins + j]);
        return 2 * kVeilPi * spreads * d / (d / (d + 2 * leap) + 8 * spreads / (speed * d)) + falling;
    }

    static double sum(const Mix &m) { return std::accumulate(m.begin(), m.end(), 0.0); }

    // The new acid settles on the grains that are there, and what they do not catch within the hour makes new ones.
    void condense(double seconds) requires(Kinds == kKinds)
    {
        double all = 0;
        for (const double g : m_gas)
            all += g * kLayerM * kEarthM2;
        if (all <= 0)
            return;
        const double turned = std::min(-std::expm1(-seconds / (kAcidDays * kVeilDayS)), kMostSulphurYear / 365.25 / kVeilDayS * seconds / all);
        for (size_t k = 0; k < kLayers; ++k)
        {
            const double acid = m_gas[k] * turned * kAcidOfSulphur / kKgM3[Acid];
            m_gas[k] *= 1 - turned;
            Mix *const cell = &m_grains[k * kBins];
            std::array<double, kBins> number{}, wants{};
            double want = 0;
            for (size_t b = 0; b < kBins; ++b)
            {
                number[b] = sum(cell[b]) / m_volume[b];
                const double kn = m_air[k].freePathM / m_radius[b];
                want += wants[b] = 4 * kVeilPi * 1e-5 * 101325 / m_air[k].pascal * number[b] * m_radius[b] * (1 + kn) / (1 + 1.71 * kn + 1.33 * kn * kn);
            }
            const double caught = acid * want * 3600 / (1 + want * 3600);
            std::array<Mix, kBins> grown{};
            for (size_t b = 0; b < kBins; ++b)
            {
                if (number[b] <= 0)
                    continue;
                Mix now = cell[b];
                now[Acid] += caught * wants[b] / want;
                const double size = sum(now) / number[b];
                const size_t to = std::min(static_cast<size_t>(std::max(0.0, std::log2(size / m_volume[0]) + 1e-12)), kBins - 1);
                const double stays = to + 1 < kBins ? std::clamp((m_volume[to + 1] - size) / (m_volume[to + 1] - m_volume[to]) * m_volume[to] / size, 0.0, 1.0) : 1;
                for (size_t q = 0; q < Kinds; ++q)
                {
                    grown[to][q] += stays * now[q];
                    if (to + 1 < kBins)
                        grown[to + 1][q] += (1 - stays) * now[q];
                }
            }
            grown[3][Acid] += acid - caught; // drops of 10 nm
            std::copy(grown.begin(), grown.end(), cell);
        }
    }
    void condense(double) requires(Kinds != kKinds) {}

    // [J94]. The gains of a size come only from smaller ones, which are done by then.
    void clump(double seconds)
    {
        for (size_t k = 0; k < kLayers; ++k)
        {
            Mix *const cell = &m_grains[k * kBins];
            std::array<double, kBins> number{};
            double all = 0;
            for (size_t b = 0; b < kBins; ++b)
                all += number[b] = sum(cell[b]) / m_volume[b];
            if (all < 1)
                continue;
            std::array<Mix, kBins> made{};
            for (size_t b = 0; b < kBins; ++b)
            {
                const double *const meets = &m_meet[(k * kBins + b) * kBins];
                double leaves = 0;
                for (size_t j = 0; j < kBins; ++j)
                {
                    const size_t to = m_into[b * kBins + j];
                    const double share = m_share[b * kBins + j], stays = b == kBins - 1 ? 1 : to == b ? share : to + 1 == b ? 1 - share : 0;
                    leaves += (1 - stays) * meets[j] * number[j];
                }
                for (size_t q = 0; q < Kinds; ++q)
                    cell[b][q] = (cell[b][q] + made[b][q]) / (1 + seconds * leaves);
                for (size_t j = 0; j < kBins; ++j)
                {
                    const size_t to = m_into[b * kBins + j];
                    const double moved = seconds * meets[j] * number[j], share = m_share[b * kBins + j];
                    for (size_t q = 0; q < Kinds; ++q)
                    {
                        if (to != b)
                            made[to][q] += share * moved * cell[b][q];
                        if (to + 1 < kBins && to + 1 != b)
                            made[to + 1][q] += (1 - share) * moved * cell[b][q];
                    }
                }
            }
        }
    }

    // Falling and mixing, all layers at once.
    void carry(double seconds)
    {
        const auto solve = [&](const double *falls, auto of) {
            std::array<double, kLayers> below{}, here{}, above{}, c{}, d{};
            const auto between = [&](size_t edge) { return seconds * m_mixing[edge] * std::sqrt(m_air[edge - 1].kgM3 * m_air[edge].kgM3) / (kLayerM * kLayerM); };
            for (size_t k = 0; k < kLayers; ++k)
            {
                here[k] = 1 + (falls ? seconds * falls[k * kBins] / kLayerM : 0);
                if (k == 0)
                    here[k] += 2 * seconds * m_mixing[0] / (kLayerM * kLayerM); // into the weather, which is empty of it
                else
                    here[k] += between(k) / m_air[k].kgM3, below[k] = -between(k) / m_air[k - 1].kgM3;
                if (k + 1 < kLayers)
                    here[k] += between(k + 1) / m_air[k].kgM3, above[k] = -between(k + 1) / m_air[k + 1].kgM3 - (falls ? seconds * falls[(k + 1) * kBins] / kLayerM : 0);
            }
            for (size_t k = 0; k < kLayers; ++k)
            {
                const double rest = here[k] - (k ? below[k] * c[k - 1] : 0);
                c[k] = above[k] / rest, d[k] = (of(k) - (k ? below[k] * d[k - 1] : 0)) / rest;
            }
            for (size_t k = kLayers; k-- > 0;)
                of(k) = d[k] - (k + 1 < kLayers ? c[k] * of(k + 1) : 0);
        };
        solve(nullptr, [this](size_t k) -> double & { return m_gas[k]; });
        for (size_t b = 0; b < kBins; ++b)
            for (size_t q = 0; q < Kinds; ++q)
                solve(&m_falls[b], [this, b, q](size_t k) -> double & { return m_grains[k * kBins + b][q]; });
    }

    std::vector<Mix> m_grains; // by layer and size
    std::array<double, kLayers> m_gas{}; // sulphur in it, kg/m3
    std::array<double, kBins> m_volume{}, m_radius{}, m_drag{}, m_reach{};
    std::array<Still, kLayers> m_air{};
    std::array<double, kLayers> m_mixing{}; // at the lower edge of each
    std::vector<double> m_meet, m_falls;
    std::array<size_t, kBins * kBins> m_into{}; // the size that two grains make, and the share that goes there and not one further
    std::array<double, kBins * kBins> m_share{};
};
} // namespace

namespace
{
constexpr int kFireRows = 360, kFireColumns = 720;
using Burnt = std::vector<char>; // which cells of half a degree have burnt already. Empty if nobody asks

VeilLoads veilWith(const Simulation &impact, const Relief &relief, double latitudeDeg, double longitudeDeg, Burnt &burnt)
{
    VeilLoads out;
    const Summary &s = impact.summary();
    // The atmosphere stops anything smaller from throwing rock out, as in Reentry.cpp.
    if (s.outcome != Outcome::Crater || s.entryEnergyMt < 200)
        return out;

    // Everything burns out to where dry leaves catch fire from the fireball, or where the sky glows with as much as wood needs. [M90]
    constexpr double woodBurnsWm2 = 12.5e3, half = kVeilPi / 360;
    const double fire = impact.frameAt(1e9).ignitionRadiusM;
    const bool wide = fire >= 80e3; // than the cells
    std::array<bool, 401> table{};
    for (size_t i = 0; i < table.size(); ++i)
        table[i] = impact.effectsAt(std::max(1.0, static_cast<double>(i) * 50e3)).skyFluxWm2 >= woodBurnsWm2;
    const double y0 = latitudeDeg * 2 * half;
    for (int row = 0; row < kFireRows; ++row)
        for (int column = 0; column < kFireColumns; ++column)
        {
            char *const before = burnt.empty() ? nullptr : &burnt[static_cast<size_t>(row * kFireColumns + column)];
            if (before && *before)
                continue;
            const double lat = -89.75 + 0.5 * row, lon = -179.75 + 0.5 * column, y = lat * 2 * half;
            if (relief.at(lat, lon).ocean)
                continue;
            const double cosine = std::sin(y) * std::sin(y0) + std::cos(y) * std::cos(y0) * std::cos((lon - longitudeDeg) * 2 * half);
            const double away = kEarthRadiusM * std::acos(std::clamp(cosine, -1.0, 1.0));
            if ((wide && away <= fire) || table[std::min(table.size() - 1, static_cast<size_t>(away / 50e3 + 0.5))])
            {
                out.burntM2 += std::pow(kEarthRadiusM * half, 2) * std::cos(y);
                if (before)
                    *before = 1;
            }
        }
    if (fire > 0 && !wide && !relief.at(latitudeDeg, longitudeDeg).ocean) // and what the sky lights comes on top
        out.burntM2 += kVeilPi * fire * fire;

    // Soot: what grows on an average square metre of land [C13], and how much of it turns to soot, in wildfires or, as the soot in the
    // rock of 66 million years ago says, sixty times as much when everything burns at once. [T16] Sect. 2.3
    constexpr double carbonKgM2 = 3.7, soot = 0.03 * 0.8, wild = 1.0 / 60; // a fifth is rained out at once
    // Only an asteroid that gets through the sea has any rock to throw up.
    const double ground = s.surfaceEnergyJ > 0 ? s.groundEnergyJ / s.surfaceEnergyJ : 0;
    constexpr double sulphurShare = 0.031;                    // of a stony asteroid. [T16] Table 2
    constexpr double splintersKgMt = 1.8e8 * 0.02 * 0.1;      // [T16] Sect. 2.1: rock blown up, of it finer than a micrometre, of it not caught by rain
    constexpr double vapourShare = 0.7;                       // at most, of the asteroid's mass, half of it from the ground. [T16] Table 3
    out.most.soot = out.burntM2 * carbonKgM2 * soot, out.least.soot = out.most.soot * wild;
    out.most.sulphur = out.least.sulphur = s.massKg * sulphurShare * ground;
    // The rock under Yucatan is full of gypsum. For the asteroid that hit it 66 million years ago simulations found 325 Gt of sulphur in
    // all [A17], and what is left of it in the rock says 67 [R25]. It is known by its crater, for which it needs 1.65e24 J here. The
    // gypsum is in the layers on top, which we take to be 3 km deep: a wide asteroid gets as much as its area, and a small one as its
    // volume. For others than that one this is our own estimate.
    if (latitudeDeg > 18 && latitudeDeg < 24 && longitudeDeg > -93 && longitudeDeg < -86)
    {
        const double energy = s.groundEnergyJ / 1.65e24, gypsum = std::min(std::pow(energy, 2.0 / 3), 6 * energy);
        out.most.sulphur = std::max(out.most.sulphur, 325e12 * gypsum), out.least.sulphur = std::max(out.least.sulphur, 67e12 * gypsum);
    }
    out.most.rock = out.least.rock = splintersKgMt * s.groundEnergyJ / kJoulesPerMt;
    out.most.vapour = vapourShare * s.massKg * ground;
    const auto middle = [](double a, double b) { return std::sqrt(a * b); };
    out.best = out.most;
    out.best.soot = middle(out.least.soot, out.most.soot), out.best.sulphur = middle(out.least.sulphur, out.most.sulphur);
    out.best.vapour = std::max(0.0, middle(out.least.rock, out.most.rock + out.most.vapour) - out.most.rock);
    return out;
}
} // namespace

VeilLoads veilOf(const Simulation &impact, const Relief &relief, double latitudeDeg, double longitudeDeg)
{
    Burnt nobodyAsks;
    return veilWith(impact, relief, latitudeDeg, longitudeDeg, nobodyAsks);
}

VeilLoads veilOf(const Comet &comet, const Relief &relief)
{
    VeilLoads out;
    Burnt burnt(static_cast<size_t>(kFireRows * kFireColumns), 0);
    for (std::size_t i = 0; i < comet.pieces().size(); ++i)
    {
        const VeilLoads one = veilWith(comet.hit(i), relief, comet.pieces()[i].latitudeDeg, comet.pieces()[i].longitudeDeg, burnt);
        const std::pair<VeilLoad *, const VeilLoad *> both[] = {{&out.least, &one.least}, {&out.best, &one.best}, {&out.most, &one.most}};
        for (const auto &[all, more] : both)
            all->soot += more->soot, all->sulphur += more->sulphur, all->rock += more->rock, all->vapour += more->vapour;
        out.burntM2 += one.burntM2;
    }
    return out;
}

Veil::Veil(const VeilLoad &load, double years, Work *work, double ofAll)
{
    Column<1> soot(true);
    Column<kKinds> rest(false);
    // Only as much soot as the sun can reach is heated and carried up by it: an optical depth of about two. The rest stays low.
    const double lit = std::min(load.soot, 2 / kSootM2Kg * kEarthM2);
    soot.add(0, lit, kSootKgM3, 0.11e-6, 1.6, 40e3, 70e3);
    soot.add(0, load.soot - lit, kSootKgM3, 0.11e-6, 1.6, kBottomM, 40e3);
    rest.addSulphur(load.sulphur, kBottomM, 60e3);
    rest.add(Rock, load.rock, kKgM3[Rock], 0.5e-6, 1.65, kBottomM, 60e3);
    rest.add(Vapour, load.vapour, kKgM3[Vapour], 10e-9, 1.3, 48e3, 54e3);

    const auto note = [&] {
        // Dark soot takes up light, and heat too, the less the longer the waves are.
        const double darkM = soot.volumeM3(0) * kSootKgM3 / kEarthM2 * kSootM2Kg * kSootGreenM;
        // The heat that the Earth sends out has to get through, and what the veil has taken in goes both ways: as in grey air, where the
        // part that comes out below is (t + 2/3) / (all + 4/3) from an optical depth of t. Eddington's old answer.
        std::array<double, kColours> thick{};
        double keeps = 0, warm = 0;
        for (size_t c = 0; c < kColours; ++c)
        {
            const Murk h = rest.murkOf(kColours + c);
            thick[c] = std::max(0.0, h.depth - h.scattered) + darkM / kHeat[c].lengthM;
            keeps += thick[c] / (thick[c] + 4 / 3.0) / kColours, warm += (thick[c] + 1e-30) / (thick[c] + 4 / 3.0);
        }
        double light = 0, gives = 0;
        for (size_t c = 0; c < kColours; ++c)
        {
            Murk h = rest.murkOf(c);
            const double dark = darkM / colours()[c], scattered = dark * kSootScatters / (1 - kSootScatters);
            h.depth += dark + scattered, h.scattered += scattered, h.forward += scattered * kSootAhead;
            // Over the day side: three heights of the sun, by Gauss.
            for (const auto &[cosine, weight] : {std::pair{0.1127017, 5 / 18.0}, std::pair{0.5, 8 / 18.0}, std::pair{0.8872983, 5 / 18.0}})
            {
                const Split part = split(h, cosine);
                const double share = 2 * cosine * weight / kColours, taken = 1 - part.up - (1 - kBelow) * part.down;
                light += share * part.down;
                for (const double t : thick)
                    gives += share * taken * (t + 1e-30) / (t + 4 / 3.0) / warm * (part.deep * t + 2 / 3.0) / (t + 4 / 3.0);
            }
        }
        m_light.push_back(static_cast<float>(light)), m_gives.push_back(static_cast<float>(std::max(0.0, gives))), m_keeps.push_back(static_cast<float>(keeps));
        m_soot.push_back(static_cast<float>(soot.volumeM3(0) * kSootKgM3));
        double kg = 0;
        for (size_t q = 0; q < kKinds; ++q)
            kg += rest.volumeM3(q) * kKgM3[q];
        m_rest.push_back(static_cast<float>(kg));
    };
    const int steps = std::max(1, static_cast<int>(std::ceil(years * 365.25 / kStepDays)));
    note();
    for (int i = 0; i < steps && !(work && work->stop); ++i)
    {
        soot.step(kStepDays * kVeilDayS);
        rest.step(kStepDays * kVeilDayS);
        note();
        if (work)
            work->done = static_cast<float>(ofAll * (i + 1) / steps);
    }
}

double Veil::at(const std::vector<float> &line, double days)
{
    const double x = std::clamp(days / kStepDays, 0.0, static_cast<double>(line.size() - 1));
    const size_t i = std::min(static_cast<size_t>(x), line.size() - 1), j = std::min(i + 1, line.size() - 1);
    return line[i] + (line[j] - line[i]) * (x - static_cast<double>(i));
}

static constexpr double kVeilTakes = 0.7; // of the time, by the clock. The temperatures take the rest

DarkYears::DarkYears(const VeilLoad &load, const Relief &relief, const Weather &weather, double dayOfYear, Work *work) : WarmYears(weather), m_veil(load, kYears, work, kVeilTakes)
{
    constexpr double year = 365.25, last = kYears * year;
    Frost frost(relief, weather, dayOfYear);
    begin(frost, dayOfYear);
    // The world today, on 73 days of the year.
    std::array<double, 74> today{};
    for (size_t t = 0; t < today.size(); ++t)
    {
        double area = 0;
        for (size_t i = 0; i < Climate::kCells; ++i)
        {
            const double part = std::cos(Climate::latitudeOf(static_cast<int>(i) / Climate::kColumns) * kVeilPi / 180);
            today[t] += part * frost.today(i, dayOfYear + 5 * static_cast<double>(t) * year / 365), area += part;
        }
        today[t] /= area;
    }
    const auto colderNow = [&](double t) {
        const double x = std::fmod(t, year) / year * 73;
        const size_t i = std::min(static_cast<size_t>(x), size_t{72});
        return today[i] + (x - static_cast<double>(i)) * (today[i + 1] - today[i]) - frost.world();
    };
    double mapped = -1e9, sum = 0, days = 0;
    // The first days one by one, because the land cools fastest then, and a map of every month later on.
    std::vector<std::pair<double, double>> sums{{0, 0}}; // of how much colder it is, over the days so far
    for (;;)
    {
        const double step = days < 10 ? 1 : Veil::kStepDays;
        const bool map = days - mapped > (days < 60 ? 0.0 : 6 * Veil::kStepDays - 0.5);
        note(frost, days, map);
        if (static_cast<double>(m_colder.size()) * Veil::kStepDays <= days + 0.5)
            m_colder.push_back(static_cast<float>(colderNow(days)));
        if (map)
            mapped = days;
        if (days >= last || (work && work->stop))
            break;
        frost.step(step, Frost::todaysSun(std::fmod(dayOfYear - 1 + days + 0.5 * step, year) + 1), {0.0, 0.0}, m_veil.shade(days + 0.5 * step));
        days += step, sum += colderNow(days) * step;
        sums.push_back({days, sum});
        if (work)
            work->done = static_cast<float>(kVeilTakes + (1 - kVeilTakes) * std::min(days / last, 1.0));
    }
    for (size_t i = 0, j = 0; j < sums.size(); ++j)
        for (; sums[j].first - sums[i].first >= year; ++i)
            if (const double here = (sums[j].second - sums[i].second) / (sums[j].first - sums[i].first); here > m_coldest)
                m_coldest = here, m_coldestDays = (sums[j].first + sums[i].first) / 2;
}

double DarkYears::darkDays() const
{
    double dark = 0;
    for (double d = 0; d < kYears * 365.25; d += Veil::kStepDays)
        dark += m_veil.light(d) < kTooDark ? Veil::kStepDays : 0;
    return dark;
}

double DarkYears::colderWorld(double days) const { return Veil::at(m_colder, days); }

double DarkYears::coldest(double latitudeDeg, double longitudeDeg) const
{
    double most = 0;
    for (int month = 0; month < static_cast<int>(12 * kYears); ++month)
        most = std::max(most, colder(latitudeDeg, longitudeDeg, (month + 0.5) * 365.25 / 12));
    return most;
}

Winter::Growing DarkYears::growing(double latitudeDeg, double longitudeDeg, int year) const
{
    Winter::Growing out;
    for (int month = 0; month < 12; ++month)
    {
        const double days = (12 * year + month + 0.5) * 365.25 / 12;
        const bool grows = usual(latitudeDeg, longitudeDeg, days) > 5;
        out.usual += grows;
        out.add(celsius(latitudeDeg, longitudeDeg, days), usual(latitudeDeg, longitudeDeg, days));
        // The maps are good to about a third of a degree.
        out.months += grows && (celsius(latitudeDeg, longitudeDeg, days) > 5 || colder(latitudeDeg, longitudeDeg, days) < 0.4) && light(days) > kTooDark;
    }
    return out;
}

int DarkYears::worstYear(double latitudeDeg, double longitudeDeg) const
{
    int worst = 0;
    double least = 1e9;
    for (int year = 0; year < static_cast<int>(kYears); ++year)
        if (const double months = growing(latitudeDeg, longitudeDeg, year).months; months < least)
            worst = year, least = months;
    return worst;
}

Range DarkSpread::over(const std::function<double(const DarkYears &)> &of) const
{
    const double a = of(*least), b = of(*best), c = of(*most);
    return {std::min({a, b, c}), b, std::max({a, b, c})};
}

// The air weighs 5.15e18 kg (Trenberth & Smith 2005, J. Climate 18, 864). To heat water from 15 to 100 C and boil it takes 85 x 4190 + 2.26e6 J/kg.
bool steamsUp(double energyJ) { return energyJ > 5.15e18 * (85 * 4190 + 2.26e6); }

// Zahnle, Lupu, Catling & Wogan (2020), Planet. Sci. J. 1, 11, arXiv:2001.00095, section 3.3: 8e27 J turn one ocean into steam as hot as
// the rock vapour above it (Eq. 15), and about half of the energy of the impact goes that way. The other half is buried or leaves for space.
bool seaBoilsAway(double energyJ) { return energyJ / 2 > 8e27; }

namespace
{
DarkSpread yearsUnder(const VeilLoads &load, const Relief &relief, const Weather &weather, Work *work)
{
    constexpr double june = 166; // nobody has said when it comes
    DarkSpread out;
    out.loads = load;
    if (const VeilLoad &most = out.loads.most; most.soot + most.sulphur + most.rock + most.vapour < 1e8) // a hundredth of Pinatubo
        return out;
    Work part[3];
    std::array<std::future<std::shared_ptr<const DarkYears>>, 3> all;
    const VeilLoad *const loads[] = {&out.loads.least, &out.loads.best, &out.loads.most};
    for (size_t i = 0; i < 3; ++i)
        all[i] = std::async(std::launch::async, [&, i] { return std::make_shared<const DarkYears>(*loads[i], relief, weather, june, &part[i]); });
    for (size_t i = 0; i < 3; ++i)
        while (all[i].wait_for(std::chrono::milliseconds(20)) != std::future_status::ready)
            if (work)
            {
                work->done = (part[0].done + part[1].done + part[2].done) / 3;
                for (Work &one : part)
                    one.stop = work->stop.load();
            }
    out.least = all[0].get(), out.best = all[1].get(), out.most = all[2].get();
    if (work && !work->stop)
        work->done = 1; // the last look at the three was a moment before they had finished
    return out;
}
} // namespace

DarkSpread darkYearsOf(const Simulation &impact, const Relief &relief, const Weather &weather, double latitudeDeg, double longitudeDeg, Work *work)
{
    if (steamsUp(impact.summary().entryEnergyJ))
        return {};
    // The heat of the sky lights fires far away.
    Simulation whole = impact;
    if (!whole.sky() && Reentry::suits(whole))
        whole.use(std::make_shared<const Reentry>(whole, 6 * 3600.0));
    return yearsUnder(veilOf(whole, relief, latitudeDeg, longitudeDeg), relief, weather, work);
}

DarkSpread darkYearsOf(const Comet &comet, const Relief &relief, const Weather &weather, Work *work)
{
    return steamsUp(comet.energyJ()) ? DarkSpread() : yearsUnder(veilOf(comet, relief), relief, weather, work);
}
} // namespace impact
