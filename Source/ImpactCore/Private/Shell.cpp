// The shallow-water equations, and for air the same ones with the pressure of a gas at one temperature, in finite volumes.
// Speeds are vectors in space, so no terms are needed for the curved grid: what points out of the ground is taken away.
//
// [Audusse] Audusse et al. (2004), A fast and stable well-balanced scheme with hydrostatic reconstruction for shallow
//           water flows, SIAM Journal on Scientific Computing 25, 2050-2065. Still water stays still over any ground, and
//           shores can move. The second order is their section 4. The same idea holds for air, whose pressure falls with
//           height by the barometric formula.
// [Toro]    Toro (2009), Riemann Solvers and Numerical Methods for Fluid Dynamics, 3rd edition, chapter 10: HLLC, with the
//           speeds of the waves after Einfeldt.
#include "ImpactCore/Shell.h"

#include "Parallel.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <map>
#include <mutex>
#include <numbers>
#include <utility>
#include <vector>

#if defined(__clang__)
#pragma clang diagnostic ignored "-Wpass-failed"
#define SHELL_VECTOR_LOOP _Pragma("clang loop vectorize(assume_safety) vectorize_width(4)")
#elif defined(__GNUC__)
#define SHELL_VECTOR_LOOP _Pragma("GCC ivdep")
#else
#define SHELL_VECTOR_LOOP
#endif

