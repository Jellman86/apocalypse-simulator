// Checks the fall of volcanic ash against what is known exactly, then against Toba, Yellowstone and Mount St. Helens.
//   ash_tests [table]
#include "ImpactCore/Aftermath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

using namespace impact;

constexpr double kYearSeconds = 365.25 * 86400;
static int failures = 0, checks = 0;
static void truth(const std::string &what, bool holds)
{
    ++checks;
    if (!holds)
        ++failures, std::printf("FAIL %s\n", what.c_str());
}
static void near(const std::string &what, double got, double want, double off)
{
    ++checks;
    if (!(std::abs(got - want) <= off))
        ++failures, std::printf("FAIL %s: %g, not %g\n", what.c_str(), got, want);
}
static void inside(const std::string &what, double got, double low, double high)
{
    ++checks;
    if (!(got >= low && got <= high))
        ++failures, std::printf("FAIL %s: %g, not between %g and %g\n", what.c_str(), got, low, high);
}

// Ash of Toba in cores and river banks, cm. Read off Fig. 2B of Costa et al. (2014), Frontiers in Earth Science 2, 16. Places
// are good to about 0.2 degrees, and one or two of their 57 lie hidden under others.
struct Layer
{
    double longitude, latitude, cm;
};
static constexpr Layer kToba[] = {{90.1, 19.4, 2}, {89.6, 17.4, 8}, {90.6, 15.1, 8}, {86.9, 14.5, 4}, {89.6, 13.0, 11}, {90.1, 12.7, 2}, {88.8, 12.0, 3}, {88.5, 11.2, 10.5}, {86.8, 10.9, 11}, {85.4, 9.7, 8}, {86.4, 7.9, 7},
    {78.2, 15.3, 5}, {75.3, 13.7, 21}, {75.6, 13.5, 19}, {75.3, 13.1, 20}, {70.6, 13.1, 18}, {71.0, 13.1, 24}, {81.9, 24.8, 5}, {82.8, 24.8, 4}, {82.0, 24.2, 5}, {82.0, 24.2, 5}, {76.7, 7.1, 2}, {79.5, 4.9, 10}, {80.1, 4.5, 9},
    {80.6, 4.2, 11}, {80.2, 3.7, 9}, {78.8, 3.8, 3}, {84.6, 5.1, 6}, {85.2, 4.5, 8}, {90.5, 5.4, 34}, {95.4, 6.4, 8}, {96.3, 6.4, 40}, {90.3, 3.0, 15}, {90.3, 1.4, 15}, {85.4, 2.4, 2}, {88.1, -3.1, 3}, {82.1, -3.1, 8},
    {78.3, -7.0, 5}, {77.8, -10.0, 10}, {78.6, -11.6, 10}, {78.6, -12.0, 2}, {75.0, -13.2, 8}, {76.1, -14.1, 8}, {101.1, 5.0, 20}, {102.4, 2.4, 150}, {102.5, -6.2, 5}, {103.3, -6.0, 2}, {110.2, 10.5, 4}, {109.9, 8.7, 2},
    {113.5, 9.4, 2}, {112.3, 8.5, 3.5}, {112.1, 7.2, 2.5}, {64.2, 23.7, 4}, {64.4, 23.1, 0.2}, {64.2, 22.2, 0.1}, {66.5, 23.1, 6}};

