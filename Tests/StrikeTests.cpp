// Checks of several nuclear explosions at once: places, groups, casualties, fallout outlines and the published plans.
// Docs/STRIKE.md lists the results. Needs Content/Data, so run it from the project folder.
#include "ImpactCore/Strike.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

using namespace impact;

static int failures = 0;
static int checks = 0;

static void near(const char *what, double got, double want, double relative)
{
    ++checks;
    if (!(std::abs(got - want) <= std::abs(want) * relative))
    {
        ++failures;
        std::printf("FAIL %s: got %.9g, want %.9g (+/- %.3g%%)\n", what, got, want, relative * 100);
    }
}

static void between(const char *what, double got, double low, double high)
{
    ++checks;
    if (!(got >= low && got <= high))
    {
        ++failures;
        std::printf("FAIL %s: got %.9g, want %.9g to %.9g\n", what, got, low, high);
    }
}

static void truth(const char *what, bool ok)
{
    ++checks;
    if (!ok)
    {
        ++failures;
        std::printf("FAIL %s\n", what);
    }
}

static double seconds() { return static_cast<double>(std::clock()) / CLOCKS_PER_SEC; } // of CPU time

static NuclearScenario weapon(double kilotons, double heightM)
{
    NuclearScenario s;
    s.yieldKt = kilotons;
    s.burstHeightM = heightM;
    return s;
}

static void places()
{
    const double quarter = kEarthRadiusM * std::acos(-1.0) / 2;
    near("equator to pole", bearingTo(0, 20, 90, 0).distanceM, quarter, 1e-9);
    near("due east", bearingTo(0, 10, 0, 11).degrees, 90, 1e-9);
    near("due west", bearingTo(0, -179.5, 0, 179.5).degrees, 270, 1e-9);
    near("across the date line", bearingTo(0, -179.5, 0, 179.5).distanceM, quarter / 90, 1e-9);
    // London to New York: 5570 km, starting at 288 degrees.
    near("London to New York", bearingTo(51.5074, -0.1278, 40.7128, -74.006).distanceM, 5.57e6, 0.002);
    near("London to New York, bearing", bearingTo(51.5074, -0.1278, 40.7128, -74.006).degrees, 288.3, 0.002);
    for (const double lat : {-75.0, -10.0, 0.0, 52.0, 88.0})
        for (const double turn : {0.0, 77.0, 180.0, 301.0})
            for (const double far : {500.0, 4e4, 6e6})
            {
                const Position p = positionAt(lat, 170, far, turn);
                const Bearing b = bearingTo(lat, 170, p.latitudeDeg, p.longitudeDeg);
                near("there and back, distance", b.distanceM, far, 1e-6);
                near("there and back, bearing", std::cos((b.degrees - turn) * std::acos(-1.0) / 180), 1, 1e-6);
                truth("longitude in range", std::abs(p.longitudeDeg) <= 180);
            }
}

static void groups()
{
    Burst middle;
    middle.latitudeDeg = 60, middle.longitudeDeg = 25;
    middle.weapon = weapon(40, 0);
    for (const int count : {1, 2, 7, 10, 19, 50, 200})
    {
        const std::vector<Burst> all = spread(middle, count, 3000);
        truth("as many as asked for", static_cast<int>(all.size()) == count);
        double closest = 1e9, furthest = 0;
        for (std::size_t i = 0; i < all.size(); ++i)
        {
            furthest = std::max(furthest, bearingTo(60, 25, all[i].latitudeDeg, all[i].longitudeDeg).distanceM);
            for (std::size_t j = 0; j < i; ++j)
                closest = std::min(closest, bearingTo(all[i].latitudeDeg, all[i].longitudeDeg, all[j].latitudeDeg, all[j].longitudeDeg).distanceM);
        }
        if (count > 1)
            near("neighbours stay apart", closest, 3000, 0.001);
        // A honeycomb has one point for each 0.866 of the spacing squared.
        if (count >= 7)
            between("they fill a circle", furthest / (3000 * std::sqrt(count * 0.866 / std::acos(-1.0))), 0.6, 1.25);
    }
    // [OTA] page 45: ten bursts of 40 kt over Leningrad with their 5 psi circles touching.
    near("touching circles", touchingSpacing(weapon(40, 1000)), 2 * Nuclear(weapon(40, 1000)).radiusOfOverpressure(5 * kPascalPerPsi), 1e-12);
}

