// Checks the storms from the Sun against measurements and against the papers they come from.
//   solar_tests [table]
#include "ImpactCore/Layers.h"
#include "ImpactCore/Report.h"
#include "ImpactCore/SolarStorm.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <tuple>
#include <utility>

using namespace impact;

static int failures = 0, checks = 0;
static void near(const std::string &what, double got, double want, double off)
{
    ++checks;
    if (!(std::abs(got - want) <= off))
        ++failures, std::printf("FAIL %s: %g, not %g\n", what.c_str(), got, want);
}
static void truth(const std::string &what, bool is)
{
    ++checks;
    if (!is)
        ++failures, std::printf("FAIL %s\n", what.c_str());
}

int main(int argc, char **argv)
{
    const bool table = argc > 1 && !std::strcmp(argv[1], "table");

    // Magnetic latitudes as printed by Hayakawa et al. (2024), Sect. 6, and how high in the sky the lights were seen there. From
    // both they work out over which magnetic latitude the lights stood overhead. Turned round, that checks our geometry.
    const struct { const char *name; double lat, lon, magnetic, high, edge; } seen[] = {
        {"Tivoli, Namibia", -23.47, 18.02, -23.2, 45, 29.8}, {"Bromfield Swamp, Australia", -17.37, 145.55, -24.5, 20, 35.0}, {"Chirimoyos, Mexico", 23.43, -105.8, 31.0, 60, 35.5}};
    SolarScenario s;
    for (const auto &p : seen)
    {
        near(std::string(p.name) + ": magnetic latitude", magneticLatitude(p.lat, p.lon), p.magnetic, 0.4);
        const SolarStorm storm(s);
        const double strength = 12 - 2200 * std::pow(std::cos(p.edge * 3.14159265358979 / 180), 6);
        near(std::string(p.name) + ": edge", storm.lightsEdge(strength), p.edge, 0.01);
        near(std::string(p.name) + ": height in the sky", storm.lightsDeg(p.lat, p.lon, strength), p.high, 5);
    }
    near("the magnetic pole", magneticLatitude(80.85, -72.76), 90, 0.1);
    near("and the other one", magneticLatitude(-80.85, 107.24), -90, 0.1);

    // How far the lights came in great storms: strength, and the lowest magnetic latitude where they stood overhead. Cliver et
    // al. (2022), Table 7. The two of 1989 are the ends of what satellites saw.
    const struct { int year; double strength, edge; } great[] = {{1859, -949, 25.1}, {1872, -1000, 24.2}, {1903, -531, 44.1}, {1909, -595, 31.6}, {1921, -907, 27.1}, {1941, -464, 38.5}, {1989, -589, 37.5}, {2024, -412, 32.6}};
    double off = 0, square = 0;
    for (const auto &g : great)
    {
        const double edge = SolarStorm(s).lightsEdge(g.strength);
        off += edge - g.edge, square += (edge - g.edge) * (edge - g.edge);
        if (table)
            std::printf("%d, %.0f nT: lights overhead down to %.1f degrees, seen at %.1f\n", g.year, g.strength, edge, g.edge);
    }
    off /= std::size(great), square = std::sqrt(square / std::size(great));
    if (table)
        std::printf("on average %.1f degrees too far from the equator, scatter %.1f\n", off, square);
    near("edge of the lights in great storms, degrees", off, 0, 4);
    near("its scatter", square, 0, 6);

    // Radio. NOAA's own examples, for the sun overhead: M1 15 MHz, M5 20, X1 25, X5 30. And how long: 25, 40, 60 and 120 minutes.
    const struct { double x, mhz, minutes; } flares[] = {{0.1, 15, 25}, {0.5, 20, 40}, {1, 25, 60}, {5, 30, 120}};
    for (const auto &f : flares)
    {
        s.flareX = f.x, s.day = 80, s.hour = 12;
        const SolarStorm storm(s);
        near("radio, MHz", storm.radioMHz(0, 0, 0), f.mhz, 2.6);
        near("radio, minutes", storm.radioSeconds() / 60 + 24.7, f.minutes, 9);
        near("dark side", storm.radioMHz(0, 180, 0), 0, 0);
        near("back to M1", storm.fluxWm2(storm.radioSeconds() - 1), 1e-5, 2e-6);
    }

    // How long clouds take: speeds and hours of the fast ones, Cliver et al. (2022), Table 5. Those of the first four are
    // measured speeds. For the others the table has the speed that this same formula needs for the hours, so they only check that
    // we typed it in correctly. Then the wind behind them.
    const struct { double speed, hours, off; } trips[] = {{2459, 18.9, 3}, {2029, 19.7, 3}, {1670, 27.9, 3}, {1537, 31.8, 3}, {1605, 28.2, 0.3}, {2117, 19.8, 0.4}, {2320, 17.8, 0.5}};
    for (const auto &t : trips)
    {
        s.cloudKmS = t.speed;
        const SolarStorm storm(s);
        if (table)
            std::printf("%.0f km/s: %.1f hours, really %.1f. Wind %.0f km/s\n", t.speed, storm.arrivalSeconds() / 3600, t.hours, storm.arrivalKmS());
        near("hours on the way", storm.arrivalSeconds() / 3600, t.hours, t.off);
    }

    for (const FamousSolarStorm &f : famousSolarStorms())
    {
        truth(std::string(f.id) + " is valid", validate(f.scenario).empty());
        const SolarStorm storm(f.scenario);
        const Range worst = storm.strongestNt();
        if (table)
            std::printf("%s: here after %.1f h at %.0f km/s, passes in %.1f h, %.0f nT (%.0f to %.0f), measured %.0f, strongest after %.1f h, lights overhead at %.1f\n", f.id, storm.arrivalSeconds() / 3600, storm.arrivalKmS(), storm.passingSeconds() / 3600, worst.best, worst.low, worst.high, f.measuredNt, (storm.strongestSeconds() - storm.arrivalSeconds()) / 3600, storm.lightsEdge(worst.best));
        truth(std::string(f.id) + ": in order", worst.high <= worst.best && worst.best <= worst.low && worst.low <= 0);
        if (f.measuredNt < 0)
            truth(std::string(f.id) + ": the measured strength is inside the range", f.measuredNt <= worst.low && f.measuredNt >= worst.high);
        near(std::string(f.id) + ": strongest", storm.strengthNt(storm.strongestSeconds()), worst.best, 1);
        near(std::string(f.id) + ": over in the end", storm.strengthNt(storm.endSeconds()), 0, 12);
        if (f.year == 1989)
            truth("one like 1989 comes every 20 to 50 years", storm.yearsBetween() > 20 && storm.yearsBetween() < 50);
        near(std::string(f.id) + ": quiet before", storm.strengthNt(storm.arrivalSeconds() - 1), 0, 0);
    }
    // Liu et al. (2014) put the measured wind of July 2012 into the same two formulas and got -600 and -1150.
    const Range missed = SolarStorm(famousSolarStorms()[2].scenario).strongestNt();
    near("July 2012, the milder formula", missed.best / -600, 1, 0.4);

    // A cloud whose field points north does next to nothing.
    s = famousSolarStorms()[0].scenario, s.southNt = -69;
    const SolarStorm north(s);
    near("north", north.strongestNt().best, 0, 0);
    near("the lights stay where they are", north.lightsEdge(0), 65.2, 0.2);

    // Power lines. NERC, Table II-1, for the storm that comes once a century: 1 at 60 degrees, 0.3 at 50, 0.2 at 45, 0.1 at 40.
    const SolarStorm quebec(famousSolarStorms()[1].scenario);
    const double sizeOf = quebec.strongestNt().best / -589;
    for (const auto &[lat, share] : {std::pair{60.0, 1.0}, {50.0, 0.3}, {45.0, 0.2}, {40.0, 0.1}})
        near("pull on power lines", quebec.voltsPerKm(lat - 9.15, -72.76).best / (8 * sizeOf), share, 0.06);
    const SolarStorm carrington(famousSolarStorms()[0].scenario);
    const double shift = quebec.lightsEdge(-589) - carrington.lightsEdge(-1142);
    near("the pattern moves as in the simulations, 10 to 15 degrees", shift, 12, 3);

    // Half the field lets the lights come nearer to the equator.
    s = famousSolarStorms()[3].scenario;
    double before = 90;
    for (const double shield : {1.0, 0.7, 0.4, 0.2, 0.1})
    {
        s.shield = shield;
        const double edge = SolarStorm(s).lightsEdge(-412);
        truth("a weaker shield", edge < before || edge == 0);
        if (table)
            std::printf("shield %.0f%%: lights overhead down to %.1f degrees in a storm like May 2024, %.1f when it is quiet\n", 100 * shield, edge, SolarStorm(s).lightsEdge(0));
        before = edge;
    }

    for (const auto &[name, lat, lon] : {std::tuple{"Edinburgh", 55.95, -3.2}, {"London", 51.5, -0.1}, {"Madrid", 40.4, -3.7}, {"New York", 40.7, -74.0}, {"Quebec", 46.8, -71.2}, {"Havana", 23.1, -82.4}, {"Sydney", -33.9, 151.2}, {"Singapore", 1.35, 103.8}})
    {
        const SolarHere h = carrington.at(lat, lon);
        truth("the nights are in order", h.lightsSeconds <= 0 || (h.seenFrom >= carrington.arrivalSeconds() && h.seenFrom <= h.seenBest && h.seenBest < h.seenUntil && h.seenDeg <= h.lightsDeg + 1e-9 && carrington.darkEnough(lat, lon, h.seenBest)));
        if (table)
            std::printf("Carrington, %s: magnetic latitude %.1f, radio %.0f MHz for %.1f h, lights %.0f degrees up, seen for %.0f h, power lines %.1f V/km (%.1f to %.1f)\n", name, h.magneticDeg, h.radioMHz, h.radioSeconds / 3600, h.lightsDeg, h.lightsSeconds / 3600, h.voltsPerKm.best, h.voltsPerKm.low, h.voltsPerKm.high);
    }
    // Maps agree with what is read at a place.
    for (const Layer layer : {Layer::Lights, Layer::Radio, Layer::Power})
    {
        truth("there is a map", happens(layer, carrington));
        const std::vector<float> map = solarMap(carrington, layer, 144, 72);
        for (const auto &[lat, lon] : {std::pair{36.25, -1.25}, {-61.25, 118.75}, {51.25, -98.75}})
            near("a map", map[static_cast<std::size_t>((lat + 90) / 2.5) * 144 + static_cast<std::size_t>((lon + 180) / 2.5)], read(layer, carrington, lat, lon)->value, 1e-4);
    }
    truth("no lights by day", read(Layer::Lights, carrington, 60, 0, carrington.strongestSeconds())->value == 0 || carrington.darkEnough(60, 0, carrington.strongestSeconds()));
    truth("report", toJson(carrington, 50, 0).find("dst_index_nt") != std::string::npos && hoursCsv(carrington, 50, 0).size() > 2000);
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
