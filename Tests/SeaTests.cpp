// Checks of the ocean against exact solutions, measured tsunamis and published simulations. Docs/SEA.md lists the
// results. Needs Content/Data/Relief.bin, so run it from the project folder.
#include "ImpactCore/Sea.h"
#include "ImpactCore/Veil.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <thread>
#include <vector>

using namespace impact;

static int failures = 0;
static int checks = 0;

static void near(const char *what, double got, double want, double relative)
{
    ++checks;
    if (!(std::abs(got - want) <= std::abs(want) * relative))
    {
        ++failures;
        std::printf("FAIL %s: got %.6g, want %.6g (+/- %.1f%%)\n", what, got, want, relative * 100);
    }
}

static void truth(const char *what, bool ok)
{
    ++checks;
    if (!ok)
    {
        ++failures;
        std::printf("FAIL %s\n", what);
    }
}

static const double kPi = std::acos(-1.0);
static const double kRad = kPi / 180;
static std::shared_ptr<const Relief> relief;

static double apart(double latA, double lonA, double latB, double lonB) // metres
{
    const double a = std::pow(std::sin((latB - latA) * kRad / 2), 2) +
                     std::cos(latA * kRad) * std::cos(latB * kRad) * std::pow(std::sin((lonB - lonA) * kRad / 2), 2);
    return 2 * kEarthRadiusM * std::asin(std::sqrt(std::min(a, 1.0)));
}

static void run(ShallowWater &water, double until)
{
    while (water.seconds() < until)
        water.step(until - water.seconds());
}

static void finish(const Sea &sea)
{
    while (!sea.progress().finished)
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
}

static void places()
{
    const struct
    {
        const char *name;
        double latitude, longitude;
        bool ocean;
        double lowest, highest;
    } known[] = {{"Challenger Deep", 11.37, 142.59, true, -11000, -7500},
                 {"North Pole", 90, 0, true, -4500, -3900},
                 {"Mariana date line", 0, 180, true, -6500, -4500},
                 {"Everest", 27.99, 86.93, false, 4500, 8850},
                 {"South Pole", -90, 0, false, 2700, 2900},
                 {"Caspian Sea", 41, 51, false, -1100, -28},
                 {"Dead Sea", 31.5, 35.5, false, -800, 0},
                 {"Black Sea", 43, 34, true, -2300, -1900},
                 {"Amsterdam", 52.37, 4.9, false, -10, 10}};
    for (const auto &p : known)
    {
        const Place at = relief->at(p.latitude, p.longitude);
        truth(p.name, at.ocean == p.ocean && at.heightM >= p.lowest && at.heightM <= p.highest);
    }
    near("longitudes wrap", relief->at(10, 190).heightM, relief->at(10, -170).heightM, 1e-9);
    const char junk[] = "RLF1 but no more than that";
    truth("broken relief file",
          !Relief::read(junk, sizeof junk) && !Relief::read(nullptr, 0) && !Relief::load("no such file"));
}

// The real sea floor, with every coast, trench and ice sheet, and the real turning of the Earth.
static void stillWater()
{
    constexpr int columns = 720, rows = 360;
    std::vector<float> ground, depth, spin;
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < columns; ++i)
        {
            const Place p = relief->cell(i * 3 + 1, j * 3 + 1);
            ground.push_back(static_cast<float>(p.ocean ? std::min(p.heightM, -1.0) : std::max(p.heightM, 0.0)));
            depth.push_back(p.ocean ? -ground.back() : 0);
            spin.push_back(static_cast<float>(1.458e-4 * std::sin(((j + 0.5) / rows - 0.5) * kPi)));
        }
    ShallowWater water(WaterGrid::globe(columns, rows), ground, depth);
    water.setSpin(spin);
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < columns; i += 8) // taking a little water out and putting it back sets the solver to work
            water.addWater(i, j, 0.001), water.addWater(i, j, -0.001);
    const double before = water.volume();
    for (int k = 0; k < 100; ++k)
        water.step(60);
    double worst = 0;
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < columns; ++i)
            worst = std::max(
                {worst, std::abs(water.change(i, j)), std::abs(water.eastMps(i, j)), std::abs(water.northMps(i, j))});
    truth("still water over the real sea floor stays exactly still", worst == 0 && water.volume() == before);
    // Charette & Smith (2010), Oceanography 23(2), 112-114.
    near("volume of the oceans", before, 1.3324e18, 0.03);

    // A wave that breaks on real coasts, worked out by one thread and by seven.
    ShallowWater other = water;
    water.setThreads(1), other.setThreads(7);
    for (ShallowWater *w : {&water, &other})
    {
        for (int j = 162; j < 190; ++j)
            for (int i = 240; i < 300; ++i)
                w->addWater(i, j, 200);
        for (int k = 0; k < 200; ++k)
            w->step(60);
    }
    double apart = 0, farthest = 0;
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < columns; ++i)
        {
            apart = std::max({apart, std::abs(water.change(i, j) - other.change(i, j)), std::abs(water.eastMps(i, j) - other.eastMps(i, j))});
            farthest = std::max(farthest, water.peak(i, j) > 1 ? std::abs(j - 180.0) : 0);
        }
    truth("it makes no difference how many threads share the work", apart == 0 && water.seconds() == other.seconds());
    truth("and the wave had crossed the seams between them, at rows 160 and 192", farthest > 21);
}

