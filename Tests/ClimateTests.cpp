// Checks the climate model against what is known exactly, then against large climate models and real eruptions.
//   climate_tests [table]
#include "ImpactCore/Climate.h"
#include "ImpactCore/Volcano.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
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
    const double day = 86400, year = 365.25 * day;
    const std::optional<Relief> relief = Relief::load("Content/Data/Relief.bin");
    near("Relief.bin loads", relief.has_value(), 1, 0);
    if (!relief)
        return 1;
    const std::vector<float> land = Climate::landOf(*relief);
    double dry = 0, all = 0;
    for (int i = 0; i < Climate::kCells; ++i)
    {
        const double a = std::cos(Climate::latitudeOf(i / Climate::kColumns) * 3.14159265358979 / 180);
        dry += a * static_cast<double>(land[static_cast<std::size_t>(i)]), all += a;
    }
    near("land is 29% of the world", dry / all, 0.292, 0.004);
    near("the Sahara is land", static_cast<double>(land[static_cast<std::size_t>(22 * 72 + 38)]), 1, 0);
    near("the middle of the Pacific is not", static_cast<double>(land[static_cast<std::size_t>(18 * 72 + 4)]), 0, 0.01);

    // Sunlight: a quarter of 1361 W/m2 on average, whatever the day.
    for (const double d : {80.0, 172.0, 355.0})
    {
        Climate::ByLatitude s;
        for (int row = 0; row < Climate::kRows; ++row)
            s[static_cast<std::size_t>(row)] = Climate::sunlight(Climate::latitudeOf(row), d);
        near("sunlight on day " + std::to_string(static_cast<int>(d)), Climate::mean(s), 1361 / 4.0, 1.5);
    }

    // Spreading heat neither makes nor destroys any. Without a sea the balance of the whole world is one simple equation,
    // however unevenly the heat arrives: C dT/dt = F - 1.13 T.
    {
        Climate all_land(std::vector<float>(Climate::kCells, 1), 0.1 * day);
        Climate::ByLatitude f{};
        f[30] = 100, f[3] = -20; // two circles of latitude
        for (int i = 0; i < 300; ++i)
            all_land.step(f);
        near("a world of land after 30 days", all_land.world(), Climate::mean(f) / 1.13 * (1 - std::exp(-30 * day * 1.13 / 5.25e6)), 0.01);
        // Around each circle nothing differs, so the ring solver must keep it that way.
        const std::vector<double> &t = all_land.change();
        near("the same all along a circle of latitude", t[30 * 72], t[30 * 72 + 41], 1e-12);
    }

    // Settled after a very long time: F = 1.13 T. [G13] a doubling of carbon dioxide, about 3.4 W/m2, warms by about 3 degrees.
    {
        Climate c(land, 0.5 * year);
        Climate::ByLatitude f;
        f.fill(3.4);
        for (int i = 0; i < 6000; ++i)
            c.step(f);
        near("settled", c.world(), 3.4 / 1.13, 0.02);
    }

    // The two box model of [G13], solved exactly, for the whole world after heat is switched on.
    {
        Climate c(land, 5 * day);
        Climate::ByLatitude f;
        f.fill(3.4);
        const double C = 7.3 * year, D = 106 * year, L = 1.13, G = 0.73;
        double t = 0, deep = 0;
        for (int i = 0; i < 73 * 10; ++i)
        {
            c.step(f);
            for (int k = 0; k < 50; ++k)
            {
                const double dt = 0.1 * day, dT = (3.4 - L * t - G * (t - deep)) / C * dt;
                deep += G * (t - deep) / D * dt, t += dT;
            }
        }
        near("after ten years like the model of two boxes", c.world(), t, 0.05 * t);
        near("land leads", c.overLand() / c.world(), 1.25, 0.25);
    }

    // Pinatubo's haze: 18 million tonnes of gas. [EVA] Eq. 4 gives 3.3 million tonnes of sulphur in droplets at the most.
    {
        const Haze h(18, 15, 5, 4);
        double most = 0;
        for (int k = 0; k < h.steps(); ++k)
        {
            const double t = (k + 1) * Haze::kStepDays;
            near("haze like Eq. 4 after " + std::to_string(t) + " days", h.sulphurAt(k), 9 * (1 - std::exp(-t / 180)) * std::exp(-t / 330), 0.08);
            most = std::max(most, h.sulphurAt(k));
        }
        near("most sulphur in droplets", most, 3.3, 0.1);
        double mean = 0;
        for (int i = 0; i < 1000; ++i)
            mean += h.shareAt(40, std::asin(-1 + 2 * (i + 0.5) / 1000) * 180 / 3.14159265358979) / 1000;
        near("the shares add up", mean, 1, 0.001);
        // It takes weeks to form, so there is none to be seen while the ash still rises.
        const Eruption e({2800, 24, 1700, 5}, 2.6, land);
        const double day = 86400, later = e.hazeDepth(0, 60 * day);
        near("no haze yet after a minute", e.hazeDepth(0, 60) / later, 0, 0.001);
        near("nor much after a day", e.hazeDepth(0, day) / later, 0.01, 0.02);
        near("and it never jumps", (e.hazeDepth(0, 10 * day + 1) - e.hazeDepth(0, 10 * day - 1)) / later, 0, 1e-4);
    }

    // How cold it gets for a given darkening, against large climate models and what was measured. The model is linear, so the
    // darkening of each study is put in for ours. Nothing is fitted. Enger et al. (2024) Fig. 4, and what they collected there.
    {
        const struct { const char *what; double mt, lat; int month; double dark, colder; } runs[] = {
            {"Pinatubo 1991, measured", 18, 15, 5, 3.0, 0.5}, {"26 Mt, equator", 26, 0, 4, 6, 0.95}, {"400 Mt, equator", 400, 0, 4, 35.5, 5.0}, {"1629 Mt, equator", 1629, 0, 4, 59, 8.4}, {"3000 Mt, equator", 3000, 0, 4, 62, 8.9},
            {"1629 Mt, 56 north", 1629, 56, 1, 42.5, 6.8}, {"Toba, Timmreck 2010", 1700, 2.6, 5, 18, 3.5}, {"Toba, Jones 2005", 1800, 2.6, 5, 60, 10.7}};
        double sum = 0;
        for (const auto &r : runs)
        {
            const Eruption e({100, 24, r.mt, r.month}, r.lat, land);
            const double got = e.coldestWorld().best / e.darkening().best * r.dark;
            sum += std::log(got / r.colder);
            if (argc > 1 && !std::strcmp(argv[1], "table"))
                std::printf("%-26s darker by %4.1f W/m2: %.2f colder (theirs %.2f), land %.2f, after %.1f years. Ours without that: %.1f to %.1f W/m2, %.2f to %.2f colder\n", r.what, r.dark, got, r.colder,
                    e.overLand(e.coldestSeconds()) / e.darkening().best * r.dark, e.coldestSeconds() / year, e.darkening().low, e.darkening().high, e.coldestWorld().low, e.coldestWorld().high);
            near(r.what, got / r.colder, 0.85, 0.25);
        }
        near("cooling against large models, on average", std::exp(sum / 8), 0.85, 0.1);
    }

    // How often. Of eruptions of 4 km3 of rock and more there have been five since 1800: Tambora 1815, Krakatau 1883, Santa Maria
    // 1902, Novarupta 1912 and Pinatubo 1991.
    {
        const auto between = [&](double km3) { return Eruption({km3, 24, 1, 5}, 0, land).yearsBetween(); };
        near("years between eruptions of 4 km3, against the five since 1800", between(4) / (225 / 5.0), 1.5, 0.3);
        near("years between eruptions of 40 km3", between(40), 670, 7);
        near("half way between two rows", between(std::sqrt(4 * 40.0)), std::sqrt(70 * 670.0), 3);
        near("no eruption is said to be rarer than what was counted", between(3000), 17000, 1);
        near("small ones are not counted", between(0.03), 0, 0);
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
