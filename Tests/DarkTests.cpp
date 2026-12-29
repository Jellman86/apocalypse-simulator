// Checks how the haze after an asteroid clumps, sinks and darkens the Earth, against volcanoes and what climate models found.
//   dark_tests [table]
#include "ImpactCore/Reentry.h"
#include "ImpactCore/Veil.h"

#include <cmath>
#include <cstdio>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace impact;

static int failures = 0, checks = 0;
static bool table = false;
static void inside(const std::string &what, double got, double low, double high)
{
    ++checks;
    if (table)
        std::printf("%-80s %.4g (%g to %g)\n", what.c_str(), got, low, high);
    if (!(got >= low && got <= high))
        ++failures, std::printf("FAIL %s: %g, not between %g and %g\n", what.c_str(), got, low, high);
}

struct Known // what others found, colder by year
{
    const char *name;
    VeilLoad load;
    std::vector<double> colder;
    double low, high; // ours over theirs, at the worst
};

int main(int count, char **)
{
    table = count > 1;
    const auto relief = Relief::load("Content/Data/Relief.bin");
    const auto weather = Weather::load("Content/Data/Weather.bin");
    if (!relief || !weather)
        return std::printf("run this from the folder of the project\n"), 1;
    constexpr double year = 365.25;
    const auto average = [](double from, double to, auto of) {
        double sum = 0;
        for (int i = 0; i < 100; ++i)
            sum += of(from + (i + 0.5) / 100 * (to - from)) / 100;
        return sum;
    };

    // Nothing there changes nothing.
    {
        const DarkYears none({}, *relief, *weather, 150);
        inside("a clear sky lets all the light through", none.light(100), 1, 1);
        inside("and changes no temperature, degrees after 20 years", none.colderWorld(20 * year), -0.1, 0.1);
        inside("in Moscow, the coldest month", none.coldest(55.75, 37.62), 0, 0.4);
        inside("crops grow there as usual", none.growing(55.75, 37.62).months - none.growing(55.75, 37.62).usual, 0, 0);
        inside("the coldest year without any haze", none.coldestWorld(), -0.1, 0.1);
    }

    const std::vector<Known> known = {
        // Measured: Soden et al. (2002), Science 296, 727. The sulphur is that of Docs/VOLCANOES.md.
        {"Pinatubo", {0, 9e9, 0, 0}, {0.3, 0.5, 0.3}, 0.7, 1.3},
        // Soot of a nuclear war. Coupe et al. (2019), Journal of Geophysical Research: Atmospheres 124, 8522, and Docs/WINTER.md.
        {"5 million tonnes of soot", {5e9, 0, 0, 0}, {0.6, 0.88}, 0.7, 1.4},
        {"27 million tonnes of soot", {27e9, 0, 0, 0}, {2, 3.27}, 0.7, 1.4},
        {"150 million tonnes of soot", {150e9, 0, 0, 0}, {5, 8.8, 8.8}, 0.7, 1.4},
        // Chicxulub. Tabor et al. (2020), Geophysical Research Letters 47, e60121, Fig. 2, read off its lines.
        {"650,000 million tonnes of sulphur dioxide", {0, 325e12, 0, 0}, {4.6, 9.3, 11.9, 13.4, 13.3, 10.7, 7.4, 4.5, 3.0, 2.2}, 0.8, 1.25},
        {"20,800 million tonnes of soot", {20800e9, 0, 0, 0}, {6.2, 12.7, 15.9, 14.9, 12.0, 8.4, 5.2, 3.6, 2.5, 1.8}, 0.55, 1.25},
        {"2 million million tonnes of fine dust", {0, 0, 2e15, 0}, {4.5, 2.3, 1.2, 0.8}, 0.3, 1.25},
    };
    std::vector<std::future<std::unique_ptr<DarkYears>>> work;
    for (const Known &one : known)
        work.push_back(std::async(std::launch::async, [&] { return std::make_unique<DarkYears>(one.load, *relief, *weather, 150); }));
    std::vector<std::unique_ptr<DarkYears>> all;
    for (auto &one : work)
        all.push_back(one.get());
    double logs = 0;
    for (std::size_t n = 0; n < known.size(); ++n)
    {
        const DarkYears &d = *all[n];
        double worst = 0, theirs = 0;
        if (table)
            std::printf("%s\n   colder by year, here and theirs:", known[n].name);
        for (std::size_t y = 0; y < known[n].colder.size(); ++y)
        {
            const double here = average(y * year, (y + 1) * year, [&](double t) { return d.colderWorld(t); });
            worst = std::max(worst, here), theirs = std::max(theirs, known[n].colder[y]);
            if (table)
                std::printf("  %.1f %.1f", here, known[n].colder[y]);
        }
        if (table)
            std::printf("\n");
        logs += std::log(worst / theirs) / static_cast<double>(known.size());
        inside(std::string(known[n].name) + ": the coldest year over theirs", worst / theirs, known[n].low, known[n].high);
        for (double t = 0; t < 20 * year; t += 50)
            if (const Shade s = d.veil().shade(t); !(s.through >= 0 && s.through <= 1.001 && s.gives >= 0 && s.gives <= 0.5 && s.keeps >= 0 && s.keeps < 1))
                inside("the light and the heat of a haze can be", 0, 1, 1);
    }
    inside("all of them on average", std::exp(logs), 0.65, 1.15);

    // The haze itself. Pinatubo's was 30 million tonnes with its water, and halved in about a year (Bluth et al. 1997 and others).
    const Veil &pinatubo = all[0]->veil();
    double most = 0;
    for (double t = 0; t < year; t += 10)
        most = std::max(most, pinatubo.restKg(t));
    inside("Pinatubo's acid at its most, million tonnes. It was about 30, but none of it so low", most / 1e9, 12, 37);
    inside("what is left of it after two years", pinatubo.restKg(2 * year) / most, 0.05, 0.4);
    // Soot of a war: Coupe et al. (2019) lose a factor e in 4 to 6 years.
    inside("soot of a war after four years, share", all[3]->veil().sootKg(4 * year) / 150e9, 0.05, 0.5);
    inside("no light to live on under the soot of Chicxulub, days. Theirs: more than a year", all[5]->darkDays(), 180, 730);
    inside("the sulphur does not make it dark enough for that", all[4]->darkDays(), 0, 0);
    inside("the light under it in the first year. Theirs 0.43", average(0, year, [&](double t) { return all[4]->light(t); }), 0.33, 0.53);

    // What asteroids of different sizes throw up.
    const auto hit = [&](double diameterM, double latitude, double longitude) {
        Scenario s;
        s.diameterM = diameterM, s.speedMps = 20e3;
        const auto place = relief->at(latitude, longitude);
        s.waterDepthM = place.ocean ? std::max(0.0, -static_cast<double>(place.heightM)) : 0.0;
        auto out = std::make_unique<Simulation>(s);
        if (Reentry::suits(*out))
            out->use(std::make_shared<const Reentry>(*out));
        return veilOf(*out, *relief, latitude, longitude);
    };
    {
        const VeilLoads tiny = hit(50, 45.76, 4.84);
        inside("50 m: nothing stays up", tiny.most.soot + tiny.most.sulphur + tiny.most.rock + tiny.most.vapour, 0, 0);
        inside("50 m: and nothing burns for years", tiny.burntM2, 0, 0);
        const VeilLoads one = hit(1000, 45.76, 4.84);
        // Toon et al. (2016), Table 3, for 68,000 Mt where we have 75,000: 28 million tonnes of soot from forest six times as dense, 44 of
        // sulphur, 26 of fine rock and at most 1000 of condensed vapour.
        inside("1 km: soot at most, million tonnes", one.most.soot / 1e9, 5, 28);
        inside("1 km: sulphur, million tonnes", one.best.sulphur / 1e9, 40, 55);
        inside("1 km: fine rock, million tonnes", one.best.rock / 1e9, 24, 30);
        inside("1 km: condensed vapour at most, million tonnes", one.most.vapour / 1e9, 900, 1200);
        inside("the middle is between", one.least.soot < one.best.soot && one.best.soot < one.most.soot && one.best.vapour > 0 && one.best.vapour < one.most.vapour, 1, 1);
        const VeilLoads sea = hit(1000, 0, -140);
        inside("1 km into the deep sea: no rock to speak of", (sea.most.rock + sea.most.sulphur + sea.most.soot) / (one.most.rock + one.most.sulphur + one.most.soot), 0, 0.02);
        const DarkYears after(one.best, *relief, *weather, 150);
        inside("1 km on land, best estimate: the coldest year", after.coldestWorld(), 1, 4);
        const VeilLoads yucatan = hit(10000, 21.3, -89.5), france = hit(10000, 45.76, 4.84);
        inside("gypsum under Yucatan: times as much sulphur as in France", yucatan.most.sulphur / france.most.sulphur, 2, 3);
        const VeilLoads real = hit(18000, 21.3, -89.5);
        inside("the crater of 66 million years ago: sulphur at most, thousand million tonnes", real.most.sulphur / 1e12, 300, 350);
        inside("and the least is what the asteroid itself brings", real.least.sulphur / france.least.sulphur / std::pow(1.8, 3), 0.99, 1.01);
        // From dust on a rock in Italy to the whole of the land: everybody finds a deep winter for Chicxulub.
        for (const VeilLoad *load : {&real.least, &real.best, &real.most})
            inside("18 km at Yucatan: the coldest year", DarkYears(*load, *relief, *weather, 150).coldestWorld(), 9, 27);
    }
    // All of it together, as the app asks for it.
    {
        Scenario s;
        s.diameterM = 2000, s.speedMps = 20e3;
        Work told;
        const DarkSpread spread = darkYearsOf(Simulation(s), *relief, *weather, 45.76, 4.84, &told);
        const Range world = spread.over([](const DarkYears &y) { return y.coldestWorld(); }), here = spread.over([](const DarkYears &y) { return y.coldest(45.76, 4.84); });
        inside("2 km: the coldest year of the world", world.best, 2, 7);
        inside("the range holds the best estimate", world.low <= world.best && world.best <= world.high && world.low < world.high, 1, 1);
        inside("land cools more than the whole world", here.best / world.best, 1.2, 4);
        inside("how far it has got", told.done, 0.999, 1.001);
        const Winter::Growing g = spread.most->growing(45.76, 4.84);
        inside("months for crops in Lyon usually", g.usual, 8, 11);
        inside("and in the year after", g.months, 1, 7);
        inside("it matters", spread.matters(), 1, 1);
        s.diameterM = 60;
        s.diameterM = 500000;
        inside("one of 500 km boils the sea instead", darkYearsOf(Simulation(s), *relief, *weather, 45.76, 4.84).matters() || !steamsUp(Simulation(s).summary().entryEnergyJ), 0, 0);
        s.diameterM = 60;
        inside("an asteroid of 60 m does not", darkYearsOf(Simulation(s), *relief, *weather, 45.76, 4.84).matters(), 0, 0);
    }
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures > 0;
}
