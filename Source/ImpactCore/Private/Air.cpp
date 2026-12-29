// Air blast and debris re-entry after a large impact. Assumptions of our own are marked as such.
//
// [C05] Collins, Melosh & Marcus (2005), Meteoritics & Planetary Science 40(6), 817-840.
// [G09] Goldin & Melosh (2009), Lunar and Planetary Science Conference 40, abstract 2342, and the paper that
//       followed it in Geology 37(12), 1135-1138. https://www.lpi.usra.edu/meetings/lpsc2009/pdf/2342.pdf
// [H16] Hartmann (2016), Global Physical Climatology, 2nd edition, chapter 2.
// [M90] Melosh, Schneider, Zahnle & Latham (1990), Nature 343, 251-254.
// [P86] Pittock et al. (1986), Environmental Consequences of Nuclear War (SCOPE 28), volume 1, chapter 1.
// [R95] Robertson & Hemingway (1995), USGS Open-File Report 95-622. https://pubs.usgs.gov/of/1995/0622/report.pdf
// [S01] Sleep, Zahnle & Neuhoff (2001), PNAS 98(7), 3666-3672. https://www.pnas.org/doi/10.1073/pnas.071045698
// [T16] Toon, Bardeen & Garcia (2016), Atmospheric Chemistry and Physics 16, 13185-13212.
// [Toro] Toro (2009), Riemann Solvers and Numerical Methods for Fluid Dynamics, 3rd edition.
#include "ImpactCore/Air.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace impact
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kHalfWay = kPi * kEarthRadiusM; // from ground zero to its antipode
constexpr double kStefan = 5.670374e-8;          // W/m2/K4

// Air. The mean temperature follows from the 8 km scale height [C05 Eq. 5], so that both models agree.
constexpr double kGas = 287.05;                             // J/kg/K, dry air
constexpr double kHeatCapacity = 3.5 * kGas;                // at constant pressure, two-atom gas
constexpr double kAirKgM2 = 101325.0 / kGravity;            // weight of the standard atmosphere
constexpr double kAirK = kCalmAirK;
constexpr double kColumnGamma = 1.0 + kGas / kHeatCapacity; // 9/7, see blow()
// How much of the heat radiation a black body would give off comes from a whole column of air. This is what a single
// layer needs to keep the ground at 288 K under today's sunshine [H16]. Steam and dust would make it higher.
constexpr double kAirShine = 0.78;
// Air hotter than this is wrapped in a skin that lets no more light out, as in nuclear fireballs: 7500 C [P86].
constexpr double kAirBrightestK = 7800.0;

// Debris
constexpr double kRockDensity = 2700.0; // of spherules and of the lumps [T16]
constexpr double kRockHeat = 1100.0;    // J/kg/K, granite and basalt near 800 K [R95]
constexpr double kWidestM = 3000e3;     // our limit on spreading, so that a stray lump cannot blanket the globe
// Fragments that set off together drift apart in proportion to how far and how long they fly. Half of each allows for
// launch speeds that differ by a quarter either way (our limit). It also keeps debris from arriving before it can.
constexpr double kWidestShare = 0.5;
constexpr double kAirAbsorbs = 0.5;     // of the heat radiation on its way down [G09]

double fourth(double x)
{
    return x * x * x * x;
}

// Heat radiated by one face of a layer, less what it would get back from surroundings as warm as the air.
double glow(double temperatureK)
{
    return kStefan * (fourth(std::min(temperatureK, kRockVapourK)) - fourth(kAirK));
}

// The same for the air itself, from either face. Thinner air shines less.
double airGlow(double temperatureK, double kgM2)
{
    return -std::expm1(std::log(1 - kAirShine) * kgM2 / kAirKgM2) * kStefan *
           (fourth(std::min(temperatureK, kAirBrightestK)) - fourth(kAirK));
}

// Share of a lump that has arrived x half-widths after its middle: a smooth hump from -1 to 1.
double arrived(double x)
{
    x = std::clamp(x, -1.0, 1.0);
    return 0.5 + 0.25 * x * (3 - x * x);
}

// Slope between neighbours that never creates a new high or low [Toro, van Leer's limiter].
double gentle(double before, double after)
{
    const double product = before * after;
    return product > 0 ? 2 * product / (before + after) : 0;
}
} // namespace

Air::Air(const std::vector<Landing> &landings, const std::vector<Piston> &pistons, double untilSeconds,
         const AirSettings &settings)
    : m_until(std::isfinite(untilSeconds) ? std::max(untilSeconds, 0.0) : 0.0), m_settings(settings)
{
    m_settings.skyBearings = std::max(settings.skyBearings, 4);
    prepare();
    fallBack(spread(landings));
    blow(pistons);
    average();
}

Air::Air(const std::vector<RingFall> &falls, double untilSeconds, const AirSettings &settings, Work *work)
    : m_until(std::isfinite(untilSeconds) ? std::max(untilSeconds, 0.0) : 0.0), m_settings(settings)
{
    m_settings.skyBearings = 1;
    prepare();
    fallBack(spread(falls));
    blow({}, work);
    average();
}

void Air::prepare()
{
    AirSettings &s = m_settings;
    s.rings = std::max(s.rings, 8);
    s.skyDistances = std::max(s.skyDistances, 4);
    s.skyBearings = std::max(s.skyBearings, 1);
    s.skySteps = std::max(s.skySteps, 1);
    s.neighbours = std::max(s.neighbours, 1);
    s.dropletM = std::max(s.dropletM, 1e-9);
    const int distances = s.skyDistances;
    for (int i = 0; i <= distances; ++i)
        m_skyEdge.push_back(!(s.finestM > 0) ? kHalfWay * i / distances : i == 0 ? 0.0 : s.finestM * std::pow(kHalfWay / s.finestM, (i - 1.0) / (distances - 1)));
    while (m_firstDistance < distances - 1 && 0.5 * (m_skyEdge[static_cast<size_t>(m_firstDistance)] + m_skyEdge[static_cast<size_t>(m_firstDistance) + 1]) < s.patchRadiusM)
        ++m_firstDistance;
}

