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
#include <cmath>
#include <cstdint>
#include <map>
#include <mutex>
#include <numbers>
#include <utility>

namespace impact
{
namespace
{
constexpr double kDeg = std::numbers::pi / 180;
constexpr float kG = static_cast<float>(Shell::kGround), kHigh = static_cast<float>(Shell::kAirM), kGas = kG * kHigh;
constexpr float kFilmM = 0.02F;  // water thinner than this lies still
constexpr float kThinM = 0.5F;   // next to water thinner than this no slopes are drawn
constexpr double kShare = 0.9;   // of a cell's content that may leave it in a step, counted with the fastest waves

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
} // namespace

Shell::Shell(Kind kind, int along) : m_kind(kind), m_along(along)
{
    const auto index = [along](int side, int i, int j) { return (side * along + j) * along + i; };
    const std::size_t count = static_cast<std::size_t>(6 * along * along);
    m_centre.resize(count), m_area.resize(count), m_next.resize(count), m_sides.resize(count);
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
                m_centre[s] = {static_cast<float>(middle.x), static_cast<float>(middle.y), static_cast<float>(middle.z)};
                m_area[s] = static_cast<float>(metres * metres * (triangle(p[0], p[1], p[2]) + triangle(p[0], p[2], p[3])));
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
    for (std::size_t c = 0; c < count; ++c)
        for (std::size_t k = 0; k < 4; ++k)
        {
            const int me = static_cast<int>(c), other = m_next[c][k];
            if (other < me)
                continue;
            const auto &theirs = m_next[static_cast<std::size_t>(other)];
            // At the corners of the cube two cells can meet along one edge only, so the first match is the right one.
            const std::size_t back = static_cast<std::size_t>(std::find(theirs.begin(), theirs.end(), me) - theirs.begin());
            const Side &line = ring[c][k];
            const Exact here{m_centre[c].x, m_centre[c].y, m_centre[c].z}, there{m_centre[static_cast<std::size_t>(other)].x, m_centre[static_cast<std::size_t>(other)].y, m_centre[static_cast<std::size_t>(other)].z};
            Exact out = unit(cross(line.a, line.b));
            if (dot(out, plus(there, here, -1)) < 0)
                out = {-out.x, -out.y, -out.z};
            const Exact t = cross(unit(plus(line.a, line.b)), out);
            Edge e;
            e.left = me, e.right = other, e.beforeLeft = m_next[c][k ^ 1], e.afterRight = theirs[back ^ 1];
            e.out = {static_cast<float>(out.x), static_cast<float>(out.y), static_cast<float>(out.z)};
            e.along = {static_cast<float>(t.x), static_cast<float>(t.y), static_cast<float>(t.z)};
            e.longM = static_cast<float>(metres * 2 * std::asin(0.5 * std::sqrt(dot(plus(line.a, line.b, -1), plus(line.a, line.b, -1)))));
            m_sides[c][k] = m_sides[static_cast<std::size_t>(other)][back] = static_cast<int>(m_edges.size());
            m_edges.push_back(e);
        }
    m_ground.assign(count, 0.F), m_deep.assign(count, 0.F), m_rough.assign(count, 0.F), m_level.assign(count, 0.F), m_deepThen.assign(count, 0.F);
    m_moving.assign(count, {}), m_speed.assign(count, {}), m_movingThen.assign(count, {});
    m_flow.assign(m_edges.size(), {});
}

double Shell::latitude(int cell) const { return std::asin(std::clamp(static_cast<double>(m_centre[static_cast<std::size_t>(cell)].z), -1.0, 1.0)) / kDeg; }
double Shell::longitude(int cell) const { return std::atan2(static_cast<double>(m_centre[static_cast<std::size_t>(cell)].y), static_cast<double>(m_centre[static_cast<std::size_t>(cell)].x)) / kDeg; }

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
    const Exact up{m_centre[c].x, m_centre[c].y, m_centre[c].z}, east = std::abs(up.z) > 0.9999999 ? Exact{0, 1, 0} : unit(cross({0, 0, 1}, up)), north = cross(up, east);
    const double h = static_cast<double>(m_deep[c]);
    m_moving[c] = {static_cast<float>(h * (eastMps * east.x + northMps * north.x)), static_cast<float>(h * (eastMps * east.y + northMps * north.y)), static_cast<float>(h * (eastMps * east.z + northMps * north.z))};
}