// A dam 10 m high breaks. Exact solutions: Stoker (1957), Water Waves, for water downstream, and Ritter (1892) for dry
// ground, both as given by Delestre et al. (2013), https://arxiv.org/abs/1110.0288, sections 4.1.1 and 4.1.2.
static void dam()
{
    for (const double ahead : {1.0, 0.0})
        for (const bool east : {true, false})
        {
            constexpr int n = 800;
            constexpr double cell = 2.5, high = 10;
            std::vector<float> depth;
            for (int j = 0; j < (east ? 3 : n); ++j)
                for (int i = 0; i < (east ? n : 3); ++i)
                    depth.push_back(static_cast<float>((east ? i : j) < n / 2 ? high : ahead));
            ShallowWater water(east ? WaterGrid::flat(n, 3, cell) : WaterGrid::flat(3, n, cell),
                               std::vector<float>(depth.size()), depth, 0);
            for (int k = 0; k < 3; ++k) // wake it at the dam
                for (const double d : {1e-3, -1e-3})
                    water.addWater(east ? n / 2 : k, east ? k : n / 2, d);
            const double before = water.volume(), until = ahead > 0 ? 50 : 35;
            run(water, until);

            const double c = std::sqrt(kGravity * high);
            double middle = 0, speed = 0, shock = 0; // of the flat part behind the bore
            if (ahead > 0)
            {
                double low = ahead, top = high;
                for (int k = 0; k < 60; ++k)
                {
                    middle = (low + top) / 2, speed = 2 * (c - std::sqrt(kGravity * middle));
                    const double needed =
                        (middle - ahead) * std::sqrt(kGravity / 2 * (middle + ahead) / (middle * ahead));
                    (speed > needed ? low : top) = middle;
                }
                shock = middle * speed / (middle - ahead);
            }
            double error = 0, front = 0;
            for (int k = 0; k < n; ++k)
            {
                const double x = (k + 0.5 - n / 2) * cell / until;
                double exact = high;
                if (ahead > 0 && x > speed - std::sqrt(kGravity * middle))
                    exact = x < shock ? middle : ahead;
                else if (x > 2 * c)
                    exact = 0;
                else if (x > -c)
                    exact = std::pow(2 * c - x, 2) / (9 * kGravity);
                const double got = east ? water.depth(k, 1) : water.depth(1, k);
                error += std::abs(got - exact) / n;
                if (got > ahead + 0.1)
                    front = (k + 1 - n / 2) * cell;
            }
            const double want = (ahead > 0 ? shock : 2 * c - std::sqrt(9 * kGravity * 0.1)) * until;
            std::printf("dam break, %.0f m ahead: depth off by %.2f%% on average, front at %.0f m, exact %.0f m\n",
                        ahead, 100 * error / high, front, want);
            truth("dam break: depth", error < 0.0025 * high);
            near("dam break: front", front, want, 0.02);
            near("dam break: water", water.volume(), before, 1e-6);
        }
}

