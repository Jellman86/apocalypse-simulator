#include "ImpactCore/Strike.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <sstream>
#include <tuple>
#include <unordered_map>

namespace impact
{
namespace
{
constexpr double kStrikePi = 3.14159265358979323846;
constexpr double kStrikeRad = kStrikePi / 180;
constexpr double kPsi5 = 5 * kPascalPerPsi;

// [OTA] US Congress, Office of Technology Assessment (1979), The Effects of Nuclear War, figure 1 on page 19: the share
// of people killed and injured by the blast between two circles.
struct Band
{
    double psi, killed, injured;
};
constexpr Band kBands[] = {{12, 0.98, 0.02}, {5, 0.50, 0.40}, {2, 0.05, 0.45}, {1, 0.00, 0.25}};

using Key = std::tuple<double, double, double, double, double, double, double>;
Key keyOf(const NuclearScenario &s)
{
    return {s.yieldKt, s.burstHeightM, s.fissionShare.value_or(-1), s.visibilityM, s.windMps, s.windToDeg, s.windShearMpsPerKm};
}

// Doses worth adding up: a ten-thousandth of a gray an hour after one hour is a few times natural background.
constexpr double kLeastRateGyH = 1e-4;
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
    // [GD] Table 12.108: 5 Gy kills most people without care, 1 Gy makes some of them ill.
    struct Level
    {
        double gray;
        const char *name;
        bool main;
    };
    constexpr Level levels[] = {{5, "Fallout deadly after a day outdoors", true}, {1, "Fallout makes you ill after a day outdoors", true}, {0.1, "Fallout worth sheltering from", false}};
    std::vector<Plume> out;
    if (!bomb.falloutAt(0, 0))
        return out;
    const auto dose = [&](double along, double across) { return bomb.falloutAt(along, across)->doseGy(0, kPlumeSeconds); };
    for (const Level &level : levels)
    {
        // The ends on the wind line, looked for outwards from the strongest place.
        double strongest = 0, most = 0;
        for (double d = -3e4; d < 2e6; d += std::max(200.0, 0.02 * std::abs(d)))
            if (const double here = dose(d, 0); here > most)
                most = here, strongest = d;
        if (most < level.gray)
            continue;
        const auto edge = [&](double way) {
            double in = 0, over = 500;
            while (dose(strongest + way * over, 0) >= level.gray)
                in = over, over *= 1.5;
            for (int i = 0; i < 24; ++i)
            {
                const double half = 0.5 * (in + over);
                (dose(strongest + way * half, 0) >= level.gray ? in : over) = half;
            }
            return strongest + way * in;
        };
        const double back = edge(-1), front = edge(1);
        Plume p;
        p.name = level.name;
        p.doseGy = level.gray;
        p.main = level.main;
        // Closer together towards both ends, where the outline turns.
        constexpr int steps = 48;
        std::vector<Offset> side;
        for (int i = 0; i <= steps; ++i)
        {
            const double x = back + (front - back) * 0.5 * (1 - std::cos(kStrikePi * i / steps));
            double in = 0, over = 100;
            while (dose(x, over) >= level.gray)
                in = over, over *= 1.5;
            for (int k = 0; k < 20; ++k)
            {
                const double half = 0.5 * (in + over);
                (dose(x, half) >= level.gray ? in : over) = half;
            }
            side.push_back({x, i == 0 || i == steps ? 0.0 : in});
            p.reachM = std::max(p.reachM, std::hypot(x, side.back().crosswindM));
        }
        for (std::size_t i = 1; i < side.size(); ++i)
            p.areaM2 += (side[i].downwindM - side[i - 1].downwindM) * (side[i].crosswindM + side[i - 1].crosswindM);
        p.outline = side;
        for (std::size_t i = side.size() - 1; i-- > 1;)
            p.outline.push_back({side[i].downwindM, -side[i].crosswindM});
        out.push_back(std::move(p));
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

Toll Strike::toll(const People &people) const
{
    // The strongest band each cell of the grid is in. A cell is about 900 m wide, wider than the inner circles of small
    // weapons, so each is looked at in nine parts.
    constexpr int bands = static_cast<int>(std::size(kBands));
    struct Cell
    {
        double people = 0;
        std::array<std::uint8_t, 9> band{};
    };
    std::unordered_map<std::uint64_t, Cell> cells;
    std::map<const Nuclear *, std::array<double, 4>> radii;
    constexpr double part = 1.0 / 360; // degrees, a third of a cell of 30 arc seconds
    for (std::size_t i = 0; i < m_bursts.size(); ++i)
    {
        const Burst &b = m_bursts[i];
        auto [found, isNew] = radii.try_emplace(m_weapons[i].get());
        if (isNew)
            for (int k = 0; k < bands; ++k)
                found->second[static_cast<std::size_t>(k)] = m_weapons[i]->radiusOfOverpressure(kBands[k].psi * kPascalPerPsi);
        const std::array<double, 4> &reach = found->second;
        // One cell further, for those whose middle is outside.
        people.visit(b.latitudeDeg, b.longitudeDeg, reach[bands - 1] + 1000, [&](double lat, double lon, double distanceM, double count) {
            const std::uint64_t key = (static_cast<std::uint64_t>(std::llround((lat + 90) * 240)) << 32) | static_cast<std::uint32_t>(std::llround((std::remainder(lon, 360.0) + 360) * 240));
            Cell *cell = nullptr;
            const bool whole = distanceM < reach[0] - 1000;
            for (int p = 0; p < 9; ++p)
            {
                const double d = whole ? distanceM : bearingTo(b.latitudeDeg, b.longitudeDeg, lat + (p / 3 - 1) * part, lon + (p % 3 - 1) * part).distanceM;
                int band = 0;
                while (band < bands && d > reach[static_cast<std::size_t>(band)])
                    ++band;
                if (band == bands)
                    continue;
                if (!cell)
                    cell = &cells[key];
                cell->people = std::max(cell->people, count); // a cell on the edge reports only the part inside
                std::uint8_t &worst = cell->band[static_cast<std::size_t>(p)];
                worst = std::max(worst, static_cast<std::uint8_t>(bands - band));
            }
        });
    }
    Toll out;
    for (const auto &[key, cell] : cells)
        for (const std::uint8_t band : cell.band)
            if (band > 0)
            {
                const Band &b = kBands[bands - band];
                out.exposed += cell.people / 9;
                out.killed += cell.people / 9 * b.killed;
                out.injured += cell.people / 9 * b.injured;
            }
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