double Air::skyPlace(double distanceM) const
{
    const auto centre = [this](size_t i) { return 0.5 * (m_skyEdge[i] + m_skyEdge[i + 1]); };
    const size_t last = m_skyEdge.size() - 2;
    const size_t i = std::min(static_cast<size_t>(std::max<std::ptrdiff_t>(0, std::upper_bound(m_skyEdge.begin(), m_skyEdge.end(), distanceM) - m_skyEdge.begin() - 1)), last);
    const size_t a = std::min(distanceM < centre(i) && i > 0 ? i - 1 : i, last - 1);
    return std::clamp(static_cast<double>(a) + (distanceM - centre(a)) / (centre(a + 1) - centre(a)), 0.0, static_cast<double>(last));
}

double Air::skyArea(int distance) const
{
    const double from = m_skyEdge[static_cast<size_t>(distance)], to = m_skyEdge[static_cast<size_t>(distance) + 1];
    return 2 * kPi * kEarthRadiusM * kEarthRadiusM * (std::cos(from / kEarthRadiusM) - std::cos(to / kEarthRadiusM));
}

// Steps grow in proportion to the square root of time, because debris comes thick and fast at first.
double Air::skyTime(double step) const
{
    const double x = step / m_settings.skySteps;
    return m_until * x * x;
}

double Air::skyStep(double seconds) const
{
    return m_until > 0 ? std::sqrt(std::clamp(seconds / m_until, 0.0, 1.0)) * m_settings.skySteps : 0.0;
}

// Rings of debris, on the same grid of distance and time as below.
std::vector<Air::Fall> Air::spread(const std::vector<RingFall> &rings)
{
    const int distances = m_settings.skyDistances, steps = m_settings.skySteps;
    std::vector<Fall> falls(static_cast<size_t>(distances * steps));
    for (const RingFall &f : rings)
    {
        const double from = std::clamp(f.nearM, 0.0, kHalfWay) / kEarthRadiusM, to = std::clamp(f.farM, 0.0, kHalfWay) / kEarthRadiusM;
        const double whole = std::cos(from) - std::cos(to), middle = 0.5 * (f.firstSeconds + f.lastSeconds), half = std::max(0.5 * (f.lastSeconds - f.firstSeconds), 1.0);
        if (!(whole > 0 && f.massKg > 0 && f.energyJ > 0 && std::isfinite(middle + half + f.massKg + f.energyJ)))
            continue;
        const double inTime = m_until > 0 ? arrived((m_until - middle) / half) : 0.0;
        m_budget.landedJ += f.energyJ * inTime;
        m_budget.laterJ += f.energyJ * (1 - inTime);
        for (int i = 0; i < distances; ++i)
        {
            const double a = std::max(from, m_skyEdge[static_cast<size_t>(i)] / kEarthRadiusM), b = std::min(to, m_skyEdge[static_cast<size_t>(i) + 1] / kEarthRadiusM);
            if (a >= b)
                continue;
            const double here = (std::cos(a) - std::cos(b)) / whole / skyArea(i);
            double before = 0;
            for (int k = 0; k < steps; ++k)
            {
                const double after = k == steps - 1 ? inTime : arrived((skyTime(k + 1) - middle) / half);
                Fall &out = falls[static_cast<size_t>(i * steps + k)];
                out.kg += f.massKg * here * (after - before);
                out.joules += f.energyJ * here * (after - before);
                before = after;
            }
        }
    }
    return falls;
}