void Shell::slide(int cell, double eastMps, double northMps)
{
    if (m_slide.empty())
        m_slide.assign(m_deep.size(), {});
    const std::size_t c = static_cast<std::size_t>(cell);
    const Exact up{m_centre[c].x, m_centre[c].y, m_centre[c].z}, east = std::abs(up.z) > 0.9999999 ? Exact{0, 1, 0} : unit(cross({0, 0, 1}, up)), north = cross(up, east);
    m_slide[c] = {static_cast<float>(eastMps * east.x + northMps * north.x), static_cast<float>(eastMps * east.y + northMps * north.y), static_cast<float>(eastMps * east.z + northMps * north.z)};
}

// Speeds, and the level of the top: for air, of the height at which it would weigh one kilogram.
void Shell::prepare(const std::vector<float> &deep, const std::vector<Vec> &moving, int threads)
{
    const bool air = m_kind == Kind::Air;
    parallel(threads, cells(), [&](int from, int to) {
        for (std::size_t c = static_cast<std::size_t>(from); c < static_cast<std::size_t>(to); ++c)
        {
            const float h = deep[c], per = h > kFilmM ? 1 / h : 0.F;
            m_speed[c] = {moving[c].x * per, moving[c].y * per, moving[c].z * per};
            m_level[c] = m_ground[c] + (air ? kHigh * std::log(std::max(h, 1e-3F)) : h);
        }
    }, 1024);
}

double Shell::longest() const
{
    double most = 1e-12;
    for (std::size_t c = 0; c < m_deep.size(); ++c)
    {
        const float h = m_deep[c], wave = m_kind == Kind::Air ? std::sqrt(kGas) : std::sqrt(kG * h);
        float all = 0;
        for (int k : m_sides[c])
        {
            const Edge &e = m_edges[static_cast<std::size_t>(k)];
            all += e.longM * (std::abs(m_speed[c].x * e.out.x + m_speed[c].y * e.out.y + m_speed[c].z * e.out.z) + wave);
        }
        most = std::max(most, static_cast<double>(all / m_area[c]));
    }
    return kShare / most;
}

