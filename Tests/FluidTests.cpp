// Checks of the fluid simulation against exact solutions and conservation laws.
#include "ImpactCore/Fluid.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace impact;

static int checks = 0, failures = 0;

static void check(bool ok, const std::string &what)
{
    ++checks;
    if (!ok)
        ++failures;
    if (!ok || what[0] == '*')
        std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
}

static void near(double got, double want, double tolerance, const char *what)
{
    char text[200];
    std::snprintf(text, sizeof text, "* %s: %.4g, expected %.4g (within %.3g%%)", what, got, want, 100 * tolerance);
    check(std::abs(got - want) <= tolerance * std::abs(want), text);
}

// Two blocks of the same rock meet head on. The state behind the shock follows from conservation alone.
static void shocks()
{
    for (const double speed : {2000.0, 6000.0, 12000.0}) // of the rock behind the shock
        for (const Rock kind : {Rock::Crust, Rock::Mantle})
        {
            const double density = kind == Rock::Crust ? 2700 : 3300;
            const Tillotson rock = rockModel(kind, density);
            // Rankine-Hugoniot: energy = u^2 / 2 and P = rho0 u^2 / (1 - rho0 / rho).
            double low = density * 1.0001, high = density * 6;
            for (int i = 0; i < 80; ++i)
            {
                const double mid = (low + high) / 2;
                const double jump = density * speed * speed / (1 - density / mid);
                (rock.pressure(mid, speed * speed / 2) < jump ? low : high) = mid;
            }
            const double shocked = (low + high) / 2;

            std::vector<FluidParticle> blocks;
            const double d = 100;
            for (int i = -24; i < 24; ++i)
                for (int j = -14; j < 14; ++j)
                    for (int k = -14; k < 14; ++k)
                    {
                        FluidParticle p;
                        p.x = static_cast<float>((i + 0.5) * d), p.y = static_cast<float>((j + 0.5) * d), p.z = static_cast<float>((k + 0.5) * d);
                        p.vx = static_cast<float>(i < 0 ? speed : -speed);
                        p.density = static_cast<float>(density);
                        p.mass = static_cast<float>(density * d * d * d);
                        p.rock = kind;
                        blocks.push_back(p);
                    }
            Fluid sim(blocks, d, density, 0);
            const FluidTotals before = sim.totals();
            const double shockSpeed = density * speed / (shocked - density);
            // Measure before the shock runs out of the far end of the block (24 d long and moving at `speed`) and
            // before the release from its sides (14 d away, at the sound speed) reaches the middle.
            const double travel = 5.5 * d;
            const double release = rock.soundSpeed(shocked, speed * speed / 2);
            check(travel < 24 * d * shockSpeed / (shockSpeed + speed) && travel / shockSpeed * release < 12 * d, "the middle of the block is still undisturbed");
            while (sim.time() * shockSpeed < travel)
                sim.step();
            double p = 0, rho = 0, u = 0, n = 0;
            for (const FluidParticle &q : sim.particles())
                if (std::abs(q.y) < 1.6 * d && std::abs(q.z) < 1.6 * d && std::abs(q.x) > 2 * d && std::abs(q.x) < 4 * d)
                    p += q.pressure, rho += q.density, u += q.energy, ++n;
            char name[80];
            std::snprintf(name, sizeof name, "%s at %.0f km/s, shock", kind == Rock::Crust ? "granite" : "olivine", speed / 1000);
            near(p / n, rock.pressure(shocked, speed * speed / 2), 0.05, (std::string(name) + " pressure").c_str());
            near(rho / n, shocked, 0.06, (std::string(name) + " density").c_str());
            // Artificial viscosity overheats the particles nearest a sudden contact. In a longer block this fades to
            // 5% by eight particles away.
            near(u / n, speed * speed / 2, 0.20, (std::string(name) + " heating").c_str());
            const FluidTotals after = sim.totals();
            check(std::abs(after.sum() / before.sum() - 1) < 0.005, "energy is conserved through a shock");
            check(std::abs(after.momentumX) < 1e-4 * before.massKg * speed, "momentum is conserved through a shock");
        }
}

static double diameterOver(const Scenario &c) { return c.diameterM / c.speedMps; }

