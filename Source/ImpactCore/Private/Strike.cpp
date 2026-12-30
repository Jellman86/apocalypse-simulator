#include "ImpactCore/Strike.h"

#include "Contour.h"
#include "Parallel.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <map>
#include <set>
#include <sstream>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace impact
{
namespace
{
constexpr double kStrikePi = 3.14159265358979323846;
constexpr double kStrikeRad = kStrikePi / 180;
constexpr double kPsi5 = 5 * kPascalPerPsi;

using Key = std::tuple<double, double, double, double, double, double, double>;
Key keyOf(const NuclearScenario &s)
{
    return {s.yieldKt, s.burstHeightM, s.fissionShare.value_or(-1), s.visibilityM, s.windMps, s.windToDeg, s.windShearMpsPerKm};
}

// Doses worth adding up: a ten-thousandth of a gray an hour after one hour is a few times natural background.
constexpr double kLeastRateGyH = 1e-4;
// Without care 4.5 Gy kills half ([OTA] page 20), and 1 Gy makes some people ill ([GD] Table 12.108).
struct FalloutLevel
{
    double gray;
    const char *name;
    bool main;
};
constexpr FalloutLevel kFalloutGy[] = {{4.5, "Fallout deadly after a day outdoors", true}, {1, "Fallout makes some ill after a day", true}, {0.1, "Fallout worth sheltering from", false}};

// Where the first 24 hours outdoors add up to this dose.
std::optional<Plume> outline(const Nuclear &bomb, double gray)
{
    if (!bomb.falloutAt(0, 0))
        return {};
    const auto dose = [&](double along, double across) { return bomb.falloutAt(along, across)->doseGy(0, kPlumeSeconds); };
    // The ends on the wind line, looked for outwards from the strongest place.
    double strongest = 0, most = 0;
    for (double d = -3e4; d < 2e6; d += std::max(200.0, 0.02 * std::abs(d)))
        if (const double here = dose(d, 0); here > most)
            most = here, strongest = d;
    if (most < gray)
        return {};
    const auto edge = [&](const std::function<double(double)> &at) {
        double in = 0, over = 500;
        while (at(over) >= gray)
            in = over, over *= 1.5;
        for (int i = 0; i < 24; ++i)
        {
            const double half = 0.5 * (in + over);
            (at(half) >= gray ? in : over) = half;
        }
        return in;
    };
    const double back = strongest - edge([&](double d) { return dose(strongest - d, 0); }), front = strongest + edge([&](double d) { return dose(strongest + d, 0); });
    Plume p;
    p.doseGy = gray;
    // Closer together towards both ends, where the outline turns.
    constexpr int steps = 48;
    std::vector<Offset> side;
    for (int i = 0; i <= steps; ++i)
    {
        const double x = back + (front - back) * 0.5 * (1 - std::cos(kStrikePi * i / steps));
        side.push_back({x, i == 0 || i == steps ? 0.0 : edge([&](double d) { return dose(x, d); })});
        p.reachM = std::max(p.reachM, std::hypot(x, side.back().crosswindM));
    }
    for (std::size_t i = 1; i < side.size(); ++i)
        p.areaM2 += (side[i].downwindM - side[i - 1].downwindM) * (side[i].crosswindM + side[i - 1].crosswindM);
    p.outline = side;
    for (std::size_t i = side.size() - 1; i-- > 1;)
        p.outline.push_back({side[i].downwindM, -side[i].crosswindM});
    return p;
}
} // namespace

Bearing bearingTo(double lat1, double lon1, double lat2, double lon2)
{
    const double a = lat1 * kStrikeRad, b = lat2 * kStrikeRad, turn = (lon2 - lon1) * kStrikeRad;
    const double east = std::sin(turn) * std::cos(b);
    const double north = std::cos(a) * std::sin(b) - std::sin(a) * std::cos(b) * std::cos(turn);
    const double up = std::sin(a) * std::sin(b) + std::cos(a) * std::cos(b) * std::cos(turn);
    const double degrees = std::atan2(east, north) / kStrikeRad;
    return {kEarthRadiusM * std::atan2(std::hypot(east, north), up), degrees < 0 ? degrees + 360 : degrees};
}

Position positionAt(double latitudeDeg, double longitudeDeg, double distanceM, double bearingDeg)
{
    const double a = latitudeDeg * kStrikeRad, far = distanceM / kEarthRadiusM, turn = bearingDeg * kStrikeRad;
    const double sine = std::clamp(std::sin(a) * std::cos(far) + std::cos(a) * std::sin(far) * std::cos(turn), -1.0, 1.0);
    const double east = std::atan2(std::sin(turn) * std::sin(far) * std::cos(a), std::cos(far) - std::sin(a) * sine);
    return {std::asin(sine) / kStrikeRad, std::remainder(longitudeDeg + east / kStrikeRad, 360.0)};
}

double touchingSpacing(const NuclearScenario &weapon) { return 2 * Nuclear(weapon).radiusOfOverpressure(kPsi5); }

std::vector<Burst> spread(const Burst &middle, int count, double spacingM)
{
    // All points of a honeycomb near the middle, the closest first and then clockwise from north.
    struct Point
    {
        double away, turn;
    };
    std::vector<Point> points;
    const int rings = 1 + static_cast<int>(std::ceil(std::sqrt(std::max(count, 1) / 2.0)));
    for (int row = -rings; row <= rings; ++row)
        for (int column = -2 * rings; column <= 2 * rings; ++column)
        {
            const double east = column + 0.5 * (row & 1), north = row * std::sqrt(0.75);
            const double turn = std::atan2(east, north) / kStrikeRad;
            points.push_back({std::hypot(east, north), turn < -1e-9 ? turn + 360 : turn});
        }
    std::sort(points.begin(), points.end(), [](const Point &a, const Point &b) { return std::abs(a.away - b.away) > 1e-6 ? a.away < b.away : a.turn < b.turn; });
    std::vector<Burst> out(static_cast<std::size_t>(std::max(count, 1)), middle);
    for (std::size_t i = 1; i < out.size(); ++i)
    {
        const Position at = positionAt(middle.latitudeDeg, middle.longitudeDeg, points[i].away * spacingM, points[i].turn);
        out[i].latitudeDeg = at.latitudeDeg;
        out[i].longitudeDeg = at.longitudeDeg;
    }
    return out;
}

std::vector<Plume> plumes(const Nuclear &bomb)
{
    std::vector<Plume> out;
    for (const FalloutLevel &level : kFalloutGy)
        if (std::optional<Plume> p = outline(bomb, level.gray))
        {
            p->name = level.name;
            p->main = level.main;
            out.push_back(std::move(*p));
        }
    return out;
}

double StrikeHere::falloutGyH(double seconds) const
{
    double sum = 0;
    for (const Fallout &f : fallout)
        sum += f.point.rateGyH(seconds - f.seconds);
    return sum;
}

double StrikeHere::falloutGy(double from, double to, double protectionFactor) const
{
    double sum = 0;
    for (const Fallout &f : fallout)
        sum += f.point.doseGy(from - f.seconds, to - f.seconds, protectionFactor);
    return sum;
}

Strike::Strike(std::vector<Burst> bursts) : m_bursts(std::move(bursts))
{
    std::map<Key, std::shared_ptr<const Nuclear>> known;
    for (const Burst &b : m_bursts)
    {
        std::shared_ptr<const Nuclear> &one = known[keyOf(b.weapon)];
        if (!one)
            one = std::make_shared<const Nuclear>(b.weapon);
        m_weapons.push_back(one);
    }
    std::map<const Nuclear *, double> reaches;
    for (const auto &weapon : m_weapons)
    {
        auto [found, isNew] = reaches.try_emplace(weapon.get(), 0.0);
        if (isNew)
            found->second = weapon->falloutReach(kLeastRateGyH).value_or(0.0);
        m_fallOutReachM.push_back(found->second);
    }
}

double Strike::yieldMt() const
{
    double sum = 0;
    for (const Burst &b : m_bursts)
        sum += b.weapon.yieldKt / 1000;
    return sum;
}

double Strike::lastSeconds() const
{
    double last = 0;
    for (const Burst &b : m_bursts)
        last = std::max(last, b.seconds);
    return last;
}

StrikeHere Strike::at(double latitudeDeg, double longitudeDeg) const
{
    StrikeHere out;
    for (std::size_t i = 0; i < m_bursts.size(); ++i)
    {
        const Burst &b = m_bursts[i];
        const Bearing here = bearingTo(b.latitudeDeg, b.longitudeDeg, latitudeDeg, longitudeDeg);
        const NuclearEffects e = m_weapons[i]->effectsAt(here.distanceM);
        const int index = static_cast<int>(i);
        if (out.nearest < 0 || here.distanceM < out.nearestM)
            out.nearest = index, out.nearestM = here.distanceM;
        if (e.blast && e.blast->overpressurePa > out.blast.overpressurePa)
        {
            out.blast = *e.blast;
            out.blastFrom = index;
            out.blastSeconds = b.seconds + e.blast->arrivalSeconds;
            out.blastDistanceM = here.distanceM;
        }
        if (e.blast && e.blast->overpressurePa >= kWindowBreakPa)
            if (const double first = b.seconds + e.blast->arrivalSeconds; out.firstBlastSeconds < 0 || first < out.firstBlastSeconds)
                out.firstBlastSeconds = first;
        if (e.heat.exposureJm2 > out.heat.exposureJm2)
        {
            out.heat = e.heat;
            out.heatFrom = index;
            out.heatSeconds = b.seconds;
            out.heatDistanceM = here.distanceM;
        }
        if (e.dose)
        {
            out.promptGy.low += e.dose->totalGy.low;
            out.promptGy.best += e.dose->totalGy.best;
            out.promptGy.high += e.dose->totalGy.high;
        }
        if (here.distanceM < m_fallOutReachM[i])
            if (const auto f = m_weapons[i]->falloutToward(here.distanceM, here.degrees); f && f->rateAtOneHourGyH >= kLeastRateGyH)
            {
                out.fallout.push_back({*f, b.seconds});
                const double first = b.seconds + f->arrivalSeconds;
                out.falloutSeconds = out.fallout.size() == 1 ? first : std::min(out.falloutSeconds, first);
            }
    }
    return out;
}

Risk StrikeHere::risk(double exposed) const
{
    Risk out;
    out.pressure = blastFrom < 0 ? 0 : killedByBlast(blast.overpressurePa);
    out.heat = heat.burn == NuclearBurn::Second || heat.burn == NuclearBurn::Third ? exposed : 0;
    out.radiation = killedByDose(promptGy.best);
    return out;
}

Strike::Radii Strike::radii(const std::function<double(const Nuclear &)> &of) const
{
    std::map<const Nuclear *, double> known;
    Radii out;
    for (const auto &weapon : m_weapons)
    {
        auto [found, isNew] = known.try_emplace(weapon.get(), 0.0);
        if (isNew)
            found->second = of(*weapon);
        out.push_back(found->second);
    }
    return out;
}

// How far reach() has got, about, once the rings have been outlined, once the people in them have been counted, once the fallout of
// each weapon has been outlined, once all of it has been added up, and once that has been outlined. The people under it come last.
// Timed with the largest plan.
static constexpr float kRinging = 0.44F, kCounting = 0.54F, kOutlining = 0.56F, kAdding = 0.7F, kPeopling = 0.87F;
static void tell(Work *work, float share)
{
    if (work && share > work->done)
        work->done = share;
}
static bool stopped(const Work *work) { return work && work->stop; }
static int threads() { return std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 2, 1, 6); }