static void outlines()
{
    truth("no fallout from an air burst", plumes(Nuclear(weapon(1000, 3000))).empty());
    for (const double kilotons : {15.0, 800.0, 15000.0})
    {
        const Nuclear bomb(weapon(kilotons, 0));
        const std::vector<Plume> all = plumes(bomb);
        truth("three levels", all.size() == 3);
        double area = 0, reach = 0;
        for (const Plume &p : all)
        {
            truth("weaker reaches further", p.areaM2 > area && p.reachM > reach);
            area = p.areaM2, reach = p.reachM;
            double worst = 0, sum = 0;
            const std::size_t n = p.outline.size();
            for (std::size_t i = 0; i < n; ++i)
            {
                const Offset &a = p.outline[i], &b = p.outline[(i + 1) % n];
                const double here = bomb.falloutAt(a.downwindM, a.crosswindM)->doseGy(0, kPlumeSeconds);
                worst = std::max(worst, std::abs(here / p.doseGy - 1));
                sum += a.downwindM * b.crosswindM - b.downwindM * a.crosswindM;
            }
            between("the dose along the outline", worst, 0, 0.01);
            near("area inside", std::abs(sum) / 2, p.areaM2, 1e-6);
            truth("downwind further than upwind", p.outline[p.outline.size() / 2].downwindM > -p.outline[0].downwindM);
        }
    }
}

static double length(const std::vector<Line> &lines)
{
    double sum = 0;
    for (const Line &line : lines)
        for (std::size_t i = 1; i < line.size(); ++i)
            sum += bearingTo(line[i - 1].latitudeDeg, line[i - 1].longitudeDeg, line[i].latitudeDeg, line[i].longitudeDeg).distanceM;
    return sum;
}

// Square metres inside closed lines, on the flat.
static double area(const std::vector<Line> &lines, double latitudeDeg)
{
    const double metres = kEarthRadiusM * std::acos(-1.0) / 180;
    double sum = 0;
    for (const Line &line : lines)
        for (std::size_t i = 0; i < line.size(); ++i)
        {
            const Position &a = line[i], &b = line[(i + 1) % line.size()];
            sum += 0.5 * (a.longitudeDeg * b.latitudeDeg - b.longitudeDeg * a.latitudeDeg);
        }
    return std::abs(sum) * metres * metres * std::cos(latitudeDeg * std::acos(-1.0) / 180);
}

static const StrikeRing &ring(const Strike::Reach &reach, const char *name)
{
    for (const StrikeRing &r : reach.rings)
        if (std::string(r.zone.name) == name)
            return r;
    truth(name, false);
    return reach.rings.front();
}