int main(int argc, char **argv)
{
    const bool table = argc > 1 && !std::strcmp(argv[1], "table");
    const std::optional<Relief> relief = Relief::load("Content/Data/Relief.bin");
    const std::optional<Weather> weather = Weather::load("Content/Data/Weather.bin");
    near("Weather.bin loads", weather.has_value() && relief.has_value(), 1, 0);
    near("no file, no weather", Weather::load("Content/Data/Ozone.bin").has_value(), 0, 0);
    if (!weather || !relief)
        return 1;
    const std::vector<float> land = Climate::landOf(*relief);

    // The weather. World average near the ground: 14 C, https://www.ncei.noaa.gov/news/noaa-global-temp
    double warm = 0, all = 0;
    for (int month = 0; month < 12; ++month)
        for (double lat = -87.5; lat < 90; lat += 5)
            for (double lon = -177.5; lon < 180; lon += 5)
            {
                const double a = std::cos(lat * 3.14159265358979 / 180);
                warm += a * weather->celsius(month + 0.5, lat, lon), all += a;
            }
    near("the world is at 14 C", warm / all, 14, 0.8);
    inside("Siberia in January", weather->celsius(0.5, 65, 130), -45, -30);
    inside("Siberia in July", weather->celsius(6.5, 65, 130), 10, 20);
    near("December runs into January", weather->celsius(12, 50, 10), (weather->celsius(11.5, 50, 10) + weather->celsius(0.5, 50, 10)) / 2, 0.01);
    near("180 east is 180 west", weather->wind(0.5, 40, 180, 9000).east, weather->wind(0.5, 40, -180, 9000).east, 1e-9);
    inside("the jet stream over Japan in January", weather->wind(0.5, 35, 140, 12000).east, 55, 80);
    inside("trade winds over the Caribbean", weather->wind(6.5, 15, -70, 800).east, -14, -6);
    inside("days differ more in the north than on the equator", weather->scatter(0.5, 50, 9000).north / weather->scatter(0.5, 0, 9000).north, 2, 5);

    // Falling grains. A small ball falls as Stokes has it, and a large one as 24/Re + 2 (0.07)^0.5 says.
    near("a ball of 20 micrometres", fallSpeed(20e-6, 2500, 1, 0), 9.80665 * 2500 * 400e-12 / (18 * 1.789e-5), 0.002);
    {
        const double v = fallSpeed(2e-3, 1000, 0.44, 0), re = 1.225 * v * 2e-3 / 1.789e-5, drag = 24 / re * std::pow(0.44, -0.828) + 2 * std::sqrt(0.63);
        near("its weight is its drag", 0.75 * drag * 1.225 * v * v / 2e-3 / (1000 * 9.80665), 1, 0.01);
    }
    inside("clumps from St. Helens fall at", fallSpeed(0.19e-3, 600, 1, 5000), 0.45, 1); // [M16] Fig. 6: 0.66 m/s at Ritzville

    // The flat cloud.
    {
        const Eruption toba({3800, 15, 0, 9, 1}, 2.6, land);
        near("the ash of Toba weighs", toba.ashKg(), 9.5e15, 1e13);
        near("its column is no higher than", toba.columnM(), 42000, 0);
        const Umbrella cloud(toba, 2.6);
        near("air arrives at 5e12 m3/s", cloud.m3PerSecond / 5e12, 1, 0.03);
        const double r = cloud.radiusM(3600), later = cloud.radiusM(8 * 3600);
        near("it grows with the time to the power 2/3", std::log(later / r) / std::log(8), 2.0 / 3, 1e-6);
        near("it goes on when the eruption ends", cloud.radiusM(54001) / cloud.radiusM(54000), 1, 1e-4);
        inside("but not for ever as fast", std::log(cloud.radiusM(400000) / cloud.radiusM(200000)) / std::log(2), 0.3, 0.45);
        const Umbrella north(Eruption({330, 72, 0, 0, 1}, 44, land), 44);
        near("the turning Earth stops it", north.radiusM(500000), north.radiusM(400000), 1);
        // A lens: 2/3 pi f R^3 / N
        near("as a lens", 2.0 / 3 * 3.14159265358979 * north.turning * std::pow(north.radiusM(500000), 3) / 0.02 / north.volumeM3(500000), 1, 1e-6);
    }

    // Real ones.
    for (const FamousEruption &f : famousEruptions())
    {
        const Eruption e(f.scenario, f.latitudeDeg, land);
        truth(std::string(f.name) + " is valid", validate(f.scenario).empty());
        near(std::string(f.name) + " sent up a usual amount of sulphur", f.scenario.sulphurMt / usualSulphurMt(f.scenario.magmaKm3), 1, 0.2);
        if (table)
            std::printf("%s: column %.1f km, flows bury %.0f km2 (%.0f to %.0f) and reach %.0f km, coldest %.2f (%.2f to %.2f) after %.1f years\n", f.name, e.columnM() / 1000, e.flowsM2().best / 1e6, e.flowsM2().low / 1e6, e.flowsM2().high / 1e6, e.flowsReachM().best / 1000,
                e.coldestWorld().best, e.coldestWorld().low, e.coldestWorld().high, e.coldestSeconds() / kYearSeconds);
    }
    {
        // 400 km2 and 12 to 16 km [USGS, Fire and Mud]. 20,000 to 30,000 km2 once, of which 7,100 are left, and 79 to 92 km [FlowDat].
        const FamousEruption &pinatubo = famousEruptions()[0], &toba = famousEruptions()[2];
        const Eruption p(pinatubo.scenario, 15, land), t(toba.scenario, 2.6, land);
        inside("the flows of Pinatubo, km2", 400 / (p.flowsM2().best / 1e6), 0.33, 3);
        inside("their reach, km", 14 / (p.flowsReachM().best / 1e3), 0.4, 1.6);
        inside("the flows of Toba", 25000 / (t.flowsM2().best / 1e6), 0.33, 3);
        inside("their reach", 85 / (t.flowsReachM().best / 1e3), 0.63, 1.6);
        // The cloud of Pinatubo was 550 km across after three hours, had 300,000 km2 after six and was more than 1,100 km across
        // after nine.
        const Umbrella cloud(p, pinatubo.latitudeDeg);
        const double seen[] = {275e3, std::sqrt(3e11 / 3.14159265358979), 550e3};
        for (int i = 0; i < 3; ++i)
        {
            const double ours = cloud.radiusM((i + 1) * 3 * 3600.0);
            std::printf("the cloud of Pinatubo after %d hours: %.0f km, seen %.0f km\n", (i + 1) * 3, ours / 1000, seen[i] / 1000);
            inside("the cloud of Pinatubo", ours / seen[i], 0.5, 1.5);
        }
        inside("its top, km", p.columnM() / 1000, 24, 40);
        near("without flows there are none", Eruption({5, 9, 18, 5, 1}, 15, land).flowsM2().high, 0, 0);
    }

    // Nothing gets lost: with the ash counted over the whole globe.
    {
        const Eruption e({10, 12, 0, 6, 1}, 15, land);
        const AshFall fall(e, 15, 120, *weather, 0, 40000);
        double kg = 0;
        for (double lat = -89.95; lat < 90; lat += 0.1)
            for (double lon = 90; lon < 150; lon += 0.1)
                kg += fall.kgPerM2(lat, lon).best * std::pow(kEarthRadiusM * 0.1 * 3.14159265358979 / 180, 2) * std::cos(lat * 3.14159265358979 / 180) * (std::abs(lat - 15) < 30);
        near("what goes up comes down", kg / e.ashKg(), 1, 0.05);
        near("all of it within ten days", fall.landedShare(), 1, 0.002);
        near("nothing at the start", fall.kgPerM2(15, 120.5, 0).best, 0, 0);
        const double half = fall.secondsAt(15, 119, 0.5);
        near("half of it at the middle time", fall.kgPerM2(15, 119, half).best / fall.kgPerM2(15, 119).best, 0.5, 0.08);
        const AshFall again(e, 15, 120, *weather, 0, 40000, 2);
        near("the same whatever the number of threads", again.kgPerM2(16, 118).best / fall.kgPerM2(16, 118).best, 1, 1e-3);
        const std::atomic<bool> stop{true};
        near("it can be stopped", AshFall(e, 15, 120, *weather, 0, 40000, 0, nullptr, &stop).landedShare(), 0, 0);
    }

    // Toba. The best run of Costa et al., with winds chosen to fit out of 400 days, has most places within a factor of 5 and
    // 40 million km2 under at least 5 mm. Ours has the usual winds, and nothing is fitted.
    double sum = 0, squares = 0, wide = 0;
    int near5 = 0, count = 0;
    for (int month = 0; month < 12; month += table ? 1 : 3)
    {
        const Eruption e({3800, 15, 0, month, 1}, 2.6, land);
        const AshFall fall(e, 2.6, 98.9, *weather);
        double s = 0, q = 0;
        int close = 0;
        for (const Layer &layer : kToba)
        {
            const double x = std::log(std::max(fall.kgPerM2(layer.latitude, layer.longitude).best / 10, 1e-3) / layer.cm);
            s += x, q += x * x, close += std::abs(x) < std::log(5.0);
        }
        const int n = static_cast<int>(std::size(kToba));
        if (table)
            std::printf("Toba, month %2d: model/measured x%.2f, scatter x%.1f, %d of %d within a factor of 5, %.0f million km2 with 5 mm or more\n", month + 1, std::exp(s / n), std::exp(std::sqrt(q / n - s * s / n / n)), close, n, fall.areaM2(5) / 1e12);
        sum += s, squares += q, near5 += close, count += n, wide += fall.areaM2(5) / 1e12 / (table ? 12 : 4);
    }
    const double mean = sum / count;
    std::printf("Toba: model/measured x%.2f, scatter x%.1f, %.0f%% within a factor of 5, %.0f million km2 with 5 mm or more (theirs 40)\n", std::exp(mean), std::exp(std::sqrt(squares / count - mean * mean)), 100.0 * near5 / count, wide);
    inside("Toba on average", std::exp(mean), 0.7, 1.4);
    inside("Toba within a factor of 5", 1.0 * near5 / count, 0.55, 1);
    inside("Toba's 5 mm", wide, 28, 45);

    // Yellowstone, 330 km3 as in Mastin et al. (2014). What their model gives, as told in
    // https://news.agu.org/press-release/yellowstone-supereruption-would-send-ash-across-north-america/
    {
        const struct { const char *name; double latitude, longitude, low, high; } towns[] = {{"Billings", 45.78, -108.5, 2, 200}, {"Casper", 42.85, -106.3, 2, 200}, {"Minneapolis", 44.98, -93.27, 1, 10}, {"Des Moines", 41.6, -93.6, 1, 10},
            {"New York", 40.7, -74, 0, 2}, {"Washington", 38.9, -77, 0, 2}, {"Los Angeles", 34.05, -118.2, 0.05, 5}, {"San Francisco", 37.8, -122.4, 0.05, 5}, {"Portland", 45.5, -122.7, 0.1, 5}, {"Seattle", 47.6, -122.3, 0.1, 5}};
        for (const int month : {0, 6})
        {
            const AshFall fall(Eruption({330, 72, 0, month, 1}, 44.4, land), 44.4, -110.6, *weather);
            for (const auto &t : towns)
            {
                const double cm = fall.kgPerM2(t.latitude, t.longitude).best / 10;
                inside(std::string("Yellowstone: cm in ") + t.name, cm, t.low, t.high);
                if (table)
                    std::printf("Yellowstone, month %d, %s: %.2f cm\n", month + 1, t.name, cm);
            }
        }
    }

    // Mount St. Helens, 0.2 km3 in 9 hours, had 5 cm of loose ash in Ritzville, 290 km away, because the wind blew one way all
    // day. The most ash at that distance, over some days.
    {
        const Eruption e({0.2, 9, 0, 4, 1}, 46.2, land);
        std::vector<double> most;
        for (int day = 0; day < 9; ++day)
        {
            const AshFall fall(e, 46.2, -122.18, *weather, day);
            double here = 0;
            for (int k = 0; k < 180; ++k)
            {
                const double far = 290e3 / kEarthRadiusM, way = k * 2 * 3.14159265358979 / 180, lat = 46.2 * 3.14159265358979 / 180;
                const double lat2 = std::asin(std::sin(lat) * std::cos(far) + std::cos(lat) * std::sin(far) * std::cos(way));
                const double lon2 = -122.18 * 3.14159265358979 / 180 + std::atan2(std::sin(way) * std::sin(far) * std::cos(lat), std::cos(far) - std::sin(lat) * std::sin(lat2));
                here = std::max(here, fall.kgPerM2(lat2 * 180 / 3.14159265358979, lon2 * 180 / 3.14159265358979).high);
            }
            if (day)
                most.push_back(here);
            else
                inside("St. Helens: the average over many days is thin", here, 0.3, 2);
        }
        std::sort(most.begin(), most.end());
        std::printf("St. Helens at 290 km: at most %.0f to %.0f kg/m2 on 8 days, middle %.0f\n", most.front(), most.back(), (most[3] + most[4]) / 2);
        inside("St. Helens: single days have more", (most[3] + most[4]) / 2, 4, 25);
    }
    // What it means for people.
    if (const auto people = People::load("Content/Data/People.bin"))
        for (const FamousEruption &f : famousEruptions())
        {
            const Eruption e(f.scenario, f.latitudeDeg, land);
            const AshFall fall(e, f.latitudeDeg, f.longitudeDeg, *weather);
            const VolcanoToll toll = volcanoToll(e, fall, *people, f.latitudeDeg, f.longitudeDeg);
            truth(std::string(f.name) + ": the best is within its range", toll.killed.low <= toll.killed.best && toll.killed.best <= toll.killed.high);
            truth(std::string(f.name) + ": in all", std::abs(toll.killed.best - toll.inFlows - toll.underRoofs) < 1);
            std::printf("%s today: %.0f die (%.0f to %.0f), %.0f in flows and %.0f under roofs, %.0f million with a centimetre of ash\n", f.name, toll.killed.best, toll.killed.low, toll.killed.high, toll.inFlows, toll.underRoofs, toll.ashPeople / 1e6);
            const struct { const char *name; double latitude, longitude; } towns[] = {{"at the volcano", f.latitudeDeg, f.longitudeDeg}, {"Angeles", 15.15, 120.59}, {"Manila", 14.6, 120.98}, {"Kuala Lumpur", 3.14, 101.69}, {"Delhi", 28.6, 77.2}, {"Berlin", 52.5, 13.4}, {"Winnipeg", 49.9, -97.1}};
            double before = 0;
            for (const auto &t : towns)
            {
                const VolcanoHere h = volcanoAt(e, fall, *weather, f.latitudeDeg, f.longitudeDeg, t.latitude, t.longitude);
                truth(std::string(f.name) + ", " + t.name + ": the ash comes in order", h.begins <= h.half && h.half <= h.ends);
                truth(std::string(f.name) + ", " + t.name + ": no year gets longer", h.months <= h.usualMonths && h.colder.best >= before);
                truth(std::string(f.name) + ", " + t.name + ": it is dark only under ash", h.darkFrom <= h.darkUntil && (h.darkUntil <= 0 || h.ashKgM2.best > 1));
                truth(std::string(f.name) + ", " + t.name + ": shares", h.killed.low >= 0 && h.killed.low <= h.killed.best && h.killed.best <= h.killed.high && h.killed.high <= 1);
                if (table)
                    std::printf("  %-15s %6.0f km, flows %d/%d, ash %.3g kg/m2 (%.3g to %.3g) from %.1f h to %.1f h, killed %.1f%%, colder by %.1f (%.1f to %.1f) after %.1f years, %d of %d growing months, dark from %.1f to %.1f h\n", t.name, h.distanceM / 1000, h.flows, h.maybeFlows,
                        h.ashKgM2.best, h.ashKgM2.low, h.ashKgM2.high, h.begins / 3600, h.ends / 3600, 100 * h.killed.best, h.colder.best, h.colder.low, h.colder.high, h.coldestSeconds / kYearSeconds, h.months, h.usualMonths, h.darkFrom / 3600, h.darkUntil / 3600);
            }
            const VolcanoHere there = volcanoAt(e, fall, *weather, f.latitudeDeg, f.longitudeDeg, f.latitudeDeg, f.longitudeDeg);
            truth(std::string(f.name) + ": nobody at the volcano lives", there.flows && there.killed.low == 1);
        }
    else
        truth("people", false);
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