static void budgets()
{
    // The worst case for the length of a step: narrow, deep cells, with noise in every one of them.
    WaterGrid narrow = WaterGrid::flat(256, 8, 100e3);
    narrow.middleM.assign(8, 4e3), narrow.edgeM.assign(9, 4e3);
    ShallowWater noisy(narrow, std::vector<float>(8 * 256, -4000), std::vector<float>(8 * 256, 4000), 0);
    for (int j = 0; j < 8; ++j)
        for (int i = 0; i < 256; ++i)
            noisy.addWater(i, j, (i % 2 ? 40 : -40) * std::sin(i / 2 * (i / 2) * 1.3 + j * 5.1));
    const double noise = noisy.energy().sum();
    double loudest = 0;
    for (int k = 0; k < 500; ++k)
        noisy.step(1e9), loudest = std::max(loudest, noisy.energy().sum());
    std::printf("noise in narrow cells: at most %.2f of its first energy, %.2f at the end\n", loudest / noise,
                noisy.energy().sum() / noise);
    truth("noise in narrow cells dies down", loudest < 4 * noise && noisy.energy().sum() < noise);

    // Towards the poles of a globe, narrow cells are moved together. A very rough sea floor must not feed waves there.
    constexpr int around = 256;
    std::vector<float> floor;
    for (int j = 0; j < around / 2; ++j)
        for (int i = 0; i < around; ++i)
            floor.push_back(static_cast<float>(
                j < 6 || j >= around / 2 - 6 ? 100 : -3500 + 2000 * std::sin(i * i * 1.3 + j * j * 2.1)));
    std::vector<float> water0(floor.size());
    std::transform(floor.begin(), floor.end(), water0.begin(), [](float g) { return std::max(-g, 0.F); });
    ShallowWater globe(WaterGrid::globe(around, around / 2), floor, water0);
    for (int j = 8; j < around / 2 - 8; ++j)
        for (int i = 0; i < around; ++i)
            globe.addWater(i, j, (i % 2 ? 1 : -1) * std::sin(i / 2 * (i / 2) * 1.7 + j * 3.1));
    double first = 0, late = 0;
    for (int k = 0; k < 3000; ++k)
    {
        globe.step(1e9);
        (k < 1000 ? first : late) += globe.energy().sum() / (k < 1000 ? 1000 : 2000);
    }
    std::printf("rough sea floor near the poles: %.2f of the energy left later on\n", late / first);
    truth("rough sea floor near the poles does not feed waves", late < first);

    // A wave rocking in a closed basin 1000 km wide: the exact period is twice the width over the speed of waves.
    constexpr int n = 100;
    constexpr double cell = 10e3;
    constexpr float deep = 4000;
    const double period = 2 * n * cell / std::sqrt(kGravity * deep);
    ShallowWater basin(WaterGrid::flat(n, 4, cell), std::vector<float>(4 * n, -deep), std::vector<float>(4 * n, deep),
                       0);
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < n; ++i)
            basin.addWater(i, j, std::cos(kPi * (i + 0.5) / n));
    const double water = basin.volume(), energy = basin.energy().sum();
    run(basin, 20 * period);
    double shape = 0;
    for (int i = 0; i < n; ++i)
        shape += basin.change(i, 1) * std::cos(kPi * (i + 0.5) / n) * 2 / n;
    std::printf("basin after 20 periods: %.4f of the energy, %.4f of the height\n", basin.energy().sum() / energy,
                shape);
    near("closed basin: energy", basin.energy().sum(), energy, 0.01);
    near("closed basin: comes back in time", shape, 1, 0.01);
    near("closed basin: water", basin.volume(), water, 1e-9);

    // Rough ground with islands, and a great wave that floods them.
    constexpr int m = 120;
    std::vector<float> ground, depth;
    for (int j = 0; j < m; ++j)
        for (int i = 0; i < m; ++i)
        {
            ground.push_back(static_cast<float>(-60 + 90 * std::sin(i * 0.31) * std::sin(j * 0.23) +
                                                20 * std::sin(i * 1.7 + j * 2.3)));
            depth.push_back(std::max(-ground.back(), 0.F));
        }
    ShallowWater rough(WaterGrid::flat(m, m, 1000), ground, depth);
    for (int j = 40; j < 60; ++j)
        for (int i = 40; i < 60; ++i)
            rough.addWater(i, j, 50);
    const double start = rough.volume();
    double last = rough.energy().sum(), growth = 0, driest = 0;
    for (int k = 0; k < 1500; ++k)
    {
        rough.step(60);
        const double now = rough.energy().sum();
        growth = std::max(growth, now / last - 1), last = now;
    }
    int flooded = 0;
    for (int j = 0; j < m; ++j)
        for (int i = 0; i < m; ++i)
        {
            const auto c = static_cast<std::size_t>(j * m + i);
            driest = std::min(driest, rough.change(i, j) + depth[c]);
            flooded += depth[c] == 0 && rough.peak(i, j) > 1;
        }
    std::printf("islands: %d cells flooded, energy never grew by more than %.1e in a step, water off by %.1e\n",
                flooded, growth, rough.volume() / start - 1);
    near("islands: water", rough.volume(), start, 1e-6);
    truth("islands: flooded, no less than dry, and energy only lost", flooded > 100 && driest > -1e-4 && growth < 1e-3);
}

// On a turning planet a step in the sea does not flatten out. It settles into a slope as wide as the speed of waves
// over the spin. Exact: Gill (1982), Atmosphere-Ocean Dynamics, section 7.2.
static void spin()
{
    constexpr int n = 1000;
    constexpr double cell = 10e3, turn = 1e-4;
    constexpr float deep = 100;
    WaterGrid grid = WaterGrid::flat(4, n, cell);
    grid.round = true;
    ShallowWater water(grid, std::vector<float>(4 * n, -deep), std::vector<float>(4 * n, deep), 0);
    water.setSpin(std::vector<float>(4 * n, static_cast<float>(turn)));
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < 4; ++i)
            water.addWater(i, j, j < n / 2 ? -0.1 : 0.1);
    const double width = std::sqrt(kGravity * deep) / turn, day = 2 * kPi / turn;
    std::vector<double> mean(n);
    while (water.seconds() < 2 * day)
    {
        const double step = water.step(day);
        for (int j = 0; j < n && water.seconds() > day; ++j)
            mean[static_cast<std::size_t>(j)] += water.change(1, j) * step / day;
    }
    double worst = 0;
    for (int j = n / 2; j < n / 2 + 100; ++j) // further out the waves have not finished
        worst = std::max(worst, std::abs(mean[static_cast<std::size_t>(j)] -
                                         0.1 * (1 - std::exp(-(j + 0.5 - n / 2) * cell / width))));
    std::printf("turning planet: slope off by %.1f%% of the step\n", worst / 0.1 * 100);
    truth("a step on a turning planet settles into the exact slope", worst < 0.002);
}