// Single lumps, spread over their surroundings on a grid of distance, bearing and time.
std::vector<Air::Fall> Air::spread(std::vector<Landing> landings)
{
    const int distances = m_settings.skyDistances, bearings = m_settings.skyBearings, steps = m_settings.skySteps;
    const auto cellAt = [this](double distanceM) { // the one it falls in
        return static_cast<int>(std::upper_bound(m_skyEdge.begin() + 1, m_skyEdge.end() - 1, distanceM) - m_skyEdge.begin()) - 1;
    };
    landings.erase(std::remove_if(landings.begin(), landings.end(),
                                  [](const Landing &l) {
                                      return !(std::isfinite(l.seconds + l.distanceM + l.bearingRad) && l.massKg > 0 &&
                                               l.energyJ > 0 && std::isfinite(l.massKg + l.energyJ));
                                  }),
                   landings.end());
    std::sort(landings.begin(), landings.end(),
              [](const Landing &a, const Landing &b) { return a.seconds < b.seconds; });

    // Straight-line positions on the globe take care of the antipode and of bearings that wrap around.
    struct Point
    {
        double x, y, z;
    };
    const auto onGlobe = [](double angle, double bearing) {
        return Point{kEarthRadiusM * std::sin(angle) * std::cos(bearing),
                     kEarthRadiusM * std::sin(angle) * std::sin(bearing), kEarthRadiusM * std::cos(angle)};
    };
    const auto squared = [](const Point &a, const Point &b) {
        return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z);
    };
    std::vector<Point> centres, points;
    std::vector<double> areas;
    for (int i = 0; i < distances; ++i)
    {
        const double from = m_skyEdge[static_cast<size_t>(i)] / kEarthRadiusM, to = m_skyEdge[static_cast<size_t>(i) + 1] / kEarthRadiusM;
        areas.push_back(skyArea(i) / bearings);
        for (int j = 0; j < bearings; ++j)
            centres.push_back(onGlobe(0.5 * (from + to), 2 * kPi * j / bearings));
    }
    for (const Landing &l : landings)
        points.push_back(onGlobe(std::clamp(l.distanceM, 0.0, kHalfWay) / kEarthRadiusM, l.bearingRad));

    // Spread every lump over its surroundings. A few thousand lumps cannot cover the globe at their own size,
    // so each reaches as far as its nearest neighbours, with time turned into distance at the lump's speed.
    std::vector<Fall> falls(centres.size() * static_cast<size_t>(steps));
    std::vector<double> nearest;
    std::vector<std::pair<size_t, double>> under;
    for (size_t n = 0; n < landings.size(); ++n)
    {
        const Landing &l = landings[n];
        if (m_until <= 0)
        {
            m_budget.laterJ += l.energyJ;
            continue;
        }
        const double speed = std::max(std::sqrt(2 * l.energyJ / l.massKg), 1000.0);
        nearest.assign(static_cast<size_t>(m_settings.neighbours), 1e300);
        const auto consider = [&](size_t other) {
            const double late = speed * (landings[other].seconds - l.seconds);
            if (late * late >= nearest.back())
                return false;
            const double d = squared(points[n], points[other]) + late * late;
            if (d < nearest.back())
            {
                size_t at = nearest.size() - 1;
                for (; at > 0 && nearest[at - 1] > d; --at)
                    nearest[at] = nearest[at - 1];
                nearest[at] = d;
            }
            return true;
        };
        for (size_t k = n; k-- > 0 && consider(k);)
            ;
        for (size_t k = n + 1; k < landings.size() && consider(k); ++k)
            ;
        const double angle = std::clamp(l.distanceM, 0.0, kHalfWay) / kEarthRadiusM;
        const size_t own = static_cast<size_t>(cellAt(l.distanceM));
        const double halfCell = 0.5 * std::hypot(m_skyEdge[own + 1] - m_skyEdge[own], 2 * kPi * kEarthRadiusM * std::sin(angle) / bearings);
        double reach = std::max(halfCell, std::cbrt(l.massKg / kRockDensity));
        if (nearest.back() < 1e300) // otherwise there are too few others to go by
            reach = std::max(reach, std::min({std::sqrt(nearest.back()), kWidestM, kWidestShare * l.distanceM}));

        const double wide = 2 * std::asin(std::min(1.0, reach / (2 * kEarthRadiusM))) * kEarthRadiusM;
        const int first = std::max(m_firstDistance, cellAt(angle * kEarthRadiusM - wide));
        const int last = cellAt(angle * kEarthRadiusM + wide);
        under.clear();
        double total = 0;
        for (int i = first; i <= last; ++i)
            for (int j = 0; j < bearings; ++j)
            {
                const size_t c = static_cast<size_t>(i * bearings + j);
                const double weight =
                    areas[static_cast<size_t>(i)] * (1 - squared(points[n], centres[c]) / (reach * reach));
                if (weight > 0)
                {
                    under.emplace_back(c, weight);
                    total += weight;
                }
            }
        if (under.empty()) // the lump lies between cell centres, or at the edge of the patch
        {
            size_t best = static_cast<size_t>(m_firstDistance * bearings);
            for (size_t c = best; c < centres.size(); ++c)
                if (squared(points[n], centres[c]) < squared(points[n], centres[best]))
                    best = c;
            under.emplace_back(best, 1.0);
            total = 1.0;
        }

        const double half = std::min(reach / speed, kWidestShare * std::max(l.seconds, 1.0));
        const double inTime = arrived((m_until - l.seconds) / half);
        m_budget.landedJ += l.energyJ * inTime;
        m_budget.laterJ += l.energyJ * (1 - inTime);
        const int begin = std::min(static_cast<int>(skyStep(l.seconds - half)), steps - 1);
        const int end = std::min(static_cast<int>(skyStep(l.seconds + half)), steps - 1);
        double before = 0;
        for (int k = begin; k <= end && inTime > 0; ++k)
        {
            const double after = k == end ? inTime : arrived((skyTime(k + 1) - l.seconds) / half);
            for (const auto &[c, weight] : under)
            {
                Fall &f = falls[c * static_cast<size_t>(steps) + static_cast<size_t>(k)];
                const double share = (after - before) * weight / (total * areas[c / static_cast<size_t>(bearings)]);
                f.kg += l.massKg * share;
                f.joules += l.energyJ * share;
            }
            before = after;
        }
    }

    return falls;
}

