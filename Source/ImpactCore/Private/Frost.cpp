// The temperature T near the ground, in kelvin, on a map of the Earth:
//   C dT/dt = S (1 - A(T)) - I(T) + div(D grad (T - w T0)) + w M + ice and deep sea          [SMS] Eq. 1, in two dimensions
// T0 is today's temperature and w = 1, so that winds only carry away what is new. Both fade with the heat that is left to move.
// M is what this equation lacks to give today's temperature of each place and month: the work of winds, currents, clouds and mountains
// that it does not know.
//
// [SMS] Spiegel, Menou & Scharf (2009), Astrophysical Journal 691, 596, Sect. 2 and Table 1, functions I2 and A2.
// [WK]  Williams & Kasting (1997), Icarus 129, 254: the heat that air over land holds, as [SMS] uses it.
// [G13] Geoffroy et al. (2013), Journal of Climate 26, 1841, Table 4: 16 climate models, how much more heat leaves a warmer Earth, and how
//       fast heat goes into the deep sea.
// [MM]  Maykut & McPhee (1995), Journal of Geophysical Research 100, 24691: the heat that the Arctic Ocean brings up to its ice.
// [GH]  Gordon & Huber (1990), Journal of Geophysical Research 95, 11655: the same around Antarctica, on average over the year.
// [AR6] IPCC (2021), Climate Change 2021: The Physical Science Basis, Table 7.10: the feedback of snow and ice.
#include "ImpactCore/Frost.h"

#include <algorithm>
#include <cmath>