// A pressure pulse crossing deep water faster than waves can: exact for small waves, from Liu & Higuera (2022),
// https://arxiv.org/abs/2205.05856, Eq. 2.13. One wave stays under the pulse and others, set off at the start, follow.
static void pressure()
{
    constexpr int n = 1600;
    constexpr float deep = 4000;
    constexpr double cell = 5e3, speed = 318, high = 500, wide = 100e3;
    ShallowWater water(WaterGrid::flat(n, 3, cell), std::vector<float>(3 * n, -deep), std::vector<float>(3 * n, deep),
                       0);
    const auto pulse = [&](double x) { return high * std::exp(-x * x / (2 * wide * wide)); };
    std::vector<float> now(n);
    while (water.seconds() < 9000)
    {
        for (int i = 0; i < n; ++i)
            now[static_cast<std::size_t>(i)] =
                static_cast<float>(pulse((i + 0.5 - n / 2) * cell - speed * water.seconds()));
        for (int j = 0; j < 3; ++j)
            for (int i = 0; i < n; i += 32)
                water.setPressure(i, j, &now[static_cast<std::size_t>(i)], 32);
        water.step(10);
    }
    const double wave = std::sqrt(kGravity * deep),
                 locked = deep / (ShallowWater::kDensity * (speed * speed - wave * wave));
    const double t = water.seconds();
    double worst = 0, most = 0;
    for (int i = 0; i < n; ++i)
    {
        const double x = (i + 0.5 - n / 2) * cell;
        const double exact = locked * (pulse(x - speed * t) - (1 + speed / wave) / 2 * pulse(x - wave * t) -
                                       (1 - speed / wave) / 2 * pulse(x + wave * t));
        worst = std::max(worst, std::abs(water.change(i, 1) - exact));
        most = std::max(most, std::abs(exact));
    }
    std::printf("pressure pulse: wave of %.2f cm, off by %.1f%% at worst\n", 100 * most, 100 * worst / most);
    truth("pressure pulse over deep water", worst < 0.02 * most);
}

struct Gauge
{
    const char *name;
    double latitude, longitude;
    int hours, minutes;
};

// When real tsunamis first reached tide gauges and deep-sea pressure recorders: NOAA NCEI Global Historical Tsunami
// Database, doi:10.7289/V5PN93H7. The sea floor rises by up to 3 m over the length and width of the fault that slipped.
// Only the timing is compared, so the height does not matter much.
static std::unique_ptr<Sea> quake(double latitude, double longitude, double lengthM, double widthM, double strikeDeg,
                                  double hours)
{
    SeaSource s;
    s.ground = [=](double r, double bearing, double t) {
        const double along = r * std::cos(bearing - strikeDeg * kRad) / lengthM,
                     across = r * std::sin(bearing - strikeDeg * kRad) / widthM;
        const bool inside = std::abs(along) < 0.5 && std::abs(across) < 0.5;
        return inside ? 3 * std::pow(std::cos(kPi * along) * std::cos(kPi * across), 2) * std::min(t / 120, 1.0) : 0.0;
    };
    s.groundReachM = lengthM, s.groundSeconds = 120;
    SeaSettings settings;
    settings.hours = hours;
    return std::make_unique<Sea>(Scenario{}, latitude, longitude, relief, s, settings);
}

static void compare(const char *event, const Sea &sea, const std::vector<Gauge> &gauges)
{
    finish(sea);
    double bias = 0, scatter = 0;
    for (const Gauge &g : gauges)
    {
        const double want = g.hours * 3600 + g.minutes * 60, got = sea.at(g.latitude, g.longitude).arrivalSeconds;
        std::printf("  %-14s %5.2f h, measured %5.2f h (%+.1f%%)\n", g.name, got / 3600, want / 3600,
                    100 * (got / want - 1));
        bias += (got / want - 1) / static_cast<double>(gauges.size());
        scatter += std::pow(got / want - 1, 2) / static_cast<double>(gauges.size());
    }
    std::printf("%s: arrivals %+.1f%% on average, %.1f%% rms\n", event, 100 * bias, 100 * std::sqrt(scatter));
    truth(event, std::abs(bias) < 0.03 && scatter < 0.1 * 0.1);
}

