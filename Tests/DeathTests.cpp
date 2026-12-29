// Checks of who dies where, against counts from real events and published estimates. Docs/DEATHS.md lists the results.
// Needs Content/Data/People.bin, so run it from the project folder.
#include "ImpactCore/Danger.h"
#include "ImpactCore/Deaths.h"
#include "ImpactCore/Houses.h"
#include "ImpactCore/Reentry.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using namespace impact;

static int failures = 0, checks = 0;

static void near(const std::string &what, double got, double want, double relative)
{
    ++checks;
    if (!(std::abs(got - want) <= std::abs(want) * relative))
    {
        ++failures;
        std::printf("FAIL %s: got %.6g, wanted %.6g within %.1f%%\n", what.c_str(), got, want, relative * 100);
    }
}

static void between(const std::string &what, double got, double low, double high)
{
    ++checks;
    if (!(got >= low && got <= high))
    {
        ++failures;
        std::printf("FAIL %s: got %.6g, wanted %.6g to %.6g\n", what.c_str(), got, low, high);
    }
}

constexpr double kMile = 1609.344;
static const double kPi = std::acos(-1.0), kFarSide = kPi * kEarthRadiusM;

static Scenario rock(double diameterM)
{
    Scenario s;
    s.diameterM = diameterM;
    s.densityKgM3 = 3100;
    s.speedMps = 20000;
    s.angleDeg = 45;
    return s;
}

