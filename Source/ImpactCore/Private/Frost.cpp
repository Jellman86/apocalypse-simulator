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
constexpr double kBelow = 2, kRock = 0.092;     // W/m2 from a sea that is still warm underneath, and from inside the Earth
// Large climate models lose 1.13 W/m2 more for each degree of warming [G13], and 0.35 of what they lack comes from less snow and ice [AR6],
// which is counted here on its own. [SMS] would lose 2.21 at 288 K. The rest is water in the air and clouds.
constexpr double kUsualK = 288, kVapourK = 15.3, kDamp = 2.21 - (1.13 + 0.35), kTaken = 240; // W/m2, the last is all the sunlight that the Earth takes in
constexpr double kStep = 5 * kFrostRad;
constexpr int kAcross = Climate::kColumns, kUp = Climate::kRows, kAll = Climate::kCells;

double breadth(int row) { return std::cos(Climate::latitudeOf(row) * kFrostRad); }
double along(int row) { return kMoves / (breadth(row) * breadth(row) * kStep * kStep); }
double edgeOf(int row, int k) { return k == 0 || k == kUp ? 0 : kMoves * std::cos((-90 + 5 * k) * kFrostRad) / (breadth(row) * kStep * kStep); }
std::size_t cellAt(int row, int column) { return static_cast<std::size_t>(row * kAcross + column); }
// The share of the sunlight that stays, with what water in the air and clouds do. Colder air holds less water, by half for every 10.6 degrees.
double kept(double T)
{
    const double damp = T < kUsualK ? kVapourK * (std::exp((T - kUsualK) / kVapourK) - 1) : std::min(T - kUsualK, 20.0); // the models end there
    return (1 - Frost::sentBack(T)) * (1 + kDamp * damp / kTaken);
}
double lostMore(double T) // for one degree more
{
    const double t = T / 273, thick = 0.5925 * t * t * t;
    return kStefan * T * T * T / (1 + thick) * (4 - 3 * thick / (1 + thick));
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

double Frost::of(const Year &year, std::size_t cell, double day)
{
    const double month = std::fmod(std::fmod(day, 365.25) + 365.25, 365.25) / 365.25 * 12 - 0.5;
    const int before = static_cast<int>(std::floor(month));
    const double part = month - before;
    return (1 - part) * year[cell][static_cast<std::size_t>((before + 12) % 12)] + part * year[cell][static_cast<std::size_t>((before + 1) % 12)];
}

Frost::Frost(const Relief &relief, const Weather &weather, double day)
    : m_day(day), m_sea(kAll), m_depth(kAll), m_warmth(kAll), m_deep(kAll, kDeepK), m_ice(kAll), m_coldest(kAll, 1e9), m_usual(kAll), m_missing(kAll)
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
    // Today's year again and again, until the ice on the sea is the same each time. The last one shows what the sum lacks.
    constexpr int kSteps = 146, kYears = 12;
    constexpr double dt = 365.25 / kSteps * kFrostDayS;
    std::vector<std::array<int, 12>> counted(kAll);
    for (std::size_t i = 0; i < kAll; ++i)
        m_warmth[i] = of(m_usual, i, day);
    for (int n = 0; n < kYears * kSteps; ++n)
    {
        const double next = day + (n + 1) * 365.25 / kSteps;
        const bool last = n >= (kYears - 1) * kSteps;
        const std::size_t month = static_cast<std::size_t>(std::clamp(std::fmod(next, 365.25) / 365.25 * 12, 0.0, 11.99));
        const Lamp lamp{1.0, 23.44 * std::sin(2 * kFrostPi * (next - 80) / 365.25)};
        std::vector<double> T(kAll);
        for (std::size_t i = 0; i < kAll; ++i)
            T[i] = of(m_usual, i, next);
        for (std::size_t i = 0; i < kAll; ++i)
        {
            const bool ice = m_ice[i] > 0;
            const double through = !ice ? 0 : T[i] < kFreezes ? kIceW / (m_ice[i] + kThin) : kMelts;
            if (last)
            {
                const double holds = (1 - m_sea[i]) * kAirJ + m_sea[i] * (ice ? kAirJ : kTopM * kWaterJ);
                const double sun = daily(Climate::latitudeOf(static_cast<int>(i) / kAcross), lamp) * kept(m_warmth[i]);
                m_missing[i][month] += holds * (T[i] - m_warmth[i]) / dt + lost(T[i]) - sun - m_sea[i] * through * (kFreezes - T[i]);
                ++counted[i][month];
            }
            if (ice)
                m_ice[i] = std::max(0.0, m_ice[i] + (through * (kFreezes - T[i]) - kBelow) * dt / kIceJ);
            else if (m_sea[i] > 0 && T[i] < kFreezes)
                m_ice[i] = 0.01;
        }
        m_warmth = T;
    }
    for (std::size_t i = 0; i < kAll; ++i)
        for (std::size_t month = 0; month < 12; ++month)
            m_missing[i][month] /= std::max(1, counted[i][month]);
}