namespace impact
{
namespace
{
constexpr double kFrostPi = 3.14159265358979323846, kFrostRad = kFrostPi / 180, kFrostDayS = 86400;
constexpr double kZeroC = 273.15, kFreezes = kZeroC - 1.8; // sea water
constexpr double kStefan = 5.670374419e-8;
constexpr double kMoves = 0.5394;               // D, W/m2 per degree. [SMS]
constexpr double kAirJ = 5.25e6;                // J/m2 per degree. [WK]
constexpr double kWaterJ = 1025 * 3990.0;       // a cubic metre of sea water, per degree
constexpr double kTopM = 60;                    // of the sea, that the seasons warm and cool. As in Climate, from [G13]
constexpr double kDeepW = 0.73 / 0.71;          // W/m2 per degree. [G13]
constexpr double kDeepK = kZeroC + 3.5;         // the average of the whole sea today
constexpr double kIceW = 2.2, kIceJ = 917 * 334000.0; // W/m per degree, and what a cubic metre gives off when it freezes
constexpr double kThin = 0.1;                   // m. New ice carries heat as well as this
constexpr double kMelts = 15;                   // W/m2 for each degree above freezing
constexpr double kNorthW = 5, kSouthW = 16;     // W/m2 that a sea which is still warm underneath brings up to its ice. [MM], [GH]
constexpr double kRock = 0.092;                 // W/m2 from inside the Earth
// Large climate models lose 1.13 W/m2 more for each degree of warming [G13], and 0.35 of what they lack comes from less snow and ice [AR6],
// which is counted here on its own. [SMS] would lose 2.21 at 288 K. The rest is water in the air and clouds.
constexpr double kUsualK = 288, kVapourK = 15.3, kDamp = 2.21 - (1.13 + 0.35), kTaken = 240; // W/m2, the last is all the sunlight that the Earth takes in
constexpr double kStep = 5 * kFrostRad;
constexpr int kAcross = Climate::kColumns, kUp = Climate::kRows, kAll = Climate::kCells;

// How long a circle of latitude is, and what a degree more moves along it and to the circles south and north of it. W/m2
struct Circle
{
    double breadth, along, south, north;
};
const Circle &circle(int row)
{
    static const std::vector<Circle> all = [] {
        std::vector<Circle> made;
        for (int n = 0; n < kUp; ++n)
        {
            const double breadth = std::cos(Climate::latitudeOf(n) * kFrostRad);
            const auto edge = [&](int k) { return k == 0 || k == kUp ? 0 : kMoves * std::cos((-90 + 5 * k) * kFrostRad) / (breadth * kStep * kStep); };
            made.push_back({breadth, kMoves / (breadth * breadth * kStep * kStep), edge(n), edge(n + 1)});
        }
        return made;
    }();
    return all[static_cast<std::size_t>(row)];
}
double breadth(int row) { return circle(row).breadth; }
std::size_t cellAt(int row, int column) { return static_cast<std::size_t>(row * kAcross + column); }
// What a temperature means for the heat. A step asks for this at every place, twice, so it comes from a table with a line for each tenth of a degree.
struct Warm
{
    double lost, more; // W/m2, and for one degree more
    double back;       // the share of the sunlight that snow, ice and clouds send back
    double seen;       // how much of a change in snow and ice the clouds let through
    double damp;       // what water in the air and clouds do to the sunlight that is taken in
};
Warm warmOf(double T)
{
    // Colder air holds less water, by half for every 10.6 degrees. Clouds hide most of what new snow and ice, or their loss, would do. Close to
    // today's temperature the whole Earth then takes in 0.35 W/m2 less for each degree of cooling, as in [AR6], and not 0.87 as with [SMS] alone.
    // The clouds go with the water in the air.
    constexpr double kSeen = 0.40;
    const double t = T / 273, thick = 0.5925 * t * t * t;
    const double damp = T < kUsualK ? kVapourK * (std::exp((T - kUsualK) / kVapourK) - 1) : std::min(T - kUsualK, 20.0); // the models end there
    return {Frost::lost(T), kStefan * T * T * T / (1 + thick) * (4 - 3 * thick / (1 + thick)), Frost::sentBack(T),
        1 - (1 - kSeen) * std::exp(std::min(0.0, T - kZeroC + 5) / kVapourK), 1 + kDamp * damp / kTaken};
}
inline Warm warmAt(double T)
{
    constexpr int kLines = 6000;
    static const std::vector<Warm> table = [] {
        std::vector<Warm> all;
        all.reserve(kLines + 1);
        for (int n = 0; n <= kLines; ++n)
            all.push_back(warmOf(0.1 * n));
        return all;
    }();
    const double line = 10 * T;
    if (!(line >= 0 && line < kLines))
        return warmOf(T);
    const std::size_t n = static_cast<std::size_t>(line);
    const double part = line - static_cast<double>(n);
    const Warm &a = table[n], &b = table[n + 1];
    return {a.lost + part * (b.lost - a.lost), a.more + part * (b.more - a.more), a.back + part * (b.back - a.back), a.seen + part * (b.seen - a.seen), a.damp + part * (b.damp - a.damp)};
}
} // namespace

std::size_t Frost::cellOf(double latitudeDeg, double longitudeDeg)
{
    const int row = std::clamp(static_cast<int>(std::floor((latitudeDeg + 90) / 5)), 0, kUp - 1);
    const int column = static_cast<int>(std::floor((longitudeDeg + 180) / 5));
    return cellAt(row, ((column % kAcross) + kAcross) % kAcross);
}

double Frost::lost(double T)
{
    const double t = T / 273;
    return kStefan * T * T * T * T / (1 + 0.5925 * t * t * t); // 0.75 x 0.79
}

double Frost::sentBack(double T) { return 0.525 - 0.245 * std::tanh((T - 268) / 5); }

double Frost::daily(double latitudeDeg, const Lamp &lamp)
{
    if (lamp.share <= 0)
        return 0;
    const double a = latitudeDeg * kFrostRad, d = lamp.northDeg * kFrostRad;
    const double half = std::acos(std::clamp(-std::tan(a) * std::tan(d), -1.0, 1.0));
    return 1361 * lamp.share / kFrostPi * (half * std::sin(a) * std::sin(d) + std::cos(a) * std::cos(d) * std::sin(half));
}

double Frost::of(const Months &year, const When &when) { return (1 - when.part) * year[when.before] + when.part * year[when.after]; }

Frost::When Frost::whenIs(double day)
{
    const double month = std::fmod(std::fmod(day, 365.25) + 365.25, 365.25) / 365.25 * 12 - 0.5;
    const int before = static_cast<int>(std::floor(month));
    return {static_cast<std::size_t>((before + 12) % 12), static_cast<std::size_t>((before + 1) % 12), month - before};
}

void Frost::setDay(double day)
{
    m_day = day;
    const When when = whenIs(day);
    for (std::size_t i = 0; i < kAll; ++i)
        m_normal[i] = of(m_usual[i], when);
}

Lamp Frost::todaysSun(double dayOfYear)
{
    // The Astronomical Almanac's sum for the place of the Sun, good to a hundredth of a degree.
    const double n = dayOfYear - 1.5, g = (357.529 + 0.98560028 * n) * kFrostRad, far = 1.00014 - 0.01671 * std::cos(g) - 0.00014 * std::cos(2 * g);
    const double along = (280.459 + 0.98564736 * n + 1.915 * std::sin(g) + 0.020 * std::sin(2 * g)) * kFrostRad;
    return {1 / (far * far), std::asin(std::sin(23.439 * kFrostRad) * std::sin(along)) / kFrostRad};
}

Frost::Frost(const Relief &relief, const Weather &weather, double day) : m_day(day), m_sea(kAll), m_depth(kAll), m_coldest(kAll, 1e9), m_normal(kAll), m_usual(kAll)
{
    const int across = relief.columns() / kAcross, up = relief.rows() / kUp;
    for (int row = 0; row < kUp; ++row)
        for (int column = 0; column < kAcross; ++column)
        {
            const std::size_t c = cellAt(row, column);
            int wet = 0;
            for (int j = 0; j < up; ++j)
                for (int i = 0; i < across; ++i)
                {
                    const auto &cell = relief.cell(column * across + i, row * up + j);
                    if (cell.ocean)
                        ++wet, m_depth[c] += std::max(1.0, -static_cast<double>(cell.heightM));
                }
            m_sea[c] = static_cast<double>(wet) / (across * up);
            m_depth[c] /= std::max(1, wet);
            for (int month = 0; month < 12; ++month)
            {
                double sum = 0;
                for (const double y : {-1.25, 1.25})
                    for (const double x : {-1.25, 1.25})
                        sum += weather.celsius(month + 0.5, Climate::latitudeOf(row) + y, -177.5 + 5 * column + x);
                m_usual[c][static_cast<std::size_t>(month)] = kZeroC + sum / 4;
                m_coldest[c] = std::min(m_coldest[c], kZeroC + sum / 4);
            }
        }
    // Today's year again and again, until the ice on the sea is the same each time.
    constexpr int kSteps = 73, kYears = 12;
    m_today = {std::vector<double>(kAll), std::vector<double>(kAll, kDeepK), std::vector<double>(kAll)};
    for (int n = -kYears * kSteps; n < 0; ++n)
    {
        setDay(day + (n + 1) * 365.25 / kSteps);
        for (std::size_t i = 0; i < kAll; ++i)
            m_today.warmth[i] = todayAt(i);
        settle(m_today, 365.25 / kSteps * kFrostDayS);
    }
    setDay(day), m_now = m_today;
}

void Frost::step(double days, const Lamp &sun, const Lamp &star, const Shade &shade)
{
    const double dt = days * kFrostDayS;
    const Lamp normal = todaysSun(m_day + 0.5 * days);
    setDay(m_day + days);
    std::array<double, kUp> light, before;
    for (int row = 0; row < kUp; ++row)
    {
        const double latitude = Climate::latitudeOf(row);
        light[static_cast<std::size_t>(row)] = daily(latitude, sun) + daily(latitude, star), before[static_cast<std::size_t>(row)] = daily(latitude, normal);
    }
    // Winds and currents live on the heat there is.
    static thread_local std::vector<Warm> warm, usually;
    warm.resize(kAll), usually.resize(kAll);
    double here = 0, once = 0;
    for (std::size_t i = 0; i < kAll; ++i)
    {
        const double part = breadth(static_cast<int>(i) / kAcross);
        warm[i] = warmAt(m_now.warmth[i]), usually[i] = warmAt(m_today.warmth[i]);
        here += part * warm[i].lost, once += part * usually[i].lost;
    }
    const double fades = m_winds = std::min(1.0, here / once);

    // What each square metre holds for a degree in this time, what it loses for a degree, and what it gets.
    struct Heat
    {
        double holds, slope, source;
    };
    const auto heat = [&](const State &s, const Warm &w, std::size_t i, double shines, double usual, const Shade &over) { // the usual at the end of the step
        const double T = s.warmth[i], sea = m_sea[i], back = usually[i].back;
        const bool ice = s.ice[i] > 0;
        const double through = !ice ? 0 : T < kFreezes ? kIceW / (s.ice[i] + kThin) : kMelts, goes = 1 - over.keeps;
        return Heat{((1 - sea) * kAirJ + sea * (ice ? kAirJ : std::min(kTopM, m_depth[i]) * kWaterJ)) / dt, goes * w.more + sea * (ice ? through : kDeepW),
            shines * (over.through * (1 - back - w.seen * (w.back - back)) * w.damp + over.gives) - goes * (w.lost - w.more * T) + sea * (ice ? through * kFreezes : kDeepW * (usual + s.deep[i] - kDeepK))};
    };
    // First along the meridians, then along the circles of latitude, each with half of the heat and half of the loss. The other way round would
    // leave stripes near the poles, where the circles are so short that they are as warm on every side.
    // The heat that the sum lacks is what takes today's climate through each of the two halves without a change. So under today's sunlight
    // nothing drifts, whatever the length of a step, until after decades tiny differences have grown at the edge of the ice.
    static thread_local std::vector<double> holds, slope, first, second, usual, between, work, round;
    for (auto *all : {&holds, &slope, &first, &second, &usual, &between})
        all->resize(kAll);
    work.resize(kAcross + kUp), round.resize(kAcross);
    for (std::size_t i = 0; i < kAll; ++i)
    {
        const std::size_t row = i / kAcross;
        const double next = todayAt(i), half = 0.5 * (m_today.warmth[i] + next);
        const Heat now = heat(m_now, warm[i], i, light[row], next, shade), was = heat(m_today, usually[i], i, before[row], next, {});
        holds[i] = now.holds, slope[i] = now.slope;
        first[i] = 0.5 * now.source + fades * (was.holds * (half - m_today.warmth[i]) + 0.5 * was.slope * half - 0.5 * was.source);
        second[i] = 0.5 * now.source + fades * (was.holds * (next - half) + 0.5 * was.slope * next - 0.5 * was.source);
        usual[i] = fades * next, between[i] = fades * half;
        m_today.warmth[i] = next;
    }
    std::vector<double> &T = m_now.warmth;
    for (int row = 0; row < kUp; ++row)
    {
        const Circle &r = circle(row);
        for (int column = 0; column < kAcross; ++column)
        {
            const std::size_t i = cellAt(row, column);
            T[i] = holds[i] * T[i] + first[i] - (row ? r.south * (between[i - kAcross] - between[i]) : 0) - (row + 1 < kUp ? r.north * (between[i + kAcross] - between[i]) : 0);
        }
    }
    for (int column = 0; column < kAcross; ++column)
    {
        for (int row = 0; row < kUp; ++row)
        {
            const std::size_t i = cellAt(row, column);
            const double south = circle(row).south, north = circle(row).north;
            const double gain = 1 / (holds[i] + south + north + 0.5 * slope[i] + (row ? south * work[static_cast<std::size_t>(row - 1)] : 0));
            work[static_cast<std::size_t>(row)] = -north * gain;
            T[i] = (T[i] + (row ? south * T[i - kAcross] : 0)) * gain;
        }
        for (int row = kUp - 1; row--;)
            T[cellAt(row, column)] -= work[static_cast<std::size_t>(row)] * T[cellAt(row + 1, column)];
    }
    for (int row = 0; row < kUp; ++row)
        for (int column = 0; column < kAcross; ++column)
        {
            const std::size_t i = cellAt(row, column);
            T[i] = holds[i] * T[i] + second[i] - circle(row).along * (usual[cellAt(row, (column + 1) % kAcross)] + usual[cellAt(row, (column + kAcross - 1) % kAcross)] - 2 * usual[i]);
        }
    for (int row = 0; row < kUp; ++row)
    {
        // A ring is a line with a correction (Sherman and Morrison).
        const double pass = circle(row).along;
        double *x = &T[cellAt(row, 0)];
        const auto middle = [&](int n) { return holds[cellAt(row, n)] + 2 * pass + 0.5 * slope[cellAt(row, n)]; };
        const double corner = -middle(0);
        double gain = 1 / (middle(0) - corner);
        work[0] = -pass * gain, x[0] *= gain, round[0] = corner * gain;
        for (int n = 1; n < kAcross; ++n)
        {
            const double m = middle(n) - (n == kAcross - 1 ? pass * pass / corner : 0);
            gain = 1 / (m + pass * work[static_cast<std::size_t>(n - 1)]);
            work[static_cast<std::size_t>(n)] = -pass * gain;
            x[n] = (x[n] + pass * x[n - 1]) * gain;
            round[static_cast<std::size_t>(n)] = ((n == kAcross - 1 ? -pass : 0) + pass * round[static_cast<std::size_t>(n - 1)]) * gain;
        }
        for (int n = kAcross - 1; n--;)
            x[n] -= work[static_cast<std::size_t>(n)] * x[n + 1], round[static_cast<std::size_t>(n)] -= work[static_cast<std::size_t>(n)] * round[static_cast<std::size_t>(n + 1)];
        const double end = -pass / corner, shift = (x[0] + end * x[kAcross - 1]) / (1 + round[0] + end * round[kAcross - 1]);
        for (int n = 0; n < kAcross; ++n)
            x[n] -= shift * round[static_cast<std::size_t>(n)];
    }
    settle(m_now, dt);
    settle(m_today, dt);
}

// Open water gets no colder than freezing. The air above does, but only once there is ice in between.
double Frost::todayAt(std::size_t i) const
{
    return m_sea[i] > 0 && m_today.ice[i] <= 0 ? std::max(m_normal[i], kFreezes) : m_normal[i];
}

// What the new temperature does to the ice and to the deep sea.
void Frost::settle(State &s, double dt) const
{
    for (std::size_t i = 0; i < kAll; ++i)
    {
        const double sea = m_sea[i];
        if (sea <= 0)
            continue;
        const double top = std::min(kTopM, m_depth[i]), deepJ = std::max(m_depth[i] - top, 0.0) * kWaterJ;
        if (s.ice[i] > 0)
        {
            const double through = s.warmth[i] < kFreezes ? kIceW / (s.ice[i] + kThin) : kMelts, below = s.deep[i] > kFreezes && deepJ > 0 ? (i < kAll / 2 ? kSouthW : kNorthW) : kRock;
            s.ice[i] = std::max(0.0, s.ice[i] + (through * (kFreezes - s.warmth[i]) - below) * dt / kIceJ);
            if (deepJ > 0)
                s.deep[i] = std::max(kFreezes, s.deep[i] - (below - kRock) * dt / deepJ);
            continue;
        }
        if (deepJ > 0)
            s.deep[i] += kDeepW * (s.warmth[i] - m_normal[i] - (s.deep[i] - kDeepK)) * dt / deepJ;
        double all = (1 - sea) * kAirJ + sea * top * kWaterJ;
        // Water that is colder than the deep sea, and colder than it ever gets there now, sinks. The whole depth has to cool before it can freeze.
        if (deepJ > 0 && s.warmth[i] < std::min(s.deep[i], m_coldest[i]))
        {
            s.warmth[i] = s.deep[i] = (all * s.warmth[i] + sea * deepJ * s.deep[i]) / (all + sea * deepJ);
            all += sea * deepJ;
        }
        if (s.warmth[i] < kFreezes + 1e-6)
        {
            s.ice[i] = std::max(0.01, all / sea * (kFreezes - s.warmth[i]) / kIceJ);
            s.warmth[i] = std::min(s.warmth[i], kFreezes);
        }
    }
}

double Frost::world() const
{
    double sum = 0, area = 0;
    for (std::size_t i = 0; i < kAll; ++i)
        sum += breadth(static_cast<int>(i) / kAcross) * m_now.warmth[i], area += breadth(static_cast<int>(i) / kAcross);
    return sum / area - kZeroC;
}

double Frost::frozenSea() const
{
    double sum = 0, area = 0;
    for (std::size_t i = 0; i < kAll; ++i)
    {
        const double part = breadth(static_cast<int>(i) / kAcross) * m_sea[i];
        sum += m_now.ice[i] > 0 ? part : 0, area += part;
    }
    return sum / area;
}

double Frost::celsius(double latitudeDeg, double longitudeDeg) const { return m_now.warmth[cellOf(latitudeDeg, longitudeDeg)] - kZeroC; }
double Frost::iceM(double latitudeDeg, double longitudeDeg) const { return m_now.ice[cellOf(latitudeDeg, longitudeDeg)]; }
} // namespace impact