// Debris falling back in turns its kinetic energy into heat radiation high in the atmosphere [M90]. This follows the
// heat in each cell of sky.
void Air::fallBack(const std::vector<Fall> &falls)
{
    const int distances = m_settings.skyDistances, bearings = m_settings.skyBearings, steps = m_settings.skySteps;
    const size_t row = static_cast<size_t>(steps) + 1, cells = static_cast<size_t>(distances * bearings);
    std::vector<double> areas;
    for (int i = 0; i < distances; ++i)
        areas.push_back(skyArea(i) / bearings);
    m_sky.assign(cells * row, {static_cast<float>(kAirK), 0, 0, 0});
    m_airHeating.assign(static_cast<size_t>(steps * distances), 0.0);
    for (size_t c = 0; c < cells; ++c)
    {
        const size_t distance = c / static_cast<size_t>(bearings);
        double rock = 0, aloft = 0, heat = 0, airHeat = 0, groundHeat = 0, layerK = kAirK;
        for (size_t k = 0; k < static_cast<size_t>(steps); ++k)
        {
            const Fall &f = falls[c * static_cast<size_t>(steps) + k];
            const double dt = skyTime(static_cast<double>(k) + 1) - skyTime(static_cast<double>(k));
            const double old = rock;
            rock += f.kg;
            if (rock <= 0)
                continue;

            // Rock slows down by sharing its momentum with the air below. If rock (R) ends up moving with the
            // air column (A), the collision turns R A / (R + A) v^2 / 2 into heat, which levels off at A v^2 / 2
            // however much rock falls. This is the part of it due to the newly fallen rock. Take that share of the
            // rock to stay aloft, and the rest to go straight through to the ground with its energy. The air then
            // never holds up more than its own weight. (Our assumption, from conservation of momentum. It is a lower
            // limit: with the ground holding the air up, fine rock falling over an hour could all be stopped.)
            const double stopped = kAirKgM2 / (kAirKgM2 + old) * kAirKgM2 / (kAirKgM2 + rock);
            const double caught = stopped * f.kg, hung = aloft;
            aloft += caught;
            heat += stopped * f.joules;
            const double buried = (1 - stopped) * f.joules;

            // How much of the heat radiated goes down? Debris that fell earlier hangs below the fresh, glowing layer
            // and blocks its light [G09]. The fresh layer is thin: at the Chicxulub rate, the debris that lands while
            // a droplet gives off its heat covers about a tenth of the sky. It shines equally both ways, and the older debris
            // sends most of its half back up. For a grey layer with optical depth t (Eddington's approximation) the
            // upward flux is then 1 + 3t/2 times the downward one. That needs a layered cloud. Once the rock
            // outweighs the air it is churned through the whole column [T16] and both faces are equally hot, as
            // in the rock-vapour atmospheres of [S01]. Blend the two by the rock's share of the column's weight.
            // (The blend is our assumption.)
            const double churned = rock / (rock + kAirKgM2);
            const double depth = 1.5 * 0.5 * (hung + aloft) / (kRockDensity * m_settings.dropletM);
            const double downShare = (1 - churned) / (2 + 1.5 * depth) + 0.5 * churned;

            // The debris keeps what it cannot radiate. Its temperature is the one it shows to space, so the upward
            // flux is that of a black body. Solve for it at the end of the step: Newton's method from the hot side
            // cannot overshoot, because radiation grows ever faster with heat.
            const double faces = 1 / (1 - downShare); // everything radiated, over what goes up
            const double capacity = kRockHeat * aloft;
            layerK = kAirK + heat / capacity;
            if (heat - dt * faces * glow(kRockVapourK) < capacity * (kRockVapourK - kAirK))
            {
                layerK = std::min(layerK, kRockVapourK);
                for (int i = 0; i < 40; ++i)
                {
                    const double error = capacity * (layerK - kAirK) + dt * faces * glow(layerK) - heat;
                    const double change = error / (capacity + dt * faces * 4 * kStefan * layerK * layerK * layerK);
                    layerK -= change;
                    if (std::abs(change) < 1e-6)
                        break;
                }
                layerK = std::max(layerK, kAirK);
            }
            const double brightK = std::min(layerK, kRockVapourK);
            const double radiated = std::min(heat / dt, faces * glow(brightK));
            heat -= radiated * dt;
            const double down = radiated * downShare;

            // The air absorbs part of it, until it is as hot as the debris. Rock churned into the air also
            // warms it by contact, down to a common temperature.
            const double airK = kAirK + airHeat / (kAirKgM2 * kHeatCapacity);
            double absorbed = 0, contact = 0;
            if (brightK > airK)
            {
                absorbed =
                    dt * down * kAirAbsorbs * (1 - (fourth(airK) - fourth(kAirK)) / (fourth(brightK) - fourth(kAirK)));
                const double share = -std::expm1(-churned * kRockHeat * caught / (kAirKgM2 * kHeatCapacity));
                contact = std::min(heat, share * kAirKgM2 * kHeatCapacity * (brightK - airK));
            }
            heat -= contact;
            airHeat += absorbed + contact;
            const double ground = down * dt - absorbed;
            groundHeat += ground;

            SkyCell &s = m_sky[c * row + k + 1];
            s = {static_cast<float>(brightK), static_cast<float>(ground / dt), static_cast<float>(groundHeat),
                 static_cast<float>(rock)};
            m_airHeating[k * static_cast<size_t>(distances) + distance] += (absorbed + contact) / dt / bearings;
            m_budget.buriedJ += buried * areas[distance];
            m_budget.spaceJ += (radiated - down) * dt * areas[distance];
        }
        m_budget.groundJ += groundHeat * areas[distance];
        m_budget.airJ += airHeat * areas[distance];
        m_budget.debrisJ += heat * areas[distance];
    }
}

// The blast. Averaged from the ground to space, a column of air of mass m per square metre at temperature T
// holds m Cp T of energy: internal energy plus the work of lifting itself, for air that has settled vertically.
// It pushes sideways with a force m R T per metre of front. Those are the equations of an ordinary gas in two
// dimensions with a heat-capacity ratio of 1 + R / Cp = 9/7. Pressure at the ground is the weight of the column.
// Weak waves then travel at 318 m/s, like the pressure waves of real eruptions, and air that is heated in place
// rises instead of pressing harder on the ground. Hot air also radiates, up to space and down to the ground, which
// is taken to soak it all up as the sea does.
void Air::blow(const std::vector<Piston> &pistons, Work *work)
{
    // The wall follows the radius. Its speed is the slope of the radius, not the speed quoted with each sample,
    // so that the air it sweeps up is exactly the air that was in the way. It rests at the first radius until the
    // first sample, and at the last one after the last.
    std::vector<Piston> path;
    for (const Piston &p : pistons)
        if (std::isfinite(p.seconds + p.radiusM) && (path.empty() || p.seconds > path.back().seconds))
            path.push_back({p.seconds, std::clamp(p.radiusM, 0.0, 0.95 * kHalfWay), p.speedMps});

    const int cells = m_settings.rings;
    GasRings air(path.empty() ? 0.0 : path.front().radiusM, kHalfWay, cells, kColumnGamma, kEarthRadiusM);
    for (int i = 0; i < cells; ++i)
        air.set(i, {kAirKgM2, 0.0, kAirKgM2 * kGas * kAirK});
    m_budget.airStartJ = air.energy();
    m_budget.airStartKg = air.mass();

    double now = 0;
    const auto save = [&] {
        m_snapshots.push_back({now, air.wall()});
        for (int i = 0; i < cells; ++i)
        {
            const GasRings::Gas g = air.gas(i);
            m_rings.push_back({static_cast<float>((g.density - kAirKgM2) * kGravity), static_cast<float>(g.speed),
                               static_cast<float>(g.pressure / (g.density * kGas))});
        }
    };
    save();

    const int distances = m_settings.skyDistances;
    std::vector<double> heating(static_cast<size_t>(cells));
    size_t next = 0;
    for (int count = 1; now < m_until; ++count)
    {
        if (work)
            work->done = static_cast<float>(now / m_until);
        if (work && work->stop)
            break;
        while (next < path.size() && path[next].seconds <= now)
            ++next;
        double speed = 0, longest = m_until - now;
        if (next < path.size())
        {
            longest = std::min(longest, path[next].seconds - now);
            if (next > 0)
                speed = (path[next].radiusM - air.wall()) / (path[next].seconds - now);
        }
        const int k = std::min(static_cast<int>(skyStep(now)), m_settings.skySteps - 1);
        const double *rates = &m_airHeating[static_cast<size_t>(k * distances)];
        for (int i = 0; i < cells; ++i)
        {
            const double place = skyPlace(air.centre(i));
            const int a = std::min(static_cast<int>(place), distances - 2);
            const double f = place - a;
            // Thin air absorbs less.
            heating[static_cast<size_t>(i)] =
                ((1 - f) * rates[a] + f * rates[a + 1]) * std::min(1.0, air.gas(i).density / kAirKgM2);
        }
        const double taken = air.step(longest, speed, heating);
        for (int i = 0; i < cells; ++i)
        {
            // The heat above normal fades exponentially within a step, so that it cannot overshoot.
            GasRings::Gas g = air.gas(i);
            const double kelvin = g.pressure / (g.density * kGas);
            const double extra = kelvin - kAirK, holds = g.density * kHeatCapacity;
            if (std::abs(extra) < 1e-6)
                continue;
            const double cooler = kAirK + extra * std::exp(-2 * airGlow(kelvin, g.density) * taken / (holds * extra));
            g.pressure = g.density * kGas * cooler;
            air.set(i, g);
            m_budget.airGlowJ += holds * (kelvin - cooler) * air.areaOf(i);
        }
        now = taken < longest ? now + taken : (longest == m_until - now ? m_until : path[next].seconds);
        if (count % 4 == 0 || now >= m_until)
            save();
    }
    m_budget.pistonJ = air.wallWork();
    m_budget.windHeatJ = air.heatAdded();
    m_budget.airEndJ = air.energy();
    m_budget.airEndKg = air.mass();
    m_airHeating = {};
}

