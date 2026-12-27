// Checks of the fluid simulation against exact solutions, conservation laws and experiments with sand.
//   fluid_tests            checks everything
//   fluid_tests impacts    checks one group: shocks, ground, impacts, ripples or heaps
#include "ImpactCore/Fluid.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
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
        // Close to 5 degrees a light comet only scrapes the ground. The scaling law, which was fitted to steeper impacts,
        // gives 1.6 diameters.
        check(cavity > (c.angleDeg < 10 ? 0.6 : 1) * c.diameterM, text);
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
        const Range rock = law.transientDiameterM; // Collins et al. (2005), Eq. 21
        char text[200];
        std::snprintf(text, sizeof text, "* %.0f degree impact: cavity %.0f km, scaling law %.0f (%.0f to %.0f)", angle, widest / 1000, rock.best / 1000, rock.low / 1000, rock.high / 1000);
        check(widest > rock.low && widest < rock.high, text);
        const FluidTotals after = sim.totals();
        std::snprintf(text, sizeof text, "* %.0f degree impact: energy drift %.2f%% of the impact energy", angle, 100 * (after.sum() - before.sum()) / energy);
        check(std::abs(after.sum() - before.sum()) < 0.02 * energy, text);

        // Orbits worked out now should match where and when debris later comes down.
        // Wait until nothing more is being thrown out.
        const double later = 2.5 * law.excavationSeconds, until = later + 400;
        while (sim.time() < later)
            sim.step();
        std::map<std::uint32_t, Landing> told;
        for (const auto &[id, landing] : sim.falling())
            told[id] = landing;
        for (const Landing &l : sim.landings(true))
            told[l.id] = l;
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
        double seconds = 0, distance = 0, heat = 0;
        int down = 0, surprises = 0, missed = 0;
        std::set<std::uint32_t> landed;
        for (const Landing &l : sim.landings(false))
        {
            landed.insert(l.id);
            const auto was = told.find(l.id);
            if (was == told.end())
                ++surprises;
            else if (was->second.distanceM >= sim.patchRadius()) // or it came down inside first, and slid over the edge
            {
                ++down;
                seconds = std::max(seconds, std::abs(l.seconds - was->second.seconds));
                distance = std::max(distance, std::abs(l.distanceM / was->second.distanceM - 1));
                heat = std::max(heat, std::abs(l.energyJ / was->second.energyJ - 1));
            }
        }
        for (const auto &[id, l] : told)
            missed += l.distanceM >= sim.patchRadius() && l.seconds < until - 10 && !landed.count(id);
        std::snprintf(text, sizeof text, "* %d lumps came down beyond the patch, within %.1f s, %.1f%% of the distance and %.1f%% of the energy predicted; %d missed, %d not predicted", down, seconds,
                      100 * distance, 100 * heat, missed, surprises);
        check(seconds < 10 && distance < 0.03 && heat < 0.06 && missed == 0 && surprises == 0, text);
        for (const FluidParticle &p : sim.particles())
            if (!std::isfinite(p.x + p.vz + p.energy + p.density + p.temperatureK))
            {
                check(false, "a particle is not a number");
                break;
            }
    }
}