Strike::Count Strike::count(const People &people, const std::vector<Radii> &rings, Work *work) const
{
    // Which circles each cell of the grid is in. A cell is about 900 m wide, wider than the inner circles of small
    // weapons, so boundary cells are looked at in nine parts. Bursts with the same radii share a group so only the
    // nearest burst in each group matters, and whole tiles (64x64) and blocks (8x8) are accepted in O(1).
    Count empty;
    empty.inside.assign(rings.size(), 0), empty.killed = empty.killedByDay = empty.inside;
    if (m_bursts.empty())
        return empty;
    std::vector<Radii> all = rings;
    std::map<const Nuclear *, BombRisk> risks;
    for (const auto &weapon : m_weapons)
        if (const auto [found, isNew] = risks.try_emplace(weapon.get()); isNew)
            found->second = bombRisk(*weapon);
    const BombRisk any; // for the shares, which are the same for every weapon
    const std::size_t blasts = all.size(), burns = blasts + any.blast.size(), doses = burns + 1;
    for (std::size_t k = 0; k < any.blast.size(); ++k)
        all.push_back(radii([&](const Nuclear &bomb) { return risks[&bomb].blast[k].radiusM; }));
    all.push_back(radii([&](const Nuclear &bomb) { return risks[&bomb].burnM; }));
    for (std::size_t k = 0; k < any.doseM.size(); ++k)
        all.push_back(radii([&](const Nuclear &bomb) { return risks[&bomb].doseM[k]; }));
    const std::array<BombRisk::Band, 4> bands = risks.empty() ? any.blast : risks.begin()->second.blast;
    if (all.empty())
        return empty;

    // Same distance formula as People::search, from cosine of central angle.
    const auto distFromCos = [](double cosine) {
        const double square = std::max(2 - 2 * cosine, 0.0), line = std::sqrt(square);
        const double angle = square < 0.06
                                 ? line * (1 + square * (1.0 / 24 + square * (3.0 / 640 + square * (5.0 / 7168))))
                                 : 2 * std::asin(std::min(line / 2, 1.0));
        return angle * kEarthRadiusM;
    };

    struct Group
    {
        struct Step
        {
            double radiusM = 0;
            std::uint64_t bit = 0;
        };
        std::vector<Step> steps; // sorted descending by radiusM
        double maxReach = 0, visitReach = 0;
        std::vector<double> ux, uy, uz, lat, lon;
        double cx = 0, cy = 0, cz = 0, boundM = 1e9;
        double minLatRad = 1e9, maxLatRad = -1e9;

        std::uint64_t maskAt(double d) const
        {
            std::uint64_t mask = 0;
            for (const Step &s : steps)
            {
                if (d > s.radiusM)
                    break;
                mask |= s.bit;
            }
            return mask;
        }
        double maxUndecided(std::uint64_t undecided) const
        {
            for (const Step &s : steps)
                if ((s.bit & undecided) != 0)
                    return s.radiusM;
            return -1.0;
        }
    };

    std::map<std::vector<double>, std::size_t> byRadii;
    std::vector<Group> groups;
    std::vector<double> reachOf(all.size());
    for (std::size_t i = 0; i < m_bursts.size(); ++i)
    {
        for (std::size_t k = 0; k < all.size(); ++k)
            reachOf[k] = all[k][i];
        auto [it, isNew] = byRadii.try_emplace(reachOf, groups.size());
        if (isNew)
        {
            Group g;
            for (std::size_t k = 0; k < reachOf.size(); ++k)
                g.steps.push_back({reachOf[k], std::uint64_t{1} << k});
            std::sort(g.steps.begin(), g.steps.end(), [](const Group::Step &a, const Group::Step &b) { return a.radiusM > b.radiusM; });
            g.maxReach = g.steps.front().radiusM;
            g.visitReach = g.maxReach + 1000.0;
            groups.push_back(std::move(g));
        }
        Group &g = groups[it->second];
        const Burst &b = m_bursts[i];
        const double latClamped = std::clamp(b.latitudeDeg, -90.0, 90.0), latRad = latClamped * kStrikeRad, lonRad = b.longitudeDeg * kStrikeRad;
        const double cLat = std::cos(latRad);
        g.ux.push_back(cLat * std::cos(lonRad));
        g.uy.push_back(cLat * std::sin(lonRad));
        g.uz.push_back(std::sin(latRad));
        g.lat.push_back(b.latitudeDeg);
        g.lon.push_back(b.longitudeDeg);
        const double reachRad = g.visitReach / kEarthRadiusM;
        g.minLatRad = std::min(g.minLatRad, latRad - reachRad);
        g.maxLatRad = std::max(g.maxLatRad, latRad + reachRad);
    }
    for (Group &g : groups)
    {
        double sx = 0, sy = 0, sz = 0;
        for (std::size_t i = 0; i < g.ux.size(); ++i)
            sx += g.ux[i], sy += g.uy[i], sz += g.uz[i];
        const double len = std::sqrt(sx * sx + sy * sy + sz * sz);
        if (len > 0.1 * static_cast<double>(g.ux.size()))
        {
            g.cx = sx / len, g.cy = sy / len, g.cz = sz / len;
            double minCos = 1.0;
            for (std::size_t i = 0; i < g.ux.size(); ++i)
                minCos = std::min(minCos, g.cx * g.ux[i] + g.cy * g.uy[i] + g.cz * g.uz[i]);
            g.boundM = distFromCos(minCos);
        }
    }

    constexpr double part = 1.0 / 360 * kStrikeRad * kEarthRadiusM; // a third of a cell of 30 arc seconds
    const double maxSubReach = part * std::sqrt(2.0) + 1.0;        // <= 437.8 m
    const std::size_t groupCount = groups.size();

    // Only walk tile rows whose latitude band can intersect at least one group.
    std::vector<int> activeRows;
    const int totalRows = people.tileRows();
    for (int r = 0; r < totalRows; ++r)
    {
        const double mid = people.tileRowLatitudeRad(r);
        const double reachRad = (people.tileRowReachM(r) + maxSubReach) / kEarthRadiusM;
        for (const Group &g : groups)
            if (mid + reachRad >= g.minLatRad && mid - reachRad <= g.maxLatRad)
            {
                activeRows.push_back(r);
                break;
            }
    }
    if (activeRows.empty())
        return empty;

    const auto addMask = [&](Count &out, std::uint64_t in, double number) {
        if (in == 0 || !(number > 0))
            return;
        Risk risk;
        double injured = 0;
        for (std::size_t k = 0; k < bands.size(); ++k)
            if (in >> (blasts + k) & 1)
            {
                out.toll.exposed += number;
                risk.pressure = bands[k].killed, injured = bands[k].injured;
                break; // the strongest one
            }
        for (std::size_t k = 0; k < any.doseM.size(); ++k)
            risk.radiation += in >> (doses + k) & 1 ? 1.0 / static_cast<double>(any.doseM.size()) : 0;
        const bool burnt = (in >> burns & 1) != 0;
        risk.heat = burnt ? BombRisk::kNight : 0;
        const double killed = number * risk.all();
        out.toll.injured += number * injured * (1 - risk.heat) * (1 - risk.radiation);
        risk.heat = burnt ? BombRisk::kOutdoors : 0;
        const double killedByDay = number * risk.all();
        out.toll.killed += killed, out.toll.killedByDay += killedByDay;
        for (std::size_t k = 0; k < rings.size(); ++k)
            if (in >> k & 1)
                out.inside[k] += number, out.killed[k] += killed, out.killedByDay[k] += killedByDay;
    };

    const int rowCount = static_cast<int>(activeRows.size());
    const int crew = std::min(threads(), rowCount);
    std::vector<Count> partial(static_cast<std::size_t>(crew));
    for (Count &c : partial)
        c.inside.assign(rings.size(), 0), c.killed = c.killedByDay = c.inside;
    std::atomic<int> nextRow{0}, doneRows{0}, workerIdx{0};

    parallel(crew, crew, [&](int, int) {
        Count &out = partial[static_cast<std::size_t>(workerIdx++)];
        std::vector<std::vector<std::size_t>> tileActive(groupCount), blockActive(groupCount);
        std::vector<double> tileDist(groupCount), blockDist(groupCount), cellDist(groupCount);
        std::vector<std::uint64_t> tileHi(groupCount), blockHi(groupCount), cellHi(groupCount);
        std::uint64_t tileLo = 0, blockLo = 0;

        for (int idx = nextRow++; idx < rowCount && !stopped(work); idx = nextRow++)
        {
            const int tileRow = activeRows[static_cast<std::size_t>(idx)];
            people.walkRows(tileRow, tileRow + 1, [&](const People::Region &reg) -> bool {
                const double px = reg.cosLat * reg.cosLon, py = reg.cosLat * reg.sinLon, pz = reg.sinLat;

                if (reg.level == 2)
                {
                    const double pad = reg.reachM + maxSubReach;
                    std::uint64_t loAll = 0, hiAll = 0;
                    for (std::size_t gi = 0; gi < groupCount; ++gi)
                    {
                        const Group &g = groups[gi];
                        tileHi[gi] = 0;
                        if (g.boundM < 1e8)
                        {
                            const double dc = distFromCos(px * g.cx + py * g.cy + pz * g.cz);
                            if (dc - g.boundM - pad > g.maxReach)
                                continue;
                        }
                        const std::size_t n = g.ux.size();
                        const double *ux = g.ux.data(), *uy = g.uy.data(), *uz = g.uz.data();
                        double maxCos = -2.0;
                        for (std::size_t m = 0; m < n; ++m)
                            maxCos = std::max(maxCos, px * ux[m] + py * uy[m] + pz * uz[m]);
                        const double dMin = distFromCos(maxCos);
                        const std::uint64_t hi = g.maskAt(std::max(0.0, dMin - pad));
                        tileHi[gi] = hi;
                        tileDist[gi] = dMin;
                        if (hi == 0)
                            continue;
                        hiAll |= hi;
                        loAll |= g.maskAt(dMin + pad);
                    }
                    if (hiAll == 0)
                        return false;
                    if (loAll == hiAll)
                    {
                        addMask(out, loAll, reg.people);
                        return false;
                    }
                    tileLo = loAll;
                    const std::uint64_t undecided = hiAll & ~loAll;
                    for (std::size_t gi = 0; gi < groupCount; ++gi)
                    {
                        tileActive[gi].clear();
                        if ((tileHi[gi] & undecided) == 0)
                            continue;
                        const Group &g = groups[gi];
                        const double limit = std::min(tileDist[gi] + 2 * pad, g.maxUndecided(undecided) + pad);
                        const double minCos = limit >= kStrikePi * kEarthRadiusM ? -2.0 : std::cos(limit / kEarthRadiusM) - 1e-12;
                        const std::size_t n = g.ux.size();
                        const double *ux = g.ux.data(), *uy = g.uy.data(), *uz = g.uz.data();
                        for (std::size_t m = 0; m < n; ++m)
                            if (px * ux[m] + py * uy[m] + pz * uz[m] >= minCos)
                                tileActive[gi].push_back(m);
                    }
                    return true;
                }

                if (reg.level == 1)
                {
                    const double pad = reg.reachM + maxSubReach;
                    std::uint64_t loAll = tileLo, hiAll = tileLo;
                    for (std::size_t gi = 0; gi < groupCount; ++gi)
                    {
                        blockHi[gi] = 0;
                        const auto &src = tileActive[gi];
                        if (src.empty())
                            continue;
                        const Group &g = groups[gi];
                        const double *ux = g.ux.data(), *uy = g.uy.data(), *uz = g.uz.data();
                        double maxCos = -2.0;
                        for (const std::size_t m : src)
                            maxCos = std::max(maxCos, px * ux[m] + py * uy[m] + pz * uz[m]);
                        const double dMin = distFromCos(maxCos);
                        const std::uint64_t hi = g.maskAt(std::max(0.0, dMin - pad));
                        blockHi[gi] = hi;
                        blockDist[gi] = dMin;
                        if (hi == 0)
                            continue;
                        hiAll |= hi;
                        loAll |= g.maskAt(dMin + pad);
                    }
                    if (hiAll == 0)
                        return false;
                    if (loAll == hiAll)
                    {
                        addMask(out, loAll, reg.people);
                        return false;
                    }
                    blockLo = loAll;
                    const std::uint64_t undecided = hiAll & ~loAll;
                    for (std::size_t gi = 0; gi < groupCount; ++gi)
                    {
                        blockActive[gi].clear();
                        if ((blockHi[gi] & undecided) == 0)
                            continue;
                        const Group &g = groups[gi];
                        const double limit = std::min(blockDist[gi] + 2 * pad, g.maxUndecided(undecided) + pad);
                        const double minCos = limit >= kStrikePi * kEarthRadiusM ? -2.0 : std::cos(limit / kEarthRadiusM) - 1e-12;
                        const double *ux = g.ux.data(), *uy = g.uy.data(), *uz = g.uz.data();
                        for (const std::size_t m : tileActive[gi])
                            if (px * ux[m] + py * uy[m] + pz * uz[m] >= minCos)
                                blockActive[gi].push_back(m);
                    }
                    return true;
                }

                // Level 0: single cell.
                const double across = part * reg.cosLat;
                const double pad = std::hypot(across, part) + 1e-6;
                std::uint64_t loAll = blockLo, hiAll = blockLo;
                for (std::size_t gi = 0; gi < groupCount; ++gi)
                {
                    cellHi[gi] = 0;
                    const auto &src = blockActive[gi];
                    if (src.empty())
                        continue;
                    const Group &g = groups[gi];
                    const double *ux = g.ux.data(), *uy = g.uy.data(), *uz = g.uz.data();
                    double maxCos = -2.0;
                    for (const std::size_t m : src)
                        maxCos = std::max(maxCos, px * ux[m] + py * uy[m] + pz * uz[m]);
                    const double dMin = distFromCos(maxCos);
                    const std::uint64_t hi = g.maskAt(std::max(0.0, dMin - pad));
                    cellHi[gi] = hi;
                    cellDist[gi] = dMin;
                    if (hi == 0)
                        continue;
                    hiAll |= hi;
                    loAll |= g.maskAt(dMin + pad);
                }
                if (hiAll == 0)
                    return false;
                if (loAll == hiAll)
                {
                    addMask(out, loAll, reg.people);
                    return false;
                }

                // Boundary cell: evaluate the 9 sub-points only for bursts that can change an undecided bit.
                std::array<std::uint64_t, 9> in;
                in.fill(loAll);
                const std::uint64_t undecided = hiAll & ~loAll;
                double cellPeople = loAll != 0 ? reg.people : 0.0;
                for (std::size_t gi = 0; gi < groupCount; ++gi)
                {
                    if ((cellHi[gi] & undecided) == 0)
                        continue;
                    const Group &g = groups[gi];
                    const double limit = std::min(cellDist[gi] + 2 * pad, g.maxUndecided(undecided) + pad);
                    const double *ux = g.ux.data(), *uy = g.uy.data(), *uz = g.uz.data();
                    for (const std::size_t m : blockActive[gi])
                    {
                        const double dist = distFromCos(px * ux[m] + py * uy[m] + pz * uz[m]);
                        if (dist > limit)
                            continue;
                        if (cellPeople < reg.people)
                        {
                            if (dist + reg.reachM <= g.visitReach)
                                cellPeople = reg.people;
                            else if (dist - reg.reachM < g.visitReach)
                                cellPeople = std::max(cellPeople, reg.people * people.cellShare(g.lat[m], g.lon[m], reg.row, reg.column, dist, g.visitReach));
                        }
                        const double turn = bearingTo(g.lat[m], g.lon[m], reg.latitudeDeg, reg.longitudeDeg).degrees * kStrikeRad;
                        const double east = dist * std::sin(turn), north = dist * std::cos(turn);
                        for (int p = 0; p < 9; ++p)
                        {
                            const double d = std::hypot(east + (p % 3 - 1) * across, north + (p / 3 - 1) * part);
                            in[static_cast<std::size_t>(p)] |= g.maskAt(d);
                        }
                    }
                }
                std::uint64_t anySet = 0;
                for (const std::uint64_t m : in)
                    anySet |= m;
                if (anySet == 0)
                    return false;
                if (cellPeople < reg.people)
                {
                    // Rare equatorial edge sliver where another group's visit radius may cover the full cell.
                    for (std::size_t gi = 0; gi < groupCount && cellPeople < reg.people; ++gi)
                    {
                        const Group &g = groups[gi];
                        const double *ux = g.ux.data(), *uy = g.uy.data(), *uz = g.uz.data();
                        for (std::size_t m = 0; m < g.ux.size() && cellPeople < reg.people; ++m)
                        {
                            const double dist = distFromCos(px * ux[m] + py * uy[m] + pz * uz[m]);
                            if (dist + reg.reachM <= g.visitReach)
                                cellPeople = reg.people;
                            else if (dist - reg.reachM < g.visitReach)
                                cellPeople = std::max(cellPeople, reg.people * people.cellShare(g.lat[m], g.lon[m], reg.row, reg.column, dist, g.visitReach));
                        }
                    }
                }
                const double share = cellPeople / 9;
                for (const std::uint64_t m : in)
                    addMask(out, m, share);
                return false;
            });
            tell(work, kRinging + (kCounting - kRinging) * static_cast<float>(++doneRows) / static_cast<float>(rowCount));
        }
    }, 1);

    if (stopped(work))
        return empty;
    Count out = std::move(partial[0]);
    for (std::size_t i = 1; i < partial.size(); ++i)
    {
        const Count &more = partial[i];
        out.toll.exposed += more.toll.exposed, out.toll.killed += more.toll.killed, out.toll.killedByDay += more.toll.killedByDay, out.toll.injured += more.toll.injured;
        for (std::size_t k = 0; k < rings.size(); ++k)
            out.inside[k] += more.inside[k], out.killed[k] += more.killed[k], out.killedByDay[k] += more.killedByDay[k];
    }
    return out;
}

