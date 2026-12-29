// Checks the paths of the planets and of a passing star, and the freezing afterwards, against published numbers.
//   orbit_tests [planets|passages|frost|stories] [table]
#include "ImpactCore/Frost.h"
#include "ImpactCore/Orbits.h"
#include "ImpactCore/StarPass.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace impact;

static int failures = 0, checks = 0;
static bool table = false;
static void inside(const std::string &what, double got, double low, double high)
{
    ++checks;
    if (table)
        std::printf("%-60s %.6g (%g to %g)\n", what.c_str(), got, low, high);
    if (!(got >= low && got <= high))
        ++failures, std::printf("FAIL %s: %g, not between %g and %g\n", what.c_str(), got, low, high);
}
// Of the processor, whatever else is running. Of all threads together, but on Windows.
static double now() { return static_cast<double>(std::clock()) / CLOCKS_PER_SEC; }
static const Space &placeOf(const Bodies &b, Orb world) { return b.at[static_cast<std::size_t>(world)]; }

// Seen from the Sun, Mercury to Neptune and the Moon: JPL Horizons, https://ssd.jpl.nasa.gov/horizons/, read on 28 December 2026.
struct Known
{
    double day;
    Space at[9];
};
static const Known kKnown[] = {
    {10000, {{-0.33115707, 0.13174755, 0.04113874}, {0.72437336, 0.03427482, -0.04132480}, {-0.53722621, -0.85718648, 0.00005996}, {-1.61532620, -0.27151589, 0.03391214}, {-4.61940509, 2.74555971, 0.09194852},
        {8.86074351, 3.00577601, -0.40506157}, {8.10829023, 17.62333430, -0.03967775}, {29.78946296, 2.10598050, -0.72987534}, {-0.53901280, -0.85907735, -0.00016802}}},
    {18262.5, {{-0.17951404, 0.26781177, 0.03834830}, {0.14178222, -0.71338422, -0.01802567}, {-0.17161217, 0.96825882, -0.00010997}, {-1.54323169, -0.50358952, 0.02720193}, {-2.39104634, 4.66407405, 0.03396564},
        {4.76622542, -8.77371993, -0.03787677}, {-17.82323642, 4.07148302, 0.24585034}, {17.39819881, 24.19778399, -0.89924181}, {-0.16920852, 0.96903808, 0.00003968}}},
    {-36525, {{-0.38972476, -0.15022407, 0.02361993}, {0.69714273, -0.20336348, -0.04301997}, {-0.18830745, 0.96506898, 0.00021484}, {0.42843271, -1.35523558, -0.03896475}, {-3.01912383, -4.45825505, 0.08586572},
        {-0.36960326, -10.05823896, 0.19168722}, {-6.48109382, -17.85267983, 0.01779084}, {1.51644973, 29.82548275, -0.64914861}, {-0.18845047, 0.96259660, 0.00023423}}},
};

static void planets()
{
    for (const Known &k : kKnown)
    {
        const Bodies b = solarSystem(k.day);
        for (int i = 0; i < 9; ++i)
        {
            const Orb world = static_cast<Orb>(i + 1);
            const double off = length(placeOf(b, world) - placeOf(b, Orb::Sun) - k.at[i]) / length(k.at[i]) * 206265;
            inside(std::string(factsOf(world).name) + " after " + std::to_string(static_cast<int>(k.day)) + " days, arc seconds", off, 0, std::abs(k.day) > 20000 ? 30 : i ? 10 : 40);
        }
    }
    // Mars at its nearest for 60,000 years, 27 August 2003 at 9:51: 0.37272 au.
    const Bodies mars = solarSystem(1334.911);
    inside("Mars in August 2003, au", length(placeOf(mars, Orb::Mars) - placeOf(mars, Orb::Earth)), 0.3727, 0.3729);
    const OrbitShape earth = orbitOf(solarSystem(0), Orb::Earth, Orb::Sun), moon = orbitOf(solarSystem(0), Orb::Moon, Orb::Earth);
    inside("a year", earth.years, 0.99, 1.01);
    inside("the oval of the Earth", earth.oval, 0.013, 0.021);
    inside("a month in days", moon.years * 365.25, 26.5, 28.5);

    // The Sun stands over the tropics in June and December, and is weakest in July.
    const Lamp june = lampOf(solarSystem(9668.0), Orb::Sun, 1), december = lampOf(solarSystem(9851.0), Orb::Sun, 1); // 21 June and 21 December 2026
    inside("the Sun in June, degrees north", june.northDeg, 23.40, 23.45);
    inside("and in December", december.northDeg, -23.45, -23.40);
    inside("sunlight in December against June", december.share / june.share, 1.06, 1.07);
    inside("the pull of the Sun on the sea", tideOf(solarSystem(0), Orb::Sun), 0.46, 0.50);
    // Measured: the Sun 1, Sirius 25 and Barnard's star 0.0035 times the light of the Sun.
    PassingStar star;
    inside("a star like the Sun", starOf(star).light, 0.95, 1.05);
    inside("and its warmth", starOf(star).kelvin, 5700, 5850);
    star.massSuns = 2.06;
    inside("a star like Sirius", starOf(star).light, 20, 30);
    inside("and its warmth", starOf(star).kelvin, 8500, 10500);
    star.massSuns = 0.16;
    inside("a star like Barnard's", starOf(star).light, 0.002, 0.005);
    inside("a full Moon in magnitudes", magnitudeOf(2.5e-6), -13, -12);

    Bodies b = solarSystem(0);
    const double before = energy(b), start = now();
    Gravity gravity;
    for (double left = 36525; left > 0;)
        left -= gravity.step(b, left);
    inside("a century keeps its energy", std::abs(energy(b) / before - 1), 0, 1e-11);
    inside("a century in seconds", now() - start, 0, 2);
}

