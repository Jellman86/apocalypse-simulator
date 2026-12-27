// The shock solver against exact and published answers, and the airburst simulation against its own symmetry. How it does
// against real airbursts is in EvidenceTests.cpp.
#include "ImpactCore/Blast.h"
#include "ImpactCore/Shock.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace impact;

static int failures = 0;
static int checks = 0;
static constexpr double kPi = 3.14159265358979323846, kNormalPa = 101325;

static void truth(const std::string &what, bool ok)
{
    ++checks;
    if (!ok)
        ++failures, std::printf("FAIL %s\n", what.c_str());
}

static void near(const std::string &what, double got, double want, double relative)
{
    ++checks;
    if (!(std::abs(got - want) <= std::abs(want) * relative))
        ++failures, std::printf("FAIL %s: got %.6g, want %.6g (+/- %.1f%%)\n", what.c_str(), got, want, relative * 100);
}

// Under gravity, air at rest has to stay at rest however long it is worked on.
static void stillAir()
{
    Shock air(3, 2, 4, 400, StillAir::standard());
    for (const double x : {5e3, 15e3})
        for (const double z : {2e3, 12e3, 20e3})
            air.add(x, z, 400, 0); // wakes the tiles, and does nothing to the air
    for (int i = 0; i < 100; ++i)
        air.step(5);
    double most = 0;
    for (int k = 0; k < air.layers(); ++k)
        for (int j = 0; j < air.rows(); ++j)
            for (int i = 0; i < air.columns(); ++i)
            {
                const Shock::Cell c = air.cell(i, j, k);
                most = std::max({most, std::abs(static_cast<double>(c.overpressurePa)), std::abs(static_cast<double>(c.z))});
            }
    truth("still air: worked on at all", !air.still(10, 0, 5));
    truth("still air: stays still", most < 0.05); // pascals or metres per second, from rounding
    near("still air: density at 11 km", StillAir::standard().density(11000), 0.3639, 0.002); // US Standard Atmosphere, 1976
    near("still air: pressure at 25 km", StillAir::standard().pressure(25000), 2511, 0.005); // the same
}

// A bubble of hot air under gravity goes up, and the total of everything outside heat and motion does not change.
static void hotAirRises()
{
    Shock air(4, 2, 6, 250, StillAir::standard());
    const double x = 8000, z = 6000;
    air.add(x, z, 800, 2e14);
    const double before = air.energyJ();
    for (int i = 0; i < 12; ++i)
        air.step(1);
    near("bubble: energy is kept until the wave leaves", air.energyJ() / before, 1, 0.01);
    while (air.seconds() < 60)
        air.step(1);
    double up = 0, mass = 0;
    for (int k = 0; k < air.layers(); ++k)
    {
        const Shock::Cell c = air.cell(static_cast<int>(x / 250), 0, k);
        const double lighter = std::max(0.0, StillAir::standard().density((k + 0.5) * 250) - c.densityKgM3);
        up += lighter * c.z, mass += lighter;
    }
    truth("bubble: rises", mass > 0 && up / mass > 5);
}

// Brode's fits to his own solution for a spherical explosion in even air: J. Appl. Phys. 26, 766 (1955). Distance in units
// of (energy / pressure)^(1/3), answer in units of the normal pressure.
static double brode(double distance)
{
    const double r3 = std::pow(distance, -3), close = 0.1567 * r3 + 1;
    return close > 10 ? close : 0.137 * r3 + 0.119 * distance / std::pow(distance, 3) + 0.269 / distance - 0.019;
}

