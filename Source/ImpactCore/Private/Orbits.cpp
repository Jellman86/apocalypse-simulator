#include "ImpactCore/Orbits.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <random>

namespace impact
{
namespace
{
constexpr double kOrbitRad = 3.14159265358979323846 / 180;
constexpr double kKmSAuDay = 1000 * kDayS / kAuM; // au a day in one kilometre a second

// Masses from the pull of each on the others, with their moons: DE440, https://ssd.jpl.nasa.gov/astro_par.html. km3/s2
constexpr double kSunKm3S2 = 132712440041.279419;
// Mean radii: https://ssd.jpl.nasa.gov/planets/phys_par.html, and of the Sun: IAU 2015 resolution B3.
constexpr WorldFacts kFacts[kWorlds] = {{"Sun", 1, 695700}, {"Mercury", 22031.868551 / kSunKm3S2, 2439.4}, {"Venus", 324858.592 / kSunKm3S2, 6051.8}, {"Earth", 398600.435507 / kSunKm3S2, 6371.0084},
    {"Mars", 42828.375816 / kSunKm3S2, 3389.5}, {"Jupiter", 126712764.1 / kSunKm3S2, 69911}, {"Saturn", 37940584.8418 / kSunKm3S2, 58232}, {"Uranus", 5794556.4 / kSunKm3S2, 25362},
    {"Neptune", 6836527.10058 / kSunKm3S2, 24622}, {"Moon", 4902.800118 / kSunKm3S2, 1737.4}, {"Visitor", 0, 0}};

struct Motion
{
    Space at, moves;
};

// Noon on 1 January 2000, seen from the middle of all mass: JPL Horizons, https://ssd.jpl.nasa.gov/horizons/, read on 28 December 2026.
constexpr Motion kNoon2000[kWorlds - 1] = {
    {{-0.007137179161607904, -0.002795997495567612, 0.0002062985061910257}, {5.378460339618783e-06, -7.406916207973516e-06, -9.43429343213747e-08}},
    {{-0.1372307845370601, -0.450083615630924, -0.02439200845186075}, {0.02137177412835578, -0.006455396660044872, -0.002487957757771483}},
    {{-0.7254394755069969, -0.03545030569537367, 0.04122048053303724}, {0.0008034959761149407, -0.02030262561844178, -0.0003235458586621571}},
    {{-0.1842722784343177, 0.964445689270963, 0.0002022132246085051}, {-0.01720224660838933, -0.003166189060532839, 1.064592514002072e-08}},
    {{1.383578742584679, -0.01621231564790753, -0.03426136426966323}, {0.0006768779813732038, 0.01517984117494233, 0.0003015574196696519}},
    {{3.994039981964449, 2.935780109470535, -0.1015789781275531}, {-0.004562935066413099, 0.006435799094013335, 7.548517732342305e-05}},
    {{6.399271680371201, 6.567193619416989, -0.3688701277386623}, {-0.004286973413503631, 0.003882908781806891, 0.0001028535064646593}},
    {{14.42471943522018, -13.73711746626653, -0.2379353892930592}, {0.002683484051759769, 0.002665288979504713, -2.486640648937235e-05}},
    {{16.80490978889128, -24.99455888678026, 0.1274291784264387}, {0.002584652719387356, 0.001769493903808153, -9.600395792023743e-05}},
    {{-0.1862215600840044, 0.9626075632308897, 0.000444671198490556}, {-0.01683057613107253, -0.003588367637063646, -6.634893538849906e-06}}};

int id(World world) { return static_cast<int>(world); }

using Vectors = std::array<Space, kWorlds>;

void pulls(const Vectors &at, const std::array<double, kWorlds> &pull, Vectors &out)
{
    out = {};
    for (int i = 0; i < kWorlds; ++i)
        for (int j = i + 1; j < kWorlds; ++j)
        {
            if (pull[i] <= 0 || pull[j] <= 0) // not there
                continue;
            const Space to = at[j] - at[i];
            const double d2 = dot(to, to), by = 1 / (d2 * std::sqrt(d2));
            out[i] = out[i] + to * (by * pull[j]);
            out[j] = out[j] - to * (by * pull[i]);
        }
}

// To the middle of all mass, at rest.
void settle(Bodies &b)
{
    Space middle, drift;
    double all = 0;
    for (int i = 0; i < kWorlds; ++i)
        middle = middle + b.at[i] * b.pull[i], drift = drift + b.moves[i] * b.pull[i], all += b.pull[i];
    for (int i = 0; i < kWorlds; ++i)
        b.at[i] = b.at[i] - middle * (1 / all), b.moves[i] = b.moves[i] - drift * (1 / all);
}

// Everything this many days later, or earlier for less than zero: with all speeds turned round, gravity runs backwards.
void travel(Bodies &b, double days, double error = 1e-11)
{
    const double way = days < 0 ? -1 : 1;
    for (Space &v : b.moves)
        v = v * way;
    Gravity gravity(error);
    for (double left = days * way; left > 1e-12;)
        left -= gravity.step(b, left);
    for (Space &v : b.moves)
        v = v * way;
}

// The star on its open orbit around the Sun, this long before it is closest. Moments when it is farther than `farAu` on the way in.
double daysFrom(const PassingStar &star, double farAu)
{
    const double pull = kSunPull * (1 + star.massSuns), v = star.speedKmS * kKmSAuDay, a = pull / (v * v), e = 1 + star.closestAu / a;
    const double way = std::acosh(std::max(1.0, (farAu / a + 1) / e));
    return (e * std::sinh(way) - way) * std::sqrt(a * a * a / pull);
}

Motion visitorAt(const PassingStar &star, double days) // days after it is closest, less than zero on the way in
{
    const double pull = kSunPull * (1 + star.massSuns), v = star.speedKmS * kKmSAuDay, a = pull / (v * v), e = 1 + star.closestAu / a;
    const double mean = days * std::sqrt(pull / (a * a * a));
    double way = std::asinh(mean / e);
    for (int i = 0; i < 60; ++i)
    {
        const double by = (mean - e * std::sinh(way) + way) / (e * std::cosh(way) - 1);
        way += std::clamp(by, -1.0, 1.0);
        if (std::abs(by) < 1e-15)
            break;
    }
    const double flat = std::sqrt(e * e - 1), r = a * (e * std::cosh(way) - 1), rate = std::sqrt(pull * a) / r;
    const double x = a * (e - std::cosh(way)), y = a * flat * std::sinh(way), dx = -rate * std::sinh(way), dy = rate * flat * std::cosh(way);
    // On the way in, long before, it lies in the direction (-1, -flat) / e of the orbit's own axes. `side` stands at right angles to where it
    // comes from, and the nearest point lies on that side.
    const double lon = star.fromLongitudeDeg * kOrbitRad, lat = star.fromLatitudeDeg * kOrbitRad, turn = star.turnDeg * kOrbitRad;
    const Space from{std::cos(lat) * std::cos(lon), std::cos(lat) * std::sin(lon), std::sin(lat)};
    const Space north{-std::sin(lat) * std::cos(lon), -std::sin(lat) * std::sin(lon), std::cos(lat)}, ahead{-std::sin(lon), std::cos(lon), 0};
    const Space side = north * std::cos(turn) + ahead * std::sin(turn);
    const Space p = from * (-1 / e) + side * (flat / e), q = from * (-flat / e) + side * (-1 / e);
    return {p * x + q * y, p * dx + q * dy};
}
} // namespace

double length(const Space &a) { return std::sqrt(dot(a, a)); }

const WorldFacts &factsOf(World world) { return kFacts[id(world)]; }

Bodies solarSystem(double day)
{
    // Every 500 days once, and from the nearest of those the rest of the way.
    constexpr double kApart = 500;
    static std::mutex busy;
    static std::map<int, Bodies> known;
    const int nearest = static_cast<int>(std::lround(day / kApart));
    Bodies b;
    {
        const std::lock_guard<std::mutex> lock(busy);
        if (known.empty())
        {
            for (int i = 0; i < kWorlds - 1; ++i)
                b.at[i] = kNoon2000[i].at, b.moves[i] = kNoon2000[i].moves;
            for (int i = 0; i < kWorlds; ++i)
                b.pull[i] = kSunPull * kFacts[i].massSuns;
            settle(b);
            known[0] = b;
        }
        for (const int way : {-1, 1})
            for (int n = way; n * way <= nearest * way; n += way)
                if (!known.count(n))
                    known[n] = known[n - way], travel(known[n], way * kApart);
        b = known[nearest];
    }
    travel(b, day - nearest * kApart);
    return b;
}

StarFacts starOf(const PassingStar &star)
{
    // Eker et al. 2018, https://arxiv.org/abs/1807.02568, Tables 4 and 5: measured in pairs of stars from 0.179 to 31 suns.
    StarFacts s;
    const double m = star.massSuns, power = std::log10(m);
    if (!star.shines || m < 0.08)
        return {0, m > 0 ? 0.1 : 0, 0};
    s.light = std::pow(10, m <= 0.45 ? 2.028 * power - 0.976 : m <= 0.72 ? 4.572 * power - 0.102 : m <= 1.05 ? 5.743 * power - 0.007 : m <= 2.4 ? 4.329 * power + 0.010 : m <= 7 ? 3.967 * power + 0.093 : 2.865 * power + 1.105);
    if (m <= 1.5)
    {
        s.radiusSuns = 0.438 * m * m + 0.479 * m + 0.075;
        s.kelvin = 5772 * std::pow(s.light / (s.radiusSuns * s.radiusSuns), 0.25);
    }
    else
    {
        s.kelvin = std::pow(10, -0.170 * power * power + 0.888 * power + 3.671);
        s.radiusSuns = std::sqrt(s.light) * std::pow(5772 / s.kelvin, 2);
    }
    return s;
}

Lamp lampOf(const Bodies &b, World world, double light)
{
    const Space to = b.at[id(world)] - b.at[id(World::Earth)];
    const double far = length(to), tilt = 23.4392911 * kOrbitRad; // the axis leans away from longitude 270
    return {light / (far * far), std::asin(std::clamp((to.y * std::sin(tilt) + to.z * std::cos(tilt)) / far, -1.0, 1.0)) / kOrbitRad};
}

double magnitudeOf(double share) { return -26.74 - 2.5 * std::log10(share); }

double tideOf(const Bodies &b, World world)
{
    const auto pull = [](double mass, double far) { return mass / (far * far * far); };
    return pull(b.pull[id(world)], length(b.at[id(world)] - b.at[id(World::Earth)])) / pull(kSunPull * factsOf(World::Moon).massSuns, 384400e3 / kAuM);
}

OrbitShape orbitOf(const Bodies &b, World world, World around)
{
    const Space r = b.at[id(world)] - b.at[id(around)], v = b.moves[id(world)] - b.moves[id(around)];
    const double pull = b.pull[id(world)] + b.pull[id(around)], far = length(r), over = dot(v, v) / 2 - pull / far;
    const Space spin{r.y * v.z - r.z * v.y, r.z * v.x - r.x * v.z, r.x * v.y - r.y * v.x};
    OrbitShape o;
    o.halfAxisAu = -pull / (2 * over);
    o.oval = std::sqrt(std::max(0.0, 1 + 2 * over * dot(spin, spin) / (pull * pull)));
    o.closestAu = dot(spin, spin) / (pull * (1 + o.oval));
    o.closed = over < 0;
    if (o.closed)
    {
        o.farthestAu = o.halfAxisAu * (1 + o.oval);
        o.years = 2 * 180 * kOrbitRad * std::sqrt(o.halfAxisAu * o.halfAxisAu * o.halfAxisAu / pull) / 365.25;
    }
    return o;
}

double energy(const Bodies &b)
{
    double all = 0;
    for (int i = 0; i < kWorlds; ++i)
    {
        all += 0.5 * b.pull[i] * dot(b.moves[i], b.moves[i]);
        for (int j = i + 1; j < kWorlds; ++j)
            if (b.pull[i] > 0 && b.pull[j] > 0)
                all -= b.pull[i] * b.pull[j] / length(b.at[i] - b.at[j]);
    }
    return all; // times G
}

// Small equal leaps (Verlet), 2, 4, 6 ... of them for the same step, and from those the answer for endlessly many: Bulirsch & Stoer 1966,
// https://doi.org/10.1007/BF02165234, with the rule of Störmer for forces that depend on the place alone, as in Hairer, Nørsett & Wanner 1993, II.14.
double Gravity::step(Bodies &b, double most)
{
    constexpr int kRows = 8;
    double h = std::min(m_next, most);
    Vectors first;
    pulls(b.at, b.pull, first);
    for (int tries = 0;; ++tries)
    {
        std::array<std::array<Vectors, 2>, kRows> table;
        double error = 1e300;
        int row = 0;
        for (; row < kRows; ++row)
        {
            const int leaps = 2 * (row + 1);
            const double dt = h / leaps;
            Vectors at = b.at, moves = b.moves, pull = first;
            for (int n = 0; n < leaps; ++n)
            {
                for (int i = 0; i < kWorlds; ++i)
                    moves[i] = moves[i] + pull[i] * (dt / 2), at[i] = at[i] + moves[i] * dt;
                pulls(at, b.pull, pull);
                for (int i = 0; i < kWorlds; ++i)
                    moves[i] = moves[i] + pull[i] * (dt / 2);
            }
            // Neville's scheme in the square of the leap, in place: table[k] holds the entry k columns to the right.
            std::array<Vectors, 2> now{at, moves}, before;
            error = 0;
            for (int k = 0; k < row; ++k)
            {
                before = table[k];
                table[k] = now;
                const double ratio = static_cast<double>(leaps) / (2 * (row - k)), by = 1 / (ratio * ratio - 1);
                const bool last = k == row - 1;
                for (int part = 0; part < 2; ++part)
                    for (int i = 0; i < kWorlds; ++i)
                    {
                        const Space change = (now[part][i] - before[part][i]) * by;
                        now[part][i] = now[part][i] + change;
                        if (last)
                            error = std::max(error, length(change) / (part ? length(moves[i]) + 1e-4 : length(at[i]) + 1e-3));
                    }
            }
            table[row] = now;
            if (row >= 3 && error < m_error)
                break;
        }
        if (row < kRows || tries > 60)
        {
            row = std::min(row, kRows - 1);
            b.at = table[row][0], b.moves = table[row][1];
            m_next = h * (row <= 4 ? 1.6 : row == 5 ? 1.15 : row == 6 ? 0.9 : 0.6);
            return h;
        }
        h *= std::clamp(0.8 * std::pow(m_error / error, 1.0 / (2 * kRows - 1)), 0.1, 0.6);
    }
}

Passage::Passage(const PassingStar &star)
    : m_star(star)
{
    // Far enough out that its pull on the Earth hardly differs from its pull on the Sun.
    const double far = std::max({40.0, 12 * star.closestAu, 40 * std::cbrt(star.massSuns)});
    m_closest = daysFrom(star, far);
    m_startDay = star.day - m_closest;
    Bodies b = solarSystem(m_startDay);
    const Motion m = visitorAt(star, -m_closest);
    const int visitor = id(World::Visitor), sun = id(World::Sun);
    b.pull[visitor] = kSunPull * star.massSuns;
    b.at[visitor] = b.at[sun] + m.at, b.moves[visitor] = b.moves[sun] + m.moves;
    settle(b);
    m_pull = b.pull;
    m_days = {0};
    m_moments = {{b.at, b.moves}};
}

void Passage::reach(double days)
{
    const double solid = 1000 / kAuM;
    // A dark visitor is a black hole, or a planet about as large as Jupiter.
    const double visitor = m_star.massSuns < 0.08 ? 69911 : m_star.shines ? 695700 * starOf(m_star).radiusSuns : 0;
    while (reached() < days && m_hit == World::Earth)
    {
        Bodies b;
        b.at = m_moments.back().at, b.moves = m_moments.back().moves, b.pull = m_pull;
        const Bodies before = b;
        const double took = m_gravity.step(b, std::max(1e-6, std::min(8.0, days - reached())));
        m_days.push_back(reached() + took);
        m_moments.push_back({b.at, b.moves});
        for (int i = 0; i < kWorlds; ++i)
            if (i != id(World::Earth) && m_pull[i] > 0)
            {
                const double touch = ((i == id(World::Visitor) ? visitor : kFacts[i].radiusKm) + 6371) * solid;
                // It came nearer at the start of this step and goes away at its end, so the nearest point of the orbit lies between.
                const int earth = id(World::Earth);
                const auto parts = [&](const Bodies &of) { return dot(of.at[i] - of.at[earth], of.moves[i] - of.moves[earth]) > 0; };
                if (length(b.at[i] - b.at[earth]) < touch || (!parts(before) && parts(b) && orbitOf(b, World::Earth, static_cast<World>(i)).closestAu < touch))
                    m_hit = static_cast<World>(i), m_hitDays = reached();
            }
    }
}

Bodies Passage::at(double days) const
{
    Bodies b;
    b.pull = m_pull;
    const double when = std::clamp(days, 0.0, reached());
    const size_t next = std::clamp<size_t>(static_cast<size_t>(std::upper_bound(m_days.begin(), m_days.end(), when) - m_days.begin()), 1, std::max<size_t>(m_days.size() - 1, 1));
    if (m_days.size() < 2)
    {
        b.at = m_moments[0].at, b.moves = m_moments[0].moves;
        return b;
    }
    // From the nearer end of the step, once more with gravity: exact, and steps are few.
    const bool late = when - m_days[next - 1] > (m_days[next] - m_days[next - 1]) / 2;
    const Moment &from = m_moments[late ? next : next - 1];
    b.at = from.at, b.moves = from.moves;
    travel(b, when - m_days[late ? next : next - 1], 1e-9);
    return b;
}

Fate Passage::fate(double days) const
{
    if (m_hit != World::Earth && days >= m_hitDays)
        return Fate::Burnt;
    const Bodies b = at(days);
    // Bound to whichever holds it more firmly.
    const OrbitShape sun = orbitOf(b, World::Earth, World::Sun), other = orbitOf(b, World::Earth, World::Visitor);
    const double hold = sun.closed ? 1 / sun.halfAxisAu : 0, otherHold = other.closed && m_star.massSuns > 0 ? m_star.massSuns / other.halfAxisAu : 0;
    if (hold <= 0 && otherHold <= 0)
        return Fate::Alone;
    return hold >= otherHold ? Fate::WithTheSun : Fate::WithTheStar;
}

PassageOdds oddsOf(const PassingStar &star, int cases, unsigned seed)
{
    PassageOdds odds;
    std::mt19937 dice(seed);
    const auto any = [&] { return (dice() + 0.5) / 4294967296.0; };
    std::vector<double> ovals;
    for (int n = 0; n < cases; ++n)
    {
        PassingStar s = star;
        s.fromLongitudeDeg = 360 * any();
        s.fromLatitudeDeg = std::asin(2 * any() - 1) / kOrbitRad;
        s.turnDeg = 360 * any();
        s.day = star.day + 4332.6 * any(); // one round of Jupiter
        Passage passage(s);
        passage.reach(passage.overDays());
        ++odds.cases;
        switch (passage.fate(passage.reached()))
        {
        case Fate::Alone: ++odds.away; break;
        case Fate::WithTheStar: ++odds.taken; break;
        case Fate::Burnt: ++odds.burnt; break;
        case Fate::WithTheSun: ovals.push_back(orbitOf(passage.at(passage.reached()), World::Earth, World::Sun).oval); break;
        }
    }
    for (double *share : {&odds.away, &odds.taken, &odds.burnt})
        *share /= std::max(1, cases);
    if (!ovals.empty())
    {
        std::nth_element(ovals.begin(), ovals.begin() + static_cast<long>(ovals.size() / 2), ovals.end());
        odds.oval = ovals[ovals.size() / 2];
    }
    return odds;
}
} // namespace impact