static void maps(const People &people)
{
    const double pi = std::acos(-1.0), lat = 52, lon = 21;
    Burst b;
    b.latitudeDeg = lat, b.longitudeDeg = lon, b.weapon = weapon(500, 0);
    const Nuclear bomb(b.weapon);
    const Strike one({b});
    const Strike::Reach alone = one.reach(&people);
    const std::vector<Zone> plain = zones(bomb);
    truth("the same rings as for one weapon", alone.rings.size() == plain.size());
    for (std::size_t i = 0; i < std::min(plain.size(), alone.rings.size()); ++i)
    {
        const StrikeRing &r = alone.rings[i];
        truth("the same name", std::string(r.zone.name) == plain[i].name && r.zone.main == plain[i].main);
        near("radius", r.zone.radiusM, plain[i].radiusM, 1e-12);
        truth("one line", r.edge.size() == 1);
        for (const Position &p : r.edge[0])
            near("on the circle", bearingTo(lat, lon, p.latitudeDeg, p.longitudeDeg).distanceM, r.zone.radiusM, 1e-6);
        near("round", length(r.edge), 2 * pi * r.zone.radiusM, 1e-3);
        if (r.zone.radiusM > 3000)
            near("people inside", r.people, people.within(lat, lon, r.zone.radiusM), 0.02);
    }
    near("toll", alone.toll.killed, one.toll(people).killed, 1e-9);

    // Two circles half a radius apart: the outside is 2 (2 pi - 2 acos(1/4)) r long.
    const double r = ring(alone, "Wooden houses and most trees fall").zone.radiusM;
    Burst c = b;
    const Position there = positionAt(lat, lon, r / 2, 70);
    c.latitudeDeg = there.latitudeDeg, c.longitudeDeg = there.longitudeDeg;
    const Strike::Reach pair = Strike({b, c}).reach(nullptr);
    near("outside of two circles", length(ring(pair, "Wooden houses and most trees fall").edge), 4 * (pi - std::acos(0.25)) * r, 2e-3);
    near("two in one place look like one", length(ring(Strike({b, b}).reach(nullptr), "Wooden houses and most trees fall").edge), 2 * pi * r, 1e-3);
    c.weapon = weapon(1, 0);
    near("a small one inside a large one", length(ring(Strike({c, b}).reach(nullptr), "Wooden houses and most trees fall").edge), 2 * pi * r, 1e-3);

    // Fallout on the grid against the outlines worked out one by one.
    const std::vector<Plume> single = plumes(bomb);
    truth("the same levels", alone.fallout.size() == single.size());
    for (std::size_t i = 0; i < std::min(single.size(), alone.fallout.size()); ++i)
    {
        near("level", alone.fallout[i].doseGy, single[i].doseGy, 1e-12);
        near("area", area(alone.fallout[i].edge, lat), single[i].areaM2, 0.02);
        double worst = 0;
        for (const Line &line : alone.fallout[i].edge)
            for (const Position &p : line)
                worst = std::max(worst, std::abs(one.at(p.latitudeDeg, p.longitudeDeg).falloutGy(0, kPlumeSeconds) / single[i].doseGy - 1));
        between("dose on the outline", worst, 0, 0.05);
        truth("closed", !alone.fallout[i].edge.empty() && bearingTo(alone.fallout[i].edge[0].front().latitudeDeg, alone.fallout[i].edge[0].front().longitudeDeg, alone.fallout[i].edge[0].back().latitudeDeg, alone.fallout[i].edge[0].back().longitudeDeg).distanceM < 1);
        truth("people under it", alone.fallout[i].people > (i ? alone.fallout[i - 1].people : 0));
    }
    // Three together: everywhere on the line the doses add up to the level.
    const std::vector<Burst> group = spread(b, 3, 15000);
    const Strike three(group);
    const Strike::Reach all = three.reach(&people);
    for (const StrikeFallout &f : all.fallout)
    {
        double worst = 0;
        for (const Line &line : f.edge)
            for (const Position &p : line)
                worst = std::max(worst, std::abs(three.at(p.latitudeDeg, p.longitudeDeg).falloutGy(0, kPlumeSeconds) / f.doseGy - 1));
        between("summed dose on the outline", worst, 0, 0.05);
    }
    truth("three reach more than one", area(all.fallout[1].edge, lat) > 2 * area(alone.fallout[1].edge, lat));
}