void Frost::step(double days, const Lamp &sun, const Lamp &star)
{
    const double dt = days * kFrostDayS;
    m_day += days;
    static thread_local std::vector<double> holds, source, slope, work, usual;
    holds.resize(kAll), source.resize(kAll), slope.resize(kAll), work.resize(kAcross + kUp), usual.resize(kAll);
    // Winds and currents live on the heat there is.
    double here = 0, once = 0;
    for (std::size_t i = 0; i < kAll; ++i)
    {
        const double part = breadth(static_cast<int>(i) / kAcross);
        here += part * lost(m_warmth[i]), once += part * lost(of(m_usual, i, m_day));
    }
    const double fades = m_winds = std::min(1.0, here / once);
    for (std::size_t i = 0; i < kAll; ++i)
    {
        const double T = m_warmth[i], sea = m_sea[i], now = of(m_usual, i, m_day), latitude = Climate::latitudeOf(static_cast<int>(i) / kAcross);
        const bool ice = m_ice[i] > 0;
        const double through = !ice ? 0 : T < kFreezes ? kIceW / (m_ice[i] + kThin) : kMelts;
        holds[i] = ((1 - sea) * kAirJ + sea * (ice ? kAirJ : std::min(kTopM, m_depth[i]) * kWaterJ)) / dt;
        slope[i] = lostMore(T) + sea * (ice ? through : kDeepW);
        source[i] = (daily(latitude, sun) + daily(latitude, star)) * kept(T) + of(m_missing, i, m_day) * fades - lost(T) + lostMore(T) * T +
            sea * (ice ? through * kFreezes : kDeepW * (now + m_deep[i] - kDeepK));
        usual[i] = now * fades;
    }
    // First along the meridians, then along the circles of latitude, each with half of the heat and half of the loss. The other way round would
    // leave stripes near the poles, where the circles are so short that they are as warm on every side.
    std::vector<double> &T = m_warmth;
    const auto fed = [&](std::size_t i, double usually) { return holds[i] * T[i] + 0.5 * source[i] - usually; };
    for (int row = 0; row < kUp; ++row)
        for (int column = 0; column < kAcross; ++column)
        {
            const std::size_t i = cellAt(row, column);
            T[i] = fed(i, (row ? edgeOf(row, row) * (usual[i - kAcross] - usual[i]) : 0) + (row + 1 < kUp ? edgeOf(row, row + 1) * (usual[i + kAcross] - usual[i]) : 0));
        }
    for (int column = 0; column < kAcross; ++column)
    {
        for (int row = 0; row < kUp; ++row)
        {
            const std::size_t i = cellAt(row, column);
            const double south = edgeOf(row, row), north = edgeOf(row, row + 1);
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
            T[i] = fed(i, along(row) * (usual[cellAt(row, (column + 1) % kAcross)] + usual[cellAt(row, (column + kAcross - 1) % kAcross)] - 2 * usual[i]));
        }
    static thread_local std::vector<double> round;
    round.resize(kAcross);
    for (int row = 0; row < kUp; ++row)
    {
        // A ring is a line with a correction (Sherman and Morrison).
        const double pass = along(row);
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
    for (std::size_t i = 0; i < kAll; ++i)
    {
        const double sea = m_sea[i];
        if (sea <= 0)
            continue;
        const double top = std::min(kTopM, m_depth[i]), deepJ = std::max(m_depth[i] - top, 0.0) * kWaterJ;
        if (m_ice[i] > 0)
        {
            const double through = T[i] < kFreezes ? kIceW / (m_ice[i] + kThin) : kMelts, below = m_deep[i] > kFreezes && deepJ > 0 ? kBelow : kRock;
            m_ice[i] = std::max(0.0, m_ice[i] + (through * (kFreezes - T[i]) - below) * dt / kIceJ);
            if (deepJ > 0)
                m_deep[i] = std::max(kFreezes, m_deep[i] - (below - kRock) * dt / deepJ);
            continue;
        }
        if (deepJ > 0)
            m_deep[i] += kDeepW * (T[i] - of(m_usual, i, m_day) - (m_deep[i] - kDeepK)) * dt / deepJ;
        double all = (1 - sea) * kAirJ + sea * top * kWaterJ;
        // Water that is colder than the deep sea, and colder than it ever gets there now, sinks. The whole depth has to cool before it can freeze.
        if (deepJ > 0 && T[i] < std::min(m_deep[i], m_coldest[i]))
        {
            T[i] = m_deep[i] = (all * T[i] + sea * deepJ * m_deep[i]) / (all + sea * deepJ);
            all += sea * deepJ;
        }
        if (T[i] < kFreezes)
        {
            m_ice[i] = std::max(0.01, all / sea * (kFreezes - T[i]) / kIceJ);
            T[i] = kFreezes;
        }
    }
}

double Frost::world() const
{
    double sum = 0, area = 0;
    for (std::size_t i = 0; i < kAll; ++i)
        sum += breadth(static_cast<int>(i) / kAcross) * m_warmth[i], area += breadth(static_cast<int>(i) / kAcross);
    return sum / area - kZeroC;
}

double Frost::frozenSea() const
{
    double sum = 0, area = 0;
    for (std::size_t i = 0; i < kAll; ++i)
    {
        const double part = breadth(static_cast<int>(i) / kAcross) * m_sea[i];
        sum += m_ice[i] > 0 ? part : 0, area += part;
    }
    return sum / area;
}

double Frost::celsius(double latitudeDeg, double longitudeDeg) const { return m_warmth[cellOf(latitudeDeg, longitudeDeg)] - kZeroC; }
double Frost::iceM(double latitudeDeg, double longitudeDeg) const { return m_ice[cellOf(latitudeDeg, longitudeDeg)]; }
} // namespace impact
