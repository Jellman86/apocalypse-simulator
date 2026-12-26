// Checks of the fluid simulation against exact solutions and conservation laws.
#include "ImpactCore/Fluid.h"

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
            near(rho / n, shocked, 0.05, (std::string(name) + " density").c_str());
            // Artificial viscosity overheats the particles nearest a sudden contact. In a longer block this fades to
            // 5% by eight particles away.
            near(u / n, speed * speed / 2, 0.20, (std::string(name) + " heating").c_str());
            const FluidTotals after = sim.totals();
            check(std::abs(after.sum() / before.sum() - 1) < 0.005, "energy is conserved through a shock");
            check(std::abs(after.momentumX) < 1e-4 * before.massKg * speed, "momentum is conserved through a shock");
        }
}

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
        while (sim.time() < until)
            sim.step();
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
    shocks();
    stillGround();
    impacts();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
