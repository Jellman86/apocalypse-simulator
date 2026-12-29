// Checks the tides of the Moon against tide gauges and what is measured of the Earth and the Moon, and those of a Moon that comes
// closer against what must hold for them. Runs in the project folder.
//   tide_tests today|near|turning [table]
#include "ImpactCore/Layers.h"
#include "ImpactCore/People.h"
#include "ImpactCore/Report.h"
#include "ImpactCore/Tides.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <fstream>
#include <numbers>
#include <sstream>
#include <string>
#include <thread>

using namespace impact;

static int failures = 0, checks = 0;
static bool table = false;
static void inside(const std::string &what, double got, double low, double high)
{
    ++checks;
    if (table)
        std::printf("%-78s %.6g (%g to %g)\n", what.c_str(), got, low, high);
    if (!(got >= low && got <= high))
        ++failures, std::printf("FAIL %s: %g, not between %g and %g\n", what.c_str(), got, low, high);
}
static constexpr double kRad = std::numbers::pi / 180, kDay = 86400;

static void wait(const Tides &sea)
{
    while (!sea.progress().finished)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
}

static void path()
{
    NearMoon m;
    inside("today a month against the stars lasts 27.32 days", NearMoon::monthS(NearMoon::kTodayM) / kDay, 27.2, 27.5);
    inside("the Moon is 0.52 degrees wide today", NearMoon::widthDeg(NearMoon::kTodayM), 0.51, 0.54);
    inside("today's Moon pulls still water up by 36 cm, times 0.69 because the ground follows", NearMoon::pull(NearMoon::kTodayM).highM, 0.24, 0.26);
    inside("it is torn apart at 18,400 km", NearMoon::apartM() / 1000, 18300, 18500);
    m.distanceM = 42336e3;
    inside("at 42,300 km it hangs still", std::abs(m.passesS()) / kDay, 1000, 1e9);
    m.distanceM = 20e6;
    inside("at 20,000 km it rises in the west every 11.5 h", m.passesS() / 3600, -12, -11);
    m.distanceM = NearMoon::kTodayM;
    inside("today it comes back to the south after 24 h 50 min", m.passesS() / 3600, 24.8, 24.9);
    inside("at the start it is full", m.lit(0), 0.9999, 1);
    inside("and stands over the other side of the Earth than the Sun", std::abs(std::remainder(m.moon(0).longitudeDeg - m.sunAt(0).longitudeDeg, 360.0)), 179.9, 180.1);
    inside("the Sun stands over 23.4 N in mid June", m.sunAt(0).latitudeDeg, 23.2, 23.5);
    inside("and over Greenwich at noon", m.sunAt(0).longitudeDeg, -0.1, 0.1);
    inside("half a Moon sends us 9% of the light of a full one", NearMoon::dims(std::numbers::pi / 2), 0.08, 0.10);
    inside("a new Moon sends us none", NearMoon::dims(std::numbers::pi), 0, 1e-12);
    inside("a clear sky lets 122,000 lux through at noon, from 133,775 above the air", 133775 * clearAir(90), 120000, 126000);
    inside("3 lux at the end of civil twilight", 133775 * clearAir(-6), 2, 5);

    // Its shadow: at 60,000 km it hides the Sun somewhere every time it passes in front of it, and from nowhere at night.
    m = NearMoon();
    m.comesDays = 0;
    double most = 0, night = 0;
    for (double t = 0; t < 3 * kDay; t += 600)
        for (double latitude = -60; latitude <= 60; latitude += 10)
            for (double longitude = -180; longitude < 180; longitude += 10)
            {
                const double hidden = m.hides(latitude, longitude, t);
                most = std::max(most, hidden);
                const NearMoon::Overhead s = m.sunAt(t);
                if (std::sin(latitude * kRad) * std::sin(s.latitudeDeg * kRad) + std::cos(latitude * kRad) * std::cos(s.latitudeDeg * kRad) * std::cos((longitude - s.longitudeDeg) * kRad) < 0)
                    night = std::max(night, hidden);
            }
    inside("at 60,000 km it hides all of the Sun", most, 1, 1);
    inside("but not at night", night, 0, 0);
    inside("no nearer than 20,000 km", validate(NearMoon{.distanceM = 19e6}).empty(), 0, 0);
    for (const ImaginedMoon &one : imaginedMoons())
        inside(std::string(one.name) + " can be used", validate(one.moon).empty(), 1, 1);
}