// The marks on the scales have to say the same as the curves that people die by.
static void limits()
{
    const Danger wind = dangers(Layer::Wind)[0];
    near("wind: one in a thousand at the first mark", killedByWind(wind.some), Danger::kFew, 0.02);
    near("wind: half at the second", killedByWind(wind.most), Danger::kHalf, 0.02);
    between("nobody below the first", static_cast<double>(wind.of(0.9 * wind.some)), 0, 0);
    between("some between the two", static_cast<double>(wind.of(1.1 * wind.some)), 1, 1);
    between("most above the second", static_cast<double>(wind.of(1.1 * wind.most)), 2, 2);

    const Danger dose = dangers(Layer::Fallout)[0];
    near("4.5 Gy is the dose that kills half", dose.most, 4.5, 0.01);
    between("roofs never kill half", dangers(Layer::Ash)[0].most == dangers(Layer::Ash)[0].most ? 1 : 0, 0, 0);

    const Dangers air = dangers(Layer::Celsius);
    between("a mild day", static_cast<double>(worst(air, 15)), 0, 0);
    // 29.2 degrees on average over nine days and nights, which killed 1 in 4,000: fewer than the first mark stands for.
    between("France in August 2003", static_cast<double>(worst(air, 29.2)), 0, 0);
    between("hotter than skin, day and night", static_cast<double>(worst(air, 36)), 1, 1);
    between("an oven", static_cast<double>(worst(air, 80)), 2, 2);
    between("a hard winter without heating", static_cast<double>(worst(air, -20)), 1, 1);
    between("colder than anywhere that people live", static_cast<double>(worst(air, -60)), 2, 2);

    // Suppasri et al. (2016): 3% at 2 m in Japan, 10% at 2 m and everybody at 8 m in Banda Aceh.
    near("2 m of water in Japan", drowned(2).warned, 0.03, 0.03);
    near("2 m of water in Banda Aceh", drowned(2).unwarned, 0.1, 1e-9);
    near("8 m of water in Banda Aceh", drowned(8).unwarned, 1, 1e-9);
    between("dry land", drowned(0).warned + drowned(0).unwarned, 0, 0);
    const Danger water = dangers(Layer::Flood)[0];
    near("the depth that drowns half", drowned(water.most).unwarned, 0.5, 0.01);
    between("it is dangerous before that", water.some, 0.1, 2);

    // Heat from the sky. [HSL] was made for flames, which are strong and short.
    const auto glow = [](double kWm2, double seconds) { return killedInTheOpen(1000 * kWm2, 1000 * kWm2 * seconds); };
    between("a day of midday sun kills nobody", glow(1.1, 86400), 0, 0);
    between("nor does what skin can stand", glow(2.5, 86400), 0, 0);
    between("just above that it takes long", glow(2.6, 1200), 0, 0.001);
    near("half die of 2000 units of a flame", glow(20, 2000 / std::pow(20, 4.0 / 3)), 0.5, 0.15);
    between("1000 units kill 1 to 5%", glow(30, 1000 / std::pow(30, 4.0 / 3)), 0.01, 0.05);
    double last = 0;
    bool rises = true;
    for (double kW = 2; kW < 6; kW += 0.01)
        rises = rises && glow(kW, 2500) >= last && glow(kW, 2500) < last + 0.05, last = glow(kW, 2500);
    between("the stronger the more, and never in a jump", rises, 1, 1);

    // What the map shows as deadly has to be what people die of there.
    const double loose = dangers(Layer::Debris)[0].some;
    near("debris: one in a thousand at the mark", killedByRoofs(loose * kLooseDebris), Danger::kFew, 0.02);

    // For an impact the marks have to lie where the chance of dying of that one effect says so.
    const Simulation stone(rock(500));
    const Danger pressure = dangers(Layer::Pressure, stone)[0], shaking = dangers(Layer::Shaking, stone)[0];
    double low = 1e3, high = 1e6;
    for (int i = 0; i < 60; ++i)
        (stone.effectsAt(std::sqrt(low * high)).overpressurePa > pressure.most ? low : high) = std::sqrt(low * high);
    const Risk there = riskAt(stone, high);
    near("half die of blast and wind where the second mark is", 1 - (1 - there.pressure) * (1 - there.wind), 0.5, 0.1);
    between("the first mark comes before the second", pressure.some / pressure.most, 0.05, 0.95);
    between("shaking: strength 6 to 9 starts to kill", shaking.some, 6, 9);

    // Second-degree burns over a bomb, which the chance of dying counts as killed.
    Burst burst;
    burst.weapon.yieldKt = 300;
    burst.weapon.burstHeightM = 1500;
    const Strike strike({burst});
    const Nuclear bomb(burst.weapon);
    near("burns", dangers(Layer::Flash, strike)[0].most, bomb.heatOfBurn(NuclearBurn::Second), 1e-6);
    between("a house falls in at 5 psi", dangers(Layer::Pressure, strike)[0].most, 30e3, 40e3);
    // An hour of glowing sky or more, so the two marks are close together but not the same.
    Simulation giant(rock(10000));
    giant.use(std::make_shared<const Reentry>(giant));
    const Danger sky = dangers(Layer::SkyHeat, giant)[0];
    std::printf("glowing sky under a 10 km asteroid: %.0f and %.0f W/m2\n", sky.some, sky.most);
    between("glowing sky: stronger than the sun", sky.some, 2500, 4000);
    between("glowing sky: no fewer die further up", sky.most / sky.some, 1, 2);
    // From the first mark outwards nobody dies of it any more, from the second one no more than half.
    for (const double mostKm : {5.0, 10.0, 18.0})
    {
        Simulation one(rock(1000 * mostKm));
        one.use(std::make_shared<const Reentry>(one));
        const Danger marks = dangers(Layer::SkyHeat, one)[0];
        const auto worstBeyond = [&](double limit) { // the largest share where the sky is weaker than that, away from the crater
            double farthest = 0, share = 0;
            for (double d = 200e3; d < 2e7; d *= 1.002)
                if (one.effectsAt(d).skyFluxWm2 >= limit)
                    farthest = d;
            for (double d = std::max(farthest, 200e3) * 1.002; d < 2e7; d *= 1.002)
                share = std::max(share, killedInTheOpen(one.effectsAt(d).skyFluxWm2, one.effectsAt(d).skyHeatJm2));
            return share;
        };
        std::printf("glowing sky, %.0f km: %.0f and %.0f W/m2\n", mostKm, marks.some, marks.most);
        between("glowing sky: next to nobody dies beyond the first mark", worstBeyond(marks.some), 0, 2 * Danger::kFew);
        between("glowing sky: half at the second", worstBeyond(marks.most), 0.4, 0.55);
    }
    // After a giant one everybody dies of it everywhere, and the marks still say what it takes.
    {
        Simulation one(rock(150e3));
        one.use(std::make_shared<const Reentry>(one));
        const Danger marks = dangers(Layer::SkyHeat, one)[0], shakes = dangers(Layer::Shaking, one)[0];
        const Effects far = one.effectsAt(2e7);
        std::printf("glowing sky, 150 km: %.0f and %.0f W/m2, and %.0f at the far end. Shaking: %.1f and %.1f\n", marks.some, marks.most, far.skyFluxWm2, shakes.some, shakes.most);
        between("a giant: the marks are near what skin can stand", marks.some, 2500, 4000);
        between("a giant: the second is no lower", marks.most / marks.some, 1, 2);
        between("a giant: everywhere is beyond them", far.skyFluxWm2 / marks.most, 1, 1e9);
        near("shaking kills at the same strength whatever the asteroid", shakes.some, shaking.some, 1e-9);
    }
}

