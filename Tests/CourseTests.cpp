// Checks of who is killed where and when: the sums have to be those that the rest of the program gives. Docs/PEOPLE.md lists the
// results. Needs Content/Data, so run it from the project folder.
#include "ImpactCore/Climate.h"
#include "ImpactCore/Course.h"
#include "ImpactCore/Layers.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <numeric>
#include <string>
#include <vector>

using namespace impact;

static int failures = 0, checks = 0;

static void near(const std::string &what, double got, double want, double relative)
{
    ++checks;
    const bool ok = std::abs(got - want) <= std::abs(want) * relative;
    failures += !ok;
    std::printf("%s %-60s %.6g against %.6g\n", ok ? "ok  " : "FAIL", what.c_str(), got, want);
}
static void truth(const std::string &what, bool ok)
{
    ++checks;
    failures += !ok;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
}

struct Clock
{
    const char *what;
    std::chrono::steady_clock::time_point from = std::chrono::steady_clock::now();
    ~Clock() { std::printf("     %s took %.0f ms\n", what, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count()); }
};

static void rises(const std::string &what, const Course &course)
{
    bool ok = course.killedBy(-1) == 0 && course.hurtBy(-1) == 0;
    for (double t = 0.1, last = 0; t < 1e7; t *= 1.1)
    {
        const double now = course.killedBy(t);
        ok &= now >= last * (1 - 1e-12);
        last = now;
    }
    truth(what + ": the number of dead only ever grows", ok);
    near(what + ": and ends with all of them", course.killedBy(1e7), course.killed(), 1e-9);
    double sum = 0;
    for (const Course::Land &land : course.lands())
        sum += land.killed;
    near(what + ": the countries add up", sum, course.killed(), 1e-9);
}

// What the map shows, added up.
static double onMap(const std::vector<Lot> &lots, const std::vector<float> &living)
{
    double sum = 0;
    for (std::size_t i = 0; i < lots.size(); ++i)
        sum += static_cast<double>(lots[i].killed) * static_cast<double>(living[i]);
    return sum;
}

