// Checks where the sea goes on an Earth that turns more slowly, against the plain formula, another way of adding up, and what is known.
//   still_tests [table]
#include "ImpactCore/Layers.h"
#include "ImpactCore/People.h"
#include "ImpactCore/Report.h"
#include "ImpactCore/StillEarth.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <string>

using namespace impact;

static int failures = 0, checks = 0;
static bool table = false;
static void inside(const std::string &what, double got, double low, double high)
{
    ++checks;
    if (table)
        std::printf("%-70s %.6g (%g to %g)\n", what.c_str(), got, low, high);
    if (!(got >= low && got <= high))
        ++failures, std::printf("FAIL %s: %g, not between %g and %g\n", what.c_str(), got, low, high);
}
static constexpr double kRad = std::numbers::pi / 180;

// Cubic metres of water in the sea.
static double waterOf(const StillEarth &e, double turning)
{
    double sum = 0;
    const int wide = e.columns(), high = e.rows();
    for (int y = 0; y < high; ++y)
        for (int x = 0; x < wide; ++x)
        {
            const double latitude = (y + 0.5) * 180 / high - 90;
            const StillEarth::Spot s = e.at(latitude, (x + 0.5) * 360 / wide - 180, turning);
            sum += s.water ? std::cos(latitude * kRad) * std::max(0.0, -s.aboveSeaM) : 0;
        }
    return sum * std::pow(6371000 * std::numbers::pi / high, 2);
}