static void stillGround()
{
    for (const double diameter : {500000.0, 50000.0})
    {
        Scenario c{diameter, 2700, 20000, 45, 2750, 0, 0};
        FluidSettings f;
        f.cellsAcross = 5, f.halfWidth = 4, f.depth = 4, f.asteroid = false;
        Fluid sim(c, f);
        const double wait = 2 * std::sqrt(diameter / kGravity);
        while (sim.time() < wait)
            sim.step();
        double sum = 0, n = 0;
        for (const FluidParticle &p : sim.particles())
            if (!p.fixed)
                sum += double(p.vx) * p.vx + double(p.vy) * p.vy + double(p.vz) * p.vz, ++n;
        char text[120];
        const double limit = 0.02 * std::sqrt(kGravity * diameter);
        std::snprintf(text, sizeof text, "* undisturbed ground, %.0f km scale: moves at %.1f m/s, limit %.1f", diameter / 1000, std::sqrt(sum / n), limit);
        check(std::sqrt(sum / n) < limit, text);
    }
}

// If nothing were in the way, the middle of the asteroid would pass through the chosen point at the chosen speed and
// angle, whatever its size, unless that would make it touch down more than two diameters short. Follows its orbit from
// where the simulation puts it.
static void aim()
{
    for (const double diameter : {500000.0, 30000.0})
        for (const double angle : {5.0, 15.0, 45.0, 90.0})
        {
            Scenario c{diameter, 2700, 20000, angle, 2750, 0, 0};
            FluidSettings f;
            f.cellsAcross = 5, f.halfWidth = 2, f.depth = 1;
            const Fluid sim(c, f);
            double x = 0, up = 0, vx = 0, vz = 0, n = 0, lowest = 1e30;
            for (const FluidParticle &p : sim.particles())
                if (p.rock == Rock::Asteroid)
                {
                    const double r = std::hypot(std::hypot(p.x, p.y), p.z + kEarthRadiusM);
                    x += p.x, up += p.z + kEarthRadiusM, vx += p.vx, vz += p.vz, ++n, lowest = std::min(lowest, r - kEarthRadiusM);
                }
            x /= n, up /= n, vx /= n, vz /= n;
            const double contact = kEarthRadiusM * std::atan2(x, up) / diameter;
            const double dt = 0.0005 * diameter / c.speedMps;
            while (std::hypot(x, up) > kEarthRadiusM && x * vx + up * vz < 0)
            {
                const double r = std::hypot(x, up), g = kGravity * std::pow(kEarthRadiusM / r, 2) / r;
                vx -= g * x * dt, vz -= g * up * dt;
                x += vx * dt, up += vz * dt;
            }
            const double off = kEarthRadiusM * std::atan2(x, up), speed = std::hypot(vx, vz);
            const double lean = std::asin(std::clamp(-(x * vx + up * vz) / std::hypot(x, up) / speed, -1.0, 1.0)) * 57.29578;
            char text[200];
            std::snprintf(text, sizeof text, "* %.0f km at %.0f degrees: touches down %.2f diameters away, heading for %.2f, at %.1f degrees and %.2f km/s", diameter / 1000, angle, contact, off / diameter, lean, speed / 1000);
            check(std::hypot(x, up) < kEarthRadiusM + 1 && (std::abs(off) < 0.05 * diameter || (off > 0 && std::abs(contact + 2) < 0.01)) && contact > -2.01 && std::abs(lean - angle) < 0.5 && std::abs(speed / c.speedMps - 1) < 0.002, text);
            check(lowest > 0 && lowest < 2 * sim.spacing(), "it starts just above the ground");
        }
}