void Air::average()
{
    const int distances = m_settings.skyDistances, bearings = m_settings.skyBearings, steps = m_settings.skySteps;
    double airHeat = 0; // reaching the ground, J/m2
    for (int k = 0; k <= steps; ++k)
    {
        World w;
        w.seconds = skyTime(k);
        double area = 0, mass = 0, airFlux = 0;
        const std::vector<AirRing> all = rings(w.seconds);
        const Moment m = moment(w.seconds);
        const double wide = (kHalfWay - m.wallM) / static_cast<double>(all.size());
        for (const AirRing &r : all)
        {
            const double ground = std::sin(r.distanceM / kEarthRadiusM) * wide;
            const double kg = ground * (kAirKgM2 + r.overpressurePa / kGravity);
            area += ground, mass += kg;
            w.airK += kg * r.temperatureK, airFlux += ground * r.groundFluxWm2;
            w.hottestAirK = std::max(w.hottestAirK, r.temperatureK);
            if (std::abs(r.windMps) > w.windMps)
                w.windMps = std::abs(r.windMps), w.windDistanceM = r.distanceM;
        }
        w.airK /= mass, airFlux /= area;
        area = 0;
        for (int i = m_firstDistance; i < distances; ++i)
        {
            const double ground = skyArea(i);
            for (int j = 0; j < bearings; ++j)
            {
                const SkyCell &s = m_sky[static_cast<size_t>((i * bearings + j) * (steps + 1) + k)];
                area += ground;
                w.groundFluxWm2 += ground * s.groundFluxWm2, w.groundHeatJm2 += ground * s.groundHeatJm2;
                w.rockKgM2 += ground * s.rockKgM2;
            }
        }
        if (k > 0)
            airHeat += airFlux * (w.seconds - m_world.back().seconds);
        w.groundFluxWm2 = w.groundFluxWm2 / area + airFlux;
        w.groundHeatJm2 = w.groundHeatJm2 / area + airHeat;
        w.rockKgM2 /= area;
        m_world.push_back(w);
    }
}

std::optional<World> Air::worldAt(double seconds) const
{
    if (!(seconds >= 0 && seconds <= m_until))
        return std::nullopt;
    const double step = skyStep(seconds);
    const size_t k = std::min(static_cast<size_t>(step), m_world.size() - 2);
    const double f = step - static_cast<double>(k);
    const World &a = m_world[k], &b = m_world[k + 1];
    const auto mix = [f](double from, double to) { return from + f * (to - from); };
    return World{seconds, mix(a.airK, b.airK), mix(a.hottestAirK, b.hottestAirK), mix(a.windMps, b.windMps),
                 (f < 0.5 ? a : b).windDistanceM, mix(a.groundFluxWm2, b.groundFluxWm2),
                 mix(a.groundHeatJm2, b.groundHeatJm2), mix(a.rockKgM2, b.rockKgM2)};
}

Outlook Air::outlookAt(double distanceM, double bearingRad) const
{
    Outlook o;
    const auto raise = [](Outlook::Peak &peak, double value, double seconds) {
        if (value > peak.value)
            peak = {value, seconds};
    };
    double before = 0;
    for (const Snapshot &s : m_snapshots)
    {
        const std::optional<AirRing> air = airAt(distanceM, s.seconds);
        if (!air)
        {
            o.buriedSeconds = s.seconds;
            break;
        }
        raise(o.overpressurePa, air->overpressurePa, s.seconds);
        raise(o.windMps, std::abs(air->windMps), s.seconds);
        raise(o.airK, air->temperatureK, s.seconds);
        if (o.blastSeconds == 0 && std::abs(air->overpressurePa) > 1000)
            o.blastSeconds = s.seconds;
        o.groundHeatJm2 += air->groundFluxWm2 * (s.seconds - before);
        before = s.seconds;
        if (const std::optional<Sky> sky = skyAt(distanceM, bearingRad, s.seconds))
            raise(o.groundFluxWm2, sky->groundFluxWm2 + air->groundFluxWm2, s.seconds);
    }
    if (const std::optional<Sky> sky = skyAt(distanceM, bearingRad, before))
        o.groundHeatJm2 += sky->groundHeatJm2, o.rockKgM2 = sky->rockKgM2;
    return o;
}