Toll Strike::toll(const People &people) const { return count(people, {}, nullptr).toll; }

std::vector<Line> Strike::edge(const Radii &radii) const
{
    std::vector<Position> middles;
    for (const Burst &b : m_bursts)
        middles.push_back({b.latitudeDeg, b.longitudeDeg});
    return outline(middles, radii);
}

std::vector<Line> outline(const std::vector<Position> &middles, const std::vector<double> &radii)
{
    struct Vector
    {
        double x, y, z;
        double dot(const Vector &o) const { return x * o.x + y * o.y + z * o.z; }
    };
    const auto outwards = [](const Position &p) {
        const double a = p.latitudeDeg * kStrikeRad, b = p.longitudeDeg * kStrikeRad;
        return Vector{std::cos(a) * std::cos(b), std::cos(a) * std::sin(b), std::sin(a)};
    };
    std::vector<Vector> middle;
    for (const Position &p : middles)
        middle.push_back(outwards(p));
    // Finer when there are few.
    const int steps = middles.size() == 1 ? 360 : middles.size() <= 60 ? 120 : 48;
    std::vector<Line> out;
    std::vector<std::size_t> near;
    for (std::size_t i = 0; i < middles.size(); ++i)
    {
        const double r = radii[i];
        if (r <= 0)
            continue;
        near.clear();
        bool covered = false;
        for (std::size_t j = 0; j < middles.size() && !covered; ++j)
        {
            if (j == i || radii[j] <= 0 || middle[i].dot(middle[j]) < std::cos(std::min(kStrikePi, (r + radii[j]) / kEarthRadiusM)))
                continue;
            const double apart = bearingTo(middles[i].latitudeDeg, middles[i].longitudeDeg, middles[j].latitudeDeg, middles[j].longitudeDeg).distanceM;
            covered = apart + r < radii[j] || (apart + r <= radii[j] * (1 + 1e-9) && j < i); // of two alike the first is drawn
            near.push_back(j);
        }
        if (covered)
            continue;
        const auto at = [&](double turn) { return positionAt(middles[i].latitudeDeg, middles[i].longitudeDeg, r, turn); };
        const auto free = [&](double turn) {
            const Vector p = outwards(at(turn));
            return std::none_of(near.begin(), near.end(), [&](std::size_t j) { return p.dot(middle[j]) > std::cos(radii[j] / kEarthRadiusM) + 1e-15; });
        };
        // The stretches outside all others, each ending where it goes into one.
        const auto crossing = [&](double open, double shut) {
            for (int k = 0; k < 20; ++k)
            {
                const double half = 0.5 * (open + shut);
                (free(half) ? open : shut) = half;
            }
            return open;
        };
        Line line;
        bool was = false;
        for (int k = 0; k <= steps; ++k)
        {
            const double turn = 360.0 * k / steps, before = 360.0 * (k - 1) / steps;
            const bool is = near.empty() || free(turn);
            if (is && !was && k > 0)
                line.push_back(at(crossing(turn, before)));
            if (is)
                line.push_back(at(turn));
            if (!is && was)
                line.push_back(at(crossing(before, turn)));
            if ((!is || k == steps) && line.size() > 1)
                out.push_back(std::move(line));
            if (!is || k == steps)
                line.clear();
            was = is;
        }
    }
    return out;
}

