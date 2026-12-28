// Checks the smoke of burning cities and the cold years after it against published studies.
//   winter_tests [table]
#include "ImpactCore/Quake.h"
#include "ImpactCore/Relief.h"
#include "ImpactCore/Winter.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using namespace impact;

static int failures = 0, checks = 0;
static void truth(const std::string &what, bool holds)
{
    ++checks;
    if (!holds)
        ++failures, std::printf("FAIL %s\n", what.c_str());
}
static void inside(const std::string &what, double got, double low, double high)
{
    ++checks;
    if (!(got >= low && got <= high))
        ++failures, std::printf("FAIL %s: %g, not between %g and %g\n", what.c_str(), got, low, high);
}

// 50 bombs of 15 kt on the fullest places of each country, none of them over ground that has burnt already.
static std::map<std::string, std::vector<Burst>> worst(const People &people, const Countries &countries)
{
    struct Cell { double lat, lon, people; };
    std::map<std::pair<int, int>, Cell> squares; // of 2 minutes of arc, about 13 km2
    people.visit(0, 0, 2.1e7, [&](double lat, double lon, double, double number) {
        if (number < 2000)
            return;
        Cell &c = squares[{static_cast<int>(std::floor(lat * 60)), static_cast<int>(std::floor(lon * 60))}];
        if (number > c.people)
            c = {lat, lon, number};
    });
    std::map<std::string, std::vector<Cell>> all;
    for (const auto &[key, c] : squares)
        if (const auto *country = countries.at(c.lat, c.lon))
            all[country->code].push_back(c);
    std::map<std::string, std::vector<Burst>> out;
    NuclearScenario w;
    w.yieldKt = 15, w.burstHeightM = 600, w.fissionShare = 1;
    for (const char *code : {"AR", "BR", "CN", "EG", "FR", "IN", "IR", "IL", "JP", "PK", "RU", "GB", "US"})
    {
        // Only the fullest can be among the 50.
        std::vector<Cell> &cells = all[code];
        std::sort(cells.begin(), cells.end(), [](const Cell &x, const Cell &y) { return x.people > y.people; });
        cells.resize(std::min<std::size_t>(cells.size(), 1500));
        for (Cell &c : cells)
            c.people = people.within(c.lat, c.lon, 2034);
        std::sort(cells.begin(), cells.end(), [](const Cell &x, const Cell &y) { return x.people > y.people; });
        std::vector<Burst> &hit = out[code];
        for (const Cell &c : cells)
            if (hit.size() < 50 && std::none_of(hit.begin(), hit.end(), [&](const Burst &b) { return bearingTo(b.latitudeDeg, b.longitudeDeg, c.lat, c.lon).distanceM < 4068; }))
                hit.push_back({c.lat, c.lon, w, 0, ""});
    }
    return out;
}