static void together(const People &people)
{
    // [OTA] page 39 and figure 6: 1 Mt at 6000 ft over Leningrad, taken as 10,000 people per square kilometre, kills
    // 890,000. All the killed are close enough in for the shape of the city not to matter.
    {
        const Nuclear bomb(weapon(1000, 1829));
        const auto area = [&](double psi) { return std::acos(-1.0) * std::pow(bomb.radiusOfOverpressure(psi * kPascalPerPsi), 2); };
        near("Leningrad 1979", 0.01 * (0.98 * area(12) + 0.5 * (area(5) - area(12)) + 0.05 * (area(2) - area(5))), 890e3, 0.05);
    }

    // One burst over a big city against the same counted outwards in narrow rings.
    const double lat = 42.355, lon = -83.06; // Detroit
    const Crowd crowd(people, lat, lon);
    for (const NuclearScenario &w : {weapon(1000, 0), weapon(1000, 1829), weapon(15, 580), weapon(100, 0), weapon(1, 0)})
    {
        const Nuclear bomb(w);
        Burst b;
        b.latitudeDeg = lat, b.longitudeDeg = lon, b.weapon = w;
        const Toll toll = Strike({b}).toll(people);
        const BombRisk risk = bombRisk(bomb);
        const double far = 3 * std::max(risk.blast[3].radiusM, risk.burnM);
        const auto count = [&](const std::function<double(double)> &chance) { return crowd.losses(chance, {far}).front().killed; };
        const double slack = w.yieldKt < 50 ? 0.06 : 0.015; // the inner circles of small weapons are a few cells wide
        near("killed", toll.killed, count([&](double d) { return risk.at(d).all(); }), slack);
        near("killed by day", toll.killedByDay, count([&](double d) { return risk.at(d, BombRisk::kOutdoors).all(); }), slack);
        near("injured", toll.injured, count([&](double d) {
            const Risk here = risk.at(d);
            for (const BombRisk::Band &band : risk.blast)
                if (d <= band.radiusM)
                    return band.injured * (1 - here.heat) * (1 - here.radiation);
            return 0.0;
        }), slack);
        near("exposed", toll.exposed, people.within(lat, lon, risk.blast[3].radiusM), slack);
        std::printf("Detroit now, %5.0f kt at %4.0f m: %4.0f thousand killed at night, %4.0f by day, %4.0f thousand injured\n", w.yieldKt, w.burstHeightM, toll.killed / 1e3, toll.killedByDay / 1e3, toll.injured / 1e3);
        // The share inside each ring, over the city and where nobody lives.
        const std::vector<StrikeRing> rings = Strike({b}).reach(&people).rings, empty = Strike({b}).reach(nullptr).rings;
        for (std::size_t i = 0; i < rings.size(); ++i)
        {
            between("share", rings[i].share, 0, rings[i].shareByDay + 1e-12);
            between("share by day", rings[i].shareByDay, 0, 1 + 1e-12);
            if (rings[i].zone.radiusM > 3000)
                near((std::string("share within ") + rings[i].zone.name).c_str(), rings[i].share, crowd.losses([&](double d) { return risk.at(d).all(); }, {rings[i].zone.radiusM}).front().share, 0.05);
            between("share of empty ground", empty[i].share, 0, 1 + 1e-12);
        }

        // The same place twice kills nobody twice.
        const Toll twice = Strike({b, b}).toll(people);
        near("two bursts at one place", twice.killed, toll.killed, 1e-9);
        // Far away they add up.
        Burst other = b;
        other.latitudeDeg = 55.75, other.longitudeDeg = 37.62; // Moscow
        near("two cities add up", Strike({b, other}).toll(people).killed, toll.killed + Strike({other}).toll(people).killed, 1e-9);
    }

    // Fallout and prompt radiation from two bursts add up, blast does not.
    Burst b;
    b.latitudeDeg = 10, b.longitudeDeg = 20, b.weapon = weapon(100, 0);
    Burst later = b;
    later.seconds = 1800;
    const Position there = positionAt(10, 20, 2e4, 90);
    const StrikeHere one = Strike({b}).at(there.latitudeDeg, there.longitudeDeg), two = Strike({b, later}).at(there.latitudeDeg, there.longitudeDeg);
    truth("fallout reaches there", one.fallout.size() == 1 && two.fallout.size() == 2);
    near("blast of the worst one", two.blast.overpressurePa, one.blast.overpressurePa, 1e-9);
    near("the first fallout", two.falloutSeconds, one.falloutSeconds, 1e-9);
    near("doses add up", two.falloutGy(0, 1e7), one.falloutGy(0, 1e7) + one.falloutGy(0, 1e7 - 1800), 1e-6);
    near("rates add up", two.falloutGyH(2e4), one.falloutGyH(2e4) + one.falloutGyH(2e4 - 1800), 1e-9);
    const StrikeHere close = Strike({b, later}).at(10.01, 20);
    near("prompt doses add up", close.promptGy.best, 2 * Strike({b}).at(10.01, 20).promptGy.best, 1e-9);
    truth("upwind there is none", Strike({b}).at(10, 19).fallout.empty());
}