// The way in from space must be one orbit: the same energy and spin all along, and in step with the clock.
static void comingIn()
{
    for (const double speed : {5000.0, 17000.0, 72000.0})
        for (const double angle : {5.0, 45.0, 90.0})
        {
            const double lean = angle / 57.29578;
            const Approach end{-3, 0, 1e5, speed * std::cos(lean), -speed * std::sin(lean)};
            const std::vector<Approach> path = pathBefore(end, 1.2e7);
            double off = 0, clock = 0;
            const auto energy = [](const Approach &a) { return 0.5 * (a.vx * a.vx + a.vz * a.vz) - kGravity * kEarthRadiusM * kEarthRadiusM / std::hypot(a.x, a.z + kEarthRadiusM); };
            const auto spin = [](const Approach &a) { return a.x * a.vz - (a.z + kEarthRadiusM) * a.vx; };
            for (size_t i = 0; i < path.size(); ++i)
            {
                off = std::max(off, std::abs(energy(path[i]) - energy(end)) / (0.5 * speed * speed) + std::abs(spin(path[i]) - spin(end)) / (kEarthRadiusM * speed));
                if (i)
                    clock = std::max(clock, std::abs(std::hypot(path[i].x - path[i - 1].x, path[i].z - path[i - 1].z) / (path[i].seconds - path[i - 1].seconds) - std::hypot(path[i].vx, path[i].vz)) / speed);
            }
            const double top = std::hypot(path[0].x, path[0].z + kEarthRadiusM) - kEarthRadiusM;
            char text[200];
            std::snprintf(text, sizeof text, "* %.0f km/s at %.0f degrees comes from %.0f km up, %.0f s before, in %zu steps; orbit off by %.1e, clock by %.1e", speed / 1000, angle, top / 1000, end.seconds - path[0].seconds, path.size(), off, clock);
            check(off < 2e-3 && clock < 0.02 && path.back().seconds == -3 && (speed < 11000 ? top < 1.2e7 : std::abs(top - 1.2e7) < 1e5), text);
        }
}

// Fast and shallow, the hardest case for the solver.
static void extremes()
{
    for (const Scenario &c : {Scenario{500000, 2700, 72000, 10, 2750, 0, 0}, Scenario{500000, 7860, 72000, 45, 1000, 0, 0}, Scenario{30000, 1000, 20000, 5, 4000, 0, 0}})
    {
        FluidSettings f;
        f.cellsAcross = 5, f.halfWidth = 4, f.depth = 3;
        Fluid sim(c, f);
        const double mass = Simulation(c).summary().massKg, energy = 0.5 * mass * c.speedMps * c.speedMps;
        const FluidTotals before = sim.totals();
        double coldest = 0;
        const auto look = [&] {
            for (const FluidParticle &p : sim.particles())
                coldest = std::min(coldest, double(p.energy));
        };
        double cavity = 0;
        const double until = std::max(12 * diameterOver(c), 0.4 * Simulation(c).summary().excavationSeconds);
        for (int i = 0; sim.time() < until; ++i)
        {
            sim.step();
            if (i % 5 == 0)
                look(), cavity = std::max(cavity, sim.cavityDiameter());
        }
        double left = 0;
        for (const FluidParticle &p : sim.particles())
            if (p.rock == Rock::Asteroid)
                left += 0.5 * p.mass * (double(p.vx) * p.vx + double(p.vy) * p.vy + double(p.vz) * p.vz);
        char text[200];
        std::snprintf(text, sizeof text, "* %.0f km of %.0f kg/m3 at %.0f km/s and %.0f degrees: digs %.1f diameters wide, keeps %.0f%% of its energy, coldest %.2g J/kg, energy drift %.2f%%",
                      c.diameterM / 1000, c.densityKgM3, c.speedMps / 1000, c.angleDeg, cavity / c.diameterM, 100 * left / energy, coldest, 100 * (sim.totals().sum() - before.sum()) / energy);
        check(cavity > c.diameterM, text);
        check(coldest > -1e4, "no rock holds less than no heat");
        check(std::abs(sim.totals().sum() - before.sum()) < 0.02 * energy, "energy is conserved");
    }
}