int main()
{
    const std::optional<People> people = People::load("Content/Data/People.bin");
    const std::optional<Countries> countries = Countries::load("Content/Data/Countries.bin");
    if (!people || !countries)
    {
        std::printf("FAIL no Content/Data\n");
        return 1;
    }
    constexpr int kSize = 768;

    // Everybody is on the map, once.
    for (const auto &[name, latitude, longitude, half] : {std::tuple{"London", 51.5, -0.12, 50e3}, {"Dhaka", 23.8, 90.4, 300e3}, {"Fiji", -17.8, 179.0, 800e3}, {"Tromso", 69.6, 18.9, 1500e3}, {"The world", 20.0, 60.0, 3.14159265358979 * kEarthRadiusM}})
    {
        const std::vector<float> living = [&] { const Clock clock{name}; return peopleMap(*people, latitude, longitude, half, kSize); }();
        double inside = 0;
        for (int row = 0; row < kSize; ++row)
            for (int column = 0; column < kSize; ++column)
                if (std::hypot(column + 0.5 - kSize / 2, row + 0.5 - kSize / 2) < kSize / 2)
                    inside += static_cast<double>(living[static_cast<std::size_t>(row * kSize + column)]);
        near(std::string(name) + ": people on the map", inside, half > 2e7 ? people->total() : people->within(latitude, longitude, half), half < 1e5 ? 0.01 : 0.005);
    }
    double area = 0;
    for (int row = 0; row < kSize; ++row)
        for (int column = 0; column < kSize; ++column)
            area += cellAreaM2(3.14159265358979 * kEarthRadiusM, kSize, column, row);
    near("The cells cover the whole world", area, 4 * 3.14159265358979 * kEarthRadiusM * kEarthRadiusM, 0.002);

    // One bomb, and a war.
    const auto strike = [&](const std::string &name, const Strike &s, double latitude, double longitude, double half) {
        const Course course = [&] { const Clock clock{"the course"}; return Course::of(s, *people, &*countries); }();
        const Toll toll = s.toll(*people);
        near(name + ": killed", course.killed(), toll.killed, 0.03);
        near(name + ": hurt", course.hurt(), toll.injured, 0.03);
        rises(name, course);
        if (half > 0)
        {
            const std::vector<Lot> lots = [&] { const Clock clock{"the map"}; return lotMap(s, latitude, longitude, half, kSize); }();
            near(name + ": killed on the map", onMap(lots, peopleMap(*people, latitude, longitude, half, kSize)), toll.killed, 0.05);
        }
        return course;
    };
    NuclearScenario w;
    w.yieldKt = 800, w.burstHeightM = 2000;
    const Course paris = strike("800 kt over Paris", Strike({{48.857, 2.352, w, 0, "Paris"}}), 48.857, 2.352, 40e3);
    truth("Paris: in France", !paris.lands().empty() && paris.lands()[0].country && paris.lands()[0].country->code == "FR");
    truth("Paris: nobody before the light and some within ten seconds", paris.killedBy(0) == 0 && paris.killedBy(10) > 0.1 * paris.killed() && paris.killedBy(10) < 0.95 * paris.killed());
    near("Paris: over within two minutes", paris.killedBy(120), paris.killed(), 0.001);
    const Strike two({{48.857, 2.352, w, 0, "Paris"}, {48.80, 2.50, w, 3600, "Paris again"}});
    const Course later = strike("The second an hour later", two, 48.857, 2.352, 40e3);
    truth("The second adds to it only once it goes off", later.killedBy(3500) < 0.999 * later.killed() && std::abs(later.killedBy(3500) - paris.killed()) < 0.12 * paris.killed());
    // Bombs that hardly reach out of a cell of 900 m, in the middle of one and at its corner.
    for (const auto &[yield, within] : {std::pair{0.01, 0.25}, {0.05, 0.2}, {0.1, 0.12}, {1.0, 0.06}, {10.0, 0.04}})
        for (const double off : {0.5, 1.0})
        {
            NuclearScenario small;
            small.yieldKt = yield, small.burstHeightM = 0;
            const Strike one({{48.85 + off / 120, 2.35 + off / 120, small, 0, "Small"}});
            const Course course = Course::of(one, *people, &*countries);
            const Toll toll = one.toll(*people);
            const std::string name = std::to_string(yield) + " kt " + (off < 1 ? "in the middle of a cell" : "at its corner");
            near(name + ": killed", course.killed(), toll.killed, within);
            near(name + ": hurt", course.hurt(), toll.injured, within);
        }
    // Whoever the first bomb kills is not alive until the second one, however much stronger that is.
    {
        NuclearScenario first, second;
        first.yieldKt = 100, second.yieldKt = 800;
        const Course early = Course::of(Strike({{48.857, 2.352, first, 0, "First"}}), *people, &*countries);
        const Course both = Course::of(Strike({{48.857, 2.352, first, 0, "First"}, {48.857, 2.375, second, 1800, "Second"}}), *people, &*countries);
        near("Killed by the first of two bombs before the second", both.killedBy(1700), early.killed(), 0.12);
    }
    {
        std::ifstream file("Content/Data/Wars.tsv", std::ios::binary);
        const std::vector<War> wars = readWars(std::string(std::istreambuf_iterator<char>(file), {}));
        const auto most = std::max_element(wars.begin(), wars.end(), [](const War &a, const War &b) { return a.bursts.size() < b.bursts.size(); });
        truth("There is a war", most != wars.end());
        if (most != wars.end())
        {
            std::printf("     %s, %zu bursts\n", most->name.c_str(), most->bursts.size());
            const Strike all(most->bursts);
            strike(most->name, all, 0, 0, 0);
            const Clock clock{"its map"};
            lotMap(all, 45, 10, 3e6, kSize);
        }
    }

    // A rock, against the way that the panel counts.
    for (const auto &[diameter, latitude, longitude] : {std::tuple{60.0, 48.857, 2.352}, {300.0, 28.6, 77.2}, {2000.0, 40.0, 116.0}})
    {
        Scenario rock;
        rock.diameterM = diameter;
        const Simulation sim(rock);
        const Lots lots = [&] { const Clock clock{"the table"}; return lotsOf(sim, latitude, longitude, 90); }();
        const Course course = [&] { const Clock clock{"the course"}; return Course::of(lots, *people, &*countries, latitude, longitude, 2.1e7); }();
        const double want = Crowd(*people, latitude, longitude).losses([&](double d, double bearing) { return riskAt(sim, d, bearing - 3.14159265358979 / 2).all(); }, {[](double) { return 2.0e7; }})[0].killed;
        const std::string name = std::to_string(static_cast<int>(diameter)) + " m of rock";
        near(name + ": killed", course.killed(), want, 0.04);
        rises(name, course);
    }

    // An earthquake.
    for (const FamousQuake &f : famousQuakes())
        if (std::string(f.id) == "kobe1995" || std::string(f.id) == "turkey2023" || &f == &famousQuakes().front())
        {
            const Quake quake(f.scenario, f.latitudeDeg, f.longitudeDeg);
            const Lots lots = [&] { const Clock clock{"the table"}; return lotsOf(quake, *countries); }();
            const Course course = Course::of(lots, *people, &*countries, f.latitudeDeg, f.longitudeDeg, 5e6);
            near(std::string(f.name) + ": killed", course.killed(), quake.reach(&*people, &*countries).deaths.killed.best, 0.06);
            rises(f.name, course);
        }
    // Two eruptions, and a comet in pieces.
    const std::optional<Weather> weather = Weather::load("Content/Data/Weather.bin");
    const std::optional<Relief> relief = Relief::load("Content/Data/Relief.bin");
    truth("The weather and the ground can be read", weather && relief);
    if (weather && relief)
        for (const FamousEruption &f : famousEruptions())
            if (std::string(f.id).find("pinatubo") != std::string::npos || &f == &famousEruptions().front())
            {
                const Volcano volcano(f.scenario, f.latitudeDeg, f.longitudeDeg, *weather, Climate::landOf(*relief));
                const Lots lots = [&] { const Clock clock{"the table"}; return lotsOf(volcano); }();
                const Course course = Course::of(lots, *people, &*countries, f.latitudeDeg, f.longitudeDeg, 5e6);
                near(std::string(f.name) + ": killed", course.killed(), volcanoToll(volcano.eruption, volcano.ash, *people, f.latitudeDeg, f.longitudeDeg).killed.best, 0.06);
                rises(f.name, course);
            }
    {
        const Comet comet(imaginedComets()[0].scenario, [](double, double) { return 0.0; });
        const Lots lots = [&] { const Clock clock{"the table"}; return lotsOf(comet); }();
        const Course course = [&] { const Clock clock{"the course"}; return Course::of(lots, *people, &*countries, 0, 0, 2.1e7); }();
        near("A comet in pieces: killed", course.killed(), comet.reach(&*people).toll.killed, 0.05);
        rises("A comet in pieces", course);
    }
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