static void bombs()
{
    // [OTA] pages 19 and 20.
    near("3 Gy", killedByDose(3), 0.1, 1e-9);
    near("4.5 Gy", killedByDose(4.5), 0.5, 1e-9);
    near("6 Gy", killedByDose(6), 0.9, 1e-9);
    between("2 Gy", killedByDose(2), 0, 0);
    between("20 Gy", killedByDose(20), 1, 1);

    // [GD] Table 12.09: of the civilians in three zones around ground zero, how many were killed. It was a sunny morning
    // with many people outdoors, so the truth should lie near the figure for the day.
    struct Zone
    {
        double toMiles, people, killed, day, tolerance;
    };
    const struct
    {
        const char *name;
        NuclearScenario weapon;
        Zone zones[3];
    } cities[] = {{"Hiroshima", nuclearPresets()[0].scenario, {{0.6, 31200, 26700, 1, 0.18}, {1.6, 144800, 39600, 1, 0.60}, {3.1, 80300, 1700, 1, 0.60}}},
                  {"Nagasaki", nuclearPresets()[1].scenario, {{0.6, 30900, 27300, 1, 0.16}, {1.6, 27700, 9500, 1, 0.55}, {3.1, 115200, 1300, 1, 3.0}}}};
    for (const auto &city : cities)
    {
        const BombRisk risk = bombRisk(Nuclear(city.weapon));
        double from = 0;
        for (const Zone &zone : city.zones)
        {
            // By area between the two circles.
            const auto share = [&](double exposed) {
                double killed = 0, area = 0;
                for (int i = 0; i < 2000; ++i)
                {
                    const double d = (from + (zone.toMiles - from) * (i + 0.5) / 2000) * kMile;
                    area += d, killed += d * risk.at(d, exposed).all();
                }
                return killed / area;
            };
            const double truth = zone.killed / zone.people;
            std::printf("%s, %.1f to %.1f miles: %4.1f%% killed at night, %4.1f%% by day; in fact %4.1f%%\n", city.name, from, zone.toMiles, 100 * share(BombRisk::kNight), 100 * share(BombRisk::kOutdoors), 100 * truth);
            near(std::string(city.name) + " to " + std::to_string(zone.toMiles), share(BombRisk::kOutdoors), truth, zone.tolerance);
            from = zone.toMiles;
        }
    }

    // Small weapons kill by radiation further out than by blast, large ones by burns.
    NuclearScenario w;
    w.yieldKt = 1, w.burstHeightM = 0;
    const BombRisk small = bombRisk(Nuclear(w));
    between("radiation of 1 kt goes further than 5 psi", small.doseM[4], small.blast[1].radiusM, 3 * small.blast[1].radiusM);
    w.yieldKt = 1000, w.burstHeightM = furthestReachBurstHeight(1000);
    const BombRisk large = bombRisk(Nuclear(w));
    between("burns of 1 Mt go further than 2 psi", large.burnM, large.blast[2].radiusM, 3 * large.blast[2].radiusM);
}