static const Tides::Extremes &worst(const Tides &sea)
{
    static std::shared_ptr<const Tides::Extremes> kept;
    kept = sea.extremes();
    return *kept;
}

// The Moon of today alone, on a circle over the equator, and the wave that it raises twice a day.
static void today(const std::shared_ptr<const Relief> &relief)
{
    NearMoon m;
    m.distanceM = NearMoon::kTodayM, m.tiltDeg = 0, m.sun = false, m.comesDays = 0, m.startsDay = 80, m.days = 9;
    const Tides sea(relief, m);
    wait(sea);
    const double period = m.passesS() / 2;
    // The real path is an oval and tilted, so that this wave carries only part of the pull: 0.2441 m of 0.268.
    const double real = 0.2441 / (0.75 * 0.0123 * 6.371e6 * std::pow(6.371 / 384.4, 3));
    std::ifstream file("Tests/tides.tsv");
    std::string line;
    int gauges = 0;
    double signal = 0, misfit = 0, ratio = 0, scatter = 0;
    while (std::getline(file, line))
    {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream in(line);
        double latitude, longitude, cm, lag;
        in >> latitude >> longitude >> cm >> lag;
        if (!sea.at(latitude, longitude, 1e9).wet)
            continue;
        const Tides::Wave wave = sea.wave(latitude, longitude, period, 8);
        const std::complex<double> seen = std::polar(cm, -lag * kRad), ours = std::polar(100 * real * wave.metres, -wave.lagRad);
        const double l = std::log(std::max(std::abs(ours), 0.1) / std::max(cm, 0.1));
        ++gauges, signal += std::norm(seen) / 2, misfit += std::norm(seen - ours) / 2, ratio += l, scatter += l * l;
    }
    inside("gauges near the deep sea", gauges, 270, 290);
    inside("share of their tide that the model explains", 1 - misfit / signal, 0.82, 0.90);
    inside("its height against theirs", std::exp(ratio / gauges), 0.80, 0.98);
    inside("scatter of that", std::exp(std::sqrt(scatter / gauges - std::pow(ratio / gauges, 2))), 1, 1.7);
    const double watts = sea.extremes()->watts() * real * real;
    inside("the Moon does 2.4 to 2.5 TW of work on the sea by this wave", watts / 1e12, 2.2, 3.2);
    const Tides::Braking b = Tides::braking(*sea.extremes(), NearMoon::kTodayM, real * real);
    inside("it moves away by 3.8 cm a year, by all of its tides", 100 * b.moonAwayM, 3, 4.5);
    inside("and makes the day 2.3 ms longer in a century", 100 * 1000 * b.dayLongerS, 1.8, 2.9);
    // The Earth turns once a day and the Moon goes round once in 27.3 days, about the same axis here: one and the same couple.
    inside("the path gains as much less than the spin loses as it is slower", worst(sea).moonWatts / worst(sea).spinWatts, 0.036, 0.0372);
}

// Where the Moon goes round about as fast as the Earth turns. The Sun stands still in this test and the Moon goes round over the
// equator, so that nothing but that slow passing moves the water: there is little work, and the braking stays finite.
static void turning(const std::shared_ptr<const Relief> &relief)
{
    double shares = 0; // what the Earth gains of what the Moon loses, against how often each of them goes round
    const auto brakes = [&](double km) {
        NearMoon m;
        m.distanceM = km * 1000, m.tiltDeg = 0, m.sun = false, m.comesDays = 1, m.days = km > 42000 && km < 43000 ? 3 : 9;
        const Tides sea(relief, m, {.columns = 180});
        wait(sea);
        const Tides::Extremes &e = worst(sea);
        const Tides::Braking b = Tides::braking(e, m.distanceM);
        shares = e.spinWatts / e.moonWatts * (86164.1 / NearMoon::monthS(m.distanceM));
        if (table)
            std::printf("%8.0f km: spin %8.1f TW, path %8.1f TW, rubbing %8.1f TW, day longer by %8.3f s and Moon away by %8.1f m a year\n", km, e.spinWatts / 1e12, e.moonWatts / 1e12, e.watts() / 1e12, b.dayLongerS, b.moonAwayM);
        return b;
    };
    const Tides::Braking inner = brakes(38000);
    inside("with a path over the equator the Earth gets the momentum that the Moon loses", shares, 0.98, 1.02);
    const Tides::Braking still = brakes(42336), over = brakes(42800), outer = brakes(48000);
    inside("further out than a day's path the day gets longer", outer.dayLongerS, 0.001, 100);
    inside("and the Moon goes away", outer.moonAwayM, 0.1, 1e5);
    inside("nearer than that the day gets shorter", inner.dayLongerS, -100, -0.001);
    inside("and the Moon comes down", inner.moonAwayM, -1e5, -0.1);
    inside("where it hangs still there is no leap", std::abs(still.dayLongerS), 0, std::max(outer.dayLongerS, -inner.dayLongerS));
    inside("and next to no friction", still.seaWarmerC / outer.seaWarmerC, 0, 0.001);
    inside("a part of a round says nothing about a year, unless a year is no more than that", inner.known && outer.known && still.known && still.stays && !over.known, 1, 1);
}