template <Shell::Kind K> void Shell::flows(const std::vector<float> &deep, const std::vector<Vec> &, int threads)
{
    constexpr bool air = K == Kind::Air;
    parallel(threads, static_cast<int>(m_edges.size()), [&](int from, int to) {
        for (std::size_t k = static_cast<std::size_t>(from); k < static_cast<std::size_t>(to); ++k)
        {
            const Edge &e = m_edges[k];
            const std::size_t l = static_cast<std::size_t>(e.left), r = static_cast<std::size_t>(e.right), ll = static_cast<std::size_t>(e.beforeLeft), rr = static_cast<std::size_t>(e.afterRight);
            const float hl = deep[l], hr = deep[r];
            Flow &flow = m_flow[k];
            if (!air && hl <= kFilmM && hr <= kFilmM)
            {
                flow = {};
                continue;
            }
            // What stands on both sides of the edge: straight lines between the middles, but for the shore.
            const auto side = [&](std::size_t me, std::size_t before, std::size_t after, float &h, float &z, Vec &v) {
                h = deep[me], z = m_ground[me], v = m_speed[me];
                if (!air && std::min({h, deep[before], deep[after]}) < kThinM)
                    return;
                const auto reach = [](float a, float b, float c) { return half(b - a, c - b); };
                const float up = reach(deep[before], h, deep[after]), level = reach(m_level[before], m_level[me], m_level[after]);
                const float h1 = h + up;
                z = air ? z + level - kHigh * std::log(h1 / h) : z + level - up;
                h = h1;
                const Vec &a = m_speed[before], &b = m_speed[me], &c = m_speed[after];
                v = {b.x + reach(a.x, b.x, c.x), b.y + reach(a.y, b.y, c.y), b.z + reach(a.z, b.z, c.z)};
            };
            float h1 = 0, z1 = 0, h2 = 0, z2 = 0;
            Vec v1, v2;
            side(l, ll, r, h1, z1, v1);
            side(r, rr, l, h2, z2, v2);
            // Above the higher ground of the two [Audusse, Eqs. 2.9 and 2.10].
            const float wall = std::max(z1, z2);
            const float a = air ? h1 * std::exp((z1 - wall) / kHigh) : std::max(h1 + z1 - wall, 0.F), b = air ? h2 * std::exp((z2 - wall) / kHigh) : std::max(h2 + z2 - wall, 0.F);
            const auto pressure = [](float h) { return air ? kGas * h : 0.5F * kG * h * h; };
            const float u1 = v1.x * e.out.x + v1.y * e.out.y + v1.z * e.out.z, u2 = v2.x * e.out.x + v2.y * e.out.y + v2.z * e.out.z;
            const float t1 = v1.x * e.along.x + v1.y * e.along.y + v1.z * e.along.z, t2 = v2.x * e.along.x + v2.y * e.along.y + v2.z * e.along.z;
            float mass = 0, across = 0;
            if (a > 0 || b > 0)
            {
                const float c1 = air ? std::sqrt(kGas) : std::sqrt(kG * a), c2 = air ? c1 : std::sqrt(kG * b);
                float slow = 0, fast = 0;
                if (!air && a <= 0)
                    slow = u2 - 2 * c2, fast = u2 + c2;
                else if (!air && b <= 0)
                    slow = u1 - c1, fast = u1 + 2 * c1;
                else
                {
                    const float s1 = std::sqrt(a), s2 = std::sqrt(b), mean = (s1 * u1 + s2 * u2) / (s1 + s2), wave = air ? c1 : std::sqrt(0.5F * kG * (a + b));
                    slow = std::min(u1 - c1, mean - wave), fast = std::max(u2 + c2, mean + wave);
                }
                const float m1 = a * u1, m2 = b * u2, p1 = m1 * u1 + pressure(a), p2 = m2 * u2 + pressure(b);
                if (slow >= 0)
                    mass = m1, across = p1;
                else if (fast <= 0)
                    mass = m2, across = p2;
                else
                {
                    const float per = 1 / (fast - slow);
                    mass = (fast * m1 - slow * m2 + slow * fast * (b - a)) * per;
                    across = (fast * p1 - slow * p2 + slow * fast * (m2 - m1)) * per;
                }
            }
            const float carried = mass * (mass > 0 ? t1 : t2);
            flow.amount = mass * e.longM;
            flow.push = {(across * e.out.x + carried * e.along.x) * e.longM, (across * e.out.y + carried * e.along.y) * e.longM, (across * e.out.z + carried * e.along.z) * e.longM};
            // The ground pushes back, both in the step at the edge and on the slope up to it [Audusse, Eqs. 4.7 to 4.11]. The
            // pressure in the middle is the same all round and is left out, so that still water is still to the last digit.
            const auto rest = [&](float h, float at, float zAt, float hIn, float zIn) {
                const float slope = zAt - zIn;
                float mean = 0.5F * (at + hIn);
                if (air)
                {
                    const float ratio = at / hIn - 1; // the mean of the barometric formula
                    mean = std::abs(ratio) < 1e-3F ? mean : hIn * ratio / std::log1p(ratio);
                }
                return pressure(at) - pressure(h) - pressure(hIn) + kG * mean * slope;
            };
            flow.onLeft = rest(a, h1, z1, hl, m_ground[l]) * e.longM;
            flow.onRight = rest(b, h2, z2, hr, m_ground[r]) * e.longM;
        }
    }, 1024);
}