static void measured()
{
    // Sizes: USGS, https://earthquake.usgs.gov/earthquakes/eventpage/official20110311054624120_30, and Lay et al.
    // (2005), Science 308, 1127-1133. The second broke northwards from Sumatra to the Andaman Islands.
    const auto japan = quake(38.30, 142.37, 400e3, 150e3, 20, 22.5);
    const auto sumatra = quake(8.65, 94.2, 1300e3, 200e3, -18, 13.5);
    // Every deep-sea recorder in the database, and one tide gauge each from Hawaii, Peru and Chile.
    compare("Tohoku 2011", *japan, {{"DART 21418", 38.71, 148.67, 0, 28},   {"DART 21401", 42.62, 152.58, 0, 57},
                                    {"DART 21419", 44.45, 155.74, 1, 19},   {"DART 21413", 30.55, 152.12, 1, 21},
                                    {"DART 21415", 50.17, 171.84, 2, 58},   {"DART 21414", 48.94, 178.27, 3, 26},
                                    {"DART 52402", 11.57, 154.59, 4, 14},   {"DART 46408", 49.63, -169.87, 4, 30},
                                    {"DART 52405", 12.88, 132.33, 4, 35},   {"DART 52403", 4.05, 146.59, 4, 39},
                                    {"DART 46402", 51.07, -164.02, 5, 22},  {"DART 46403", 52.65, -156.94, 5, 41},
                                    {"DART 52406", -5.29, 165.00, 6, 33},   {"DART 51407", 19.63, -156.51, 7, 33},
                                    {"DART 51425", -9.50, -176.23, 8, 1},   {"DART 46411", 39.34, -127.01, 9, 6},
                                    {"DART 55023", -14.80, 153.58, 9, 14},  {"DART 46412", 32.25, -120.70, 10, 7},
                                    {"DART 43412", 16.03, -107.00, 13, 20}, {"DART 51406", -8.49, -125.01, 13, 23},
                                    {"DART 43413", 10.84, -100.08, 14, 49}, {"DART 32411", 5.00, -90.85, 16, 36},
                                    {"Hilo", 19.73, -155.06, 7, 56},        {"Callao", -12.07, -77.17, 20, 17},
                                    {"Coquimbo", -29.95, -71.34, 22, 4}});
    compare("Sumatra 2004", *sumatra,
            {{"Cocos Islands", -12.117, 96.892, 2, 18},
             {"Chennai", 13.083, 80.3, 2, 34},
             {"Male", 4.18, 73.52, 3, 15},
             {"Gan", -0.687, 73.152, 3, 17},
             {"Hillarys", -31.82, 115.73, 6, 23},
             {"Port Louis", -20.157, 57.504, 6, 47},
             {"Salalah", 16.941, 54.008, 7, 9},
             {"Richards Bay", -28.8, 32.083, 11, 7},
             {"Dumont d'Urville", -66.63, 140.01, 12, 49}});
}

// Hunga Tonga, 15 January 2022. The pressure is that of Diaz & Rigby (2022),
// https://doi.org/10.1007/s00193-022-01092-4, for 60 Mt, and moves at the measured 309 m/s as a single swell 800 km
// long. The sea floor recorders felt the weight of the air and the raised sea together: Liu & Higuera (2022), Table 1.
static void tonga()
{
    constexpr double latitude = -20.546, longitude = -175.39, speed = 309, length = 800e3;
    SeaSource s;
    s.pressure = [=](double r, double t) {
        const double behind = speed * t - r;
        return behind > 0 && behind < length
                   ? 1395 * std::pow(60, 0.923) * std::pow(std::max(r, 100e3) / 1000, -0.684) *
                         std::pow(std::sin(kPi * behind / length), 2)
                   : 0.0;
    };
    s.pressureSeconds = 14 * 3600;
    SeaSettings settings;
    settings.hours = 13;
    const Sea sea(Scenario{}, latitude, longitude, relief, s, settings);
    finish(sea);
    const struct
    {
        const char *name;
        double latitude, longitude, readingCm, seaCm;
    } recorders[] = {{"DART 32411", 4.95, -90.85, 1.38, 0.57},
                     {"DART 32401", -20.47, -73.43, 2.13, 0.85},
                     {"DART 32404", -28.7, -80.0, 1.96, 0.89}};
    double mean = 0, meanWant = 0;
    for (const auto &d : recorders)
    {
        const double r = apart(latitude, longitude, d.latitude, d.longitude);
        double reading = 0, height = 0;
        for (double t = r / speed; t < (r + length) / speed; t += 60)
        {
            const double h = sea.heightAt(d.latitude, d.longitude, t),
                         all = h + s.pressure(r, t) / (ShallowWater::kDensity * kGravity);
            if (all > reading)
                reading = all, height = h;
        }
        std::printf("  %s, %.0f km: reading %.2f cm, measured %.2f cm; sea %.2f cm, worked out %.2f cm\n", d.name,
                    r / 1e3, 100 * reading, d.readingCm, 100 * height, d.seaCm);
        mean += 100 * reading / 3, meanWant += d.readingCm / 3;
    }
    std::printf("Tonga 2022: readings of %.2f cm on average, measured %.2f cm\n", mean, meanWant);
    near("Tonga 2022: sea floor pressure under the blast wave", mean, meanWant, 0.25);
}