// The same starts, followed with the program REBOUND 4 and its method IAS15 (https://rebound.readthedocs.io): the Earth and Jupiter at the end.
struct Followed
{
    PassingStar star;
    double days;
    Fate fate;
    Space earth, jupiter;
};
static const Followed kFollowed[] = {
    {{1, 30, 0.8, 40, 20, 60, 9000, true}, 4058.2975762255742, Fate::Alone, {4.851507635, 42.775147499, 14.454648695}, {-11.218194738, 14.821827115, 11.858888428}},
    {{0.3, 20, 0.5, 200, -35, 300, 15000, true}, 5788.8247643714994, Fate::WithTheSun, {14.493799796, 0.575771410, -1.287650805}, {15.855152673, -15.514726873, -13.964965232}},
    {{2, 60, 1.2, 310, 5, 180, 20000, true}, 2780.0350132551844, Fate::WithTheSun, {18.396580857, -20.415941101, -20.931475782}, {33.962925069, -22.766758211, -1.230487660}},
    {{0.05, 15, 0.9, 120, 60, 10, 12000, false}, 7390.249942407233, Fate::WithTheSun, {1.223300946, -0.935302997, 0.444628935}, {-3.587964219, -6.678967722, 0.202447294}},
};

static void passages()
{
    for (const Followed &f : kFollowed)
    {
        const std::string name = std::to_string(f.star.massSuns).substr(0, 4) + " suns: ";
        Passage p(f.star);
        inside(name + "how long it takes, days", p.overDays(), f.days - 1e-3, f.days + 1e-3);
        p.reach(f.days);
        inside(name + "the fate of the Earth", static_cast<double>(p.fate(p.reached())), static_cast<double>(f.fate), static_cast<double>(f.fate));
        const Bodies b = p.at(f.days);
        inside(name + "the Earth, au off", length(placeOf(b, Orb::Earth) - f.earth), 0, 2e-6);
        inside(name + "Jupiter, au off", length(placeOf(b, Orb::Jupiter) - f.jupiter), 0, 2e-6);
        double least = 1e9, at = 0;
        for (double day = p.closestDays() - 200; day < p.closestDays() + 200; day += 0.5)
        {
            const Bodies m = p.at(day);
            const double far = length(placeOf(m, Orb::Visitor) - placeOf(m, Orb::Sun));
            if (far < least)
                least = far, at = day;
        }
        inside(name + "passes as close as asked", least / f.star.closestAu, 0.97, 1.03);
        inside(name + "and when", at - p.closestDays(), -4, 4);
    }
    // The same moment, whether it was reached in one go or in many, and between two steps.
    Passage once(kFollowed[0].star), often(kFollowed[0].star);
    once.reach(once.overDays());
    for (double day = 0; day < often.overDays(); day += 37.7)
        often.reach(day);
    often.reach(often.overDays());
    inside("in one go or in many", length(placeOf(once.at(2500.123), Orb::Earth) - placeOf(often.at(2500.123), Orb::Earth)), 0, 1e-7);

    // From every side: a star like the Sun has to come within about 2.5 au.
    PassageOdds near, far;
    PassingStar close, distant;
    close.closestAu = 0.8, distant.closestAu = 3.4;
    const double start = std::clock();
    std::thread other([&] { far = oddsOf(distant, 150); });
    near = oddsOf(close, 300);
    other.join();
    inside("300 cases in seconds of one processor", static_cast<double>(std::clock() - start) / CLOCKS_PER_SEC, 0, 40); // whatever else is running
    inside("at 0.8 au, thrown out or taken along", near.away + near.taken, 0.27, 0.45);
    inside("at 3.4 au", far.away + far.taken + far.burnt, 0, 0.007);
    inside("at 3.4 au the orbit hardly changes", far.oval, 0.03, 0.09);
}