double Shell::step(double longestSeconds, int threads)
{
    prepare(m_deep, m_moving, threads);
    const float dt = static_cast<float>(std::min(longestSeconds, longest()));
    m_deepThen = m_deep;
    m_movingThen = m_moving;
    // Heun's method: a step, another one from there, and the average.
    for (int half = 0; half < 2; ++half)
    {
        if (half == 1)
            prepare(m_deep, m_moving, threads);
        m_kind == Kind::Air ? flows<Kind::Air>(m_deep, m_moving, threads) : flows<Kind::Water>(m_deep, m_moving, threads);
        parallel(threads, cells(), [&](int from, int to) {
            for (std::size_t c = static_cast<std::size_t>(from); c < static_cast<std::size_t>(to); ++c)
            {
                float amount = 0;
                Vec push;
                for (int k : m_sides[c])
                {
                    const Edge &e = m_edges[static_cast<std::size_t>(k)];
                    const Flow &f = m_flow[static_cast<std::size_t>(k)];
                    const bool mine = e.left == static_cast<int>(c);
                    const float sign = mine ? 1.F : -1.F, on = mine ? f.onLeft : f.onRight;
                    amount += sign * f.amount;
                    push.x += sign * (f.push.x + on * e.out.x), push.y += sign * (f.push.y + on * e.out.y), push.z += sign * (f.push.z + on * e.out.z);
                }
                const float per = dt / m_area[c];
                const Vec up = m_centre[c], q = m_moving[c];
                const float spin = static_cast<float>(2 * m_turn) * up.z * dt;
                // The force of the turning ground, to the right in the north: -f (up x q).
                Vec next = {q.x - per * push.x - spin * (up.y * q.z - up.z * q.y), q.y - per * push.y - spin * (up.z * q.x - up.x * q.z), q.z - per * push.z - spin * (up.x * q.y - up.y * q.x)};
                float h = m_deep[c] - per * amount;
                if (half == 1)
                {
                    h = 0.5F * (h + m_deepThen[c]);
                    next = {0.5F * (next.x + m_movingThen[c].x), 0.5F * (next.y + m_movingThen[c].y), 0.5F * (next.z + m_movingThen[c].z)};
                }
                const float out = next.x * up.x + next.y * up.y + next.z * up.z;
                m_deep[c] = std::max(h, 0.F);
                m_moving[c] = h > kFilmM ? Vec{next.x - out * up.x, next.y - out * up.y, next.z - out * up.z} : Vec{};
            }
        }, 1024);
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
    std::mutex lock;
    parallel(threads, cells(), [&](int from, int to) {
        double lost = 0;
        for (std::size_t c = static_cast<std::size_t>(from); c < static_cast<std::size_t>(to); ++c)
        {
            const float h = m_deep[c], n = m_rough[c];
            if (!(h > kFilmM) || n <= 0)
                continue;
            const float per = 1 / h;
            const Vec under = m_slide.empty() ? Vec{} : m_slide[c];
            const Vec v = {m_moving[c].x * per - under.x, m_moving[c].y * per - under.y, m_moving[c].z * per - under.z};
            const float fast = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
            const float drag = dt * fast * (air ? n / kHigh : kG * n * n * per / std::cbrt(h));
            const float kept = 1 / (0.5F + std::sqrt(0.25F + drag));
            m_moving[c] = {h * (under.x + v.x * kept), h * (under.y + v.y * kept), h * (under.z + v.z * kept)};
            lost += 0.5 * static_cast<double>(h * fast * fast * (1 - kept * kept) * m_area[c]);
        }
        const std::lock_guard hold(lock);
        m_rubbedJ += lost * (air ? 1 : kSeaWater);
    }, 1024);
}

double Shell::eastMps(int cell) const
{
    const std::size_t c = static_cast<std::size_t>(cell);
    const float h = m_deep[c], flat = std::hypot(m_centre[c].x, m_centre[c].y);
    return h > kFilmM && flat > 1e-6F ? static_cast<double>((m_moving[c].y * m_centre[c].x - m_moving[c].x * m_centre[c].y) / (flat * h)) : 0;
}

double Shell::northMps(int cell) const
{
    const std::size_t c = static_cast<std::size_t>(cell);
    const float h = m_deep[c], flat = std::hypot(m_centre[c].x, m_centre[c].y);
    return h > kFilmM ? static_cast<double>(m_moving[c].z / (std::max(flat, 1e-6F) * h)) : 0;
}

double Shell::speedMps(int cell) const
{
    const std::size_t c = static_cast<std::size_t>(cell);
    return m_deep[c] > kFilmM ? static_cast<double>(std::sqrt(m_moving[c].x * m_moving[c].x + m_moving[c].y * m_moving[c].y + m_moving[c].z * m_moving[c].z) / m_deep[c]) : 0;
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
            sum += 0.5 * static_cast<double>(m_area[c]) * static_cast<double>((m_moving[c].x * m_moving[c].x + m_moving[c].y * m_moving[c].y + m_moving[c].z * m_moving[c].z) / m_deep[c]);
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
