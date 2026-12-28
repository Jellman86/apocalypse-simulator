// Checks the thin layer of water or air that moves over the globe against what must come out, and the sudden stop of the Earth.
//   shell_tests [table]
#include "ImpactCore/Layers.h"
#include "ImpactCore/Report.h"
#include "ImpactCore/Shell.h"
#include "ImpactCore/SuddenStop.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <numbers>
#include <string>
#include <thread>
#include <vector>

using namespace impact;

static int failures = 0, checks = 0;
static bool table = false;

static void inside(const std::string &what, double value, double low, double high)
{
    ++checks;
    const bool ok = value >= low && value <= high;
    if (!ok)
        ++failures;
    if (table || !ok)
        std::printf("%s%-70s %.6g (%.6g to %.6g)\n", ok ? "" : "FAILED ", what.c_str(), value, low, high);
}

constexpr double kRad = std::numbers::pi / 180, kSpin = 7.292115e-5, kSpeed = kSpin * kEarthRadiusM;

// A layer that goes on turning over a smooth globe whose ground turns more slowly from one moment to the next. Nothing slows
// it down, and the bulge that it lies on is just what its speed holds up, so nothing may change.
static void turnsOn(Shell::Kind kind, double left)
{
    const bool air = kind == Shell::Kind::Air;
    Shell s(kind, 32);
    const double slip = (1 - left) * kSpeed, bulge = (1 - left * left) * 0.5 * kSpeed * kSpeed / Shell::kGround, deep = air ? 10333 : 4000;
    s.turn(left * kSpin);
    double area = 0;
    for (int c = 0; c < s.cells(); ++c)
    {
        const double la = s.latitude(c) * kRad;
        s.lay(c, bulge * std::pow(std::cos(la), 2), deep), s.push(c, slip * std::cos(la), 0);
        area += s.areaM2(c);
    }
    const double total = s.total(), moving = s.movingJ();
    while (s.seconds() < 86400)
        s.step(600, 4);
    double off = 0, thin = 0;
    for (int c = 0; c < s.cells(); ++c)
        off += s.areaM2(c) / area * std::hypot(s.eastMps(c) - slip * std::cos(s.latitude(c) * kRad), s.northMps(c)), thin += s.areaM2(c) / area * std::abs(s.amount(c) / deep - 1);
    const std::string name = std::string(air ? "Air" : "Water") + (left > 0 ? ", ground at half speed" : ", ground at a stop");
    inside(name + ": area of the globe", area / (4 * std::numbers::pi * kEarthRadiusM * kEarthRadiusM), 0.999999, 1.000001);
    inside(name + ": nothing gets lost in a day", s.total() / total - 1, -1e-6, 1e-6);
    inside(name + ": goes on moving", s.movingJ() / moving, 0.985, 1.001);
    inside(name + ": as before, m/s off on average", off, 0, 6);
    inside(name + ": as deep as before, share off on average", thin, 0, 0.03);
}