static void frost()
{
    const auto relief = Relief::load("Content/Data/Relief.bin");
    const auto weather = Weather::load("Content/Data/Weather.bin");
    if (!relief || !weather)
    {
        ++failures, std::printf("FAIL Content/Data is missing: run this from the folder of the project\n");
        return;
    }
    struct Year
    {
        double world, ice;
    };
    const auto year = [](Frost &f, double share, double step = 365.25 / 36) {
        Year y{0, 0};
        const int steps = static_cast<int>(std::lround(365.25 / step));
        for (int n = 0; n < steps; ++n)
        {
            const Lamp sun = Frost::todaysSun(f.day() + 0.5 * step);
            f.step(step, {share * sun.share, sun.northDeg});
            y.world += f.world() / steps, y.ice += f.frozenSea() / steps;
        }
        return y;
    };
    const auto months = [&](Frost &f, bool north) {
        double least = 1e9, most = 0;
        for (int n = 0; n < 36; ++n)
        {
            f.step(365.25 / 36, Frost::todaysSun(f.day() + 365.25 / 72));
            double area = 0;
            for (std::size_t i = 0; i < Climate::kCells; ++i)
            {
                const double latitude = Climate::latitudeOf(static_cast<int>(i) / Climate::kColumns);
                if ((latitude > 0) == north && f.ice()[i] > 0)
                    area += f.sea()[i] * std::cos(latitude * 0.0174533) * std::pow(5 * 0.0174533 * 6.371, 2);
            }
            least = std::min(least, area), most = std::max(most, area);
        }
        return std::pair{least, most};
    };
    // Today stays today. The sea ice of the satellites, million km2: 5 to 15 in the north, 3 to 18 in the south.
    Frost today(*relief, *weather, 80);
    const auto north = months(today, true), south = months(today, false);
    inside("Arctic ice, least", north.first, 2, 9);
    inside("Arctic ice, most", north.second, 12, 22);
    inside("Antarctic ice, least", south.first, 2, 11);
    inside("Antarctic ice, most", south.second, 14, 24.5); // 24.1 with Microsoft's compiler
    Year y{};
    double first = 0;
    for (int n = 0; n < 200; ++n)
    {
        y = year(today, 1);
        first = n ? first : y.world;
    }
    inside("200 years of today's sunlight, degrees", y.world - first, -1, 1);

    // With a little less sunlight the whole sea freezes. MIROC4m (https://doi.org/10.5194/cp-22-845-2026): never at 96%, after 1330 years at
    // 94% and 430 at 91%. CCSM4 (https://doi.org/10.5194/cp-8-907-2012): between 91 and 92%. Here 94% leaves most of it open for good.
    const auto freezes = [&](double share, int most, double &open) {
        Frost f(*relief, *weather, 80);
        for (int n = 1; n <= most; ++n)
            if ((open = 1 - year(f, share, 5).ice) < 0.005)
                return n;
        return 100000;
    };
    int at94 = 0, at91 = 0;
    double open = 0, shut = 0;
    std::thread other([&] { at94 = freezes(0.94, 300, open); });
    at91 = freezes(0.91, 900, shut);
    other.join();
    inside("years until all is ice at 94%", at94, 100000, 100000);
    inside("and the open sea after 300 years", open, 0.65, 0.9);
    inside("at 91%", at91, 300, 700);

    // No Sun at all.
    Frost dark(*relief, *weather, 80);
    const double start = now();
    double month = 0, frozen = 0, yearly = 0;
    for (int day = 5; day <= 40 * 365; day += 5)
    {
        dark.step(5, {0, 0});
        if (day == 30)
            month = dark.celsius(55.7, 37.6);
        if (day == 365)
            yearly = dark.world();
        if (!frozen && dark.frozenSea() > 0.999)
            frozen = day / 365.25;
    }
    inside("Moscow a month after the Sun is gone", month, -40, -10);
    inside("the last open sea, years", frozen, 5, 30);
    inside("the world after a year", yearly, -40, 0);
    inside("the world after 40 years", dark.world(), -200, -150);
    inside("ice after 40 years, m", dark.iceM(0, -150), 30, 70);
    inside("40 years in seconds of processor time", now() - start, 0, 15);
}