// Sideways ripples run through squeezed rock at a speed set by its stiffness against shear.
static void ripples()
{
    const double d = 100, density = 2700, squeezed = 1.05 * density;
    const Tillotson rock = rockModel(Rock::Crust, density);
    const double wave = 2 * 3.14159265358979 / (16 * d);
    std::vector<FluidParticle> block;
    for (int i = -20; i < 20; ++i)
        for (int j = -14; j < 14; ++j)
            for (int k = -14; k < 14; ++k)
            {
                FluidParticle p;
                p.x = static_cast<float>((i + 0.5) * d), p.y = static_cast<float>((j + 0.5) * d), p.z = static_cast<float>((k + 0.5) * d);
                p.vy = static_cast<float>(5 * std::cos(wave * p.x));
                p.density = static_cast<float>(squeezed);
                p.mass = static_cast<float>(squeezed * d * d * d);
                block.push_back(p);
            }
    Fluid sim(block, d, density, 0, true);
    const FluidTotals before = sim.totals();
    const auto swing = [&] {
        double sum = 0;
        for (const FluidParticle &p : sim.particles())
            if (std::abs(p.x) < 4 * d && std::abs(p.y) < 2 * d && std::abs(p.z) < 2 * d)
                sum += p.vy * std::cos(wave * p.x);
        return sum;
    };
    double was = swing(), then = 0, crossed = 0;
    for (int i = 0; i < 200 && crossed == 0; ++i)
    {
        sim.step();
        const double now = swing();
        if (now <= 0)
            crossed = then + (sim.time() - then) * was / (was - now);
        was = now, then = sim.time();
    }
    near(crossed, 0.5 * 3.14159265358979 / (wave * std::sqrt(0.6 * rock.A / squeezed)), 0.05, "quarter of a sideways ripple, s");
    check(std::abs(sim.totals().sum() - before.sum()) < 0.01 * before.massKg * 0.5 * rock.A / density * 0.05 * 0.05, "energy is conserved in a ripple, to 1% of what it took to squeeze the rock");
}

// A cylinder of loose grains that is let go slumps into a heap. How far it spreads depends only on how tall it was for its
// width: Lube et al. (2004), doi:10.1017/S0022112004009036, for sand, rice and sugar alike.
static void heaps()
{
    for (const double tall : {0.8, 1.5, 2.5}) // over its radius
    {
        const double d = 1000, radius = 8 * d, density = 2700;
        std::vector<FluidParticle> grains;
        for (int k = -4; k < std::lround(tall * radius / d); ++k)
            for (int i = -32; i < 32; ++i)
                for (int j = -32; j < 32; ++j)
                {
                    FluidParticle p;
                    p.x = static_cast<float>((i + 0.5) * d), p.y = static_cast<float>((j + 0.5) * d), p.z = static_cast<float>((k + 0.5) * d);
                    if (std::hypot(p.x, p.y) > (k < 0 ? 31 * d : radius))
                        continue;
                    p.density = static_cast<float>(density);
                    p.mass = static_cast<float>(density * d * d * d);
                    p.fixed = k < 0;
                    grains.push_back(p);
                }
        Fluid sim(grains, d, density, 0, true, 0.48, true); // 3 tan(30 deg) / sqrt(9 + 12 tan^2(30 deg)), for sand that rests at 30 degrees and flows in a plane
        const double wait = 6 * std::sqrt(tall * radius / kGravity);
        while (sim.time() < wait)
            sim.step();
        // As far as it still covers a quarter of the ground, as the edge of a heap of single grains is ragged.
        std::vector<double> covered(40, 0);
        double fastest = 0;
        for (const FluidParticle &p : sim.particles())
            if (!p.fixed)
            {
                const size_t ring = static_cast<size_t>(std::hypot(p.x, p.y) / d);
                if (ring < covered.size())
                    covered[ring] += d * d / (3.14159265358979 * d * d * (2 * static_cast<double>(ring) + 1));
                fastest = std::max(fastest, double(std::hypot(std::hypot(p.vx, p.vy), p.vz)));
            }
        size_t edge = 0;
        while (edge < covered.size() && covered[edge] > 0.25)
            ++edge;
        char text[160];
        std::snprintf(text, sizeof text, "a heap from a column %.1f radii tall spreads to, radii (still moving at %.0f m/s)", tall, fastest);
        near(static_cast<double>(edge) * d / radius, 1 + (tall < 1.7 ? 1.24 * tall : 1.6 * std::sqrt(tall)), 0.15, text);
    }
}

int main(int argc, char **argv)
{
    const std::map<std::string, std::vector<void (*)()>> groups = {
        {"shocks", {comingIn, shocks}}, {"ground", {stillGround, aim, extremes}}, {"impacts", {impacts}}, {"ripples", {ripples}}, {"heaps", {heaps}}};
    if (argc > 1 && !groups.count(argv[1]))
    {
        std::puts("No such group of checks");
        return 2;
    }
    for (const auto &[name, tests] : groups)
        if (argc < 2 || name == argv[1])
            for (const auto test : tests)
                test();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
