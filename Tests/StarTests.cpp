// Checks the exploding stars against the papers they come from.
//   star_tests [table]
#include "ImpactCore/Layers.h"
#include "ImpactCore/Report.h"
#include "ImpactCore/Star.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>

using namespace impact;

static int failures = 0, checks = 0;
static void near(const std::string &what, double got, double want, double off)
{
    ++checks;
    if (!(std::abs(got - want) <= off))
        ++failures, std::printf("FAIL %s: %g, not %g\n", what.c_str(), got, want);
}

int main(int argc, char **argv)
{
    const bool table = argc > 1 && !std::strcmp(argv[1], "table");
    const std::optional<Ozone> ozone = Ozone::load("Content/Data/Ozone.bin");
    near("Ozone.bin loads", ozone.has_value(), 1, 0);
    if (!ozone)
        return 1;
    // Thomas et al. (2005), Tables 1, 2 and 4: greatest loss for the whole world and in one place. A burst over the equator in March.
    StarScenario s = typicalStar(StarKind::Burst);
    const Star burst(s, 0, 0, &*ozone);
    near("energy at 2 kpc, kJ/m2", burst.raysJm2() / 1e3, 100, 6);
    const struct { double kJ, world, place; } runs[] = {{10, 0.16, 0.28}, {100, 0.36, 0.55}, {1000, 0.65, 0.80}};
    for (const auto &r : runs)
    {
        s.distanceLy = 1, s.raysJ = r.kJ * 1e3 * 4 * 3.14159265 * kLightYearM * kLightYearM;
        const Star star(s, 0, 0, &*ozone);
        if (table)
            std::printf("%g kJ/m2: world %.3f (theirs %.2f), one place %.3f (%.2f), back after %.1f years\n", r.kJ, star.worstOfWorld(), r.world, star.worstAnywhere(), r.place, star.recoveredSeconds() / kYearS);
        near("world, " + std::to_string(r.kJ), star.worstOfWorld(), r.world, 0.03);
        near("one place, " + std::to_string(r.kJ), star.worstAnywhere(), r.place, 0.07);
    }
    // "Globally averaged depletions of at least 10% are present up to 5-7 years and full recovery is not achieved until 10-12."
    near("still a tenth after 5 years", burst.worldLost(5 * kYearS) > 0.08 && burst.worldLost(7 * kYearS) < 0.1, 1, 0);
    near("back after", burst.recoveredSeconds() / kYearS, 11, 1.5);
    near("before it arrives", burst.lost(40, -1), 0, 0);

    // Van Heuklon: a peak in the northern spring and hardly any change at the equator.
    near("ozone at the equator", usualOzone(0, 0, 100), 235, 0.1);
    near("ozone over Madrid in June", usualOzone(40.4, -3.7, 172), 340, 25);
    // World Health Organization, Global Solar UV Index, 2002, Table: highest monthly maxima. Madrid 9, Singapore 12, Paris 7-8.
    near("UV index in Madrid in June", uvIndex(noonSun(40.4, 172), usualOzone(40.4, -3.7, 172)), 9.5, 1);
    near("UV index at the equator in March", uvIndex(noonSun(0, 80), usualOzone(0, 0, 80)), 16, 1.5);
    near("no sun in the polar night", uvIndex(noonSun(85, 355), 300), 0, 0);
    near("fair skin at an index of 8, minutes", burnSeconds(8) / 60, 21, 1);

    // Gehrels et al. (2003): a supernova 8 parsecs away takes about as much ozone as it takes to double the ultraviolet light.
    const Star nova(typicalStar(StarKind::Supernova), 0, 0, &*ozone);
    if (table)
    {
        std::printf("supernova at 26 light years: %.1f kJ/m2, world %.2f, one place %.2f, magnitude %.1f, %.0f full moons, every %.3g years\n", nova.raysJm2() / 1e3, nova.worstOfWorld(), nova.worstAnywhere(), *nova.magnitude(), *nova.fullMoons(), nova.yearsBetween());
        for (const StarKind k : {StarKind::Burst, StarKind::Supernova, StarKind::BrightSupernova, StarKind::Flare})
        {
            const Star star(typicalStar(k), 30, 0, &*ozone);
            const StarHere h = star.at(40.4, -3.7);
            std::printf("%s at %.0f light years: %.2f kJ/m2, world -%.0f%%, Madrid -%.0f%%, UV index %.0f instead of %.0f after %.1f years, %.0f days over 11 instead of %.0f, flash %.0f to %.0f J/m2\n", toString(k), star.scenario().distanceLy, star.raysJm2() / 1e3, 100 * star.worstOfWorld(), 100 * h.mostLost, h.worst.index, h.worst.usualIndex, h.worst.seconds / kYearS, h.daysOver, h.usualDaysOver, h.flashJm2.low, h.flashJm2.high);
        }
    }
    near("Betelgeuse, magnitude", *Star({StarKind::Supernova, 650, 1.8e40, 300 * 86400.0, 80}, 7, 0, &*ozone).magnitude(), -10.2, 0.3);

    // Those of the list. The two that happened did nothing to the ozone layer, and WR 104 is said to take a quarter to a third of it.
    for (const FamousStar &f : famousStars())
    {
        near(std::string(f.id) + " is valid", validate(f.scenario).empty(), 1, 0);
        const Star star(f.scenario, f.latitudeDeg, f.longitudeDeg, &*ozone);
        if (table)
            std::printf("%s: %.3g J/m2, world -%.1f%%, back after %.1f years\n", f.id, star.raysJm2(), 100 * star.worstOfWorld(), star.recoveredSeconds() / kYearS);
        near(std::string(f.id) + " ozone", star.worstOfWorld(), std::strcmp(f.id, "wr104") ? 0 : 0.29, std::strcmp(f.id, "wr104") ? 0.01 : 0.05);
    }
    near("flare of 2004, J/m2", Star(famousStars()[0].scenario, 0, 0, &*ozone).raysJm2(), 7e-4, 1e-4);

    // Maps agree with what is read at a place, and have no seams.
    const Star wr(famousStars()[2].scenario, -23.6, 20, &*ozone);
    const std::clock_t began = std::clock();
    const std::vector<float> index = starMap(wr, Layer::Sunburn, 144, 72), gone = starMap(wr, Layer::Ozone, 144, 72, 2 * kYearS);
    if (table)
        std::printf("maps take %.2f s of one core\n", static_cast<double>(std::clock() - began) / CLOCKS_PER_SEC);
    near("map of the sun", index[50 * 144 + 71], read(Layer::Sunburn, wr, 36.25, -1.25)->value, 1e-4);
    near("map of the ozone", gone[50 * 144 + 71], wr.lost(36.25, 2 * kYearS), 1e-6);
    double seam = 0;
    for (int row = 4; row < 68; ++row)
        for (int column = 0; column < 144; ++column)
            seam = std::max(seam, std::abs(index[static_cast<std::size_t>(row * 144 + column)] / index[static_cast<std::size_t>(row * 144 + (column + 1) % 144)] - 1.0));
    near("greatest step between neighbours", seam, 0, 0.015);
    near("a day in the report", monthsCsv(wr, 40, 0).size() > 3000 && toJson(wr, 40, 0).find("ozone_lost_at_worst") != std::string::npos, 1, 0);
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