Air::Moment Air::moment(double seconds) const
{
    const auto after = std::upper_bound(m_snapshots.begin(), m_snapshots.end(), seconds,
                                        [](double t, const Snapshot &s) { return t < s.seconds; });
    const size_t i = static_cast<size_t>(after - m_snapshots.begin()) - 1;
    const Snapshot &a = m_snapshots[i], &b = after == m_snapshots.end() ? a : *after;
    const double share = b.seconds > a.seconds ? (seconds - a.seconds) / (b.seconds - a.seconds) : 0.0;
    return {i, share, a.wallM + share * (b.wallM - a.wallM)};
}

AirRing Air::blend(double distanceM, const Moment &m) const
{
    const size_t cells = static_cast<size_t>(m_settings.rings);
    const double place =
        std::clamp((distanceM - m.wallM) / (kHalfWay - m.wallM) * m_settings.rings - 0.5, 0.0, m_settings.rings - 1.0);
    const size_t i = std::min(static_cast<size_t>(place), cells - 2);
    const double f = place - static_cast<double>(i);
    AirRing r;
    r.distanceM = distanceM;
    for (size_t s = 0; s < 2; ++s)
        for (size_t c = 0; c < 2; ++c)
        {
            const double weight = (s ? m.share : 1 - m.share) * (c ? f : 1 - f);
            if (weight == 0)
                continue;
            const Ring &g = m_rings[(m.snapshot + s) * cells + i + c];
            r.overpressurePa += weight * g.overpressurePa;
            r.windMps += weight * g.windMps;
            r.temperatureK += weight * g.temperatureK;
        }
    r.groundFluxWm2 = std::max(0.0, airGlow(r.temperatureK, kAirKgM2 + r.overpressurePa / kGravity));
    return r;
}

std::vector<AirRing> Air::rings(double seconds) const
{
    std::vector<AirRing> all;
    if (!(seconds >= 0 && seconds <= m_until))
        return all;
    const Moment m = moment(seconds);
    for (int c = 0; c < m_settings.rings; ++c)
        all.push_back(blend(m.wallM + (kHalfWay - m.wallM) * (c + 0.5) / m_settings.rings, m));
    return all;
}

std::optional<AirRing> Air::airAt(double distanceM, double seconds) const
{
    if (!(seconds >= 0 && seconds <= m_until && distanceM <= kHalfWay))
        return std::nullopt;
    const Moment m = moment(seconds);
    if (!(distanceM >= m.wallM))
        return std::nullopt;
    return blend(distanceM, m);
}

std::optional<Sky> Air::skyAt(double distanceM, double bearingRad, double seconds) const
{
    if (!(distanceM >= m_settings.patchRadiusM && distanceM >= 0 && distanceM <= kHalfWay && seconds >= 0 &&
          seconds <= m_until && std::isfinite(bearingRad)))
        return std::nullopt;
    const int distances = m_settings.skyDistances, bearings = m_settings.skyBearings, steps = m_settings.skySteps;
    const double up = std::max(skyPlace(distanceM), static_cast<double>(m_firstDistance));
    const double turn = bearingRad / (2 * kPi);
    const double round = (turn - std::floor(turn)) * bearings;
    const double time = skyStep(seconds);
    const int i = static_cast<int>(up), j = static_cast<int>(round), k = std::min(static_cast<int>(time), steps - 1);
    Sky s;
    for (int a = 0; a < 2; ++a)
        for (int b = 0; b < 2; ++b)
            for (int c = 0; c < 2; ++c)
            {
                const double weight =
                    (a ? up - i : 1 - up + i) * (b ? round - j : 1 - round + j) * (c ? time - k : 1 - time + k);
                const int cell = std::min(i + a, distances - 1) * bearings + (j + b) % bearings;
                const SkyCell &g =
                    m_sky[static_cast<size_t>(cell) * static_cast<size_t>(steps + 1) + static_cast<size_t>(k + c)];
                s.temperatureK += weight * g.temperatureK;
                s.groundFluxWm2 += weight * g.groundFluxWm2;
                s.groundHeatJm2 += weight * g.groundHeatJm2;
                s.rockKgM2 += weight * g.rockKgM2;
            }
    return s;
}

// A second-order finite-volume scheme (MUSCL-Hancock with the HLLC flux, [Toro] chapters 10 and 14) on cells that
// stretch between the moving wall and the fixed end. Exchanging mass and energy only through shared faces
// conserves both to round-off.
GasRings::GasRings(double wallM, double endM, int cells, double gamma, double planetRadiusM)
    : m_wall(wallM), m_end(endM), m_gamma(gamma), m_invGm1(1.0 / (gamma - 1.0)), m_radius(planetRadiusM),
      m_active(cells), m_cells(static_cast<size_t>(cells)), m_gas(static_cast<size_t>(cells)),
      m_edges(static_cast<size_t>(cells)), m_area(static_cast<size_t>(cells)), m_invArea(static_cast<size_t>(cells)),
      m_spread(static_cast<size_t>(cells)), m_length(static_cast<size_t>(cells) + 1)
{
    measure();
}

void GasRings::set(int cell, const Gas &gas)
{
    m_cells[static_cast<size_t>(cell)] = toState(gas);
    m_gas[static_cast<size_t>(cell)] = gas;
    m_activeDirty = true;
}

GasRings::Gas GasRings::gas(int cell) const
{
    return m_gas[static_cast<size_t>(cell)];
}

double GasRings::face(double wallM, int index) const
{
    return wallM + (m_end - wallM) * index / static_cast<double>(m_cells.size());
}

double GasRings::centre(int cell) const
{
    return 0.5 * (face(m_wall, cell) + face(m_wall, cell + 1));
}

// Length of a circle around ground zero, and the ground between two circles.
double GasRings::length(double atM) const
{
    return m_radius > 0 ? 2 * kPi * m_radius * std::sin(atM / m_radius) : 1.0;
}

double GasRings::area(double fromM, double toM) const
{
    if (!(m_radius > 0))
        return toM - fromM;
    return 4 * kPi * m_radius * m_radius * std::sin((toM + fromM) / (2 * m_radius)) *
           std::sin((toM - fromM) / (2 * m_radius));
}