int main(int count, char **words)
{
    table = count > 1 && std::string(words[count - 1]) == "table";
    const auto relief = Relief::load("Content/Data/Relief.bin");
    const auto people = People::load("Content/Data/People.bin");
    if (!relief || !people)
        return std::puts("Run this from the top folder of the repository"), 1;
    for (const Shell::Kind kind : {Shell::Kind::Water, Shell::Kind::Air})
        for (const double left : {0.0, 0.5})
            turnsOn(kind, left);

    // Still water and still air stay still over the real sea floor and mountains.
    for (const bool air : {false, true})
    {
        Shell s(air ? Shell::Kind::Air : Shell::Kind::Water, 32);
        for (int c = 0; c < s.cells(); ++c)
        {
            const Place p = relief->at(s.latitude(c), s.longitude(c));
            const double g = air ? std::max(p.heightM, 0.0) : p.ocean ? std::min(p.heightM, -1.0) : std::max(p.heightM, 0.0);
            s.lay(c, g, air ? 10333 * std::exp(-g / Shell::kAirM) : std::max(-g, 0.0));
        }
        while (s.seconds() < 21600)
            s.step(600, 4);
        double fastest = 0;
        for (int c = 0; c < s.cells(); ++c)
            fastest = std::max(fastest, s.speedMps(c));
        inside(std::string(air ? "Air" : "Water") + " at rest over the real Earth stays at rest, m/s", fastest, 0, 0.01);
    }

    // A small hump in water of one depth, and what comes of it on the other side of the globe. Exact: the hump as a sum of
    // Legendre polynomials, each of which swings at sqrt(l (l + 1) g h) / R.
    {
        Shell s(Shell::Kind::Water, 96); // as fine as in the app
        const double deep = 4000, perSecond = std::sqrt(Shell::kGround * deep) / kEarthRadiusM, wide = 0.2;
        const auto hump = [&](double away) { return 10 * std::exp(-std::pow(away / wide, 2)); };
        const auto away = [&](int c) { return std::acos(std::clamp(std::cos(s.latitude(c) * kRad) * std::cos((s.longitude(c) - 20) * kRad), -1.0, 1.0)); };
        for (int c = 0; c < s.cells(); ++c)
            s.lay(c, 0, deep + hump(away(c)));
        constexpr int kMost = 40;
        const auto legendre = [](double x) {
            std::vector<double> p = {1, x};
            for (int l = 1; l < kMost; ++l)
                p.push_back(((2 * l + 1) * x * p[static_cast<std::size_t>(l)] - l * p[static_cast<std::size_t>(l) - 1]) / (l + 1));
            return p;
        };
        std::vector<double> part(kMost + 1);
        constexpr int kPieces = 20000;
        for (int i = 0; i < kPieces; ++i)
        {
            const double a = std::numbers::pi * (i + 0.5) / kPieces;
            const auto p = legendre(std::cos(a));
            for (int l = 0; l <= kMost; ++l)
                part[static_cast<std::size_t>(l)] += (l + 0.5) * hump(a) * p[static_cast<std::size_t>(l)] * std::sin(a) * std::numbers::pi / kPieces;
        }
        const int far = s.cellAt(0, -160);
        const auto there = legendre(std::cos(away(far)));
        double off = 0, all = 0, highest = 0;
        while (s.seconds() * perSecond < 4)
        {
            s.step(600, 4);
            double exact = 0;
            for (int l = 0; l <= kMost; ++l)
                exact += part[static_cast<std::size_t>(l)] * there[static_cast<std::size_t>(l)] * std::cos(std::sqrt(l * (l + 1.0)) * perSecond * s.seconds());
            off += std::pow(s.amount(far) - deep - exact, 2), all += exact * exact, highest = std::max(highest, exact);
        }
        inside("A wave on the other side of the globe, m high there", highest, 2, 10);
        inside("Against the exact one, share of it that is wrong", std::sqrt(off / all), 0, 0.12);
    }

    // Friction alone: 1/u grows evenly.
    {
        Shell s(Shell::Kind::Air, 24);
        const double share = 0.002;
        for (int c = 0; c < s.cells(); ++c)
        {
            const double la = s.latitude(c) * kRad;
            s.lay(c, 0.5 * kSpeed * kSpeed / Shell::kGround * std::pow(std::cos(la), 2), 10333);
            s.push(c, kSpeed * std::cos(la), 0), s.roughen(c, share);
        }
        while (s.seconds() < 600)
            s.step(60, 4);
        const int c = s.cellAt(2, 40);
        const double from = kSpeed * std::cos(s.latitude(c) * kRad);
        inside("Air slowed by the ground after ten minutes, share of 1 / (1/u + t c / H)", s.speedMps(c) * (1 / from + s.seconds() * share / Shell::kAirM), 0.985, 1.015);
        inside("What friction took is what the air lost", s.rubbedJ() / 1e23, 0.2, 2);
    }

    // The Earth stops at once.
    const auto shared = std::make_shared<const Relief>(*relief);
    const auto still = StillEarth::make(*relief);
    const auto run = [&](int along, double turning) {
        auto s = std::make_unique<SuddenStop>(shared, still, turning, StopSettings{48, along, 4});
        while (!s->progress().finished)
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        return s;
    };
    const auto coarse = run(24, 0), fine = run(48, 0);
    // Energy of a sea that turns with the ground, from its mass and where it lies: 1.07e26 J.
    inside("Energy of the running sea, 1e26 J", fine->whole(0).seaMovingJ / 1e26, 1.02, 1.12);
    // All air at once: 2/3 of half the square of 465 m/s over 1005 J/kg/K.
    inside("Air warmer in the end by, C", fine->whole(48 * 3600.0).airWarmerC, 66, 72);
    inside("Sea warmer in the end by, C", fine->whole(48 * 3600.0).seaWarmerC, 18, 26);
    inside("Land that was under water after 12 hours, share", fine->whole(12 * 3600.0).landWet, 0.88, 0.98);
    inside("The same with cells twice as wide", coarse->whole(12 * 3600.0).landWet / fine->whole(12 * 3600.0).landWet, 0.9, 1.1);
    const auto first = fine->at(0.0, 36.8, 60);
    inside("Wind in the first minute on the equator in Africa, m/s", first.windEastMps, 440, 470);
    inside("London: water there within the hour", fine->story(51.5, -0.1).comesS / 3600, 0, 1);
    inside("Lhasa: no water", fine->story(29.65, 91.1).deepestM, 0, 0);
    // At first the air turns once a day against the ground, 15.04 degrees an hour, and friction slows it down.
    inside("The air has run ahead by, degrees in the first five minutes", fine->whole(300).airAheadRad / kRad, 1.23, 1.26);
    inside("In the first day", fine->whole(86400).airAheadRad / kRad, 60, 350);
    const auto dusty = fine->dust(51.5, -0.1, 60, fine->story(51.5, -0.1).comesS);
    inside("One sees in the dust of London after a minute, m", dusty.seesM(), 100, 400);
    inside("Which reaches up to, m", dusty.highM, 200, 500);
    inside("No dust over the open sea", fine->dust(40, -40, 600, -1).depth(), 0, 0);
    // In the end the sea seeks the level that StillEarth works out without following the way there.
    double off = 0, all = 0;
    for (int la = -88; la < 90; la += 4)
        for (int lo = -178; lo < 180; lo += 4)
        {
            const double share = std::cos(la * kRad);
            const auto spot = still->at(la, lo, 0);
            off += share * std::abs(fine->at(la, lo, 48 * 3600.0).waterM - (spot.water ? std::max(0.0, -spot.aboveSeaM) : 0)), all += share;
        }
    inside("Depth after two days against that of the resting sea, m off on average", off / all, 0, 450);
    const auto toll = SuddenStop::toll(*fine->extremes(), *relief, *people, 0);
    inside("People on ground that loses more than 30 m/s, share", toll.thrown / people->total(), 0.99999, 1);
    inside("People where the water came, share", toll.flooded / people->total(), 0.9, 1);
    inside("And where it did not, but the wind did", toll.blown / people->total(), 0.002, 0.1);
    inside("Saved numbers", static_cast<double>(toJson(*fine, &toll, 0, 51.5, 0.1).size()), 600, 1600);
    const std::string hours = hoursCsv(*fine, 51.5, 0.1);
    inside("And hours", static_cast<double>(std::count(hours.begin(), hours.end(), '\n')), 155, 160);
    inside("Height at London on the map after two hours, m under water", read(Layer::Height, *fine, 51.5, -0.1, 7200)->value, -4000, -1000);
    inside("The strongest wind there, m/s", read(Layer::Wind, *fine, 51.5, -0.1, 7200)->value, 200, 320);
    {
        SuddenStop brief(shared, still, 0, StopSettings{48, 24, 4});
        while (brief.progress().seconds < 3600)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        brief.finish();
        while (!brief.progress().finished)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        const SuddenStop::Progress p = brief.progress();
        inside("Told to finish early, it has worked out hours", p.seconds / 3600, 1, 47);
        inside("And knows that this is the end", p.cut && p.until == p.seconds && brief.whole(p.until).landWet > 0, 1, 1);
    }
    const auto gentle = run(24, 0.99);
    inside("A stop by a hundredth floods much less land", gentle->whole(6 * 3600.0).landWet, 0, 0.1);
    inside("And blows at no more than a storm, m/s", gentle->extremes()->strongestMps(0, 36.8), 2, 8);

    std::printf("%d checks, %d failed\n", checks, failures);
    return failures > 0;
}