static void plans(const People &people)
{
    std::ifstream file("Content/Data/Wars.tsv", std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(file)), {});
    double before = seconds();
    const std::vector<War> wars = readWars(text);
    std::printf("read %zu plans in %.0f ms\n", wars.size(), 1000 * (seconds() - before));
    truth("all plans", wars.size() == 12);
    for (const War &war : wars)
    {
        truth("weapons, a source and a year", !war.bursts.empty() && !war.source.empty() && !war.link.empty() && war.year > 1940);
        double last = 0;
        for (const Burst &b : war.bursts)
        {
            truth("usable", validate(b.weapon).empty() && std::abs(b.latitudeDeg) <= 90 && std::abs(b.longitudeDeg) <= 180 && b.seconds >= 0);
            last = std::max(last, b.seconds);
        }
        before = seconds();
        const Strike strike(war.bursts);
        const double made = seconds();
        const Toll toll = strike.toll(people);
        const double counted = seconds();
        const StrikeHere here = strike.at(51.5, -0.1);
        const double looked = seconds();
        std::printf("%-22s %4d %4zu weapons %8.1f Mt, last after %4.0f min, %6.1f M killed %6.1f M injured. ms: made %.0f, counted %.0f, one place %.1f\n", war.id.c_str(), war.year, war.bursts.size(), strike.yieldMt(), last / 60, toll.killed / 1e6, toll.injured / 1e6,
                    1000 * (made - before), 1000 * (counted - made), 1000 * (looked - counted));
        truth("in time to follow a slider", counted - made < 3 && looked - counted < 0.5);
        truth("something is worst somewhere", here.nearest >= 0);
        before = seconds();
        Work work;
        const Strike::Reach reach = strike.reach(&people, &work);
        truth("tells how far it got", work.done == 1);
        const double whole = seconds() - before;
        std::size_t points = 0;
        for (const StrikeRing &r : reach.rings)
            for (const Line &line : r.edge)
                points += line.size();
        for (const StrikeFallout &f : reach.fallout)
            for (const Line &line : f.edge)
                points += line.size();
        std::printf("    map: %.0f ms, %zu rings, %zu fallout levels, %zu points; under deadly fallout %.1f M\n", 1000 * (seconds() - before), reach.rings.size(), reach.fallout.size(), points, reach.fallout.empty() ? 0 : reach.fallout[0].people / 1e6);
        near("the same dead", reach.toll.killed, toll.killed, 1e-9);
        Work cut;
        std::thread other([&] { strike.reach(&people, &cut); });
        while (cut.done < 0.1F)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        cut.stop = true;
        before = seconds();
        other.join();
        truth("stops soon when told to", seconds() - before < std::max(0.2, 0.3 * whole));
        between("people", toll.killed + toll.injured, 0, toll.exposed);
    }
}

int main()
{
    const std::optional<People> people = People::load("Content/Data/People.bin");
    if (!people)
    {
        std::printf("Content/Data/People.bin is missing: run this from the project folder\n");
        return 1;
    }
    places();
    groups();
    outlines();
    together(*people);
    maps(*people);
    plans(*people);
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