// The two ways to give the sea a blast: from a simulation of the air, and from the scaling laws.
static void blast()
{
    std::vector<Piston> push;
    for (int t = 0; t <= 600; t += 10)
        push.push_back({double(t), 50e3 + 2000.0 * t, 2000});
    const auto air = std::make_shared<const Air>(std::vector<Landing>{}, push, 6 * 3600);
    Scenario s;
    s.diameterM = 30000;
    const SeaSource given = SeaSource::fromLaws(Simulation(s), air);
    double worst = 0, greatest = 0;
    for (double t = 60; t < 6 * 3600; t += 600)
        for (double r = 1300e3; r < 19000e3; r += 700e3)
        {
            const double want = air->airAt(r, t)->overpressurePa;
            worst = std::max(worst, std::abs(given.pressure(r, t) - want)), greatest = std::max(greatest, want);
        }
    truth("blast: that of the simulated air", greatest > 1e4 && worst < 1e-3 * greatest);

    // The model for people on the ground uses the relations of Glazachev et al. (2021), which this knows nothing about.
    for (const double diameter : {1000.0, 3000.0, 10000.0})
    {
        s.diameterM = diameter;
        const Simulation impact(s);
        const SeaSource laws = SeaSource::fromLaws(impact);
        double peak = 0;
        for (double t = 0; t < 3 * 3600; t += 30)
            peak = std::max(peak, laws.pressure(1000e3, t));
        const double want = impact.effectsAt(1000e3).overpressurePa;
        std::printf("blast of a %.0f km asteroid 1000 km away: %.0f Pa, on the ground %.0f Pa\n", diameter / 1000,
                    peak, want);
        truth("blast: within a factor of two of that on the ground", peak > want / 2 && peak < 2 * want);
    }
}

// Range et al. (2022), AGU Advances 3, doi:10.1029/2021AV000627, followed the rock and water of the Chicxulub impact in
// a flat sea 1 km deep, without air. After 10 minutes their wave was 1.5 km high and 220 km out.
static void chicxulub()
{
    std::vector<unsigned char> bytes(8 + 2 * 36 * 18);
    const std::uint16_t size[2] = {36, 18}, cell = 12000 - 1000 + 32768; // as Art/relief.py writes them
    std::memcpy(bytes.data(), "RLF1", 4);
    std::memcpy(&bytes[4], size, 4);
    for (std::size_t i = 8; i < bytes.size(); i += 2)
        std::memcpy(&bytes[i], &cell, 2);
    const auto flat = std::make_shared<const Relief>(Relief::read(bytes.data(), bytes.size()).value());
    const Scenario s{14000, 2650, 12000, 90, 2750, 1000, 0};
    const Simulation impact(s);
    SeaSource source = SeaSource::fromLaws(impact);
    source.pressure = nullptr;
    SeaSettings settings;
    settings.hours = 1.0 / 6;
    settings.columns = 2880;
    const Sea sea(s, 0, 50, flat, source, settings);
    finish(sea);
    double crest = 0, where = 0;
    for (double km = 50; km < 600; km += 5)
        if (const double h = sea.heightAt(0, 50 + km / 111.2, 600); h > crest)
            crest = h, where = km;
    const SeaProgress p = sea.progress();
    std::printf("Chicxulub after 10 min: crest of %.0f m at %.0f km, Range et al. 1500 m at 220 km; %.2f%% of the "
                "energy, Range et al. 0.19%%\n",
                crest, where, 100 * p.energyJ / impact.summary().surfaceEnergyJ);
    truth("Chicxulub: wide enough to simulate", p.craterWave == CraterWave::Simulated);
    near("Chicxulub: crest", crest, 1500, 0.35);
    near("Chicxulub: where", where, 220, 0.1);
    // Water in the air counts as accounted for. This is against the water the crater throws out.
    truth("Chicxulub: water", std::abs(p.waterErrorM3) < 1e-3 * kPi * std::pow(source.cavityRadiusM, 2) * 1000);
}

// Craters just wide enough for the grid are simulated and narrower ones estimated. The two must be alike where they
// meet.
static void handover()
{
    Scenario s;
    s.diameterM = 13000;
    s.densityKgM3 = 2700;
    s.speedMps = 20000;
    s.angleDeg = 45;
    s.waterDepthM = -relief->at(5, -150).heightM;
    SeaSource source = SeaSource::fromLaws(Simulation(s));
    source.pressure = nullptr;
    SeaSettings settings;
    settings.hours = 5;
    settings.columns = 1280; // two cells across the crater's radius
    const Sea simulated(s, 5, -150, relief, source, settings);
    settings.cellsPerRadius = 1e9;
    const Sea estimated(s, 5, -150, relief, source, settings);
    finish(simulated), finish(estimated);
    truth("handover: kinds", simulated.progress().craterWave == CraterWave::Simulated &&
                                 estimated.progress().craterWave == CraterWave::Estimated);
    for (const double km : {1500.0, 3000.0})
    {
        double got = 0, want = 0, sooner = 0;
        for (int b = 0; b < 360; b += 10)
        {
            const double north =
                std::asin(std::sin(5 * kRad) * std::cos(km * 1000 / kEarthRadiusM) +
                          std::cos(5 * kRad) * std::sin(km * 1000 / kEarthRadiusM) * std::cos(b * kRad));
            const double east =
                std::atan2(std::sin(b * kRad) * std::sin(km * 1000 / kEarthRadiusM) * std::cos(5 * kRad),
                           std::cos(km * 1000 / kEarthRadiusM) - std::sin(5 * kRad) * std::sin(north));
            const SeaAt a = simulated.at(north / kRad, -150 + east / kRad),
                        e = estimated.at(north / kRad, -150 + east / kRad);
            if (a.seaDepthM < 3000)
                continue;
            got += std::log(e.peakM.best / a.peakM.best), sooner += a.arrivalSeconds / e.arrivalSeconds, ++want;
            truth("handover: range", e.peakM.low <= e.peakM.best && e.peakM.best <= e.peakM.high);
        }
        std::printf("handover: at %.0f km the estimate is %.2f of the simulated height and comes at %.2f of the time\n",
                    km, std::exp(got / want), want / sooner);
        truth("handover: alike", std::abs(got / want) < std::log(1.6));
    }
}