// Sines are slow, and the wall is at rest for most of a run.
void GasRings::measure()
{
    const int cells = static_cast<int>(m_cells.size());
    for (int i = 0; i <= cells; ++i)
    {
        m_length[static_cast<size_t>(i)] = length(face(m_wall, i));
        if (i == cells)
            break;
        m_area[static_cast<size_t>(i)] = area(face(m_wall, i), face(m_wall, i + 1));
        m_invArea[static_cast<size_t>(i)] = 1.0 / m_area[static_cast<size_t>(i)];
        m_spread[static_cast<size_t>(i)] = m_radius > 0 ? 1 / (m_radius * std::tan(centre(i) / m_radius)) : 0.0;
    }
}

GasRings::Gas GasRings::toGas(const State &s) const
{
    const double speed = s.momentum / s.mass;
    return {s.mass, speed, (m_gamma - 1) * (s.energy - 0.5 * s.momentum * speed)};
}

GasRings::State GasRings::toState(const Gas &g) const
{
    return {g.density, g.density * g.speed, g.pressure * m_invGm1 + 0.5 * g.density * g.speed * g.speed};
}

// Flow through a face that itself moves: the HLLC approximate Riemann solver [Toro, section 10.4].
GasRings::State GasRings::flux(const Gas &left, const Gas &right, double faceSpeed) const
{
    if (faceSpeed == 0.0 && left.speed == 0.0 && right.speed == 0.0 && left.density == right.density &&
        left.pressure == right.pressure)
        return {0.0, left.pressure, 0.0};
    const double invRhoL = 1.0 / left.density, invRhoR = 1.0 / right.density;
    const double soundL = std::sqrt(m_gamma * left.pressure * invRhoL);
    const double soundR = std::sqrt(m_gamma * right.pressure * invRhoR);
    const State l = toState(left), r = toState(right);
    // Fastest waves from Roe's average state [Toro, Eqs. 10.49-10.52]
    const double rootL = std::sqrt(left.density), rootR = std::sqrt(right.density), invRoot = 1.0 / (rootL + rootR);
    const double speed = (rootL * left.speed + rootR * right.speed) * invRoot;
    const double enthalpy =
        (rootL * (l.energy + left.pressure) * invRhoL + rootR * (r.energy + right.pressure) * invRhoR) * invRoot;
    const double sound = std::sqrt(std::max(0.0, (m_gamma - 1) * (enthalpy - 0.5 * speed * speed)));
    const double slow = std::min(left.speed - soundL, speed - sound),
                 fast = std::max(right.speed + soundR, speed + sound);
    const double massL = left.density * (slow - left.speed), massR = right.density * (fast - right.speed);
    const double middle = (right.pressure - left.pressure + massL * left.speed - massR * right.speed) / (massL - massR);

    const bool fromLeft = middle >= faceSpeed;
    const Gas &g = fromLeft ? left : right;
    const State &s = fromLeft ? l : r;
    const double edge = fromLeft ? slow : fast;
    State f{s.momentum, s.momentum * g.speed + g.pressure, (s.energy + g.pressure) * g.speed};
    State through = s;
    if (fromLeft ? slow < faceSpeed : fast > faceSpeed)
    {
        const double rEdgeU = g.density * (edge - g.speed), invEM = 1.0 / (edge - middle);
        const double squeezed = rEdgeU * invEM;
        // Algebraically cancels g.density and rEdgeU from squeezed * (s.energy/rho + (middle-u)*(middle + p/rEdgeU)).
        const double eStar = ((edge - g.speed) * s.energy + (middle - g.speed) * (g.pressure + rEdgeU * middle)) * invEM;
        through = {squeezed, squeezed * middle, eStar};
        f = {f.mass + edge * (through.mass - s.mass), f.momentum + edge * (through.momentum - s.momentum),
             f.energy + edge * (through.energy - s.energy)};
    }
    return {f.mass - faceSpeed * through.mass, f.momentum - faceSpeed * through.momentum,
            f.energy - faceSpeed * through.energy};
}

// Exact pressure on a solid wall that closes in on the gas, or draws away from it [Toro, section 4.3].
double GasRings::wallPressure(const Gas &g, double closingSpeed) const
{
    const double sound = std::sqrt(m_gamma * g.pressure / g.density);
    if (closingSpeed > 0)
    {
        const double half = 0.25 * (m_gamma + 1) * closingSpeed;
        return g.pressure + g.density * closingSpeed * (half + std::sqrt(half * half + sound * sound));
    }
    return g.pressure *
           std::pow(std::max(0.0, 1 + 0.5 * (m_gamma - 1) * closingSpeed / sound), 2 * m_gamma / (m_gamma - 1));
}