// The passages on offer do what their descriptions say.
static void stories()
{
    const auto relief = Relief::load("Content/Data/Relief.bin");
    const auto weather = Weather::load("Content/Data/Weather.bin");
    if (!relief || !weather)
    {
        ++failures, std::printf("FAIL Content/Data is missing: run this from the folder of the project\n");
        return;
    }
    const std::vector<ImaginedPass> &all = imaginedPasses();
    std::vector<std::unique_ptr<const StarPass>> done(all.size());
    std::vector<std::thread> threads;
    const double start = now();
    for (std::size_t i = 0; i < all.size(); ++i)
        threads.emplace_back([&, i] { done[i] = std::make_unique<const StarPass>(all[i].star, *relief, *weather); });
    for (std::thread &t : threads)
        t.join();
    inside("six passages in seconds of processor time", now() - start, 0, 120);
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        const StarPass &p = *done[i];
        const std::string id = all[i].id, name = id + ": ";
        const double closest = p.passage().closestDays();
        const auto after = [&](double years) { return p.at(closest + 365.25 * years); };
        inside(name + "valid", validate(all[i].star).empty(), 1, 1);
        inside(name + "before it starts, the world", p.at(0).world, 12, 18);
        double hottest = -300;
        for (double day = 0; day < p.lastDays(); day += 5)
            hottest = std::max(hottest, p.at(day).world);
        inside(name + "no nonsense when it is hot", hottest, 10, 900);
        if (id == "dark")
        {
            inside(name + "alone", static_cast<double>(p.fate()), 2, 2);
            inside(name + "never hot", hottest, 10, 25);
            inside(name + "after 20 years", after(20).world, -190, -130);
            const double frost = p.firstDay(51.5, 0, 0, true), harder = p.firstDay(51.5, 0, -50, true);
            inside(name + "London freezes, years after", (frost - closest) / 365.25, 0.1, 2);
            inside(name + "and gets below -50, years after", (harder - closest) / 365.25, 1, 12);
            inside(name + "the sea off Lisbon has ice", p.iceM(38, -12.5, p.lastDays()), 20, 100);
        }
        else if (id == "taken")
        {
            inside(name + "with the star", static_cast<double>(p.fate()), 1, 1);
            inside(name + "a year there, months", p.orbit().years * 12, 15.5, 16.9);
        }
        else if (id == "oval")
        {
            inside(name + "with the Sun", static_cast<double>(p.fate()), 0, 0);
            inside(name + "how oval", p.orbit().oval, 0.2, 0.4);
        }
        else if (id == "furnace")
        {
            inside(name + "with the Sun", static_cast<double>(p.fate()), 0, 0);
            inside(name + "inside the orbit of Mercury, au", p.orbit().halfAxisAu, 0.3, 0.45);
            inside(name + "hot", after(5).world, 100, 900);
        }
        else if (id == "moon")
        {
            inside(name + "what falls", static_cast<double>(p.passage().hit()), static_cast<double>(Orb::Moon), static_cast<double>(Orb::Moon));
            inside(name + "years after", (p.passage().hitDays() - closest) / 365.25, 1.8, 2.6);
        }
        else
        {
            inside(name + "with the Sun", static_cast<double>(p.fate()), 0, 0);
            inside(name + "how oval", p.orbit().oval, 0, 0.08);
            double near = 1e9;
            for (double day = closest - 100; day < closest + 100; day += 1)
                near = std::min(near, p.at(day).starAu);
            inside(name + "how close to the Earth, au", near, 0.3, 0.6);
        }
    }
    // Halfway between two moments, and where a place differs from its surroundings.
    const StarPass &p = *done.back();
    inside("Lhasa is as cold as it is today before it starts", p.celsius(29.65, 91.1, 0) - p.usual(29.65, 91.1, 0), -3, 3);
}

int main(int count, char **words)
{
    const auto asked = [&](const char *word) { return std::any_of(words + 1, words + count, [&](const char *w) { return !std::strcmp(w, word); }); };
    table = asked("table");
    const bool all = !asked("planets") && !asked("passages") && !asked("frost") && !asked("stories");
    if (all || asked("planets"))
        planets();
    if (all || asked("passages"))
        passages();
    if (all || asked("frost"))
        frost();
    if (all || asked("stories"))
        stories();
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures > 0;
}