static void explosion()
{
    // On the ground, so half of the ball is missing and the other half holds all of the energy: twice as much in a ball.
    constexpr double energy = 4.184e15;
    constexpr int fine = 16; // cells per (energy / pressure)^(1/3)
    const double length = std::cbrt(energy / kNormalPa), cell = length / fine;
    constexpr int half = 3;
    Shock air(2 * half, half, half, cell, StillAir::even(kNormalPa, 1.225));
    constexpr int middle = half * Shock::kTile;
    air.add(middle * cell, 0, 1.5 * cell, energy);
    near("explosion: all of the energy is in the air", air.energyJ(), energy, 1e-4);
    const double start = air.energyJ();
    constexpr double at[] = {0.8, 1.2, 1.7, 2.4};
    PressureGauge along[4], across[4], up[4];
    while (air.seconds() < 3.3 * length / 340)
    {
        const double dt = air.step(9);
        if (air.seconds() > 0.25 * length / 340)
            air.thicken(2000);
        for (int n = 0; n < 4; ++n)
        {
            const int away = static_cast<int>(at[n] * fine);
            along[n].record(air.seconds(), dt, air.cell(middle + away, 0, 0).overpressurePa);
            across[n].record(air.seconds(), dt, air.cell(middle, away, 0).overpressurePa);
            up[n].record(air.seconds(), dt, air.cell(middle, 0, away).overpressurePa);
        }
        if (air.seconds() < 2 * length / 340)
            near("explosion: energy is kept", air.energyJ() / start, 1, 0.02);
    }
    for (int n = 0; n < 4; ++n)
    {
        const double distance = (static_cast<int>(at[n] * fine) + 0.5) / fine / std::cbrt(2.0);
        const std::string where = " at " + std::to_string(distance);
        near("explosion: peak" + where, along[n].peakPa() / kNormalPa, brode(distance), 0.12);
        near("explosion: the same to the side" + where, across[n].peakPa(), along[n].peakPa(), 0.01);
        near("explosion: the same upwards" + where, up[n].peakPa(), along[n].peakPa(), 0.01);
    }
}

// The gauge on its own, on a wave whose true peak is known but that a coarse grid has smeared.
static void gauge()
{
    for (const double peak : {2e3, 2e4})
    {
        const double steep = 1.36 * std::pow(peak / kNormalPa, 0.515), lasts = 8, arrives = 20, smear = 1;
        const auto wave = [&](double t) {
            const double s = (t - arrives) / lasts;
            return s < 0 ? 0 : peak * (1 - s) * std::exp(-steep * s);
        };
        PressureGauge smooth;
        for (double t = 0; t < 40; t += 0.05)
        {
            double sum = 0;
            for (int i = 0; i < 40; ++i)
                sum += wave(t + 0.05 + smear * ((i + 0.5) / 40 - 0.5)) / 40;
            smooth.record(t + 0.05, 0.05, static_cast<float>(sum));
        }
        near("gauge: peak of a smeared wave", smooth.peakPa(), peak, 0.05);
        near("gauge: arrival of a smeared wave", smooth.arrivalSeconds(), arrives, 0.02);
        truth("gauge: the smeared peak was lower", smooth.simulatedPa() < 0.97 * peak);
        truth("gauge: quiet again", smooth.quiet());
    }
}

static std::shared_ptr<const BlastMap> burst(const Scenario &scenario, double detail)
{
    BlastRun run(scenario, {detail, 0});
    run.wait();
    truth("airburst: finishes", run.progress().finished);
    return run.map();
}

static void airburst()
{
    // Straight down there is no direction for the damage to prefer.
    const Scenario down{50, 3000, 20000, 90, 2500, 0, 0};
    truth("airburst: is one", BlastRun::suits(Simulation(down)));
    const auto round = burst(down, 0.45);
    for (const double km : {5., 15., 40.})
        for (const double way : {0.0, 0.25 * kPi, 0.5 * kPi, 0.75 * kPi})
            near("straight down: round", round->at(km * 1000, way).overpressurePa, round->at(km * 1000, kPi).overpressurePa, 0.05);
    truth("straight down: centred", std::abs(round->shortM()) < round->cellM());

    // At an angle, the same asteroid flattens more to the sides, and its middle is short of the aim.
    const Scenario slanted{50, 3000, 20000, 35, 2500, 0, 0};
    Simulation with(slanted);
    const Simulation without(slanted);
    const auto map = burst(slanted, 0.45);
    with.use(map);
    truth("slanted: further to the side", map->reach(5000, 0.5 * kPi) > 1.15 * map->reach(5000, 0) && map->reach(5000, 0.5 * kPi) > 1.15 * map->reach(5000, kPi));
    truth("slanted: short of the aim", map->shortM() > 0.5 * without.summary().blastShortM && map->shortM() < 1.5 * without.summary().blastShortM);
    near("slanted: within a factor of the formula", with.radiusOfOverpressure(5000), without.radiusOfOverpressure(5000), 0.6);
    truth("slanted: weaker further out", map->overpressure(20e3) > map->overpressure(50e3) && map->overpressure(50e3) > map->overpressure(500e3));
    truth("slanted: later further out", map->arrival(50e3) > map->arrival(20e3));
    near("slanted: a circle of the same ground", map->overpressure(map->reach(5000)), 5000, 0.02);

    truth("craters are left to the formulas", !BlastRun::suits(Simulation({500, 3000, 20000, 45, 2500, 0, 0})));
}

int main()
{
    stillAir();
    hotAirRises();
    explosion();
    gauge();
    airburst();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