static void near(const std::shared_ptr<const Relief> &relief)
{
    NearMoon m;
    m.days = 6;
    const Tides sea(relief, m);
    wait(sea);
    // Water is neither made nor lost: over the whole Earth the sea level that is higher in one place is lower in another.
    const auto volume = [&](double seconds) {
        std::vector<float> level;
        constexpr int wide = 720, high = 360;
        sea.waters(seconds, wide, high, level);
        double sum = 0, moved = 0;
        for (int y = 0; y < high; ++y)
            for (int x = 0; x < wide; ++x)
            {
                const double latitude = (y + 0.5) * 180 / high - 90, area = std::cos(latitude * kRad), top = static_cast<double>(level[static_cast<std::size_t>(y * wide + x)]);
                const Place ground = relief->at(latitude, (x + 0.5) * 360 / wide - 180);
                if (top < -1e5)
                    continue;
                const double rise = ground.ocean ? std::max(top, ground.heightM) : std::max(top - std::max(ground.heightM, 0.0), 0.0);
                sum += area * rise, moved += area * std::abs(rise);
            }
        return std::pair(sum, moved);
    };
    const auto [sum, moved] = volume(5 * kDay);
    inside("the water that is missing in one place is elsewhere, as a share of what has moved", sum / moved, -0.1, 0.1);
    const auto most = sea.extremes();
    const Tides::Story york = sea.story(40.71, -74.01), madrid = sea.story(40.42, -3.70);
    inside("the sea comes to New York", york.deepestM, 20, 120);
    inside("more than once", york.floods, 2, 12);
    inside("and never to Madrid", madrid.comesS, -1, -1);
    inside("the highest water is what the map of the floods says", most->deepestM(40.71, -74.01, sea.at(40.71, -74.01, 0).groundM) / york.deepestM, 0.8, 1.3);
    const auto flood = read(Layer::Flood, sea, 40.71, -74.01, 0), level = read(Layer::Level, sea, 0, -150, 5 * kDay);
    inside("the map of the floods has New York", flood ? flood->value : 0, 20, 120);
    inside("and that of the sea level the Pacific", level ? std::abs(level->value) : 1e9, 0, 200);
    inside("but no level where it is dry", read(Layer::Level, sea, 40.42, -3.70, 5 * kDay).has_value(), 0, 0);
    const People people = *People::load("Content/Data/People.bin");
    const Tides::Toll toll = Tides::toll(*most, *relief, people);
    inside("at 60,000 km one part in twenty of the land is flooded", toll.land, 0.03, 0.10);
    inside("it reaches one person in four: most live low and near the coast in Asia", toll.flooded, 1.5e9, 3e9);
    inside("and more of them with a metre of water than with two", toll.wet / toll.flooded, 1, 1.5);
    inside("the report has them", toJson(sea, &toll, 40.71, -74.01).size(), 300, 1e5);
    inside("and the hours", hoursCsv(sea, 40.71, -74.01).size(), 1000, 1e6);
}

int main(int count, char **words)
{
    const std::string which = count > 1 ? words[1] : "";
    table = count > 2;
    const auto relief = std::make_shared<const Relief>(*Relief::load("Content/Data/Relief.bin"));
    if (which.empty() || which == "today")
        path(), today(relief);
    if (which.empty() || which == "turning")
        turning(relief);
    if (which.empty() || which == "near")
        near(relief);
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