static void asteroids(const People &people)
{
    // Nobody was killed at Chelyabinsk, and the curves must not kill anybody where nothing happens.
    for (const Preset &preset : presets())
        if (std::string(preset.id) == "chelyabinsk")
        {
            const Simulation event(preset.scenario);
            const Crowd crowd(people, preset.latitudeDeg, preset.longitudeDeg);
            const Crowd::Loss all = crowd.losses([&](double d) { return riskAt(event, d).all(); }, {kFarSide}).front();
            between("nobody dies at Chelyabinsk", all.killed, 0, 0);
            near("everybody is on Earth", all.people, people.total(), 1e-3);
        }

    // Rumpf et al. (2017), Table 7: bodies of 50 and 200 m over two cities. They used an older and coarser map of
    // people, and the wind curve that we take lower for weak winds.
    const struct
    {
        const char *name;
        double latitude, longitude, diameter, killed, tolerance;
    } cases[] = {{"Berlin, 50 m", 52.51, 13.40, 50, 1180450, 0.83}, {"Berlin, 200 m", 52.51, 13.40, 200, 3511397, 0.16}, {"London, 50 m", 51.50, -0.10, 50, 2818507, 0.89}, {"London, 200 m", 51.50, -0.10, 200, 8761812, 0.12}};
    for (const auto &c : cases)
    {
        const Simulation event(rock(c.diameter));
        const double killed = Crowd(people, c.latitude, c.longitude).losses([&](double d) { return riskAt(event, d).all(); }, {kFarSide}).front().killed;
        std::printf("%s: %.2f million killed, %.2f in the paper\n", c.name, killed / 1e6, c.killed / 1e6);
        near(c.name, killed, c.killed, c.tolerance);
    }

    // Always a chance, and never better closer in, but for the blast of an airburst, which is strongest a little way off.
    for (const double diameter : {30.0, 100.0, 400.0, 2000.0, 15000.0})
    {
        const Simulation event(rock(diameter));
        double last = 1;
        for (double d = 100; d < kFarSide; d *= 1.05)
        {
            const double here = riskAt(event, d).all();
            between("chance of " + std::to_string(diameter) + " m at " + std::to_string(d), here, 0, event.summary().outcome == Outcome::Crater ? last + 1e-9 : 1);
            last = here;
        }
    }
}