int main(int argc, char **argv)
{
    const bool table = argc > 1 && std::string(argv[1]) == "table";
    const auto runs = SmokeRuns::load("Content/Data/Smoke.bin");
    const auto people = People::load("Content/Data/People.bin");
    const auto relief = Relief::load("Content/Data/Relief.bin");
    const auto countries = Countries::load("Content/Data/Countries.bin");
    if (!runs || !people || !relief || !countries)
        return std::printf("FAIL the files are in Content/Data\n"), 1;

    // How far it burns, against the rule of [T07] and later studies: 13 km2 for 15 kt, and in step with the yield.
    for (const double kt : {15.0, 50.0, 100.0, 475.0, 1000.0})
    {
        NuclearScenario w;
        w.yieldKt = kt, w.burstHeightM = furthestReachBurstHeight(kt), w.fissionShare = 0.5;
        const double r = burntRadiusM(Nuclear(w)), rule = std::sqrt(13e6 * kt / 15 / 3.14159265);
        inside(std::to_string(static_cast<int>(kt)) + " kt: burns as far as the rule says", r / rule, 0.7, 1.15);
        if (table)
            std::printf("%5.0f kt burns %.1f km far, the rule says %.1f\n", kt, r / 1000, rule / 1000);
    }

    // [T07] Table 13: soot from 50 bombs of 15 kt on the fullest places.
    const struct { const char *code, *name; double mt; } lands[] = {{"AR", "Argentina", 1.41}, {"BR", "Brazil", 2.22}, {"CN", "China", 5.22}, {"EG", "Egypt", 2.63}, {"FR", "France", 1.05}, {"IN", "India", 3.67}, {"IR", "Iran", 2.4}, {"IL", "Israel", 0.85}, {"JP", "Japan", 1.92}, {"PK", "Pakistan", 2.9}, {"RU", "Russia", 1.89}, {"GB", "United Kingdom", 0.91}, {"US", "United States", 1.2}};
    double logs = 0, squares = 0;
    int n = 0;
    const auto targets = worst(*people, *countries);
    for (const auto &l : lands)
    {
        const Strike s(targets.at(l.code));
        const Soot soot = sootOf(s, *people);
        const double off = std::log(soot.mt.best / l.mt);
        logs += off, squares += off * off, ++n;
        inside(std::string(l.name) + ": soot against the study", soot.mt.best / l.mt, 0.4, 2.2);
        truth(std::string(l.name) + ": a range around it", soot.mt.low < soot.mt.best && soot.mt.best < soot.mt.high);
        if (table)
            std::printf("%-15s %zu bombs, %.1f million people, %.2f Mt of soot (%.2f to %.2f), theirs %.2f\n", l.name, s.bursts().size(), soot.people / 1e6, soot.mt.best, soot.mt.low, soot.mt.high, l.mt);
    }
    const double mean = std::exp(logs / n), scatter = std::exp(std::sqrt(squares / n - logs * logs / n / n));
    inside("soot of 13 countries on average", mean, 0.8, 1.35);
    if (table)
        std::printf("on average x%.2f, scatter x%.2f\n", mean, scatter);

    // The published runs, and how the map spreads them, against Coupe et al. (2019), Journal of Geophysical Research 124, 8522.
    const std::vector<float> land = Climate::landOf(*relief), crowd = Winter::peopleOf(*people);
    double all = 0;
    for (const float p : crowd)
        all += static_cast<double>(p);
    inside("nobody is lost", all / people->total(), 0.999, 1.001);
    const auto begin = std::chrono::steady_clock::now();
    const Winter w(*runs, 150, land, crowd);
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    constexpr double month = 365.25 * 86400 / 12;
    if (table)
        std::printf("worked out in %.2f s. Coldest %.2f after %.1f years, farms then %.2f, sea %.2f, %.0f%% darker after half a year\n", took, w.coldestWorld(), w.coldestSeconds() / month / 12, w.colderFarms(w.coldestSeconds()), w.colderSea(w.coldestSeconds()), 100 * w.darker(6 * month));
    inside("150 Mt: the whole world, theirs 8 to 10", w.coldestWorld(), 7, 11);
    // Their Fig. 9: first winter (December to February) and second summer (June to August).
    const struct { const char *name; double lat, lon; double winter[2], summer[2]; } places[] = {
        {"Iowa", 42, -95, {10, 15}, {20, 30}}, {"Ukraine", 49, 32, {7.5, 15}, {15, 25}}, {"central Siberia", 60, 100, {7.5, 15}, {25, 35}}, {"Kazakhstan", 48, 68, {12.5, 20}, {25, 35}},
        {"the Sahara", 24, 5, {15, 20}, {20, 25}}, {"India", 22, 78, {12.5, 20}, {5, 12.5}}, {"the Amazon", -8, -60, {5, 10}, {7.5, 12.5}}, {"southern Africa", -18, 24, {5, 7.5}, {7.5, 10}},
        {"Australia", -25, 135, {7.5, 10}, {5, 10}}, {"the Pacific, equator", 0, -150, {1, 2.5}, {1, 2.5}}, {"the North Pacific", 40, -170, {2.5, 5}, {5, 7.5}}, {"the Southern Ocean", -50, 90, {1, 2.5}, {1, 2.5}}};
    double most = 0;
    for (const auto &p : places)
    {
        const double winter = (w.colder(p.lat, p.lon, 7 * month) + w.colder(p.lat, p.lon, 8 * month) + w.colder(p.lat, p.lon, 9 * month)) / 3;
        const double summer = (w.colder(p.lat, p.lon, 13 * month) + w.colder(p.lat, p.lon, 14 * month) + w.colder(p.lat, p.lon, 15 * month)) / 3;
        if (table)
            std::printf("%-22s first winter %5.1f (theirs %.1f to %.1f), second summer %5.1f (theirs %.1f to %.1f)\n", p.name, winter, p.winter[0], p.winter[1], summer, p.summer[0], p.summer[1]);
        // The interiors of the north cool less here than there, and the tropics more. Docs/WINTER.md says so.
        inside(std::string(p.name) + ": first winter against the study", winter / std::sqrt(p.winter[0] * p.winter[1]), 0.5, 2.1);
        inside(std::string(p.name) + ": second summer against the study", summer / std::sqrt(p.summer[0] * p.summer[1]), 0.5, 2.8);
        most = std::max(most, summer);
        truth(std::string(p.name) + ": no month is colder than the coldest", w.coldest(p.lat, p.lon) >= std::max(winter, summer) && w.coldest(p.lat, p.lon) < 2.5 * std::max(winter, summer));
    }
    inside("the coldest summer is in the middle of Asia, but less so than in the study", most, 18, 30);

    const auto weather = Weather::load("Content/Data/Weather.bin");
    truth("the usual weather is there", weather.has_value());
    if (weather)
    {
        const Winter::Growing iowa = w.growing(*weather, 42, -95), amazon = w.growing(*weather, -8, -60);
        truth("Iowa has far fewer months to grow in than usual", iowa.usual >= 6 && iowa.months <= iowa.usual - 2);
        truth("the Amazon stays warm enough", amazon.usual == 12 && amazon.months == 12);
        if (table)
            std::printf("months to grow in: Iowa %d of %d, Amazon %d of %d\n", iowa.months, iowa.usual, amazon.months, amazon.usual);
    }

    // Less soot is less of everything, and the lines come back to where they began.
    double before = 0;
    for (const double mt : {0.5, 5.0, 10.0, 27.0, 47.0, 90.0, 150.0, 300.0})
    {
        const Winter one(*runs, mt, land, crowd);
        const std::string name = std::to_string(mt) + " Mt: ";
        truth(name + "no less cold than after a smaller war", one.coldestWorld() >= before - 1e-9);
        inside(name + "over after 14 years", one.colderWorld(14 * 12 * month), -0.5, 2.5);
        truth(name + "nothing before it", one.colderWorld(-1) == 0 && one.colder(40, 0, -1) == 0);
        inside(name + "hunger", one.hungry(), 0, 0.8);
        truth(name + "beyond the runs", one.beyond() == (mt > 150));
        if (table)
            std::printf("%5.1f Mt: world %.2f colder at worst, after %.1f years. %2.0f%% without food, %2.0f%% of the sunlight lost\n", mt, one.coldestWorld(), one.coldestSeconds() / month / 12, 100 * one.hungry(), 100 * one.darker(6 * month));
        before = one.coldestWorld();
    }
    truth("no soot, no winter", Winter(*runs, 0, land, crowd).coldestWorld() == 0);

    // The plans of the app. Each takes a moment, even with a thousand bombs.
    std::ifstream wars("Content/Data/Wars.tsv");
    std::stringstream text;
    text << wars.rdbuf();
    for (const War &war : readWars(text.str()))
    {
        const auto then = std::chrono::steady_clock::now();
        const Strike s(war.bursts);
        const Soot soot = sootOf(s, *people);
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - then).count();
        truth(war.id + ": some of it burns, and not more than there is", soot.people > 0 && soot.people < people->total());
        if (table)
            std::printf("%-22s %4zu bombs, %7.1f Mt of explosives, %6.1f million people live where it burns, soot %.1f Mt (%.1f to %.1f), %.1f s\n", war.id.c_str(), war.bursts.size(), s.yieldMt(), soot.people / 1e6, soot.mt.best, soot.mt.low, soot.mt.high, seconds);
    }

    // Files that are cut short or damaged are refused.
    std::ifstream file("Content/Data/Smoke.bin", std::ios::binary);
    std::vector<char> data{std::istreambuf_iterator<char>(file), {}};
    truth("the whole file is read", SmokeRuns::read(data.data(), data.size()).has_value());
    truth("a short one is refused", !SmokeRuns::read(data.data(), data.size() - 1));
    data[5] = 77;
    truth("a damaged one is refused", !SmokeRuns::read(data.data(), data.size()));

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