namespace impact
{
namespace
{
constexpr double kDeg = std::numbers::pi / 180;
constexpr float kG = static_cast<float>(Shell::kGround), kHigh = static_cast<float>(Shell::kAirM), kGas = kG * kHigh;
const float kSqrtG = std::sqrt(kG), kSqrtGas = std::sqrt(kGas);
constexpr float kInvHigh = 1.F / kHigh;
constexpr float kFilmM = 0.02F;  // water thinner than this lies still
constexpr float kThinM = 0.5F;   // next to water thinner than this no slopes are drawn
constexpr double kShare = 1.5;   // of a cell's content that may leave it in a step, counted with the fastest waves. The limit is 2: with 0.9 all
                                 // results are the same to three parts in a thousand

struct Exact
{
    double x, y, z;
};
Exact cross(const Exact &a, const Exact &b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
double dot(const Exact &a, const Exact &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Exact unit(const Exact &a)
{
    const double l = 1 / std::sqrt(dot(a, a));
    return {a.x * l, a.y * l, a.z * l};
}
Exact plus(const Exact &a, const Exact &b, double s = 1) { return {a.x + s * b.x, a.y + s * b.y, a.z + s * b.z}; }

// A point on one of the six sides of the cube, from -1 to 1 along equal angles.
Exact onSide(int side, double a, double b)
{
    const double x = std::tan(a * std::numbers::pi / 4), y = std::tan(b * std::numbers::pi / 4);
    switch (side)
    {
    case 0: return unit({1, x, y});
    case 1: return unit({-x, 1, y});
    case 2: return unit({-1, -x, y});
    case 3: return unit({x, -1, y});
    case 4: return unit({-y, x, 1});
    default: return unit({y, x, -1});
    }
}
// And back.
int sideOf(const Exact &p, double &a, double &b)
{
    const double ax = std::abs(p.x), ay = std::abs(p.y), az = std::abs(p.z);
    const auto angle = [](double t) { return std::atan(t) * 4 / std::numbers::pi; };
    if (ax >= ay && ax >= az)
        return a = angle(p.y / p.x), b = angle(p.z / ax), p.x > 0 ? 0 : 2;
    if (ay >= az)
        return a = angle(-p.x / p.y), b = angle(p.z / ay), p.y > 0 ? 1 : 3;
    return a = angle(p.y / az), b = angle(-p.x / p.z), p.z > 0 ? 4 : 5;
}
Exact place(double latitudeDeg, double longitudeDeg)
{
    const double c = std::cos(latitudeDeg * kDeg);
    return {c * std::cos(longitudeDeg * kDeg), c * std::sin(longitudeDeg * kDeg), std::sin(latitudeDeg * kDeg)};
}
// Area of a triangle on the ball, Van Oosterom and Strackee 1983.
double triangle(const Exact &a, const Exact &b, const Exact &c)
{
    return 2 * std::atan2(std::abs(dot(a, cross(b, c))), 1 + dot(a, b) + dot(b, c) + dot(c, a));
}

// Half the slope between neighbours that never makes a new high or low [Toro, van Leer's limiter].
inline float half(float before, float after)
{
    const float product = before * after;
    return product > 0 ? product / (before + after) : 0.F;
}

// Logarithm and power of e to seven digits, after Moshier's Cephes library. Unlike those of the standard library, the
// compiler can work them out for several numbers at once.
inline float logOf(float x)
{
    const std::int32_t bits = std::bit_cast<std::int32_t>(x), e = (bits - 0x3f3504f3) >> 23; // the rest lies between 0.71 and 1.41
    const std::int32_t mantBits = bits - static_cast<std::int32_t>(static_cast<std::uint32_t>(e) << 23);
    const float f = std::bit_cast<float>(mantBits) - 1, z = f * f;
    const float y = ((((((((7.0376836292e-2F * f - 1.1514610310e-1F) * f + 1.1676998740e-1F) * f - 1.2420140846e-1F) * f + 1.4249322787e-1F) * f - 1.6668057665e-1F) * f + 2.0000714765e-1F) * f - 2.4999993993e-1F) * f + 3.3333331174e-1F) * f * z;
    return static_cast<float>(e) * 0.693147181F + (f + (y - 0.5F * z));
}
inline float expOf(float x) // of zero or less
{
    x = std::max(x, -80.F);
    const std::int32_t n = static_cast<std::int32_t>(x * 1.44269504F - 0.5F);
    const float r = x - static_cast<float>(n) * 0.693359375F + static_cast<float>(n) * 2.12194440e-4F;
    const float y = ((((1.9875691500e-4F * r + 1.3981999507e-3F) * r + 8.3334519073e-3F) * r + 4.1665795894e-2F) * r + 1.6666665459e-1F) * r + 5.0000001201e-1F;
    return (y * r * r + r + 1) * std::bit_cast<float>((n + 127) << 23);
}
// 1 / cube root to full float32 precision (~1e-7), in a form the compiler vectorizes cleanly.
inline float inverseCubeRoot(float x)
{
    float y = std::bit_cast<float>(0x548c2b4b - std::bit_cast<std::int32_t>(x) / 3);
    y *= 1.3333333F - 0.33333334F * x * y * y * y;
    y *= 1.3333333F - 0.33333334F * x * y * y * y;
    return y * (1.3333333F - 0.33333334F * x * y * y * y);
}

// Computes Riemann fluxes and hydrostatic source terms across a contiguous block of `n` edges.
template <bool air>
void flowBlock(std::size_t n,
               const float *__restrict dpL, const float *__restrict dpBL, const float *__restrict dpR, const float *__restrict dpAR,
               const float *__restrict grL, const float *__restrict grR,
               const float *__restrict lvL, const float *__restrict lvBL, const float *__restrict lvR, const float *__restrict lvAR,
               const float *__restrict vxL, const float *__restrict vyL, const float *__restrict vzL,
               const float *__restrict vxBL, const float *__restrict vyBL, const float *__restrict vzBL,
               const float *__restrict vxR, const float *__restrict vyR, const float *__restrict vzR,
               const float *__restrict vxAR, const float *__restrict vyAR, const float *__restrict vzAR,
               const float *__restrict ox, const float *__restrict oy, const float *__restrict oz,
               const float *__restrict wx, const float *__restrict wy, const float *__restrict wz,
               const float *__restrict lm,
               float *__restrict oA,
               float *__restrict oLX, float *__restrict oLY, float *__restrict oLZ,
               float *__restrict oRX, float *__restrict oRY, float *__restrict oRZ)
{
    const auto pressure = [](float h) { return air ? kGas * h : 0.5F * kG * h * h; };
    SHELL_VECTOR_LOOP
    for (std::size_t i = 0; i < n; ++i)
    {
        const float hL = dpL[i], hBL = dpBL[i], hR = dpR[i], hAR = dpAR[i];
        const float lL = lvL[i], lBL = lvBL[i], lR = lvR[i], lAR = lvAR[i];
        const float eox = ox[i], eoy = oy[i], eoz = oz[i];
        const float ewx = wx[i], ewy = wy[i], ewz = wz[i];

        // Left side reconstruction
        const bool plainL = !air && std::min(std::min(hL, hBL), hR) < kThinM;
        const float upL = plainL ? 0.F : half(hL - hBL, hR - hL);
        const float dLvL = plainL ? 0.F : half(lL - lBL, lR - lL);
        const float atL = hL + upL;
        float slopeL, meanL;
        if constexpr (air)
        {
            const float lnL = logOf(atL / hL);
            slopeL = dLvL - kHigh * lnL;
            const bool flatL = std::abs(upL) < 1e-3F * hL;
            meanL = flatL ? hL + 0.5F * upL : upL / (flatL ? 1.F : lnL);
        }
        else
            slopeL = dLvL - upL, meanL = hL + 0.5F * upL;
        const float floorL = grL[i] + slopeL;
        const float sL = plainL ? 0.F : 1.F;
        const float rvxL = vxL[i] + sL * half(vxL[i] - vxBL[i], vxR[i] - vxL[i]);
        const float rvyL = vyL[i] + sL * half(vyL[i] - vyBL[i], vyR[i] - vyL[i]);
        const float rvzL = vzL[i] + sL * half(vzL[i] - vzBL[i], vzR[i] - vzL[i]);
        const float u1 = rvxL * eox + rvyL * eoy + rvzL * eoz;
        const float alongL = rvxL * ewx + rvyL * ewy + rvzL * ewz;

        // Right side reconstruction
        const bool plainR = !air && std::min(std::min(hR, hAR), hL) < kThinM;
        const float upR = plainR ? 0.F : half(hR - hAR, hL - hR);
        const float dLvR = plainR ? 0.F : half(lR - lAR, lL - lR);
        const float atR = hR + upR;
        float slopeR, meanR;
        if constexpr (air)
        {
            const float lnR = logOf(atR / hR);
            slopeR = dLvR - kHigh * lnR;
            const bool flatR = std::abs(upR) < 1e-3F * hR;
            meanR = flatR ? hR + 0.5F * upR : upR / (flatR ? 1.F : lnR);
        }
        else
            slopeR = dLvR - upR, meanR = hR + 0.5F * upR;
        const float floorR = grR[i] + slopeR;
        const float sR = plainR ? 0.F : 1.F;
        const float rvxR = vxR[i] + sR * half(vxR[i] - vxAR[i], vxL[i] - vxR[i]);
        const float rvyR = vyR[i] + sR * half(vyR[i] - vyAR[i], vyL[i] - vyR[i]);
        const float rvzR = vzR[i] + sR * half(vzR[i] - vzAR[i], vzL[i] - vzR[i]);
        const float u2 = rvxR * eox + rvyR * eoy + rvzR * eoz;
        const float alongR = rvxR * ewx + rvyR * ewy + rvzR * ewz;

        // Above the higher ground of the two [Audusse, Eqs. 2.9 and 2.10].
        float a, b;
        if constexpr (air)
        {
            const float drop = expOf(-std::abs(floorL - floorR) * kInvHigh);
            a = floorL < floorR ? atL * drop : atL;
            b = floorR < floorL ? atR * drop : atR;
        }
        else
        {
            const float wall = std::max(floorL, floorR);
            a = std::max(atL + (floorL - wall), 0.F);
            b = std::max(atR + (floorR - wall), 0.F);
        }
        const float s1 = std::sqrt(a), s2 = std::sqrt(b);
        const float c1 = air ? kSqrtGas : kSqrtG * s1, c2 = air ? kSqrtGas : kSqrtG * s2;
        const float mean = (s1 * u1 + s2 * u2) / (s1 + s2), wave = air ? kSqrtGas : std::sqrt(0.5F * kG * (a + b));
        // Next to dry ground the front of the water runs ahead at twice the speed of waves.
        const float slow = a <= 0 ? u2 - 2 * c2 : b <= 0 ? u1 - c1 : std::min(u1 - c1, mean - wave);
        const float fast = a <= 0 ? u2 + c2 : b <= 0 ? u1 + 2 * c1 : std::max(u2 + c2, mean + wave);
        const float m1 = a * u1, m2 = b * u2, p1 = m1 * u1 + pressure(a), p2 = m2 * u2 + pressure(b), per = 1.F / (fast - slow);
        const float mixed = (fast * m1 - slow * m2 + slow * fast * (b - a)) * per, pushed = (fast * p1 - slow * p2 + slow * fast * (m2 - m1)) * per;
        const bool none = a + b <= 0;
        const float mass = none ? 0.F : slow >= 0 ? m1 : fast <= 0 ? m2 : mixed;
        const float across = none ? 0.F : slow >= 0 ? p1 : fast <= 0 ? p2 : pushed;
        const float carried = mass * (mass > 0 ? alongL : alongR);
        // The ground pushes back, both in the step at the edge and on the slope up to it [Audusse, Eqs. 4.7 to 4.11].
        const float onLeft = pressure(atL) - pressure(a) - pressure(hL) + kG * meanL * slopeL;
        const float onRight = pressure(atR) - pressure(b) - pressure(hR) + kG * meanR * slopeR;
        const float some = !air && hL <= kFilmM && hR <= kFilmM ? 0.F : lm[i];
        const float al = (across + onLeft) * some, ar = (across + onRight) * some;
        const float cs = carried * some;
        const float cwx = cs * ewx, cwy = cs * ewy, cwz = cs * ewz;
        oA[i] = mass * some;
        oLX[i] = al * eox + cwx, oLY[i] = al * eoy + cwy, oLZ[i] = al * eoz + cwz;
        oRX[i] = -(ar * eox + cwx), oRY[i] = -(ar * eoy + cwy), oRZ[i] = -(ar * eoz + cwz);
    }
}

// Edges at cube seams are gathered into 64-wide lanes.
constexpr std::size_t kTogether = 64;
} // namespace

Shell::Shell(Kind kind, int along) : m_kind(kind), m_along(along)
{
    const auto index = [along](int side, int i, int j) { return (side * along + j) * along + i; };
    const std::size_t count = static_cast<std::size_t>(6 * along * along);
    m_cx.resize(count), m_cy.resize(count), m_cz.resize(count);
    m_area.resize(count), m_invArea.resize(count);
    m_next.resize(count), m_sides.resize(count), m_sideMine.assign(count, 0);
    // Two cells meet where the middles of their edges do.
    std::map<std::array<std::int64_t, 3>, std::pair<int, int>> open;
    const auto cornerAt = [along](int side, int i, int j) { return onSide(side, 2.0 * i / along - 1, 2.0 * j / along - 1); };
    const double metres = kEarthRadiusM;
    struct Side
    {
        Exact a, b;
    };
    std::vector<std::array<Side, 4>> ring(count);
    for (int side = 0; side < 6; ++side)
        for (int j = 0; j < along; ++j)
            for (int i = 0; i < along; ++i)
            {
                const int c = index(side, i, j);
                const std::size_t s = static_cast<std::size_t>(c);
                const Exact p[4] = {cornerAt(side, i, j), cornerAt(side, i + 1, j), cornerAt(side, i + 1, j + 1), cornerAt(side, i, j + 1)};
                const Exact middle = unit(plus(plus(p[0], p[1]), plus(p[2], p[3])));
                m_cx[s] = static_cast<float>(middle.x), m_cy[s] = static_cast<float>(middle.y), m_cz[s] = static_cast<float>(middle.z);
                m_area[s] = static_cast<float>(metres * metres * (triangle(p[0], p[1], p[2]) + triangle(p[0], p[2], p[3])));
                m_invArea[s] = 1.F / m_area[s];
                ring[s] = {{{p[0], p[3]}, {p[1], p[2]}, {p[0], p[1]}, {p[3], p[2]}}}; // west, east, south, north
                const auto meet = [&](int k, int other, int otherK) {
                    m_next[s][static_cast<std::size_t>(k)] = other;
                    m_next[static_cast<std::size_t>(other)][static_cast<std::size_t>(otherK)] = c;
                };
                if (i + 1 < along)
                    meet(1, c + 1, 0);
                if (j + 1 < along)
                    meet(3, c + along, 2);
                for (int k = 0; k < 4; ++k)
                    if ((k == 0 && i == 0) || (k == 1 && i + 1 == along) || (k == 2 && j == 0) || (k == 3 && j + 1 == along))
                    {
                        const Exact m = unit(plus(ring[s][static_cast<std::size_t>(k)].a, ring[s][static_cast<std::size_t>(k)].b));
                        const std::array<std::int64_t, 3> key = {std::llround(m.x * 1e7), std::llround(m.y * 1e7), std::llround(m.z * 1e7)};
                        // Rounding may fall either way, so look around it.
                        bool found = false;
                        for (int d = 0; d < 27 && !found; ++d)
                            if (const auto it = open.find({key[0] + d % 3 - 1, key[1] + d / 3 % 3 - 1, key[2] + d / 9 - 1}); it != open.end())
                                meet(k, it->second.first, it->second.second), open.erase(it), found = true;
                        if (!found)
                            open[key] = {c, k};
                    }
            }

    const auto addEdge = [&](std::size_t c, std::size_t k) {
        const int me = static_cast<int>(c), other = m_next[c][k];
        const auto &theirs = m_next[static_cast<std::size_t>(other)];
        const std::size_t back = static_cast<std::size_t>(std::find(theirs.begin(), theirs.end(), me) - theirs.begin());
        const Side &line = ring[c][k];
        const Exact here{m_cx[c], m_cy[c], m_cz[c]};
        const std::size_t os = static_cast<std::size_t>(other);
        const Exact there{m_cx[os], m_cy[os], m_cz[os]};
        Exact out = unit(cross(line.a, line.b));
        if (dot(out, plus(there, here, -1)) < 0)
            out = {-out.x, -out.y, -out.z};
        const Exact t = cross(unit(plus(line.a, line.b)), out);
        const std::size_t eIdx = m_edges.size();
        m_edges.push_back({me, other, m_next[c][k ^ 1], theirs[back ^ 1]});
        m_eOutX.push_back(static_cast<float>(out.x)), m_eOutY.push_back(static_cast<float>(out.y)), m_eOutZ.push_back(static_cast<float>(out.z));
        m_eAlongX.push_back(static_cast<float>(t.x)), m_eAlongY.push_back(static_cast<float>(t.y)), m_eAlongZ.push_back(static_cast<float>(t.z));
        m_eLongM.push_back(static_cast<float>(metres * 2 * std::asin(0.5 * std::sqrt(dot(plus(line.a, line.b, -1), plus(line.a, line.b, -1))))));
        m_sides[c][k] = m_sides[os][back] = static_cast<int>(eIdx);
        m_sideMine[c] |= static_cast<std::uint8_t>(1u << k);
    };

    // Group interior east and north edges into contiguous unit-stride runs so flows() and step() vectorize without gathers.
    std::vector<std::uint8_t> added(count * 4, 0);
    if (along >= 4)
    {
        m_eastRowEdges = static_cast<std::size_t>(along - 3);
        for (int side = 0; side < 6; ++side)
            for (int j = 0; j < along; ++j)
            {
                const std::size_t edgeStart = m_edges.size();
                const std::size_t cellStart = static_cast<std::size_t>(index(side, 1, j));
                for (int i = 1; i <= along - 3; ++i)
                {
                    const std::size_t c = static_cast<std::size_t>(index(side, i, j));
                    addEdge(c, 1);
                    added[c * 4 + 1] = 1;
                }
                m_spans.push_back({edgeStart, cellStart, m_eastRowEdges, 1});
            }
        m_northBase = m_edges.size();
        for (int side = 0; side < 6; ++side)
            for (int j = 1; j <= along - 3; ++j)
            {
                const std::size_t edgeStart = m_edges.size();
                const std::size_t cellStart = static_cast<std::size_t>(index(side, 0, j));
                for (int i = 0; i < along; ++i)
                {
                    const std::size_t c = static_cast<std::size_t>(index(side, i, j));
                    addEdge(c, 3);
                    added[c * 4 + 3] = 1;
                }
                m_spans.push_back({edgeStart, cellStart, static_cast<std::size_t>(along), static_cast<std::size_t>(along)});
            }
    }
    m_seamStart = m_edges.size();
    for (std::size_t c = 0; c < count; ++c)
        for (std::size_t k = 0; k < 4; ++k)
        {
            if (added[c * 4 + k])
                continue;
            const int me = static_cast<int>(c), other = m_next[c][k];
            if (other < me)
                continue;
            addEdge(c, k);
        }

    m_ground.assign(count, 0.F), m_deep.assign(count, 0.F), m_rough.assign(count, 0.F), m_level.assign(count, 0.F), m_deepThen.assign(count, 0.F);
    m_mx.assign(count, 0.F), m_my.assign(count, 0.F), m_mz.assign(count, 0.F);
    m_vx.assign(count, 0.F), m_vy.assign(count, 0.F), m_vz.assign(count, 0.F);
    m_mxThen.assign(count, 0.F), m_myThen.assign(count, 0.F), m_mzThen.assign(count, 0.F);
    const std::size_t eCount = m_edges.size();
    m_fAmount.assign(eCount, 0.F);
    m_fLeftX.assign(eCount, 0.F), m_fLeftY.assign(eCount, 0.F), m_fLeftZ.assign(eCount, 0.F);
    m_fRightX.assign(eCount, 0.F), m_fRightY.assign(eCount, 0.F), m_fRightZ.assign(eCount, 0.F);
}

double Shell::latitude(int cell) const { return std::asin(std::clamp(static_cast<double>(m_cz[static_cast<std::size_t>(cell)]), -1.0, 1.0)) / kDeg; }
double Shell::longitude(int cell) const { return std::atan2(static_cast<double>(m_cy[static_cast<std::size_t>(cell)]), static_cast<double>(m_cx[static_cast<std::size_t>(cell)])) / kDeg; }

int Shell::cellAt(double latitudeDeg, double longitudeDeg) const { return between(latitudeDeg, longitudeDeg).cell[0]; }

Shell::Between Shell::between(double latitudeDeg, double longitudeDeg) const
{
    double a = 0, b = 0;
    const int side = sideOf(place(latitudeDeg, longitudeDeg), a, b);
    const double x = 0.5 * (a + 1) * m_along, y = 0.5 * (b + 1) * m_along;
    const int i = std::clamp(static_cast<int>(x), 0, m_along - 1), j = std::clamp(static_cast<int>(y), 0, m_along - 1);
    const int c = (side * m_along + j) * m_along + i;
    const double east = x - i - 0.5, north = y - j - 0.5;
    const auto &next = m_next[static_cast<std::size_t>(c)];
    const float fx = static_cast<float>(std::min(std::abs(east), 0.5)), fy = static_cast<float>(std::min(std::abs(north), 0.5));
    return {{c, next[east < 0 ? 0 : 1], next[north < 0 ? 2 : 3]}, {1 - fx - fy, fx, fy}};
}

void Shell::lay(int cell, double groundM, double amount)
{
    m_ground[static_cast<std::size_t>(cell)] = static_cast<float>(groundM);
    m_deep[static_cast<std::size_t>(cell)] = static_cast<float>(amount);
}

void Shell::raise(int cell, double groundM) { m_ground[static_cast<std::size_t>(cell)] = static_cast<float>(groundM); }

void Shell::push(int cell, double eastMps, double northMps)
{
    const std::size_t c = static_cast<std::size_t>(cell);
    const Exact up{m_cx[c], m_cy[c], m_cz[c]}, east = std::abs(up.z) > 0.9999999 ? Exact{0, 1, 0} : unit(cross({0, 0, 1}, up)), north = cross(up, east);
    const double h = static_cast<double>(m_deep[c]);
    m_mx[c] = static_cast<float>(h * (eastMps * east.x + northMps * north.x));
    m_my[c] = static_cast<float>(h * (eastMps * east.y + northMps * north.y));
    m_mz[c] = static_cast<float>(h * (eastMps * east.z + northMps * north.z));
}

void Shell::slide(int cell, double eastMps, double northMps)
{
    if (m_sx.empty())
        m_sx.assign(m_deep.size(), 0.F), m_sy.assign(m_deep.size(), 0.F), m_sz.assign(m_deep.size(), 0.F);
    const std::size_t c = static_cast<std::size_t>(cell);
    const Exact up{m_cx[c], m_cy[c], m_cz[c]}, east = std::abs(up.z) > 0.9999999 ? Exact{0, 1, 0} : unit(cross({0, 0, 1}, up)), north = cross(up, east);
    m_sx[c] = static_cast<float>(eastMps * east.x + northMps * north.x);
    m_sy[c] = static_cast<float>(eastMps * east.y + northMps * north.y);
    m_sz[c] = static_cast<float>(eastMps * east.z + northMps * north.z);
}

void Shell::slideFrom(const Shell &other, double leastAmount, int threads)
{
    if (m_sx.empty())
        m_sx.assign(m_deep.size(), 0.F), m_sy.assign(m_deep.size(), 0.F), m_sz.assign(m_deep.size(), 0.F);
    const float least = static_cast<float>(leastAmount);
    const float *__restrict deep = other.m_deep.data();
    const float *__restrict omx = other.m_mx.data(), *__restrict omy = other.m_my.data(), *__restrict omz = other.m_mz.data();
    float *__restrict sx = m_sx.data(), *__restrict sy = m_sy.data(), *__restrict sz = m_sz.data();
    parallel(threads, cells(), [&](int from, int to) {
        SHELL_VECTOR_LOOP
        for (std::size_t c = static_cast<std::size_t>(from); c < static_cast<std::size_t>(to); ++c)
        {
            const float h = deep[c];
            const float inv = h > least ? 1.F / h : 0.F;
            sx[c] = omx[c] * inv;
            sy[c] = omy[c] * inv;
            sz[c] = omz[c] * inv;
        }
    }, 1024);
}

// Speeds, top level, and optionally the CFL limit in one pass.
double Shell::prepare(const std::vector<float> &deep, const std::vector<float> &mx, const std::vector<float> &my, const std::vector<float> &mz, bool wantLongest, int threads)
{
    const bool air = m_kind == Kind::Air;
    const float *__restrict dp = deep.data(), *__restrict gr = m_ground.data(), *__restrict invA = m_invArea.data();
    const float *__restrict px = mx.data(), *__restrict py = my.data(), *__restrict pz = mz.data();
    float *__restrict lv = m_level.data(), *__restrict vx = m_vx.data(), *__restrict vy = m_vy.data(), *__restrict vz = m_vz.data();
    const std::array<int, 4> *__restrict sides = m_sides.data();
    const float *__restrict eox = m_eOutX.data(), *__restrict eoy = m_eOutY.data(), *__restrict eoz = m_eOutZ.data(), *__restrict el = m_eLongM.data();
    double most = 1e-12;
    std::mutex lock;
    parallel(threads, cells(), [&](int from, int to) {
        if (air)
        {
            SHELL_VECTOR_LOOP
            for (std::size_t c = static_cast<std::size_t>(from); c < static_cast<std::size_t>(to); ++c)
            {
                const float h = dp[c], per = h > kFilmM ? 1.F / h : 0.F;
                vx[c] = px[c] * per, vy[c] = py[c] * per, vz[c] = pz[c] * per;
                lv[c] = gr[c] + kHigh * logOf(std::max(h, 1e-3F));
            }
        }
        else
        {
            SHELL_VECTOR_LOOP
            for (std::size_t c = static_cast<std::size_t>(from); c < static_cast<std::size_t>(to); ++c)
            {
                const float h = dp[c], per = h > kFilmM ? 1.F / h : 0.F;
                vx[c] = px[c] * per, vy[c] = py[c] * per, vz[c] = pz[c] * per;
                lv[c] = gr[c] + h;
            }
        }
        if (wantLongest)
        {
            float here = 0;
            for (std::size_t c = static_cast<std::size_t>(from); c < static_cast<std::size_t>(to); ++c)
            {
                const float wave = air ? kSqrtGas : std::sqrt(kG * dp[c]);
                const float ux = vx[c], uy = vy[c], uz = vz[c];
                float all = 0;
                for (int k : sides[c])
                {
                    const std::size_t e = static_cast<std::size_t>(k);
                    all += el[e] * (std::abs(ux * eox[e] + uy * eoy[e] + uz * eoz[e]) + wave);
                }
                here = std::max(here, all * invA[c]);
            }
            const std::lock_guard hold(lock);
            most = std::max(most, static_cast<double>(here));
        }
    }, 1024);
    return wantLongest ? kShare / most : 0.0;
}

template <Shell::Kind K> void Shell::flows(const std::vector<float> &deep, int threads)
{
    constexpr bool air = K == Kind::Air;
    const float *__restrict dp = deep.data(), *__restrict gr = m_ground.data(), *__restrict lv = m_level.data();
    const float *__restrict vx = m_vx.data(), *__restrict vy = m_vy.data(), *__restrict vz = m_vz.data();
    const float *__restrict eox = m_eOutX.data(), *__restrict eoy = m_eOutY.data(), *__restrict eoz = m_eOutZ.data();
    const float *__restrict ewx = m_eAlongX.data(), *__restrict ewy = m_eAlongY.data(), *__restrict ewz = m_eAlongZ.data();
    const float *__restrict el = m_eLongM.data();
    float *__restrict fa = m_fAmount.data();
    float *__restrict flx = m_fLeftX.data(), *__restrict fly = m_fLeftY.data(), *__restrict flz = m_fLeftZ.data();
    float *__restrict frx = m_fRightX.data(), *__restrict fry = m_fRightY.data(), *__restrict frz = m_fRightZ.data();

    // Contiguous interior east and north edge spans: zero gather, full unit-stride vectorization.
    parallel(threads, static_cast<int>(m_spans.size()), [&](int from, int to) {
        for (int sp = from; sp < to; ++sp)
        {
            const Span s = m_spans[static_cast<std::size_t>(sp)];
            const std::size_t e0 = s.edgeStart, c0 = s.cellStart, n = s.length, st = s.stride;
            if constexpr (!air)
            {
                bool anyWet = false;
                for (std::size_t i = 0; i < n; ++i)
                    if (dp[c0 + i] > kFilmM || dp[c0 + st + i] > kFilmM)
                    {
                        anyWet = true;
                        break;
                    }
                if (!anyWet)
                {
                    std::fill_n(fa + e0, n, 0.F);
                    std::fill_n(flx + e0, n, 0.F), std::fill_n(fly + e0, n, 0.F), std::fill_n(flz + e0, n, 0.F);
                    std::fill_n(frx + e0, n, 0.F), std::fill_n(fry + e0, n, 0.F), std::fill_n(frz + e0, n, 0.F);
                    continue;
                }
            }
            flowBlock<air>(n, dp + c0, dp + c0 - st, dp + c0 + st, dp + c0 + 2 * st, gr + c0, gr + c0 + st,
                           lv + c0, lv + c0 - st, lv + c0 + st, lv + c0 + 2 * st,
                           vx + c0, vy + c0, vz + c0, vx + c0 - st, vy + c0 - st, vz + c0 - st,
                           vx + c0 + st, vy + c0 + st, vz + c0 + st, vx + c0 + 2 * st, vy + c0 + 2 * st, vz + c0 + 2 * st,
                           eox + e0, eoy + e0, eoz + e0, ewx + e0, ewy + e0, ewz + e0, el + e0,
                           fa + e0, flx + e0, fly + e0, flz + e0, frx + e0, fry + e0, frz + e0);
        }
    }, 16);

    // Remaining boundary and cube-seam edges (~5% of total), gathered into 64-wide lanes.
    const std::size_t seamCount = m_edges.size() - m_seamStart;
    if (seamCount == 0)
        return;
    const Edge *__restrict edges = m_edges.data() + m_seamStart;
    parallel(threads, static_cast<int>(seamCount), [&](int from, int to) {
        alignas(32) float hL[kTogether], hBL[kTogether], hR[kTogether], hAR[kTogether], grL[kTogether], grR[kTogether];
        alignas(32) float lvL[kTogether], lvBL[kTogether], lvR[kTogether], lvAR[kTogether];
        alignas(32) float vxL[kTogether], vyL[kTogether], vzL[kTogether], vxBL[kTogether], vyBL[kTogether], vzBL[kTogether];
        alignas(32) float vxR[kTogether], vyR[kTogether], vzR[kTogether], vxAR[kTogether], vyAR[kTogether], vzAR[kTogether];
        for (std::size_t first = static_cast<std::size_t>(from); first < static_cast<std::size_t>(to); first += kTogether)
        {
            const std::size_t n = std::min(kTogether, static_cast<std::size_t>(to) - first);
            const std::size_t e0 = m_seamStart + first;
            for (std::size_t i = 0; i < n; ++i)
            {
                const Edge &e = edges[first + i];
                const std::size_t l = static_cast<std::size_t>(e.left), bl = static_cast<std::size_t>(e.beforeLeft);
                const std::size_t r = static_cast<std::size_t>(e.right), ar = static_cast<std::size_t>(e.afterRight);
                hL[i] = dp[l], hBL[i] = dp[bl], hR[i] = dp[r], hAR[i] = dp[ar];
                grL[i] = gr[l], grR[i] = gr[r];
                lvL[i] = lv[l], lvBL[i] = lv[bl], lvR[i] = lv[r], lvAR[i] = lv[ar];
                vxL[i] = vx[l], vyL[i] = vy[l], vzL[i] = vz[l];
                vxBL[i] = vx[bl], vyBL[i] = vy[bl], vzBL[i] = vz[bl];
                vxR[i] = vx[r], vyR[i] = vy[r], vzR[i] = vz[r];
                vxAR[i] = vx[ar], vyAR[i] = vy[ar], vzAR[i] = vz[ar];
            }
            flowBlock<air>(n, hL, hBL, hR, hAR, grL, grR, lvL, lvBL, lvR, lvAR,
                           vxL, vyL, vzL, vxBL, vyBL, vzBL, vxR, vyR, vzR, vxAR, vyAR, vzAR,
                           eox + e0, eoy + e0, eoz + e0, ewx + e0, ewy + e0, ewz + e0, el + e0,
                           fa + e0, flx + e0, fly + e0, flz + e0, frx + e0, fry + e0, frz + e0);
        }
    }, 256);
}

double Shell::step(double longestSeconds, int threads)
{
    const float dt = static_cast<float>(std::min(longestSeconds, prepare(m_deep, m_mx, m_my, m_mz, true, threads)));
    m_deepThen = m_deep;
    m_mxThen = m_mx, m_myThen = m_my, m_mzThen = m_mz;
    const float *__restrict fa = m_fAmount.data();
    const float *__restrict flx = m_fLeftX.data(), *__restrict fly = m_fLeftY.data(), *__restrict flz = m_fLeftZ.data();
    const float *__restrict frx = m_fRightX.data(), *__restrict fry = m_fRightY.data(), *__restrict frz = m_fRightZ.data();
    const float *__restrict cx = m_cx.data(), *__restrict cy = m_cy.data(), *__restrict cz = m_cz.data(), *__restrict invA = m_invArea.data();
    const float *__restrict dpThen = m_deepThen.data(), *__restrict mxThen = m_mxThen.data(), *__restrict myThen = m_myThen.data(), *__restrict mzThen = m_mzThen.data();
    float *__restrict dp = m_deep.data(), *__restrict mx = m_mx.data(), *__restrict my = m_my.data(), *__restrict mz = m_mz.data();
    const std::array<int, 4> *__restrict sides = m_sides.data();
    const std::uint8_t *__restrict sideMine = m_sideMine.data();
    const float twoTurnDt = static_cast<float>(2 * m_turn) * dt;
    const int along = m_along;
    const std::size_t eastRow = m_eastRowEdges, northBase = m_northBase;
    const auto updateCell = [&](std::size_t c, bool secondHalf) {
        float amount = 0, px = 0, py = 0, pz = 0;
        const std::uint8_t mask = sideMine[c];
        const std::array<int, 4> &s = sides[c];
        for (int j = 0; j < 4; ++j)
        {
            const std::size_t e = static_cast<std::size_t>(s[static_cast<std::size_t>(j)]);
            if ((mask >> j) & 1u)
                amount += fa[e], px += flx[e], py += fly[e], pz += flz[e];
            else
                amount -= fa[e], px += frx[e], py += fry[e], pz += frz[e];
        }
        const float per = dt * invA[c];
        const float upx = cx[c], upy = cy[c], upz = cz[c], qx = mx[c], qy = my[c], qz = mz[c];
        const float spin = twoTurnDt * upz;
        float nx = qx - per * px - spin * (upy * qz - upz * qy);
        float ny = qy - per * py - spin * (upz * qx - upx * qz);
        float nz = qz - per * pz - spin * (upx * qy - upy * qx);
        float h = dp[c] - per * amount;
        if (secondHalf)
        {
            h = 0.5F * (h + dpThen[c]);
            nx = 0.5F * (nx + mxThen[c]), ny = 0.5F * (ny + myThen[c]), nz = 0.5F * (nz + mzThen[c]);
        }
        const float out = nx * upx + ny * upy + nz * upz;
        const float keep = h > kFilmM ? 1.F : 0.F;
        dp[c] = std::max(h, 0.F);
        mx[c] = keep * (nx - out * upx), my[c] = keep * (ny - out * upy), mz[c] = keep * (nz - out * upz);
    };

    // Heun's method: a step, another one from there, and the average.
    for (int half = 0; half < 2; ++half)
    {
        if (half == 1)
            prepare(m_deep, m_mx, m_my, m_mz, false, threads);
        m_kind == Kind::Air ? flows<Kind::Air>(m_deep, threads) : flows<Kind::Water>(m_deep, threads);
        const bool secondHalf = half == 1;
        if (along >= 5)
        {
            // Parallel by cube-face row: interior cells (i in 2..along-3, j in 2..along-3) vectorize with direct edge indexing.
            const int totalRows = 6 * along;
            parallel(threads, totalRows, [&](int fromRow, int toRow) {
                for (int r = fromRow; r < toRow; ++r)
                {
                    const int side = r / along, j = r % along;
                    const std::size_t rowCell = static_cast<std::size_t>(r * along);
                    if (j >= 2 && j <= along - 3)
                    {
                        updateCell(rowCell, secondHalf);
                        updateCell(rowCell + 1, secondHalf);
                        const std::size_t n = static_cast<std::size_t>(along - 4);
                        const std::size_t c0 = rowCell + 2;
                        const std::size_t w0 = static_cast<std::size_t>(r) * eastRow;
                        const std::size_t e0 = w0 + 1;
                        const std::size_t s0 = northBase + static_cast<std::size_t>(side * (along - 3) + (j - 2)) * static_cast<std::size_t>(along) + 2;
                        const std::size_t n0 = s0 + static_cast<std::size_t>(along);
                        if (secondHalf)
                        {
                            SHELL_VECTOR_LOOP
                            for (std::size_t k = 0; k < n; ++k)
                            {
                                const std::size_t c = c0 + k;
                                const float amount = fa[e0 + k] - fa[w0 + k] + fa[n0 + k] - fa[s0 + k];
                                const float px = flx[e0 + k] + frx[w0 + k] + flx[n0 + k] + frx[s0 + k];
                                const float py = fly[e0 + k] + fry[w0 + k] + fly[n0 + k] + fry[s0 + k];
                                const float pz = flz[e0 + k] + frz[w0 + k] + flz[n0 + k] + frz[s0 + k];
                                const float per = dt * invA[c];
                                const float upx = cx[c], upy = cy[c], upz = cz[c], qx = mx[c], qy = my[c], qz = mz[c];
                                const float spin = twoTurnDt * upz;
                                const float nx = 0.5F * (qx - per * px - spin * (upy * qz - upz * qy) + mxThen[c]);
                                const float ny = 0.5F * (qy - per * py - spin * (upz * qx - upx * qz) + myThen[c]);
                                const float nz = 0.5F * (qz - per * pz - spin * (upx * qy - upy * qx) + mzThen[c]);
                                const float h = 0.5F * (dp[c] - per * amount + dpThen[c]);
                                const float out = nx * upx + ny * upy + nz * upz;
                                const float keep = h > kFilmM ? 1.F : 0.F;
                                dp[c] = std::max(h, 0.F);
                                mx[c] = keep * (nx - out * upx), my[c] = keep * (ny - out * upy), mz[c] = keep * (nz - out * upz);
                            }
                        }
                        else
                        {
                            SHELL_VECTOR_LOOP
                            for (std::size_t k = 0; k < n; ++k)
                            {
                                const std::size_t c = c0 + k;
                                const float amount = fa[e0 + k] - fa[w0 + k] + fa[n0 + k] - fa[s0 + k];
                                const float px = flx[e0 + k] + frx[w0 + k] + flx[n0 + k] + frx[s0 + k];
                                const float py = fly[e0 + k] + fry[w0 + k] + fly[n0 + k] + fry[s0 + k];
                                const float pz = flz[e0 + k] + frz[w0 + k] + flz[n0 + k] + frz[s0 + k];
                                const float per = dt * invA[c];
                                const float upx = cx[c], upy = cy[c], upz = cz[c], qx = mx[c], qy = my[c], qz = mz[c];
                                const float spin = twoTurnDt * upz;
                                const float nx = qx - per * px - spin * (upy * qz - upz * qy);
                                const float ny = qy - per * py - spin * (upz * qx - upx * qz);
                                const float nz = qz - per * pz - spin * (upx * qy - upy * qx);
                                const float h = dp[c] - per * amount;
                                const float out = nx * upx + ny * upy + nz * upz;
                                const float keep = h > kFilmM ? 1.F : 0.F;
                                dp[c] = std::max(h, 0.F);
                                mx[c] = keep * (nx - out * upx), my[c] = keep * (ny - out * upy), mz[c] = keep * (nz - out * upz);
                            }
                        }
                        updateCell(rowCell + static_cast<std::size_t>(along - 2), secondHalf);
                        updateCell(rowCell + static_cast<std::size_t>(along - 1), secondHalf);
                    }
                    else
                    {
                        for (int i = 0; i < along; ++i)
                            updateCell(rowCell + static_cast<std::size_t>(i), secondHalf);
                    }
                }
            }, 8);
        }
        else
        {
            parallel(threads, cells(), [&](int from, int to) {
                for (std::size_t c = static_cast<std::size_t>(from); c < static_cast<std::size_t>(to); ++c)
                    updateCell(c, secondHalf);
            }, 1024);
        }
    }
    rub(dt, threads);
    m_seconds += static_cast<double>(dt);
    return static_cast<double>(dt);
}

// Friction, worked out from the speed after rubbing, so that it can stop the layer but never turn it round.
// Water: Manning's law. Air: a share of the speed squared, on air as dense as it is at the ground.
void Shell::rub(float dt, int threads)
{
    const bool air = m_kind == Kind::Air;
    const bool hasSlide = !m_sx.empty();
    const float *__restrict dp = m_deep.data(), *__restrict rg = m_rough.data(), *__restrict ar = m_area.data();
    const float *__restrict sx = hasSlide ? m_sx.data() : nullptr, *__restrict sy = hasSlide ? m_sy.data() : nullptr, *__restrict sz = hasSlide ? m_sz.data() : nullptr;
    float *__restrict mx = m_mx.data(), *__restrict my = m_my.data(), *__restrict mz = m_mz.data();
    std::mutex lock;
    parallel(threads, cells(), [&](int from, int to) {
        double lost = 0;
        if (air)
        {
            const float dtInvHigh = dt * kInvHigh;
            SHELL_VECTOR_LOOP
            for (std::size_t c = static_cast<std::size_t>(from); c < static_cast<std::size_t>(to); ++c)
            {
                const float h = dp[c], n = rg[c];
                const bool active = h > kFilmM && n > 0.F;
                const float safeH = active ? h : 1.F;
                const float per = 1.F / safeH;
                const float ux = hasSlide ? sx[c] : 0.F, uy = hasSlide ? sy[c] : 0.F, uz = hasSlide ? sz[c] : 0.F;
                const float vx = mx[c] * per - ux, vy = my[c] * per - uy, vz = mz[c] * per - uz;
                const float fast2 = vx * vx + vy * vy + vz * vz;
                const float fast = std::sqrt(fast2);
                const float drag = active ? dtInvHigh * fast * n : 0.F;
                const float kept = 1.F / (0.5F + std::sqrt(0.25F + drag));
                if (active)
                {
                    mx[c] = h * (ux + vx * kept), my[c] = h * (uy + vy * kept), mz[c] = h * (uz + vz * kept);
                    lost += 0.5 * static_cast<double>(h * fast2 * (1.F - kept * kept) * ar[c]);
                }
            }
        }
        else
        {
            const float dtG = dt * kG;
            SHELL_VECTOR_LOOP
            for (std::size_t c = static_cast<std::size_t>(from); c < static_cast<std::size_t>(to); ++c)
            {
                const float h = dp[c], n = rg[c];
                const bool active = h > kFilmM && n > 0.F;
                const float safeH = active ? h : 1.F;
                const float per = 1.F / safeH;
                const float ux = hasSlide ? sx[c] : 0.F, uy = hasSlide ? sy[c] : 0.F, uz = hasSlide ? sz[c] : 0.F;
                const float vx = mx[c] * per - ux, vy = my[c] * per - uy, vz = mz[c] * per - uz;
                const float fast2 = vx * vx + vy * vy + vz * vz;
                const float fast = std::sqrt(fast2);
                const float drag = active ? dtG * fast * n * n * per * inverseCubeRoot(safeH) : 0.F;
                const float kept = 1.F / (0.5F + std::sqrt(0.25F + drag));
                if (active)
                {
                    mx[c] = h * (ux + vx * kept), my[c] = h * (uy + vy * kept), mz[c] = h * (uz + vz * kept);
                    lost += 0.5 * static_cast<double>(h * fast2 * (1.F - kept * kept) * ar[c]);
                }
            }
        }
        const std::lock_guard hold(lock);
        m_rubbedJ += lost * (air ? 1 : kSeaWater);
    }, 1024);
}

double Shell::eastMps(int cell) const
{
    const std::size_t c = static_cast<std::size_t>(cell);
    const float h = m_deep[c], flat = std::hypot(m_cx[c], m_cy[c]);
    return h > kFilmM && flat > 1e-6F ? static_cast<double>((m_my[c] * m_cx[c] - m_mx[c] * m_cy[c]) / (flat * h)) : 0;
}

double Shell::northMps(int cell) const
{
    const std::size_t c = static_cast<std::size_t>(cell);
    const float h = m_deep[c], flat = std::hypot(m_cx[c], m_cy[c]);
    return h > kFilmM ? static_cast<double>(m_mz[c] / (std::max(flat, 1e-6F) * h)) : 0;
}

double Shell::speedMps(int cell) const
{
    const std::size_t c = static_cast<std::size_t>(cell);
    return m_deep[c] > kFilmM ? static_cast<double>(std::sqrt(m_mx[c] * m_mx[c] + m_my[c] * m_my[c] + m_mz[c] * m_mz[c]) / m_deep[c]) : 0;
}

double Shell::total() const
{
    double sum = 0;
    for (std::size_t c = 0; c < m_deep.size(); ++c)
        sum += static_cast<double>(m_deep[c]) * static_cast<double>(m_area[c]);
    return sum;
}

double Shell::movingJ() const
{
    double sum = 0;
    for (std::size_t c = 0; c < m_deep.size(); ++c)
        if (m_deep[c] > kFilmM)
            sum += 0.5 * static_cast<double>(m_area[c]) * static_cast<double>((m_mx[c] * m_mx[c] + m_my[c] * m_my[c] + m_mz[c] * m_mz[c]) / m_deep[c]);
    return sum * (m_kind == Kind::Air ? 1 : kSeaWater);
}

double Shell::liftedJ() const
{
    double sum = 0;
    for (std::size_t c = 0; c < m_deep.size(); ++c)
    {
        const double h = static_cast<double>(m_deep[c]), z = static_cast<double>(m_ground[c]), area = static_cast<double>(m_area[c]);
        // Air: the work to press it together at one temperature, and its height.
        sum += area * (m_kind == Kind::Air ? kGround * h * (z + kAirM * std::log(std::max(h, 1e-3) / 10333)) : kSeaWater * kGround * h * (z + 0.5 * h));
    }
    return sum;
}
} // namespace impact
