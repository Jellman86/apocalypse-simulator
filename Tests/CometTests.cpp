#include "ImpactCore/Comet.h"
#include "ImpactCore/Danger.h"
#include "ImpactCore/Deaths.h"
#include "ImpactCore/Layers.h"
#include "ImpactCore/Report.h"
#include "ImpactCore/Strike.h"
#include "ImpactCore/Veil.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

using namespace impact;

static int failures = 0, checks = 0;

static void near(const char *what, double got, double want, double off)
{
    ++checks;
    if (!(std::abs(got - want) <= off))
        ++failures, std::printf("FAIL %s: %.6g, not %.6g\n", what, got, want);
}

static void truth(const char *what, bool ok)
{
    ++checks;
    if (!ok)
        ++failures, std::printf("FAIL %s\n", what);
}

int main(int argc, char **argv)
{
    const bool table = argc > 1 && !std::strcmp(argv[1], "table");
    constexpr double day = 86400, km = 1000;

    // The real one: a comet about 1.5 km wide [Movshovitz et al. 2012] that went round Jupiter in 2 years and came to 1.3 times its
    // radius from the centre [Chodas & Yeomans 1996]. Its pieces took 5.5 days to hit. Nothing is fitted.
    {
        const Breakup real{1.26687e17, 1.3 * 71492 * km, 2 * 365.25 * day, 1500};
        if (table)
            std::printf("Shoemaker-Levy 9: a string of %.1f days, really 5.5\n", real.stringSeconds() / day);
        near("the string of Shoemaker-Levy 9, against the real one", real.stringSeconds() / day / 5.5, 1.6, 0.1);
        const Breakup back = Breakup::toLast(real.stringSeconds(), 1500, real.closestM);
        Breakup same = back;
        near("an orbit for a string, and the string of that orbit", same.stringSeconds() / real.stringSeconds(), 1, 1e-9);
    }

    CometScenario s;
    s.piece = {700, 1000, 11100, 45, 2500, 0, 0};
    s.latitudeDeg = 40, s.longitudeDeg = -100, s.headingDeg = 120;
    // Round the Earth: always the same latitude, and further west by the turning of the Earth.
    {
        const std::vector<CometPiece> p = cometPieces(s);
        truth("all of them", p.size() == 20);
        near("the first at once", p.front().seconds, 0, 0);
        near("the last at the end", p.back().seconds, s.seconds, 1);
        for (const CometPiece &one : p)
        {
            near("the same latitude", one.latitudeDeg, 40, 1e-9), near("the same way down", one.angleDeg, 45, 1e-9), near("the same way", one.headingDeg, 120, 1e-9);
            near("as far as the Earth has turned", std::remainder(one.longitudeDeg + 100 + 360 * one.seconds / 86164.1, 360.0), 0, 1e-6);
        }
        near("the second as on Jupiter, hours", p[1].seconds / 3600 * (131.908 * 3600 / s.seconds), 6.65, 0.01);
        s.pieces = 2;
        truth("two of them", cometPieces(s).size() == 2);
        s.pieces = 60;
        const std::vector<CometPiece> many = cometPieces(s);
        truth("in order", std::is_sorted(many.begin(), many.end(), [](const CometPiece &a, const CometPiece &b) { return a.seconds < b.seconds; }));
    }

    // Straight from its way round the Sun: a line across one face of the Earth within minutes.
    s.circling = false, s.pieces = 13, s.piece.speedMps = 51000;
    {
        const std::vector<CometPiece> p = cometPieces(s);
        near("the first where it was wanted", p.front().latitudeDeg + p.front().longitudeDeg, -60, 1e-9);
        double steepest = 0, latest = 0;
        for (const CometPiece &one : p)
        {
            steepest = std::max(steepest, one.angleDeg), latest = std::max(latest, one.seconds);
            truth("not too shallow", one.angleDeg >= 4.99);
            if (table)
                std::printf("%6.0f s: %6.1f %7.1f, %4.1f degrees, towards %3.0f\n", one.seconds, one.latitudeDeg, one.longitudeDeg, one.angleDeg, one.headingDeg);
        }
        truth("one of them nearly straight down", steepest > 75);
        truth("within minutes", latest > 120 && latest < 900);
        truth("the last comes the other way", std::cos((p.back().headingDeg - p.front().headingDeg) * 3.14159265 / 180) < -0.2);
        near("and just skims it", p.back().angleDeg, 5, 0.1);
        // Without the pull of the Earth, 45 degrees is 45 degrees away from the place below them. It draws them in, so it is more.
        const double across = bearingTo(p.front().latitudeDeg, p.front().longitudeDeg, p.back().latitudeDeg, p.back().longitudeDeg).distanceM / kEarthRadiusM * 180 / 3.14159265;
        truth("more than a straight line would", across > 45 + 85 && across < 145);
        // The slower they are the more it bends them.
        s.piece.speedMps = 20000;
        const std::vector<CometPiece> slow = cometPieces(s);
        const double wider = bearingTo(slow.front().latitudeDeg, slow.front().longitudeDeg, slow.back().latitudeDeg, slow.back().longitudeDeg).distanceM / kEarthRadiusM * 180 / 3.14159265;
        if (table)
            std::printf("They cover %.0f degrees at 51 km/s and %.0f at 20 km/s, in %.0f and %.0f s\n", across, wider, latest, slow.back().seconds);
        truth("further round if they are slow", wider > across + 10);
        for (const double speed : {16600.0, 25000.0, 35000.0, 45000.0, 60000.0, 72000.0})
        {
            s.piece.speedMps = speed;
            truth("can be used", validate(s).empty());
            const std::vector<CometPiece> q = cometPieces(s);
            if (table)
                std::printf("%.1f km/s: %.0f s, the earliest after %.0f s\n", speed / km, q.back().seconds, q[1].seconds);
            truth("all of them come after the first, or almost", q[1].seconds > -60);
        }
        s.piece.speedMps = 12000;
        truth("a comet cannot come this slowly", !validate(s).empty());
    }

    // What one place gets is the worst that any of them does there.
    {
        s.circling = true, s.pieces = 20, s.piece.speedMps = 11100, s.seconds = 5.5 * day;
        const Comet comet(s, [](double, double longitude) { return longitude < -120 ? 4000.0 : 0.0; });
        near("twenty times the energy", comet.energyJ() / comet.hit(0).summary().entryEnergyJ, 20, 1e-9);
        truth("sea and land", comet.hit(0).scenario().waterDepthM == 0 && std::any_of(comet.pieces().begin(), comet.pieces().end(), [](const CometPiece &p) { return p.longitudeDeg < -120; }));
        for (const std::size_t i : {std::size_t{0}, std::size_t{4}, std::size_t{19}})
        {
            const CometPiece &p = comet.pieces()[i];
            const Position by = positionAt(p.latitudeDeg, p.longitudeDeg, 30 * km, 10);
            const Comet::Here here = comet.at(by.latitudeDeg, by.longitudeDeg);
            truth("it is the one next to it", here.pressure.piece == static_cast<int>(i));
            near("closest", here.closestM, 30 * km, 1);
            truth("after it has come", here.pressure.seconds > p.seconds && here.pressure.seconds < p.seconds + 200);
            truth("no less than from that one alone", here.killed >= 0.01 && here.killed <= 1);
        }
        const Comet::Here far = comet.at(-80, 0);
        near("nobody dies at the South Pole", far.killed, 0, 0.01);
        near("the comet before it broke up, m", wholeCometM(s), 1900, 1);
    }

    // Who dies, and where the edges run.
    {
        s.circling = true, s.pieces = 20, s.piece.speedMps = 11100, s.seconds = 5.5 * day, s.latitudeDeg = 40, s.longitudeDeg = -3.7;
        const std::optional<People> people = People::load("Content/Data/People.bin");
        truth("people", people.has_value());
        const Comet comet(s, {});
        Work work;
        const Comet::Reach reach = comet.reach(&*people, &work);
        const Comet::Toll &toll = reach.toll;
        near("it tells when it is done", work.done, 1, 0);
        double sum = 0, most = 0;
        for (std::size_t i = 0; i < comet.pieces().size(); ++i)
        {
            const CometPiece &p = comet.pieces()[i];
            sum += toll.alone[i], most = std::max(most, toll.alone[i]);
            const std::vector<Crowd::Loss> by = Crowd(*people, p.latitudeDeg, p.longitudeDeg).losses([&](double d, double bearing) { return riskAt(comet.hit(i), d, bearing - p.headingDeg * 3.14159265358979 / 180).all(); }, {[](double) { return 2e7; }});
            if (table)
                std::printf("piece %2zu at %6.1f %7.1f: %11.0f killed, %11.0f by the other way of counting\n", i, p.latitudeDeg, p.longitudeDeg, toll.alone[i], by[0].killed);
            near("as many as counted ring by ring", toll.alone[i] / std::max(by[0].killed, 1.0), 1, by[0].killed > 1000 ? 0.12 : 1e9);
        }
        if (table)
            std::printf("all together: %.0f, and %.0f one by one\n", toll.killed, sum);
        truth("nobody dies twice", toll.killed <= sum && toll.killed >= most);
        truth("they lie far apart", toll.killed > 0.95 * sum);

        // All at one place within a minute: those who live through one may die of the next, but nobody dies twice.
        s.seconds = 60, s.pieces = 3;
        const Comet close(s, {});
        const Comet::Reach near3 = close.reach(&*people);
        const Comet::Toll &same = near3.toll;
        truth("less than three times as many", same.killed < 0.8 * (same.alone[0] + same.alone[1] + same.alone[2]) && same.killed > same.alone[0]);

        const std::vector<Comet::Ring> &rings = near3.rings, &apart = reach.rings;
        truth("rings", rings.size() >= 5 && rings.size() == zones(close.hit(0)).size());
        const auto blast = std::find_if(rings.begin(), rings.end(), [](const Comet::Ring &r) { return r.zone.kind == ZoneKind::Blast; });
        const auto wide = std::find_if(apart.begin(), apart.end(), [](const Comet::Ring &r) { return r.zone.kind == ZoneKind::Ground; });
        truth("one line around those that overlap, in stretches", blast != rings.end() && blast->edge.size() <= 7);
        truth("one each for those that do not", wide != apart.end() && wide->edge.size() == 20);
        const Position &rim = wide->edge[7].front();
        near("as far as it goes", bearingTo(comet.pieces()[7].latitudeDeg, comet.pieces()[7].longitudeDeg, rim.latitudeDeg, rim.longitudeDeg).distanceM, wide->zone.radiusM, 1);
        double people3 = 0;
        for (const CometPiece &p : comet.pieces())
            people3 += people->within(p.latitudeDeg, p.longitudeDeg, wide->zone.radiusM);
        near("the people inside, km apart from each other", wide->people / people3, 1, 0.15);
        for (const std::vector<Comet::Ring> *all : {&rings, &apart})
            for (const Comet::Ring &r : *all)
                truth("no more die inside than live there, or than in the whole world", r.killed <= r.people * 1.000001 && r.killed <= (all == &rings ? same : toll).killed * 1.000001);
        const auto windows = std::find_if(apart.begin(), apart.end(), [](const Comet::Ring &r) { return !std::strcmp(r.zone.name, "Some windows break"); });
        truth("nearly all that die, die where windows break", windows != apart.end() && windows->killed > 0.99 * toll.killed);
        truth("without people it still knows the edges", comet.reach(nullptr).rings.size() == apart.size());

        // Around each piece a circle of its own.
        for (const Comet::Ring &r : apart)
        {
            truth("a radius for every piece", r.radiiM.size() == comet.pieces().size());
            truth("none wider than the widest", *std::max_element(r.radiiM.begin(), r.radiiM.end()) <= r.zone.radiusM * (1 + 1e-9));
            for (std::size_t i = 0; i < r.radiiM.size(); ++i)
                truth("the middle of a circle lies inside", r.radiiM[i] <= 0 || comet.reaches(r.radiiM, comet.pieces()[i].latitudeDeg, comet.pieces()[i].longitudeDeg));
            const Position beyond = positionAt(comet.pieces()[0].latitudeDeg, comet.pieces()[0].longitudeDeg, 1.01 * r.radiiM[0], 0);
            std::vector<double> only(r.radiiM.size(), 0.0);
            only[0] = r.radiiM[0];
            truth("a place just outside does not", !comet.reaches(only, beyond.latitudeDeg, beyond.longitudeDeg));
        }

        // Close to a piece that one is the worst, and one line for each of them in the file.
        for (const int i : {0, 5, 19})
            truth("the worst is the nearest", comet.at(comet.pieces()[i].latitudeDeg + 0.05, comet.pieces()[i].longitudeDeg).worst == i);
        const std::string table2 = piecesCsv(comet, toll);
        truth("a line for each piece", std::count(table2.begin(), table2.end(), '\n') == 1 + static_cast<int>(comet.pieces().size()));

        // The same as colours on a map.
        const CometPiece &seventh = comet.pieces()[7];
        const std::vector<float> dead = cometMap(comet, Layer::Death, seventh.latitudeDeg, seventh.longitudeDeg, 50 * km, 101);
        near("sure to die in the middle of the map", dead[50 * 101 + 50], 1, 0.01);
        near("as at that place itself", dead[70 * 101 + 50], comet.at(positionAt(seventh.latitudeDeg, seventh.longitudeDeg, 40.0 * km / 101 * 50, 0).latitudeDeg, seventh.longitudeDeg).killed, 0.03);
        // One by one, what kills people adds up to all of it.
        const auto by = [](const Comet::Here &h) { // the light and the glow meet the same people
            const double lit = 1 - (1 - h.flash.chance / kInTheLight) * (1 - h.sky.chance / kInTheLight);
            return 1 - (1 - h.buried.chance) * (1 - h.blast.chance) * (1 - kInTheLight * lit) * (1 - h.shook.chance) * (1 - h.roofs.chance);
        };
        const Comet::Here beside = comet.at(seventh.latitudeDeg + 0.1, seventh.longitudeDeg);
        near("the perils make up the whole", by(beside), beside.killed, 1e-9);
        truth("it is worse outdoors", beside.indoors <= beside.killed && beside.killed <= beside.outdoors);
        // Between all of the pieces: a wall keeps out the light of every one, and what counts is when the first of them kills.
        int early = 0;
        for (const CometPiece &p : comet.pieces())
            for (const double north : {0.05, 0.15, 0.3})
            {
                const Comet::Here h = comet.at(p.latitudeDeg + north, p.longitudeDeg);
                truth("no more by the light than are in it", h.flash.chance <= kInTheLight + 1e-12 && h.sky.chance <= kInTheLight + 1e-12);
                double first = 1e30, worst = 0, when = 0;
                for (std::size_t i = 0; i < comet.pieces().size(); ++i)
                {
                    const CometPiece &q = comet.pieces()[i];
                    const Bearing way = bearingTo(q.latitudeDeg, q.longitudeDeg, p.latitudeDeg + north, p.longitudeDeg);
                    const double bearing = (way.degrees - q.headingDeg) * 3.14159265358979 / 180;
                    const Risk one = riskAt(comet.hit(i), way.distanceM, bearing);
                    const double kills = 1 - (1 - one.pressure) * (1 - one.wind), at = q.seconds + comet.hit(i).effectsAt(way.distanceM, bearing).blastArrivalSeconds;
                    if (kills >= Danger::kFew)
                        first = std::min(first, at);
                    if (kills > worst)
                        worst = kills, when = at;
                }
                if (worst >= Danger::kFew)
                    near("the first deadly blast", h.blast.seconds, first, 1e-6), early += first < when;
            }
        truth("which is not always the worst", early > 0);
        truth("each blast has a time of its own", !happens(Layer::Arrival, comet) && !read(Layer::Arrival, comet, seventh.latitudeDeg, seventh.longitudeDeg + 0.2));
        const std::optional<Reading> hardest = read(Layer::Pressure, comet, seventh.latitudeDeg, seventh.longitudeDeg + 0.2);
        near("the most of any", hardest ? hardest->value : 0, comet.at(seventh.latitudeDeg, seventh.longitudeDeg + 0.2).pressure.much, 1e-6);
    }

    // Pieces large enough to make the sky glow all over the world.
    {
        s.circling = true, s.pieces = 2, s.piece.speedMps = 11100, s.piece.diameterM = 6000, s.seconds = day;
        Comet comet(s, {});
        const double before = comet.at(0, 100).heat.much;
        comet.workOutSky();
        truth("they do", comet.hit(0).sky() != nullptr);
        if (table)
            std::printf("heat far away: %.3g J/m2 by the formula, %.3g worked out\n", before, comet.at(0, 100).heat.much);
    }

    // What they leave in the air adds up, but no forest burns twice.
    {
        s.circling = false, s.pieces = 5, s.piece.speedMps = 30000, s.piece.diameterM = 4000, s.latitudeDeg = 50, s.longitudeDeg = 20;
        const std::optional<Relief> relief = Relief::load("Content/Data/Relief.bin");
        const std::optional<Weather> weather = Weather::load("Content/Data/Weather.bin");
        if (!relief || !weather)
        {
            std::printf("FAIL Content/Data is missing: run this from the folder of the project\n");
            return 1;
        }
        Comet comet(s, [&](double latitude, double longitude) { const Place p = relief->at(latitude, longitude); return p.ocean ? -p.heightM : 0.0; });
        comet.workOutSky();
        const VeilLoads all = veilOf(comet, *relief);
        double burnt = 0, rock = 0, widest = 0;
        for (std::size_t i = 0; i < comet.pieces().size(); ++i)
        {
            const VeilLoads one = veilOf(comet.hit(i), *relief, comet.pieces()[i].latitudeDeg, comet.pieces()[i].longitudeDeg);
            burnt += one.burntM2, rock += one.best.rock, widest = std::max(widest, one.burntM2);
        }
        if (table)
            std::printf("dust of five pieces of 4 km: %.3g kg, soot %.3g to %.3g kg from %.3g km2 of fires, and %.3g if each burnt its own\n", all.best.rock, all.least.soot, all.most.soot, all.burntM2 / 1e6, burnt / 1e6);
        near("all of the dust", all.best.rock / rock, 1, 1e-9);
        truth("fires", all.burntM2 > 1e12);
        truth("the fires no more than once", all.burntM2 <= burnt * (1 + 1e-9) && all.burntM2 >= widest * (1 - 1e-9));
        const DarkSpread years = darkYearsOf(comet, *relief, *weather);
        truth("it gets colder", years.matters());
        const DarkSpread one = darkYearsOf(comet.hit(0), *relief, *weather, 50, 40);
        if (table && years.best && one.best)
            std::printf("coldest year of the world: %.2f degrees colder, and %.2f after one piece alone\n", years.best->coldestWorld(), one.best->coldestWorld());
        truth("more than after one alone", years.best && one.best && years.best->coldestWorld() > one.best->coldestWorld());
    }

    // The comets of the list, and what is refused.
    {
        for (const ImaginedComet &one : imaginedComets())
        {
            truth(one.name, validate(one.scenario).empty());
            const std::vector<CometPiece> p = cometPieces(one.scenario);
            truth("all of its pieces", static_cast<int>(p.size()) == one.scenario.pieces);
            if (table)
                std::printf("%s: %zu pieces from %.0f to %.0f s\n", one.name, p.size(), p.front().seconds, p.back().seconds);
        }
        truth("two of them, with names of their own", imaginedComets().size() == 2 && std::strcmp(imaginedComets()[0].id, imaginedComets()[1].id));
        CometScenario wrong = imaginedComets()[0].scenario;
        wrong.piece.diameterM = 9001;
        truth("a piece too wide", !validate(wrong).empty());
        wrong.piece.diameterM = 9000;
        truth("the widest", validate(wrong).empty());
        wrong.pieces = 1;
        truth("one piece is no string", !validate(wrong).empty());
        wrong.pieces = 5, wrong.circling = false;
        truth("too slow to come straight in", !validate(wrong).empty());
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