static void crowds(const People &people)
{
    const Crowd london(people, 51.5, -0.1), nowhere;
    for (const double r : {300.0, 2500.0, 17000.0, 1.3e5, 2e6, 1.4e7})
        near("counted once, " + std::to_string(r), london.within(r), people.within(51.5, -0.1, r), r < 1000 ? 0.25 : 0.03);
    // Half of the people inside 10 km, and nobody outside.
    const auto half = [](double d) { return d < 1e4 ? 0.5 : 0.0; };
    const std::vector<Crowd::Loss> some = london.losses(half, {2e4, 1e4, 5e3});
    near("half inside", some[1].share, 0.5, 1e-6);
    near("half of those further in", some[2].share, 0.5, 1e-6);
    near("the same dead inside twice the distance", some[0].killed, some[1].killed, 0.02);
    near("of more people", some[0].share, 0.5 * london.within(1e4) / london.within(2e4), 0.02);
    // Where nobody lives it goes by area: a quarter of the circle.
    near("by area", nowhere.losses(half, {2e4}).front().share, 0.125, 0.02);
    between("nobody there", nowhere.losses(half, {2e4}).front().people, 0, 0);
    // Around a coast, so that people live on one side only. An oval holds what lies inside it, whichever way it points.
    const Crowd lisbon(people, 38.72, -9.45);
    const auto all = [](double, double) { return 1.0; };
    const auto oval = [](double towards) { return Crowd::Edge([towards](double bearing) { const double c = std::cos(bearing - towards), s = std::sin(bearing - towards); return 6e4 / std::hypot(c, 3 * s); }); };
    const std::vector<Crowd::Loss> shapes = lisbon.losses(all, {oval(0), oval(kPi / 2), [](double) { return 4e4; }});
    for (int way = 0; way < 2; ++way)
    {
        double inside = 0;
        people.visit(38.72, -9.45, 6e4, [&](double latitude, double longitude, double distance, double there) {
            const double bearing = std::atan2((longitude + 9.45) * std::cos(38.72 * kPi / 180), latitude - 38.72);
            inside += distance < oval(way * kPi / 2)(bearing) ? there : 0;
        });
        near("people in an oval", shapes[static_cast<std::size_t>(way)].people, inside, 0.06);
    }
    near("a circle by sectors", shapes[2].people, lisbon.within(4e4), 0.02);
    // Only those to the east of the place, which is where they live.
    const std::vector<Crowd::Loss> east = lisbon.losses([](double, double bearing) { return std::sin(bearing) > 0.1 ? 1.0 : 0.0; }, {[](double) { return 3e4; }});
    between("most live to the east", east.front().share, 0.9, 1);
    near("half of an empty world", nowhere.losses([](double, double bearing) { return std::cos(bearing - 0.1) > 0 ? 1.0 : 0.0; }, {[](double) { return 3e4; }}).front().share, 0.5, 0.05);

    const Crowd pacific(people, -48.9, -123.4); // Point Nemo
    near("by area at sea", pacific.losses(half, {2e4}).front().share, 0.125, 0.02);
}

// Houses and trees around a place. The numbers are those of the sources in Docs/DEATHS.md.
void houses()
{
    constexpr double psi = 6894.76;
    near("a few houses at 1.7 psi", housesDown(1.7 * psi), 0.05, 0.01);
    near("nearly all at 5 psi", housesDown(5 * psi), 0.95, 0.01);
    between("none in calm air", housesDown(0), 0, 0);
    between("none at 0.5 psi", housesDown(0.5 * psi), 0, 0.001); // where only the glass breaks
    near("some bigger ones at 42.6 kPa", strongHousesDown(42600), 0.05, 0.01);
    near("nearly all at 20 psi", strongHousesDown(20 * psi), 0.95, 0.01);
    near("some windows at 0.7 kPa", windowsBroken(700), 0.05, 0.01);
    near("most windows at 6.9 kPa", windowsBroken(6900), 0.95, 0.01);
    between("no windows at 0.1 kPa", windowsBroken(100), 0, 0.001);
    near("trees at 40 m/s", treesDown(40), 0.30, 0.01);
    near("trees at 62 m/s", treesDown(62), 0.90, 0.01);
    between("no trees in a breeze", treesDown(10), 0, 0.001);
    between("trees with no wind", treesDown(0), 0, 0);
    between("roofs under nothing", roofsDown(0), 0, 0);
    between("roofs under 3 cm of ash", roofsDown(30), 0, 0.001);
    between("roofs under 1 m of wet ash", roofsDown(1500), 0.99, 1);
    near("every house down", housesShakenDown(0.10), 1, 1e-9);
    near("one house in five", housesShakenDown(0.02), 0.2, 1e-9);
    between("never more than all", housesShakenDown(0.6), 1, 1);
}

int main()
{
    const std::optional<People> people = People::load("Content/Data/People.bin");
    if (!people)
    {
        std::printf("FAIL cannot read Content/Data/People.bin\n");
        return 1;
    }
    limits();
    bombs();
    houses();
    asteroids(*people);
    crowds(*people);
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures > 0;
}