std::vector<StrikeFallout> Strike::fallout(const People *people, Work *work) const
{
    std::vector<StrikeFallout> out;
    struct Alone
    {
        std::vector<Plume> levels;
        std::optional<Plume> whole;
    };
    std::map<const Nuclear *, Alone> known;
    // What each burst leaves out beyond this adds up to little.
    const double least = std::rbegin(kFalloutGy)->gray / (m_bursts.size() > 1 ? 10 * std::min<double>(20, static_cast<double>(m_bursts.size())) : 1);
    // A map of the dose, flat but for the narrowing of the degrees of longitude, around all bursts.
    double west = 1e9, east = -1e9, south = 1e9, north = -1e9, finest = 1e9;
    const double origin = m_bursts.empty() ? 0 : m_bursts[0].longitudeDeg;
    struct Box
    {
        double west, east, south, north;
    };
    std::vector<Box> boxes;
    const float before = people ? kCounting : kRinging;
    const std::size_t kinds = std::set<std::shared_ptr<const Nuclear>>(m_weapons.begin(), m_weapons.end()).size();
    for (std::size_t i = 0; i < m_bursts.size(); ++i)
    {
        if (stopped(work))
            return {};
        const Burst &b = m_bursts[i];
        auto [found, isNew] = known.try_emplace(m_weapons[i].get());
        if (isNew)
        {
            found->second = {plumes(*m_weapons[i]), outline(*m_weapons[i], least)};
            tell(work, before + (kOutlining - before) * static_cast<float>(known.size()) / static_cast<float>(kinds));
        }
        Box box{1e9, -1e9, 1e9, -1e9};
        for (const Plume &p : found->second.levels)
        {
            auto level = std::find_if(out.begin(), out.end(), [&](const StrikeFallout &f) { return f.doseGy == p.doseGy; });
            if (level == out.end())
                level = out.insert(std::upper_bound(out.begin(), out.end(), p.doseGy, [](double dose, const StrikeFallout &f) { return dose > f.doseGy; }), StrikeFallout{p.name, p.doseGy, 0, p.main, {}, 0});
            level->reachM = std::max(level->reachM, p.reachM);
            double side = 0;
            for (const Offset &o : p.outline)
                side = std::max(side, o.crosswindM);
            finest = std::min(finest, side / 10);
        }
        if (found->second.whole)
            for (const Offset &o : found->second.whole->outline)
            {
                const Position at = positionAt(b.latitudeDeg, b.longitudeDeg, std::hypot(o.downwindM, o.crosswindM) * 1.05, b.weapon.windToDeg + std::atan2(o.crosswindM, o.downwindM) / kStrikeRad);
                const double lon = origin + std::remainder(at.longitudeDeg - origin, 360.0);
                box = {std::min(box.west, lon), std::max(box.east, lon), std::min(box.south, at.latitudeDeg), std::max(box.north, at.latitudeDeg)};
            }
        boxes.push_back(box);
        west = std::min(west, box.west), east = std::max(east, box.east), south = std::min(south, box.south), north = std::max(north, box.north);
    }
    if (out.empty())
        return out;
    south = std::max(south, -85.0), north = std::min(north, 85.0);
    const double metresNorth = kStrikeRad * kEarthRadiusM, metresEast = metresNorth * std::cos(0.5 * (south + north) * kStrikeRad);
    const double longest = std::max((east - west) * metresEast, (north - south) * metresNorth);
    const double cell = std::max(longest / 1500, std::min(finest, longest / 400));
    const double stepLon = cell / metresEast, stepLat = cell / metresNorth;
    const int columns = 2 + static_cast<int>((east - west) / stepLon), rows = 2 + static_cast<int>((north - south) / stepLat);
    std::vector<double> dose(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows));
    std::atomic<std::size_t> filled{0};
    parallel(threads(), rows, [&](int from, int to) {
        for (std::size_t i = 0; i < m_bursts.size() && !stopped(work); ++i)
        {
            tell(work, kOutlining + (kAdding - kOutlining) * static_cast<float>(filled += static_cast<std::size_t>(to - from)) / static_cast<float>(static_cast<std::size_t>(rows) * m_bursts.size()));
            const Burst &b = m_bursts[i];
            const Box &box = boxes[i];
            if (box.west > box.east || b.seconds >= kPlumeSeconds)
                continue;
            for (int row = std::max(from, static_cast<int>((box.south - south) / stepLat)); row < to && south + row * stepLat <= box.north + stepLat; ++row)
                for (int column = std::max(0, static_cast<int>((box.west - west) / stepLon)); column < columns && west + column * stepLon <= box.east + stepLon; ++column)
                {
                    const Bearing towards = bearingTo(b.latitudeDeg, b.longitudeDeg, south + row * stepLat, west + column * stepLon);
                    dose[static_cast<std::size_t>(row) * static_cast<std::size_t>(columns) + static_cast<std::size_t>(column)] += m_weapons[i]->falloutToward(towards.distanceM, towards.degrees)->doseGy(0, kPlumeSeconds - b.seconds);
                }
        }
    }, 8);
    const auto at = [&](int column, int row) { return dose[static_cast<std::size_t>(row) * static_cast<std::size_t>(columns) + static_cast<std::size_t>(column)]; };
    for (StrikeFallout &level : out)
    {
        // The dose fades by a constant share per metre, so go by its logarithm.
        for (const std::vector<GridPoint> &points : contours(columns, rows, [&](int column, int row) { return std::log(std::max(at(column, row), 1e-30) / level.doseGy); }))
        {
            Line line;
            for (const GridPoint &p : points)
                line.push_back({south + p.row * stepLat, std::remainder(west + p.column * stepLon, 360.0)});
            level.edge.push_back(std::move(line));
        }
        tell(work, kAdding + (kPeopling - kAdding) * static_cast<float>(&level - out.data() + 1) / static_cast<float>(out.size()));
    }
    if (people)
    {
        // Whoever lives in each cell of the map, one row of tiles after another on several cores. Only what lies under the plumes
        // is looked at.
        const double lon = 0.5 * (west + east);
        const int tiles = people->tileRows();
        std::vector<std::vector<double>> sums(static_cast<std::size_t>(tiles), std::vector<double>(out.size()));
        std::atomic<int> looked{0};
        parallel(threads(), tiles, [&](int first, int last) {
            for (int tile = first; tile < last && !stopped(work); ++tile)
            {
                people->walkRows(tile, tile + 1, [&](const People::Region &part) {
                    // Only a single cell says where it is in degrees.
                    const double latitude = part.level > 0 ? std::asin(part.sinLat) / kStrikeRad : part.latitudeDeg;
                    const double longitude = part.level > 0 ? std::atan2(part.sinLon, part.cosLon) / kStrikeRad : part.longitudeDeg;
                    const double touches = part.reachM / metresNorth, across = std::remainder(longitude - lon, 360.0);
                    const double wide = touches / std::max(0.01, part.cosLat) + stepLon;
                    if (latitude - touches - stepLat > north || latitude + touches + stepLat < south || std::abs(across) - wide > 0.5 * (east - west))
                        return false;
                    if (part.level > 0)
                        return true;
                    const int row = static_cast<int>(std::lround((latitude - south) / stepLat)), column = static_cast<int>(std::lround((lon + across - west) / stepLon));
                    if (row < 0 || row >= rows || column < 0 || column >= columns)
                        return false;
                    const double here = at(column, row);
                    for (std::size_t k = 0; k < out.size(); ++k)
                        if (here >= out[k].doseGy)
                            sums[static_cast<std::size_t>(tile)][k] += part.people;
                    return false;
                });
                tell(work, kPeopling + (1 - kPeopling) * static_cast<float>(++looked) / static_cast<float>(tiles));
            }
        }, 1);
        for (const std::vector<double> &sum : sums)
            for (std::size_t k = 0; k < out.size(); ++k)
                out[k].people += sum[k];
    }
    return out;
}