double GasRings::step(double longestSeconds, double wallSpeed, const std::vector<double> &heating)
{
    if (!(longestSeconds > 0))
        return 0;
    const int cells = static_cast<int>(m_cells.size());
    const bool moving = wallSpeed != 0;
    const bool heated = !heating.empty();
    const double width = (m_end - m_wall) / cells;
    const auto meshSpeed = [&](double index) { return wallSpeed * (1 - index / cells); };

    // When the wall is still and there is no external heating, undisturbed uniform rest air ahead of the wave
    // front stays identically at rest, so only cells up to the front need to be advanced.
    const Gas rest = m_gas.back();
    const bool trackFront = !moving && !heated && rest.speed == 0.0;
    if (!trackFront)
        m_active = cells, m_activeDirty = true;
    else if (m_activeDirty)
    {
        int last = cells - 1;
        while (last > 0 && m_gas[static_cast<size_t>(last)].density == rest.density &&
               m_gas[static_cast<size_t>(last)].pressure == rest.pressure &&
               m_gas[static_cast<size_t>(last)].speed == 0.0)
            --last;
        m_active = std::min(cells, last + 2);
        m_activeDirty = false;
    }
    const int active = trackFront ? std::min(cells, m_active + 1) : cells;

    double fastest = trackFront && active < cells ? std::sqrt(m_gamma * rest.pressure / rest.density) : 0.0;
    for (int i = 0; i < active; ++i)
    {
        const Gas &g = m_gas[static_cast<size_t>(i)];
        const double rel = moving ? g.speed - meshSpeed(i + 0.5) : g.speed;
        fastest = std::max(fastest, std::abs(rel) + std::sqrt(m_gamma * g.pressure / g.density));
    }
    fastest += 0.5 * (m_gamma + 1) * std::abs(wallSpeed - m_gas.front().speed); // a shock about to leave the wall
    const double dt = std::min(longestSeconds, 0.8 * width / fastest);

    // Slope in each cell, then the state at its edges half a step later.
    const int edgeCount = trackFront ? std::min(cells, active + 1) : cells;
    const double halfDtOverWidth = 0.5 * dt / width;
    for (int i = 0; i < edgeCount; ++i)
    {
        const Gas &g = m_gas[static_cast<size_t>(i)];
        const Gas mirrorWall{g.density, 2 * wallSpeed - g.speed, g.pressure},
            mirrorEnd{g.density, -g.speed, g.pressure};
        const Gas &a = i > 0 ? m_gas[static_cast<size_t>(i - 1)] : mirrorWall;
        const Gas &b = i + 1 < cells ? m_gas[static_cast<size_t>(i + 1)] : mirrorEnd;
        const Gas half{0.5 * gentle(g.density - a.density, b.density - g.density),
                       0.5 * gentle(g.speed - a.speed, b.speed - g.speed),
                       0.5 * gentle(g.pressure - a.pressure, b.pressure - g.pressure)};
        const Gas left{g.density - half.density, g.speed - half.speed, g.pressure - half.pressure};
        const Gas right{g.density + half.density, g.speed + half.speed, g.pressure + half.pressure};
        const State l = toState(left), r = toState(right), &m = m_cells[static_cast<size_t>(i)];
        const double drift = moving ? meshSpeed(i + 0.5) : 0.0;
        const double spread = 0.5 * dt * g.speed * m_spread[static_cast<size_t>(i)];
        const State change{halfDtOverWidth * (l.momentum - r.momentum + drift * (r.mass - l.mass)) - spread * m.mass,
                           halfDtOverWidth * (l.momentum * left.speed + left.pressure - r.momentum * right.speed -
                                              right.pressure + drift * (r.momentum - l.momentum)) -
                               spread * m.momentum,
                           halfDtOverWidth * ((l.energy + left.pressure) * left.speed -
                                              (r.energy + right.pressure) * right.speed + drift * (r.energy - l.energy)) -
                               spread * (m.energy + g.pressure)};
        const auto later = [&](const State &s) {
            return toGas({s.mass + change.mass, s.momentum + change.momentum, s.energy + change.energy});
        };
        Edges &e = m_edges[static_cast<size_t>(i)];
        e = {later(l), later(r), later(m).pressure};
        if (!(e.left.density > 0 && e.right.density > 0 && e.left.pressure > 0 && e.right.pressure > 0 &&
              e.pressure > 0))
            e = {g, g, g.pressure}; // too violent to look ahead: fall back to first order
    }

    // Exchange through the faces, then divide by the new area of each ring. A moving face also sweeps up ground.
    std::vector<double> before;
    const double wallBefore = m_wall;
    if (moving)
    {
        before = m_area;
        m_wall += wallSpeed * dt;
        measure();
    }
    const auto exchange = [&](int f, double &span) {
        const double from = moving ? face(wallBefore, f) : 0, to = moving ? face(m_wall, f) : 0;
        span = (moving ? length(0.5 * (from + to)) : m_length[static_cast<size_t>(f)]) * dt;
        const double swept = moving ? area(from, to) : 0.0;
        if (f == 0)
        {
            const Gas &g = m_edges.front().left;
            const double p = wallPressure(g, wallSpeed - g.speed);
            m_wallWork += p * swept;
            return State{0, p * span, p * swept};
        }
        if (f == cells)
        {
            const Gas &g = m_edges.back().right;
            return State{0, wallPressure(g, g.speed) * span, 0};
        }
        const State s =
            flux(m_edges[static_cast<size_t>(f - 1)].right, m_edges[static_cast<size_t>(f)].left, moving ? swept / span : 0.0);
        return State{s.mass * span, s.momentum * span, s.energy * span};
    };
    double spanIn = 0, spanOut = 0;
    State in = exchange(0, spanIn);
    for (int idx = 0; idx < active; ++idx)
    {
        const size_t i = static_cast<size_t>(idx);
        const State out = exchange(idx + 1, spanOut);
        State &s = m_cells[i];
        const double sideways = m_edges[i].pressure * (spanOut - spanIn); // the ring widens outwards
        const double invA = m_invArea[i];
        if (moving)
            s = {(s.mass * before[i] + in.mass - out.mass) * invA,
                 (s.momentum * before[i] + in.momentum - out.momentum + sideways) * invA,
                 (s.energy * before[i] + in.energy - out.energy) * invA};
        else
            s = {s.mass + (in.mass - out.mass) * invA,
                 s.momentum + (in.momentum - out.momentum + sideways) * invA,
                 s.energy + (in.energy - out.energy) * invA};
        double added = heated ? heating[i] * dt : 0.0;
        // Behind a wall that retreats faster than gas can follow there is almost nothing, and rounding errors in
        // its energy can make the pressure negative. Keep it just above zero, and count what that costs.
        const double least = 1e-9 * s.momentum * s.momentum / s.mass;
        added += std::max(0.0, least - toGas(s).pressure) * m_invGm1;
        s.energy += added;
        m_heatAdded += added * m_area[i];
        m_gas[i] = toGas(s);
        in = out;
        spanIn = spanOut;
    }
    if (trackFront && m_active < cells)
    {
        const Gas &edge = m_gas[static_cast<size_t>(active - 1)];
        if (edge.density != rest.density || edge.pressure != rest.pressure || edge.speed != 0.0)
            m_active = std::min(cells, active + 1);
    }
    return dt;
}

double GasRings::mass() const
{
    double sum = 0;
    for (size_t i = 0; i < m_cells.size(); ++i)
        sum += m_cells[i].mass * m_area[i];
    return sum;
}

double GasRings::energy() const
{
    double sum = 0;
    for (size_t i = 0; i < m_cells.size(); ++i)
        sum += m_cells[i].energy * m_area[i];
    return sum;
}
} // namespace impact