// Debris that covers half the globe, water thrown over the mountains, and films of it racing over the narrow cells at the
// poles of the grid. The steps used to shrink without end.
static void giants()
{
    for (const double km : {100.0, 250.0})
    {
        Scenario s;
        s.diameterM = km * 1000, s.densityKgM3 = 7800, s.speedMps = 17000, s.waterDepthM = 4000;
        const Simulation impact(s);
        truth("giants: the sea does not boil away", !seaBoilsAway(impact.summary().entryEnergyJ));
        const SeaSource source = SeaSource::fromLaws(impact);
        SeaSettings settings;
        settings.columns = SeaSettings::columnsFor(source), settings.hours = 3;
        const auto begin = std::chrono::steady_clock::now();
        const Sea sea(s, 30, -40, relief, source, settings);
        const auto spent = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count(); };
        while (!sea.progress().finished && spent() < 120)
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        const SeaProgress p = sea.progress();
        std::printf("%.0f km of iron: %.1f hours of sea in %.1f s\n", km, p.seconds / 3600, p.workSeconds);
        truth("giants: gets to the end", p.finished);
        truth("giants: keeps its water", std::abs(p.waterErrorM3) < 1e-3 * p.waterM3);
    }
    Scenario s;
    s.diameterM = 500e3, s.densityKgM3 = 2700, s.speedMps = 17000;
    truth("a stony asteroid of 500 km boils the sea away", seaBoilsAway(Simulation(s).summary().entryEnergyJ));
}