static void impacts()
{
    for (const double angle : {90.0, 30.0})
    {
        Scenario c{300000, 2700, 20000, angle, 2750, 0, 0};
        FluidSettings f;
        f.cellsAcross = 5, f.halfWidth = 6, f.depth = 4;
        Fluid sim(c, f), same(c, [&] { FluidSettings one = f; one.threads = 1; return one; }());
        const Summary law = Simulation(c).summary();
        const FluidTotals before = sim.totals();
        const double energy = 0.5 * law.massKg * c.speedMps * c.speedMps;
        double widest = 0;
        for (int i = 0; i < 20; ++i)
            sim.step(), same.step();
        const std::vector<FluidParticle> a = sim.particles(), b = same.particles();
        bool equal = a.size() == b.size();
        for (size_t i = 0; equal && i < a.size(); ++i)
            equal = a[i].id == b[i].id && a[i].x == b[i].x && a[i].vz == b[i].vz && a[i].energy == b[i].energy;
        check(equal, "* the result does not depend on the number of threads");

        while (sim.time() < 1.2 * law.excavationSeconds)
            sim.step(), widest = std::max(widest, sim.cavityDiameter());
        // The scaling law for rock includes its friction. This rock has none, so compare with the law's
        // coefficient for liquid water: 1.365 instead of 1.161 (Collins et al. 2005, Eqs. 21 and 22).
        const Range rock = law.transientDiameterM;
        const double fluid = 1.365 / 1.161 / 1000;
        char text[200];
        std::snprintf(text, sizeof text, "* %.0f degree impact: cavity %.0f km, scaling law for a fluid %.0f (%.0f to %.0f)", angle, widest / 1000, rock.best * fluid, rock.low * fluid,
                      rock.high * fluid);
        check(widest > 1000 * rock.low * fluid && widest < 1000 * rock.high * fluid, text);
        const FluidTotals after = sim.totals();
        std::snprintf(text, sizeof text, "* %.0f degree impact: energy drift %.2f%% of the impact energy", angle, 100 * (after.sum() - before.sum()) / energy);
        check(std::abs(after.sum() - before.sum()) < 0.02 * energy, text);

        // Orbits worked out now should match where and when debris later comes down.
        // Wait until nothing more is being thrown out.
        const double later = 2.5 * law.excavationSeconds, until = later + 400;
        while (sim.time() < later)
            sim.step();
        double count = 0, mass = 0, distance = 0, heat = 0;
        for (const Landing &l : sim.landings(true))
            if (l.seconds < until)
                ++count, mass += l.massKg, distance += l.massKg * l.distanceM, heat += l.energyJ;
        double missing = 0;
        while (sim.time() < until)
        {
            sim.step();
            // Everything above the ground beyond the patch must be on the list, down to the last metre.
            double flying = 0, listed = 0;
            for (const FluidParticle &p : sim.particles())
            {
                const double up = p.z + kEarthRadiusM, r = std::hypot(std::hypot(p.x, p.y), up);
                const double v2 = double(p.vx) * p.vx + double(p.vy) * p.vy + double(p.vz) * p.vz;
                const double rise = (p.x * p.vx + p.y * p.vy + up * p.vz) / r;
                const double gm = kGravity * kEarthRadiusM * kEarthRadiusM, momentum2 = r * r * (v2 - rise * rise);
                const bool returns = v2 / 2 < gm / r && momentum2 / gm < kEarthRadiusM * (1 + std::sqrt(std::max(0.0, 1 + (v2 - 2 * gm / r) * momentum2 / (gm * gm))));
                if (r > kEarthRadiusM && kEarthRadiusM * std::acos(up / r) > sim.patchRadius() && returns)
                    flying += p.mass;
            }
            for (const Landing &l : sim.landings(true))
                listed += l.seconds > sim.time() ? l.massKg : 0;
            missing = std::max(missing, flying > 0 ? 1 - listed / flying : 0);
        }
        std::snprintf(text, sizeof text, "* debris beyond the patch stays on the list until it lands: at most %.2f%% missing", 100 * missing);
        check(missing < 1e-6, text);
        double mass2 = 0, distance2 = 0, heat2 = 0;
        for (const Landing &l : sim.landings(false))
            mass2 += l.massKg, distance2 += l.massKg * l.distanceM, heat2 += l.energyJ;
        std::printf("      %.0f lumps came down\n", count);
        if (count == 0)
        {
            check(mass2 == 0, "nothing lands when nothing was predicted to");
            continue;
        }
        // Each lump is a few percent of the total, so these can only agree to within a few lumps.
        near(mass2, mass, 0.12, "debris landed by the predicted time");
        near(distance2 / mass2, distance / mass, 0.05, "mean landing distance");
        near(heat2, heat, 0.12, "energy brought down");
        for (const FluidParticle &p : sim.particles())
            if (!std::isfinite(p.x + p.vz + p.energy + p.density + p.temperatureK))
            {
                check(false, "a particle is not a number");
                break;
            }
    }
}

int main()
{
    comingIn();
    shocks();
    stillGround();
    aim();
    extremes();
    impacts();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