int main(int count, char **words)
{
    table = count > 1 && std::string(words[count - 1]) == "table";
    const auto relief = Relief::load("Content/Data/Relief.bin");
    const auto people = People::load("Content/Data/People.bin");
    if (!relief || !people)
        return std::puts("Run this from the top folder of the repository"), 1;

    // Days
    inside("A day of 24 hours is the turning of today", StillEarth::turning(24), 1, 1);
    inside("There and back, 100 hours", StillEarth::dayHours(StillEarth::turning(100)), 99.999, 100.001);
    inside("Standing still, a day takes a year and the Sun rises in the west", StillEarth::dayHours(0), -8767, -8766);
    inside("Half as fast against the stars", StillEarth::dayHours(0.5), 48, 48.3);

    // On a rigid Earth whose water weighs nothing, the level at the poles rises against the equator by half the square of the
    // speed of the ground there, over the gravity: 465.1 m/s squared, over 19.61.
    StillEarth::Rock bare;
    bare.spin = 1, bare.pulls = false, bare.rigid = true;
    const auto plain = StillEarth::make(*relief, nullptr, bare);
    const auto between = [](const StillEarth &e, double turning) { return e.seaRiseM(89.5, 0, turning) - 0.5 * (e.seaRiseM(0.5, 0, turning) + e.seaRiseM(-0.5, 0, turning)); };
    inside("Rigid, without its pull: pole against equator, m", between(*plain, 0), 11015, 11050);
    inside("The same when it turns half as fast", between(*plain, 0.5) / between(*plain, 0), 0.7499, 0.7501);

    // The pull of the water added up piece by piece, instead of by waves on a globe. It comes to 1,800 m. The pieces next to the
    // place are too coarse for the last 5 to 10 m of it, where much water has come.
    StillEarth::Rock stiff = bare;
    stiff.pulls = true;
    const auto rigid = StillEarth::make(*relief, nullptr, stiff);
    const auto pull = [&](double latitude, double longitude) {
        double sum = 0;
        for (int y = 0; y < 180; ++y)
            for (int x = 0; x < 360; ++x)
            {
                const double la = y - 89.5, lo = x - 179.5;
                double moved = 0;
                for (int j = 0; j < 6; ++j)
                    for (int i = 0; i < 6; ++i)
                    {
                        const double a = la - 0.5 + (j + 0.5) / 6, o = lo - 0.5 + (i + 0.5) / 6;
                        const StillEarth::Spot now = rigid->at(a, o, 0), then = rigid->at(a, o, 1);
                        moved += (now.water ? std::max(0.0, -now.aboveSeaM) : 0) - (then.water ? std::max(0.0, -then.aboveSeaM) : 0);
                    }
                const double s1 = std::sin(0.5 * (la - latitude) * kRad), s2 = std::sin(0.5 * (lo - longitude) * kRad);
                const double chord = 2 * std::sqrt(s1 * s1 + std::cos(la * kRad) * std::cos(latitude * kRad) * s2 * s2);
                sum += moved / 36 * std::cos(la * kRad) / chord;
            }
        // The potential of the water over the gravity of the Earth, which is G times 4/3 pi R 5514.
        return sum * std::pow(kRad, 2) * 1025 * 3 / (4 * std::numbers::pi * 5514);
    };
    const auto spin = [](double latitude) { return -11029 * std::pow(std::cos(latitude * kRad), 2); };
    const double places[][2] = {{80, 20}, {-70, -170}, {45, -40}, {10, 160}};
    const double first = rigid->seaRiseM(0, -25, 0) - spin(0) - pull(0, -25);
    for (const auto &p : places)
        inside("Pull of the water at " + std::to_string(static_cast<int>(p[0])) + ", " + std::to_string(static_cast<int>(p[1])) + ", m apart from adding it up",
            rigid->seaRiseM(p[0], p[1], 0) - spin(p[0]) - pull(p[0], p[1]) - first, -15, 15);

    const auto e = StillEarth::make(*relief);
    const double water = waterOf(*e, 1);
    inside("Water in the sea today, million km3 (1,335: NOAA)", water / 1e15, 1300, 1370);
    for (double turning : {0.9, 0.6, 0.3, 0.0})
        inside("Water when it turns at " + std::to_string(turning) + ", as a share", waterOf(*e, turning) / water, 0.998, 1.002);
    inside("Pole against equator, m", between(*e, 0), 11029 * StillEarth::spinFactor, 11029 * StillEarth::spinFactor * 1.35);
    inside("Air over the sea today, kPa", e->world(1).airAtSeaKPa, 101.32, 101.33);
    inside("Land today, share of the Earth (0.292: Natural Earth)", e->world(1).landShare, 0.285, 0.30);
    inside("People under water today, millions", e->lives(*people, 1).drowned / 1e6, 0, 0.001);
    {
        // Single-pass lives() must match individual lives() calls to 1e-9 relative across all 33 UI steps.
        std::vector<double> allTurnings;
        for (int step = 0; step <= 32; ++step)
            allTurnings.push_back(std::sqrt(std::max(0.0, 1.0 - static_cast<double>(step) / 32.0)));
        const std::vector<StillEarth::Lives> batch = e->lives(*people, allTurnings);
        inside("Batch lives count", static_cast<double>(batch.size()), 33, 33);
        double maxRel = 0;
        for (int step : {0, 12, 32})
        {
            const StillEarth::Lives single = e->lives(*people, allTurnings[static_cast<std::size_t>(step)]);
            const StillEarth::Lives got = batch[static_cast<std::size_t>(step)];
            const auto rel = [](double a, double b) { return std::abs(a - b) / std::max({std::abs(a), std::abs(b), 1.0}); };
            maxRel = std::max({maxRel, rel(got.drowned, single.drowned), rel(got.noAir, single.noAir)});
        }
        inside("Single-pass lives max relative diff", maxRel, 0, 1e-9);
    }
    inside("Weight gained at the equator, % (Clairaut: 0.35)", 100 * e->at(0, 0, 0).heavier, 0.34, 0.35);
    inside("Air in La Paz today, kPa (about 63 to 65)", e->at(-16.5, -68.15, 1).airKPa, 58, 68);
    const auto london = e->changesAt(51.5, -0.12, true), madrid = e->changesAt(40.4, -3.7, true);
    inside("London goes under at a day of so many hours", london ? StillEarth::dayHours(*london) : 0, 24, 24.5);
    inside("Madrid stays dry", madrid ? 1 : 0, 0, 0);
    inside("Singapore stands high, m", e->at(1.35, 103.8, 0, true).aboveSeaM, 2500, 4000);

    const Slowing slow{0, 10};
    const double year = 365.25 * 86400;
    inside("Half as fast after half of the time", slow.at(5 * year), 0.4999, 0.5001);
    inside("And then it is so many seconds in", slow.secondsAt(0.5) / year, 4.999, 5.001);
    double turns = 0;
    for (int i = 0; i < 120000; ++i)
        turns += slow.at((i + 0.5) * year / 10000) * year / 10000 / 86164.1;
    inside("Turned in twelve years, against adding it up", slow.turned(12 * year) / turns, 0.9999, 1.0001);
    for (const ImaginedStop &s : imaginedStops())
        inside(std::string(s.name) + ": can be used", validate(s.slowing).empty() ? 1 : 0, 1, 1);
    inside("Nothing else is let through", (validate(Slowing{1.0, 10}).empty() ? 1 : 0) + (validate(Slowing{0.5, 0}).empty() ? 1 : 0) + (validate(Slowing{std::nan(""), 10}).empty() ? 1 : 0), 0, 0);
    inside("Height at London in the colours of the map", read(Layer::Height, *e, 51.5, 0.1, 0)->value, -3000, -1500);
    inside("Saved numbers", static_cast<double>(toJson(*e, slow, people ? &*people : nullptr, 51.5, 0.1).size()), 400, 1500);
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures > 0;
}