static void answers()
{
    Scenario s;
    s.diameterM = 1000;
    s.waterDepthM = -relief->at(38.3, 142.6).heightM;
    SeaSettings settings;
    settings.hours = 9;
    SeaSource source = SeaSource::fromLaws(Simulation(s));
    source.pressure = nullptr; // which leaves nothing for the grid to do
    const Sea sea(s, 38.3, 142.6, relief, source, settings);
    finish(sea);
    truth("small crater: estimated", sea.progress().craterWave == CraterWave::Estimated);
    const SeaAt madrid = sea.at(40.42, -3.7), hilo = sea.at(19.73, -155.06);
    truth("Madrid: inland", !madrid.place.ocean && madrid.coastKm > 270 && madrid.coastKm < 340 && madrid.floodM == 0);
    near("Hilo: arrival", hilo.arrivalSeconds, 7.93 * 3600, 0.05); // as the tsunami of 2011
    truth("Hilo: heights", hilo.peakM.best > 0.1 && hilo.shoreM.best > hilo.peakM.best && hilo.inlandKm > 0);
    truth("Lisbon: behind too much land", sea.at(38.7, -9.4).arrivalSeconds < 0);
    std::vector<float> heights, peaks, arrivals;
    sea.heights(600, 90, 45, heights);
    sea.peaks(90, 45, peaks, arrivals);
    truth("maps", heights.size() == 90 * 45 && peaks.size() == heights.size() && arrivals.size() == heights.size());
    bool same = true;
    for (int j = 0; j < 45; ++j)
        for (int i = 0; i < 90; ++i)
            same &=
                std::abs(heights[static_cast<std::size_t>(j * 90 + i)] - sea.heightAt(j * 4 - 88, i * 4 - 178, 600)) <
                0.01 + 0.01 * std::abs(heights[static_cast<std::size_t>(j * 90 + i)]);
    truth("a map and single places agree", same);

    // How high it gets on the shore, for the red marks along the coasts.
    sea.peaks(720, 360, peaks, arrivals);
    const std::vector<float> shores = sea.shores(720, 360, peaks);
    int coasts = 0, lower = 0, inland = 0;
    double japan = 0, atlantic = 0;
    for (int j = 0; j < 360; ++j)
        for (int i = 0; i < 720; ++i)
            if (const std::size_t p = static_cast<std::size_t>(j * 720 + i); shores[p] >= 0)
            {
                const double north = j * 0.5 - 89.75, east = i * 0.5 - 179.75;
                ++coasts, lower += shores[p] < 0.999F * peaks[p], inland += north > 45 && north < 50 && east > 60 && east < 110;
                if (north > 36 && north < 40 && east > 140 && east < 143)
                    japan = std::max(japan, static_cast<double>(shores[p]));
                if (north > 37 && north < 50 && east > -10 && east < 0)
                    atlantic = std::max(atlantic, static_cast<double>(shores[p]));
            }
    std::printf("shores: %d cells beside land, up to %.1f m in Japan and %.2f m between Lisbon and Brest\n", coasts, japan, atlantic);
    truth("shores: along the coasts only", coasts > 1000 && coasts < 720 * 360 / 10 && inland == 0);
    truth("shores: waves grow as they run ashore", lower == 0);
    truth("shores: high close by, and little behind too much land", japan > 5 && atlantic < 0.5);
    truth("Hilo: high enough on the shore as soon as it counts as high", (hilo.shoreM.best >= SeaAt::kHighM) == (hilo.highSeconds >= 0));

    // The crater's wave is narrower than a cell. It has to be an unbroken ring all the same, and the picture that is
    // drawn from its times and heights has to be the same sea.
    const Sea::Crest wave = sea.crest(720, 360);
    std::vector<float> with, without;
    sea.heights(3000, 720, 360, with);
    sea.heights(3000, 720, 360, without, false);
    double worst = 0, highest = 0;
    for (std::size_t p = 0; p < with.size(); ++p)
    {
        const double turns = wave.seconds[p] < 0 ? 0 : (3000 - wave.seconds[p]) / wave.periodSeconds;
        const double rise = turns > 0 && turns < 1 ? wave.metres[p] * std::sin(2 * kPi * turns) : 0;
        worst = std::max(worst, std::abs(with[p] - without[p] - rise));
        highest = std::max(highest, std::abs(rise));
    }
    truth("narrow wave: drawn as computed", highest > 1 && worst < 0.01 * highest);
    double least = 1e9, most = 0;
    for (int bearing = 80; bearing <= 130; bearing += 5) // the open Pacific
    {
        double top = 0;
        for (double degrees = 2; degrees < 12; degrees += 0.01)
            top = std::max(top, sea.heightAt(38.3 + degrees * std::cos(bearing * kPi / 180),
                                             142.6 + degrees * std::sin(bearing * kPi / 180) / std::cos(0.62), 3000));
        least = std::min(least, top), most = std::max(most, top);
    }
    std::printf("narrow wave: %.1f to %.1f m high around the ring\n", least, most);
    truth("narrow wave: an unbroken ring", least > 0.6 * most);

    // An impact in the middle of a continent, stopped at once and read all the while.
    s.waterDepthM = 0;
    Sea stopped(s, 48, 68, relief, SeaSource::fromLaws(Simulation(s)));
    stopped.cancel();
    truth("nothing yet", stopped.heightAt(0, 0, 100) == 0 && stopped.at(0, 0).arrivalSeconds < 0 &&
                             stopped.progress().craterWave == CraterWave::None);

    // Memoised Sea::Chart: shared across concurrent runs, identical results, and bounded by cache budget.
    {
        Scenario waterRock{2000, 3000, 20000, 45, 2500, 4000, 0};
        const Simulation rockSim(waterRock);
        const SeaSettings cfg{.hours = 0.5, .columns = 384, .snapshotSeconds = 180};
        Sea::clearChartCache();
        Sea a(waterRock, 35.0, 145.0, relief, SeaSource::fromLaws(rockSim), cfg);
        Sea b(waterRock, 35.0, 145.0, relief, SeaSource::fromLaws(rockSim), cfg);
        finish(a);
        finish(b);
        truth("concurrent memoised chart runs match",
              a.heightAt(35.0, 145.0, 1200) == b.heightAt(35.0, 145.0, 1200) &&
                  a.at(35.5, 139.8).peakM.best == b.at(35.5, 139.8).peakM.best);
        Sea::setChartCacheBytes(0);
        Sea c(waterRock, 35.0, 145.0, relief, SeaSource::fromLaws(rockSim), cfg);
        finish(c);
        truth("zero-budget chart cache still matches",
              c.heightAt(35.0, 145.0, 1200) == a.heightAt(35.0, 145.0, 1200));
        Sea::setChartCacheBytes(32 * 1024 * 1024);
    }
}

// Runs everything, or only the group named on the command line.
int main(int argc, char **argv)
{
    if (auto loaded = Relief::load("Content/Data/Relief.bin"))
        relief = std::make_shared<const Relief>(std::move(*loaded));
    if (!relief)
    {
        std::printf("FAIL Content/Data/Relief.bin is missing or broken\n");
        return 1;
    }
    const struct
    {
        const char *name;
        void (*run)();
    } groups[] = {{"places", places}, {"still", stillWater},    {"dam", dam},           {"budgets", budgets},
                  {"spin", spin},     {"pressure", pressure},   {"measured", measured}, {"tonga", tonga},
                  {"blast", blast},   {"chicxulub", chicxulub}, {"handover", handover}, {"answers", answers},
                  {"giants", giants}};
    for (const auto &g : groups)
        if (argc < 2 || std::string(argv[1]) == g.name)
        {
            const std::clock_t start = std::clock();
            g.run();
            std::printf("[%s: %.1f s of CPU time]\n", g.name, double(std::clock() - start) / CLOCKS_PER_SEC);
        }
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures || !checks ? 1 : 0;
}