Strike::Reach Strike::reach(const People *people, Work *work) const
{
    Reach out;
    if (m_bursts.empty())
        return out;
    std::map<const Nuclear *, std::vector<Zone>> known;
    std::vector<const std::vector<Zone> *> of;
    for (const auto &weapon : m_weapons)
    {
        auto [found, isNew] = known.try_emplace(weapon.get());
        if (isNew)
            found->second = zones(*weapon, true);
        of.push_back(&found->second);
    }
    std::vector<Radii> rings;
    for (std::size_t k = 0; k < of[0]->size() && !stopped(work); ++k)
    {
        tell(work, kRinging * static_cast<float>(k) / static_cast<float>(of[0]->size()));
        Zone zone = (*of[0])[k];
        Radii radii;
        for (const std::vector<Zone> *all : of)
        {
            radii.push_back((*all)[k].radiusM);
            if ((*all)[k].radiusM > zone.radiusM)
                zone = (*all)[k];
        }
        if (zone.radiusM <= 0)
            continue;
        // As in zones(): two rings on top of each other cannot be told apart.
        if (!out.rings.empty() && out.rings.back().zone.kind == zone.kind && zone.radiusM < 1.02 * out.rings.back().zone.radiusM)
        {
            out.rings.back().zone.main |= zone.main;
            continue;
        }
        StrikeRing ring{zone, edge(radii)};
        // For places where nobody lives: the weapon that reaches furthest, on empty ground.
        const BombRisk risk = bombRisk(*m_weapons[static_cast<std::size_t>(std::max_element(radii.begin(), radii.end()) - radii.begin())]);
        ring.share = Crowd().losses([&](double d) { return risk.at(d).all(); }, {zone.radiusM}).front().share;
        ring.shareByDay = Crowd().losses([&](double d) { return risk.at(d, BombRisk::kOutdoors).all(); }, {zone.radiusM}).front().share;
        out.rings.push_back(std::move(ring));
        rings.push_back(std::move(radii));
    }
    if (people)
    {
        const Count counted = count(*people, rings, work);
        for (std::size_t k = 0; k < rings.size(); ++k)
        {
            StrikeRing &ring = out.rings[k];
            ring.people = counted.inside[k], ring.killed = counted.killed[k], ring.killedByDay = counted.killedByDay[k];
            if (ring.people >= 1)
                ring.share = ring.killed / ring.people, ring.shareByDay = ring.killedByDay / ring.people;
        }
        out.toll = counted.toll;
    }
    out.fallout = fallout(people, work);
    if (work)
        work->done = 1;
    return out;
}

