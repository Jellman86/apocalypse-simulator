// Checks how the Earth cools without the Sun and how it answers to a fainter or a brighter one, against plain formulas and what
// climate models found.
//   sun_tests [table]
#include "ImpactCore/Layers.h"
#include "ImpactCore/Report.h"
#include "ImpactCore/SunYears.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <future>
#include <limits>
#include <map>
#include <string>

using namespace impact;

static int failures = 0, checks = 0;
static bool table = false;
static void inside(const std::string &what, double got, double low, double high)
{
    ++checks;
    if (table)
        std::printf("%-80s %.6g (%g to %g)\n", what.c_str(), got, low, high);
    if (!(got >= low && got <= high))
        ++failures, std::printf("FAIL %s: %g, not between %g and %g\n", what.c_str(), got, low, high);
}

int main(int count, char **)
{
    table = count > 1;
    const auto relief = Relief::load("Content/Data/Relief.bin");
    const auto weather = Weather::load("Content/Data/Weather.bin");
    if (!relief || !weather)
        return std::printf("run this from the folder of the project\n"), 1;
    constexpr double year = 365.25;

    // What can be set.
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (const SunChange &bad : {SunChange{-0.1, 0, 1}, SunChange{1.2, 0, 1}, SunChange{nan, 0, 1}, SunChange{0.5, 300, 1}, SunChange{0.5, nan, 1}, SunChange{0.5, 0, 0}})
        inside("a change that cannot be is turned down", !validate(bad).empty(), 1, 1);
    for (const ImaginedSun &one : imaginedSuns())
        inside(std::string(one.id) + " can be set", validate(one.change).empty(), 1, 1);
    inside("half of a slow change after half the time", SunYears::shareAt({0.9, 100, 1}, 50 * year), 0.9499, 0.9501);

    // What stays in the sky for a while. Planets are 0 to 2 au farther from the Sun and back than the Earth is.
    inside("Jupiter goes dark after, minutes, at least", lastGlow(5.203).least / 60, 69.5, 70.5);
    inside("at most", lastGlow(5.203).most / 60, 86, 87);
    inside("Saturn, hours, at least", lastGlow(9.555).least / 3600, 2.3, 2.45);
    // The Sun gets a tenth brighter in about a billion years, and was a tenth fainter 1.3 billion years ago (Gough 1981).
    inside("10% more light, billion years from now", SunYears::yearsFromNow(1.1) / 1e9, 1.0, 1.15);
    inside("10% less light, billion years ago", SunYears::yearsFromNow(0.9) / 1e9, -1.35, -1.2);
    inside("never as faint as half", std::isnan(SunYears::yearsFromNow(0.5)), 1, 1);
    // Span and Wagner (1996), equation 3.12: the pressure over carbon dioxide snow.
    const double t = 216.592 / (kDryIceC + 273.15), u = 1 - 1 / t;
    inside("pressure of carbon dioxide over its snow, Pa", 0.51795e6 * std::exp(t * (-14.740846 * u + 2.4327015 * std::pow(u, 1.9) - 5.3061778 * std::pow(u, 2.9))), 41, 45);

    std::map<double, std::future<std::unique_ptr<SunYears>>> work;
    for (const double share : {0.0, 0.8, 0.9, 0.94, 1.0, 1.1})
        work[share] = std::async(std::launch::async, [&, share] { return std::make_unique<SunYears>(SunChange{share, 0, share > 0 ? 80.0 : 167.0}, *relief, *weather); });
    std::map<double, std::unique_ptr<SunYears>> ends;
    for (auto &[share, one] : work)
        ends[share] = one.get();

    const SunYears &same = *ends[1.0];
    inside("nothing changes with today's Sun, degrees", same.world(same.lastDays() - 1) - same.world(0), -1, 1);
    inside("and here", same.celsius(51.5, -0.1, 100 * year) - same.usual(51.5, -0.1, 100 * year), -0.5, 0.5);

    // Without the Sun.
    const SunYears &dark = *ends[0.0];
    inside("how long it is followed, years", dark.lastDays() / year, 59.9, 60.1);
    // The land has no store of heat worth the name. The sea has: 3,700 m of water that lose 200 W/m2 take some nine years to get to freezing.
    // Under thick smoke, Turco et al. (1983, Science 222, 1283) found 36 degrees less on land after three weeks.
    inside("the middle of Siberia after three weeks, degrees colder", dark.usual(60, 100, 21) - dark.celsius(60, 100, 21), 25, 55);
    inside("the middle of the Pacific after a week", dark.usual(0, -140, 7) - dark.celsius(0, -140, 7), 0, 3);
    double before = dark.world(0);
    for (const double days : {7.0, 30.0, 90.0, 365.0, 5 * year, 10 * year, 20 * year, 40 * year, 60 * year})
    {
        inside("colder and colder, day " + std::to_string(static_cast<int>(days)), dark.world(days), -240, before);
        before = dark.world(days);
    }
    inside("the world after a year", dark.world(year), -20, 0);
    inside("the world after 60 years", dark.world(60 * year), -200, -160);
    inside("all of the sea has ice on it after, years", [&] { for (double d = 0;; d += 30) if (dark.frozenSea(d) > 0.99 || d >= dark.lastDays()) return d / year; }(), 5, 20);
    // The ice against Stefan's law, 2 k / (rho L) times the sum of the frost, with 2.2 to 3.5 W/m/K from -2 to -150 degrees.
    for (const double latitude : {30.0, -40.0})
    {
        double frost = 0;
        for (double d = 0; d < 40 * year; d += 5)
            frost += 5 * 86400 * std::max(0.0, -1.8 - dark.celsius(latitude, -40, d));
        inside("ice on the Atlantic after 40 years against Stefan's law", dark.iceM(latitude, -40, 40 * year) / std::sqrt(2 * 2.2 * frost / (917 * 3.34e5)), 0.8, 1.3);
    }

    // A 3-D model freezes over below 92% of today's sunlight and stays below 42 degrees up to 112% (Wolf et al. 2017).
    inside("80%: frozen sea", ends[0.8]->frozenSea(ends[0.8]->lastDays()), 0.999, 1);
    inside("90%: frozen sea", ends[0.9]->frozenSea(ends[0.9]->lastDays()), 0.999, 1);
    inside("94%: frozen sea", ends[0.94]->frozenSea(ends[0.94]->lastDays()), 0.1, 0.6);
    inside("110%: warmer by", ends[1.1]->world(ends[1.1]->lastDays()) - same.world(same.lastDays()), 8, 27);
    inside("110%: frozen sea", ends[1.1]->frozenSea(ends[1.1]->lastDays()), 0, 0.05);

    // What the app and its files say.
    const std::optional<Reading> here = read(Layer::Celsius, dark, 51.5, -0.1, year);
    inside("the map says the same", here ? here->value - dark.celsius(51.5, -0.1, year) : nan, 0, 0);
    inside("London below freezing after, days", dark.firstDay(51.5, -0.1, 0, true), 20, 80);
    const std::string months = monthsCsv(dark, 51.5, -0.1);
    inside("the file has a line for every month", static_cast<double>(std::count(months.begin(), months.end(), '\n')), 721, 722);
    inside("the summary has the world", toJson(dark, 51.5, -0.1).find("after_a_year_c") != std::string::npos, 1, 1);
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures > 0;
}