std::vector<War> readWars(const std::string &text)
{
    std::vector<War> out;
    std::istringstream lines(text);
    std::string line;
    const auto next = [&](std::vector<std::string> &cells) {
        cells.clear();
        if (!std::getline(lines, line))
            return false;
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        std::size_t from = 0;
        for (std::size_t tab; (tab = line.find('\t', from)) != std::string::npos; from = tab + 1)
            cells.push_back(line.substr(from, tab - from));
        cells.push_back(line.substr(from));
        return true;
    };
    const auto number = [](const std::string &s) { return std::strtod(s.c_str(), nullptr); };
    std::vector<std::string> cells;
    if (!next(cells))
        return out;
    const int count = std::atoi(cells[0].c_str());
    for (int i = 0; i < count && next(cells); ++i)
        if (cells.size() >= 8)
        {
            War war;
            war.id = cells[0], war.name = cells[1], war.about = cells[3], war.source = cells[4], war.link = cells[5], war.documented = cells[6], war.assumed = cells[7];
            war.year = std::atoi(cells[2].c_str());
            out.push_back(std::move(war));
        }
    std::map<double, double> heights; // the search takes a moment, and many weapons are alike
    std::map<std::string, double> spacings;
    struct Window
    {
        double from = 0, to = 0;
        std::vector<std::size_t> bursts;
    };
    std::map<std::string, std::map<std::string, Window>> windows;
    while (next(cells))
    {
        if (cells.size() < 11)
            continue;
        const auto war = std::find_if(out.begin(), out.end(), [&](const War &w) { return w.id == cells[0]; });
        if (war == out.end())
            continue;
        Burst b;
        b.place = cells[1];
        b.latitudeDeg = number(cells[2]);
        b.longitudeDeg = number(cells[3]);
        b.weapon.yieldKt = number(cells[4]);
        if (cells[5] == "air")
        {
            // Where the source gives no height, the one that flattens the most houses.
            const auto [found, isNew] = heights.try_emplace(b.weapon.yieldKt, 0.0);
            if (isNew)
                found->second = furthestReachBurstHeight(b.weapon.yieldKt);
            b.weapon.burstHeightM = cells[6].empty() ? found->second : number(cells[6]);
        }
        if (!validate(b.weapon).empty())
            continue;
        Window &window = windows[war->id][cells[8]];
        const std::size_t dash = cells[8].find('-');
        window.from = 60 * number(cells[8]);
        window.to = dash == std::string::npos ? window.from : 60 * number(cells[8].substr(dash + 1));
        const int weapons = std::max(1, std::atoi(cells[7].c_str()));
        double spacing = 0;
        if (weapons > 1)
        {
            const auto [found, isNew] = spacings.try_emplace(cells[4] + cells[5] + cells[6], 0.0);
            if (isNew)
                found->second = touchingSpacing(b.weapon);
            spacing = found->second;
        }
        for (Burst &one : spread(b, weapons, spacing))
        {
            window.bursts.push_back(war->bursts.size());
            war->bursts.push_back(std::move(one));
        }
    }
    // Weapons that share a window go off one after another through it. Those without a time go off at the start of the
    // first window.
    for (War &war : out)
    {
        double first = -1;
        for (const auto &[name, window] : windows[war.id])
            if (!name.empty() && (first < 0 || window.from < first))
                first = window.from;
        for (const auto &[name, window] : windows[war.id])
            for (std::size_t i = 0; i < window.bursts.size(); ++i)
                war.bursts[window.bursts[i]].seconds = name.empty() ? 0.0 : window.from - first + (window.to - window.from) * static_cast<double>(i) / static_cast<double>(window.bursts.size());
    }
    return out;
}
} // namespace impact
