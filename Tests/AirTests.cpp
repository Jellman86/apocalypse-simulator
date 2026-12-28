#include "ImpactCore/Air.h"
#include "ImpactCore/Reentry.h"
#include "ImpactCore/Zones.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <limits>
#include <random>
#include <string>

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
static const double kFarSide = kPi * kEarthRadiusM;
static const double kEarthM2 = 4 * kPi * kEarthRadiusM * kEarthRadiusM;

// The parts of the energy budget must add up.
static void balanced(const char *what, const AirBudget &b)
{
    near(what, b.buriedJ + b.spaceJ + b.groundJ + b.airJ + b.debrisJ, b.landedJ, 1e-9);
    near(what, b.airEndJ, b.airStartJ + b.pistonJ + b.windHeatJ - b.airGlowJ, 1e-9);
}

static void stillAir()
{
    const Air air({}, {}, 4 * 3600);
    double worst = 0;
    for (double t : {0.0, 3600.0, 4 * 3600.0})
        for (const AirRing &r : air.rings(t))
            worst = std::max(
                {worst, std::abs(r.overpressurePa), std::abs(r.windMps), std::abs(r.temperatureK / 273.4 - 1) * 100});
    truth("still air stays still", worst < 0.02);
    near("still air: mass", air.budget().airEndKg, air.budget().airStartKg, 1e-12);
    near("still air: energy", air.budget().airEndJ, air.budget().airStartJ, 1e-12);
    // 5.148e18 kg is the measured mass (Trenberth & Smith 2005, J. Climate 18, 864). Mountains take up the difference.
    near("still air: weight of the atmosphere", air.budget().airStartKg, 5.148e18, 0.03);
    const auto sky = air.skyAt(5e6, 1, 100);
    truth("quiet sky", sky && sky->groundFluxWm2 == 0 && sky->groundHeatJm2 == 0 && sky->rockKgM2 == 0);
}

// Exact solution of a shock tube (Toro 2009, section 4.2) at x/t.
static GasRings::Gas shockTube(const GasRings::Gas &l, const GasRings::Gas &r, double g, double at)
{
    const double cl = std::sqrt(g * l.pressure / l.density), cr = std::sqrt(g * r.pressure / r.density);
    const auto side = [&](const GasRings::Gas &s, double c, double p) {
        if (p > s.pressure)
            return (p - s.pressure) * std::sqrt(2 / ((g + 1) * s.density) / (p + (g - 1) / (g + 1) * s.pressure));
        return 2 * c / (g - 1) * (std::pow(p / s.pressure, (g - 1) / (2 * g)) - 1);
    };
    double low = 1e-9, high = 100;
    for (int i = 0; i < 200; ++i)
    {
        const double p = 0.5 * (low + high);
        (side(l, cl, p) + side(r, cr, p) + r.speed - l.speed > 0 ? high : low) = p;
    }
    const double p = low, u = 0.5 * (l.speed + r.speed + side(r, cr, p) - side(l, cl, p));
    const bool onLeft = at < u;
    const GasRings::Gas &s = onLeft ? l : r;
    const double c = onLeft ? cl : cr, sign = onLeft ? 1 : -1, ratio = p / s.pressure, k = (g - 1) / (g + 1);
    if (ratio > 1)
    {
        const double shock = s.speed - sign * c * std::sqrt((g + 1) / (2 * g) * ratio + (g - 1) / (2 * g));
        return sign * (at - shock) < 0 ? s : GasRings::Gas{s.density * (ratio + k) / (k * ratio + 1), u, p};
    }
    const double head = s.speed - sign * c, tail = u - sign * c * std::pow(ratio, (g - 1) / (2 * g));
    if (sign * (at - head) < 0)
        return s;
    if (sign * (at - tail) > 0)
        return {s.density * std::pow(ratio, 1 / g), u, p};
    const double inside = 2 / (g + 1) + sign * k / c * (s.speed - at);
    return {s.density * std::pow(inside, 2 / (g - 1)), 2 / (g + 1) * (sign * c + (g - 1) / 2 * s.speed + at),
            s.pressure * std::pow(inside, 2 * g / (g - 1))};
}

static double sodError(int cells)
{
    const GasRings::Gas l{1, 0, 1}, r{0.125, 0, 0.1};
    GasRings tube(0, 1, cells, 1.4, 0);
    for (int i = 0; i < cells; ++i)
        tube.set(i, i < cells / 2 ? l : r);
    for (double t = 0; t < 0.2 - 1e-12;)
        t += tube.step(0.2 - t, 0);
    double error = 0;
    for (int i = 0; i < cells; ++i)
        error += std::abs(tube.gas(i).density - shockTube(l, r, 1.4, (tube.centre(i) - 0.5) / 0.2).density) / cells;
    return error;
}

static void sod()
{
    // Published star state (Toro 2009, Table 4.2, test 1).
    const GasRings::Gas star = shockTube({1, 0, 1}, {0.125, 0, 0.1}, 1.4, 0.5);
    near("Sod: reference solution, pressure", star.pressure, 0.30313, 1e-4);
    near("Sod: reference solution, speed", star.speed, 0.92745, 1e-4);
    const double e100 = sodError(100), e200 = sodError(200), e400 = sodError(400), e800 = sodError(800);
    std::printf("Sod density error: %.5f %.5f %.5f %.5f for 100, 200, 400, 800 cells\n", e100, e200, e400, e800);
    truth("Sod: small error", e400 < 0.003);
    // Shocks and contacts limit any scheme to first order or a little less.
    truth("Sod: converges", e200 < 0.62 * e100 && e400 < 0.62 * e200 && e800 < 0.62 * e400);
}

// A wall driven into still gas at constant speed makes a shock of constant strength (Rankine-Hugoniot).
static void planarPiston()
{
    for (double gamma : {1.4, 9.0 / 7})
        for (double mach : {0.1, 1.0, 20.0})
        {
            const int cells = 400;
            GasRings tube(0, 1, cells, gamma, 0);
            const double sound = std::sqrt(gamma), speed = mach * sound; // density and pressure 1
            for (int i = 0; i < cells; ++i)
                tube.set(i, {1, 0, 1});
            const double before = tube.energy();
            const double half = 0.25 * (gamma + 1) * speed, shock = half + std::sqrt(half * half + sound * sound);
            const double end = 0.6 / shock;
            for (double t = 0; t < end * (1 - 1e-12);)
                t += tube.step(end - t, speed);
            const double wall = speed * end, middle = 0.5 * (wall + 0.6);
            double front = 0;
            GasRings::Gas behind{};
            for (int i = 0; i < cells; ++i)
            {
                if (tube.centre(i) < middle)
                    behind = tube.gas(i);
                if (tube.gas(i).pressure > 1 + 0.5 * speed * shock)
                    front = tube.centre(i);
            }
            near("piston: wall", tube.wall(), wall, 1e-12);
            near("piston: pressure behind the shock", behind.pressure, 1 + speed * shock, 0.002);
            near("piston: density behind the shock", behind.density, shock / (shock - speed), 0.005);
            near("piston: gas speed", behind.speed, speed, 0.002);
            near("piston: shock position", front, 0.6, 0.01);
            near("piston: mass", tube.mass(), 1, 1e-12);
            near("piston: energy equals work", tube.energy(), before + tube.wallWork(), 1e-12);
            near("piston: work", tube.wallWork(), (1 + speed * shock) * wall, 0.01);
        }
}

// A sudden release of energy on an axis spreads as sqrt(time) (Sedov). The constant for a cylinder with gamma 1.4
// is in Kamm & Timmes (2007), LA-UR-07-2849, https://cococubed.com/papers/la-ur-07-2849.pdf
static double sedovFront(int cells)
{
    const double size = 100e3, energy = 1e15;
    GasRings disc(0, size, cells, 1.4, kEarthRadiusM);
    const double seed = 5e3;
    const int hot = std::max(1, static_cast<int>(std::lround(seed / size * cells)));
    for (int i = 0; i < cells; ++i)
        disc.set(i, {1.0, 0, i < hot ? 0.4 * energy / (kPi * seed * seed) : 1e-6});
    const double end = std::pow(70e3, 2) / std::sqrt(energy / 0.984041);
    for (double t = 0; t < end * (1 - 1e-12);)
        t += disc.step(end - t, 0);
    int top = 0;
    for (int i = 0; i < cells; ++i)
        if (disc.gas(i).density > disc.gas(top).density)
            top = i;
    return disc.centre(top);
}

static void sedov()
{
    const double coarse = sedovFront(200), fine = sedovFront(800);
    std::printf("Sedov front: %.1f km and %.1f km with 200 and 800 cells, exact 70 km\n", coarse / 1e3, fine / 1e3);
    near("Sedov: front", fine, 70e3, 0.01);
    truth("Sedov: converges", std::abs(fine - 70e3) < std::abs(coarse - 70e3));
}

// Hunga Tonga 2022: 318.2 +/- 6 m/s, reaching the antipode after 18.1 h (Wright et al. 2022, Nature 609, 741).
static void antipode()
{
    // A gentle push, so that the wave travels like a real pressure wave rather than a shock.
    std::vector<Piston> push;
    for (int i = 0; i <= 60; ++i)
        push.push_back({i * 10.0, 100e3 + 5 * i * 10.0, 5});
    const Air air({}, push, 20 * 3600);
    const auto arrival = [&](double distance) {
        double best = 0, when = 0;
        for (double t = 0; t <= air.until(); t += 30)
            if (const auto r = air.airAt(distance, t); r && r->overpressurePa > best)
                best = r->overpressurePa, when = t;
        return when;
    };
    const double near5 = arrival(5e6), near15 = arrival(15e6), far = arrival(kFarSide);
    std::printf("weak wave: %.1f m/s, at the antipode after %.2f h\n", 10e6 / (near15 - near5), far / 3600);
    near("weak wave: speed", 10e6 / (near15 - near5), 318.2, 6 / 318.2);
    near("weak wave: antipode", far / 3600, 18.1, 0.05);
    // Energy gathers again at the antipode.
    double there = 0, halfway = 0;
    for (double t = 0; t <= air.until(); t += 60)
    {
        there = std::max(there, air.airAt(kFarSide, t)->overpressurePa);
        halfway = std::max(halfway, air.airAt(0.5 * kFarSide, t)->overpressurePa);
    }
    truth("weak wave: refocuses at the antipode", there > 3 * halfway);
    balanced("weak wave: energy", air.budget());
}

static void bigBlast()
{
    // The edge of the rock sheet slows from 6 km/s to a stop 3,000 km out.
    std::vector<Piston> push;
    for (int i = 0; i <= 200; ++i)
    {
        const double t = 5.0 * i, x = std::min(1.0, t / 750);
        push.push_back({t, 750e3 + 2250e3 * x * (2 - x), 6000 * (1 - x)});
    }
    const Air air({}, push, 4 * 3600);
    const AirBudget &b = air.budget();
    near("blast: mass", b.airEndKg, b.airStartKg, 1e-10);
    balanced("blast: energy", b);
    truth("blast: the piston did work", b.pistonJ > 0);
    double peak = 1e300, front = 0;
    for (double d : {4e6, 6e6, 8e6})
    {
        double highest = 0, when = 0;
        for (double t = 0; t <= air.until(); t += 20)
            if (const auto r = air.airAt(d, t); r && r->overpressurePa > highest)
                highest = r->overpressurePa, when = t;
        std::printf("blast at %.0f km: %.2f bar after %.0f s\n", d / 1e3, highest / 1e5, when);
        truth("blast: weakens with distance", highest < peak && highest > 0);
        truth("blast: arrives later further out", when > front);
        peak = highest;
        front = when;
    }
    truth("blast: outruns sound", front < 5e6 / 318);
    truth("blast: nothing ahead of the shock", std::abs(air.airAt(19e6, 1800)->overpressurePa) < 0.1);
    truth("blast: no air inside the piston", !air.airAt(1e6, 3600) && air.airAt(3.1e6, 3600));
    truth("blast: rings start at the piston", air.rings(3600).front().distanceM > 3e6);
    bool sane = true;
    for (const AirRing &r : air.rings(4 * 3600))
        sane = sane && r.temperatureK > 50 && r.temperatureK < 1e5 && r.overpressurePa > -101325 &&
               std::isfinite(r.windMps);
    truth("blast: sane values", sane);

    // A shock is smeared over a ring or two, so twice the rings should halve the error.
    std::vector<std::vector<double>> pressures;
    for (int rings : {500, 1000, 2000})
    {
        AirSettings settings;
        settings.rings = rings;
        const Air same({}, push, 1500, settings);
        std::vector<double> &line = pressures.emplace_back();
        for (double d = 3.1e6; d < 10e6; d += 20e3)
            line.push_back(same.airAt(d, 1500)->overpressurePa);
    }
    double first = 0, second = 0, size = 0;
    for (size_t i = 0; i < pressures[0].size(); ++i)
    {
        first += std::abs(pressures[0][i] - pressures[1][i]);
        second += std::abs(pressures[1][i] - pressures[2][i]);
        size += std::abs(pressures[2][i]);
    }
    std::printf("blast after 1500 s: 500 and 1000 rings differ by %.1f%%, 1000 and 2000 by %.1f%%\n",
                100 * first / size, 100 * second / size);
    truth("blast: converges with more rings", second < 0.65 * first && second < 0.05 * size);
}

// A thousand lumps or more, spread evenly over the globe, arriving at a rate that rises then falls in straight lines.
static std::vector<Landing> worldwide(int count, double kgM2, double speed, double peak, double end)
{
    std::mt19937 random(7);
    std::uniform_real_distribution<double> any(0, 1);
    std::vector<Landing> all;
    for (int i = 0; i < count; ++i)
    {
        const double u = any(random), split = peak / end;
        const double t = u < split ? std::sqrt(u * peak * end) : end - std::sqrt((1 - u) * (end - peak) * end);
        const double kg = kgM2 * kEarthM2 / count;
        all.push_back(
            {t, kEarthRadiusM * std::acos(1 - 2 * any(random)), 2 * kPi * any(random), kg, 0.5 * kg * speed * speed});
    }
    return all;
}

// Twenty lumps, all with few neighbours, that come down 2000 km away or more after at least 200 s. Spread out as
// they are, none may arrive in less than half its time or at less than half its distance.
static void notTooSoon()
{
    std::vector<Landing> all;
    for (int i = 0; i < 20; ++i)
        all.push_back({200.0 + 60 * i, 2e6 + 0.8e6 * i, 2.4 * i, 1e15, 0.5e15 * 25e6});
    const Air air(all, {}, 1440); // sky worked out every 6 s
    double early = 0, close = 0, later = 0;
    for (int b = 0; b < 48; ++b)
        for (double d = 0; d < 19e6; d += 0.25e6)
        {
            early = std::max(early, double(air.skyAt(d, b * kPi / 24, 90)->rockKgM2));
            const double end = air.skyAt(d, b * kPi / 24, 1440)->rockKgM2;
            (d < 0.6e6 ? close : later) = std::max(d < 0.6e6 ? close : later, end);
        }
    truth("few lumps: none before half its time", early == 0);
    truth("few lumps: none closer than half its distance", close == 0 && later > 0);
}

struct Pulse
{
    double peak = 0, when = 0, above5 = 0, aboveSun = 0, heat = 0, sky = 0, speckle = 0;
};
static Pulse average(const Air &air)
{
    Pulse p;
    const double dt = air.until() / 240;
    for (double t = 0; t <= air.until(); t += dt)
    {
        double flux = 0, square = 0, heat = 0, sky = 0;
        const int n = 200;
        for (int i = 0; i < n; ++i) // evenly spread points
        {
            const Sky s = *air.skyAt(kEarthRadiusM * std::acos(1 - 2 * (i + 0.5) / n), i * 2.39996, t);
            flux += s.groundFluxWm2 / n;
            square += s.groundFluxWm2 * s.groundFluxWm2 / n;
            heat += s.groundHeatJm2 / n;
            sky += s.temperatureK / n;
        }
        if (flux > p.peak)
            p.peak = flux, p.when = t, p.speckle = std::sqrt(std::max(0.0, square - flux * flux)) / flux;
        p.above5 += flux > 5000 ? dt : 0;
        p.aboveSun += flux > 1400 ? dt : 0;
        p.heat = heat;
        p.sky = std::max(p.sky, sky);
    }
    return p;
}

// Heat radiated to space by surfaces as hot as the sky looks. Nothing can send out more than that.
static double brightness(const Air &air, double until)
{
    constexpr int kDistances = 60, kTimes = 960;
    double sum = 0;
    for (int i = 0; i < kDistances; ++i)
    {
        const double a = kPi * (i + 0.5) / kDistances, area = 2 * kPi * kEarthRadiusM * kEarthRadiusM * std::sin(a) * kPi / kDistances;
        for (int b = 0; b < 12; ++b)
            for (int k = 0; k < kTimes; ++k)
            {
                const double sky = air.skyAt(a * kEarthRadiusM, b * kPi / 6, until * (k + 0.5) / kTimes)->temperatureK;
                sum += 5.670374e-8 * (std::pow(sky, 4) - std::pow(273.2, 4)) * area / 12 * until / kTimes;
            }
    }
    return sum;
}

// Goldin & Melosh (2009), LPSC abstract 2342: 5 kg/m2 of spherules at 8 km/s over an hour, most of them at 10 min.
// They find a peak of about 6 kW/m2 at 500 s, over 5 kW/m2 for a few minutes and over 1.4 kW/m2 for 25 min.
static void chicxulub()
{
    const Air air(worldwide(20000, 5, 8000, 600, 3600), {}, 7200);
    const Pulse p = average(air);
    std::printf(
        "Chicxulub, 5 kg/m2: peak %.1f kW/m2 at %.0f s, >5 kW/m2 for %.0f min, >1.4 kW/m2 for %.0f min, %.1f MJ/m2, "
        "sky %.0f K, scatter %.0f%%\n",
        p.peak / 1e3, p.when, p.above5 / 60, p.aboveSun / 60, p.heat / 1e6, p.sky, 100 * p.speckle);
    const AirBudget &b = air.budget();
    std::printf(
        "  of %.2g J: %.1f%% to space, %.1f%% to the ground, %.1f%% to the air, %.2f%% carried into the ground\n",
        b.landedJ, 100 * b.spaceJ / b.landedJ, 100 * b.groundJ / b.landedJ, 100 * b.airJ / b.landedJ,
        100 * b.buriedJ / b.landedJ);
    std::printf("  heat radiated in the first hour: %.0f times mean sunlight (340 W/m2)\n",
                (b.spaceJ + b.groundJ + b.airJ) / kEarthM2 / 3600 / 340);
    near("Chicxulub: energy", b.landedJ, 0.5 * 5 * 64e6 * kEarthM2, 1e-9);
    balanced("Chicxulub: energy", b);
    near("Chicxulub: the sky is as bright as the heat it sends to space", brightness(air, 7200), b.spaceJ, 0.05);
    truth("Chicxulub: peak flux within a factor of two of 6 kW/m2", p.peak > 3000 && p.peak < 12000);
    near("Chicxulub: time of the peak", p.when, 500, 0.25);
    truth("Chicxulub: well above sunlight for 25 min, within a factor of two", p.aboveSun > 750 && p.aboveSun < 3000);

    // Without shielding they quote earlier work that found over 10 kW/m2 for more than 20 minutes.
    AirSettings clear;
    clear.dropletM = 1;
    const Air open(worldwide(20000, 5, 8000, 600, 3600), {}, 7200, clear);
    int minutes = 0;
    for (int m = 0; m < 120; ++m)
        minutes += open.skyAt(10e6, 1, 60 * m)->groundFluxWm2 > 10e3;
    std::printf("  without shielding: peak %.1f kW/m2, >10 kW/m2 for %d min\n", average(open).peak / 1e3, minutes);
    truth("Chicxulub: earlier estimates without shielding", minutes > 20 && minutes < 60);

    // About 1e16 kg worldwide.
    const Air heavy(worldwide(20000, 1e16 / kEarthM2, 8000, 600, 3600), {}, 7200);
    const Pulse q = average(heavy);
    std::printf("Chicxulub, 1e16 kg: peak %.1f kW/m2 at %.0f s, >1.4 kW/m2 for %.0f min, %.1f MJ/m2, sky %.0f K\n",
                q.peak / 1e3, q.when, q.aboveSun / 60, q.heat / 1e6, q.sky);
    // "Increasing thermal radiation production ... only enhances the strength of self-shielding."
    truth("more debris shields itself", q.peak < 3 * p.peak && q.when < p.when);
}

// The averages for the whole planet and the summary for one place must agree with the detail they come from, and hot
// air must cool as fast as it radiates.
static void summaries()
{
    const double kg = 2700 * kPi / 6 * std::pow(40e3, 3);
    std::vector<Piston> push;
    for (int i = 0; i <= 100; ++i)
        push.push_back({15.0 * i, 500e3 + 1500e3 * i / 100.0 * (2 - i / 100.0), 0});
    const Air air(worldwide(5000, kg / kEarthM2, 8000, 1800, 7200), push, 24 * 3600);
    const AirBudget &b = air.budget();
    balanced("whole day: energy", b);
    const Pulse p = average(air);
    double peak = 0, windiest = 0;
    for (double t = 0; t <= air.until(); t += 60)
    {
        const World w = *air.worldAt(t);
        peak = std::max(peak, w.groundFluxWm2), windiest = std::max(windiest, w.windMps);
    }
    const World end = *air.worldAt(air.until());
    std::printf("whole day after 40 km of debris: heat at the ground up to %.1f kW/m2, air %.0f K at the end, wind up to %.0f m/s\n", peak / 1e3, end.airK, windiest);
    truth("whole day: hot air adds a little to the heat from the sky", peak > 0.97 * p.peak && peak < 1.4 * p.peak);
    near("whole day: mean air temperature holds the air's energy", end.airK, b.airEndJ / b.airEndKg / 1004.675, 0.01);
    near("whole day: rock fallen", end.rockKgM2, kg / kEarthM2, 0.02);

    const Outlook o = air.outlookAt(8e6, 1);
    double pressure = 0, wind = 0, first = 0;
    for (double t = 0; t <= air.until(); t += 10)
    {
        const AirRing r = *air.airAt(8e6, t);
        pressure = std::max(pressure, r.overpressurePa), wind = std::max(wind, std::abs(r.windMps));
        if (first == 0 && std::abs(r.overpressurePa) > 1000)
            first = t;
    }
    near("one place: highest pressure", o.overpressurePa.value, pressure, 0.02);
    near("one place: strongest wind", o.windMps.value, wind, 0.02);
    truth("one place: when the blast arrives", std::abs(o.blastSeconds - first) < 250);
    near("one place: rock fallen", o.rockKgM2, air.skyAt(8e6, 1, air.until())->rockKgM2, 1e-6);
    truth("one place: nothing buries it", o.buriedSeconds == 0);
    truth("one place: the flying rock buries it", air.outlookAt(1e6, 1).buriedSeconds > 0);

    Scenario big;
    big.diameterM = 40e3;
    const auto begin = std::clock();
    const std::vector<Zone> rings = zones(Simulation(big), air, 300e3);
    std::printf("  rings worked out in %.0f ms:", 1e3 * double(std::clock() - begin) / CLOCKS_PER_SEC);
    for (const Zone &z : rings)
        std::printf(" %s %.0f km after %.0f s;", z.name, z.radiusM / 1000, z.seconds);
    std::printf("\n");
    truth("rings: some of blast and heat", std::any_of(rings.begin(), rings.end(), [](const Zone &z) { return z.kind == ZoneKind::Blast; }) &&
                                              std::any_of(rings.begin(), rings.end(), [](const Zone &z) { return z.kind == ZoneKind::Heat; }));
    for (const Zone &z : rings)
        if (z.kind == ZoneKind::Blast && z.radiusM < 1.9e7)
        {
            const double least = z.name == std::string("Most windows shatter") ? 6900 : z.name == std::string("Some windows break") ? 700 : 0;
            const auto pressure = [&](double d) { return air.outlookAt(d, 0).overpressurePa.value; };
            if (least > 0)
                near("rings: pressure at the edge", pressure(z.radiusM), least, 0.06);
        }

    // The debris is cold after half a day, and from then on the air only radiates.
    double kelvin = air.worldAt(12 * 3600)->airK;
    const double before = kelvin;
    for (int i = 0; i < 12 * 3600; ++i)
        kelvin -= 2 * 0.78 * 5.670374e-8 * (std::pow(kelvin, 4) - std::pow(273.4, 4)) / (101325 / 9.81 * 1004.675);
    std::printf("  hot air: %.0f K after 12 hours, %.0f K after 24, exact %.0f\n", before, end.airK, kelvin);
    near("hot air cools as it radiates", end.airK, kelvin, 0.02);
}

// Far more rock than the air can stop.
// Debris by the scaling laws instead of the fluid simulation, on rings that widen outwards.
static void reentry()
{
    // Debris that falls evenly on the whole world must do the same as single lumps of it, on either kind of grid.
    const double kg = 5 * kEarthM2, joules = 0.5 * kg * 64e6;
    AirSettings widening;
    widening.finestM = 5e4;
    for (const AirSettings &settings : {AirSettings{}, widening})
    {
        const Air air(std::vector<RingFall>{{0, kFarSide, 600, 4200, kg, joules}}, 7200, settings);
        balanced("rings: energy", air.budget());
        near("rings: all of it lands", air.budget().landedJ, joules, 1e-9);
        near("rings: the same everywhere", air.outlookAt(3e5, 1).groundFluxWm2.value, air.outlookAt(1.5e7, 0).groundFluxWm2.value, 0.02);
        near("rings: weight", air.skyAt(1e7, 2, 7200)->rockKgM2, 5, 1e-3);
        near("rings: average of the world", air.worldAt(7200)->rockKgM2, 5, 1e-3);
        truth("rings: heat within a factor of two of 6 kW/m2", air.outlookAt(1e7, 0).groundFluxWm2.value > 3000 && air.outlookAt(1e7, 0).groundFluxWm2.value < 12000);
    }

    truth("the atmosphere stops the debris of small impacts", ringFalls(Simulation({60, 7800, 17000, 45, 2500, 0, 0})).empty());
    Simulation chicxulub({18000, 2700, 20000, 45, 2750, 0, 0});
    const double wide = chicxulub.summary().transientDiameterM.best;
    double mass = 0, energy = 0;
    for (const RingFall &f : ringFalls(chicxulub))
        mass += f.massKg, energy += f.energyJ;
    near("Chicxulub: all of the rock beyond the crater", mass, 2750 * 2 * kPi / 112 * std::pow(wide, 4) * (1 / (0.525 * wide) - 1 / (0.98 * kFarSide)), 1e-6);
    truth("Chicxulub: less energy than the asteroid brought", energy < 0.5 * chicxulub.summary().entryEnergyJ);
    const double before = chicxulub.effectsAt(9.5e6).skyFluxWm2;
    const auto sky = std::make_shared<const Reentry>(chicxulub);
    balanced("Chicxulub by the laws: energy", sky->air()->budget());
    // The paper's flight times start at the middle of the crater, ours at its edge.
    for (const double km : {300., 1000., 4000., 9000.})
        near("Chicxulub: flight time", sky->flightSeconds(km * 1000 + 0.5 * wide), chicxulub.effectsAt(km * 1000).ejectaArrivalSeconds, 1e-3);
    chicxulub.use(sky);
    truth("Chicxulub: no heat from the sky until it is worked out", before == 0);
    const Effects far = chicxulub.effectsAt(9.5e6), other = chicxulub.effectsAt(1.5e7), close = chicxulub.effectsAt(2e6);
    std::printf("Chicxulub by the laws, 9500 km away: %.1f kg/m2, up to %.1f kW/m2, air up to %.1f K warmer. The world's air: %.1f K\n", sky->at(9.5e6).rockKgM2, far.skyFluxWm2 / 1000, far.airWarmingK, sky->air()->worldAt(86399)->airK - kCalmAirK);
    truth("Chicxulub: the sky far away within a factor of two of 6 kW/m2", far.skyFluxWm2 > 3000 && far.skyFluxWm2 < 12000);
    truth("Chicxulub: hotter closer in", close.skyFluxWm2 > far.skyFluxWm2 && close.airWarmingK > far.airWarmingK);
    // What the falling debris looks like. Until 1979 the candela was a sixtieth of the light of a square centimetre of a black body at the
    // freezing point of platinum, 2042 K.
    near("a black body at 2042 K: 60 candela from a square centimetre", glowLuminance(2042), 6.0e5, 0.03);
    truth("a black body: hotter is brighter", glowLuminance(900) > 0 && glowLuminance(1500) > 1000 * glowLuminance(900) && glowLuminance(299) == 0);
    near("as much light as the Sun sends, from a surface as hot as the Sun", seenOfHeat(5772), 0.93, 0.05);
    truth("little of the heat of a surface at 1500 K can be seen", seenOfHeat(3000) > 0.1 && seenOfHeat(3000) < 0.3 && seenOfHeat(1500) < 0.002 && seenOfHeat(1500) > 0);
    truth("droplets of a quarter of a millimetre sink for some hours", debrisFallSeconds(250e-6) > 2 * 3600 && debrisFallSeconds(250e-6) < 5 * 3600 && debrisFallSeconds(0.05) < 600);
    truth("grains that enter faster get hotter", enteringGrainK(9000) > enteringGrainK(7000) && enteringGrainK(7500) > 1300 && enteringGrainK(7500) < 1900);
    const auto seen = [&](double seconds) { const Sky s = *sky->air()->skyAt(8.6e6, 0, seconds); return kPi * debrisGlow(s.groundFluxWm2, s.rockKgM2, 8.6e6).candelaM2; };
    std::printf("Chicxulub, 8600 km away: the sky sends down %.0f lux after 28 minutes, %.0f after 35, %.2g after 50\n", seen(1700), seen(2100), seen(3000));
    truth("Chicxulub: far away the sky glows brighter than any lamp, and goes out as more of it hangs in the air", seen(1000) == 0 && seen(1700) > 100 && seen(1700) < 5000 && seen(3000) < 1);
    truth("Chicxulub: then it hides the Sun", throughDebris(0) == 1 && throughDebris(sky->air()->skyAt(8.6e6, 0, 5400)->rockKgM2) < 1e-4);
    truth("Chicxulub: debris reaches the far side", other.ejectaThicknessM > 5e-4 && other.ejectaThicknessM < 5e-3 && other.ejectaArrivalSeconds > 3600);
    truth("Chicxulub: the world's air warms, by less than if it took up everything", sky->air()->worldAt(86399)->airK > kCalmAirK + 1 && sky->air()->worldAt(86399)->airK < kCalmAirK + chicxulub.summary().mostAirWarmingK);
}

static void giants()
{
    double previous = 0;
    for (double km : {50.0, 100.0, 200.0, 500.0})
    {
        const double kg = 2700 * kPi / 6 * std::pow(km * 1e3, 3), speed = 8000;
        const Air air(worldwide(5000, kg / kEarthM2, speed, 1800, 7200), {}, 4 * 3600);
        const AirBudget &b = air.budget();
        const Pulse p = average(air);
        std::printf(
            "%3.0f km: %.2g kg/m2, sky up to %.0f K, ground peak %.3g kW/m2, %.3g MJ/m2, %.0f%% stopped by the air, "
            "air warmed by %.0f K\n",
            km, kg / kEarthM2, p.sky, p.peak / 1e3, p.heat / 1e6, 100 * (1 - b.buriedJ / b.landedJ),
            b.airJ / kEarthM2 / (1.0329e4 * 1004.7));
        balanced("giant: energy", b);
        near("giant: the sky is as bright as the heat it sends to space", brightness(air, 4 * 3600), b.spaceJ, 0.05);
        truth("giant: air takes no more than its own mass can stop",
              b.landedJ - b.buriedJ <= 0.5 * 1.0329e4 * speed * speed * kEarthM2);
        truth("giant: sky no hotter than rock vapour glows", p.sky <= 2300.01);
        truth("giant: air no hotter than the debris", b.airJ / kEarthM2 / (1.0329e4 * 1004.7) < 2300 - 273);
        truth("giant: more rock, more heat at the ground", p.heat > previous);
        previous = p.heat;
    }
}

static void fewLandings()
{
    const double kg = 1e15, joules = 0.5 * kg * 49e6;
    AirSettings patch;
    patch.patchRadiusM = 1.75e6;
    for (double distance : {2e6, 10e6, kFarSide})
        for (double bearing : {0.0, 2 * kPi - 1e-9, -kPi, 7.5})
        {
            const Air air({{2000, distance, bearing, kg, joules}}, {}, 7200, patch);
            const AirBudget &b = air.budget();
            near("one landing: energy", b.landedJ, joules, 1e-12);
            balanced("one landing: energy", b);
            const double fell = air.skyAt(distance, bearing, 7200)->rockKgM2;
            truth("one landing: seen where it fell", fell > 0);
            near("one landing: a full turn changes nothing", air.skyAt(distance, bearing + 2 * kPi, 7200)->rockKgM2,
                 fell, 1e-6);
            truth("one landing: not elsewhere",
                  air.skyAt(std::max(kFarSide - distance, 1.8e6), bearing + kPi, 7200)->rockKgM2 == 0);
            truth("one landing: not before", air.skyAt(distance, bearing, 1000)->groundHeatJm2 == 0);
            truth("patch: no fallout reported inside", !air.skyAt(1e6, 0, 100));
        }
    // Mass on the ground adds up, whatever the smoothing did.
    const auto rain = worldwide(3000, 5, 8000, 600, 3600);
    const Air air(rain, {}, 7200);
    double sum = 0;
    const int rows = 240, columns = 96;
    for (int i = 0; i < rows; ++i)
        for (int j = 0; j < columns; ++j)
        {
            const double from = kPi * i / rows, to = kPi * (i + 1) / rows;
            sum += air.skyAt(0.5 * (from + to) * kEarthRadiusM, 2 * kPi * j / columns, 7200)->rockKgM2 * 2 * kPi *
                   kEarthRadiusM * kEarthRadiusM * (std::cos(from) - std::cos(to)) / columns;
        }
    near("rain: mass", sum, 5 * kEarthM2, 0.01);

    // A lump that lands after the end is reported, not lost.
    const Air late({{9000, 5e6, 1, kg, joules}}, {}, 7200);
    near("late landing", late.budget().laterJ, joules, 1e-12);
    truth("late landing: nothing yet", late.budget().landedJ == 0 && late.skyAt(5e6, 1, 7200)->rockKgM2 == 0);
}

static void oddInputs()
{
    const double nan = std::nan(""), inf = std::numeric_limits<double>::infinity();
    const Air none({}, {}, 0);
    truth("no time at all", none.rings(0).size() == 1000 && !none.airAt(1e6, 1) && none.skyAt(1e6, 0, 0));
    near("no time at all: debris still to come", Air({{5, 1e6, 0, 1e12, 1e19}}, {}, 0).budget().laterJ, 1e19, 1e-12);
    GasRings still(0, 1e6, 10, 1.4, 1e9);
    for (int i = 0; i < 10; ++i)
        still.set(i, {1, 0, 1e5});
    truth("a step of no length changes nothing", still.step(0, 100, {}) == 0 && still.gas(0).pressure == 1e5);
    const Air bad({{nan, 1e6, 0, 1, 1},
                   {5, inf, 0, 1, 1},
                   {5, 1e6, 0, -1, 1},
                   {5, 1e6, 0, 0, 0},
                   {-50, 5e7, 1e9, 1e12, 1e19},
                   {1e30, 1e6, 0, 1e12, 1e19},
                   {-1e30, 1e6, 0, 1e12, 1e19}},
                  {{0, nan, 0}, {5, 1e5, 0}, {5, 2e5, 0}, {4, 3e5, 0}, {6, -5, 0}, {50, 1e9, 0}, {60, 2e6, nan}}, 100);
    truth("bad samples are skipped", std::isfinite(bad.budget().airEndJ) && std::isfinite(bad.budget().landedJ));
    balanced("bad samples: energy", bad.budget());
    bool finite = true;
    for (const AirRing &r : bad.rings(100))
        finite = finite && std::isfinite(r.overpressurePa) && std::isfinite(r.windMps) && r.temperatureK > 0;
    truth("bad samples: finite", finite);
    truth("outside the run", bad.rings(-1).empty() && bad.rings(101).empty() && bad.rings(nan).empty() &&
                                 !bad.skyAt(1e6, 0, 101) && !bad.skyAt(1e6, nan, 1) && !bad.airAt(nan, 1) &&
                                 !bad.skyAt(nan, 0, 1));
}

static void speed()
{
    std::vector<Piston> push;
    for (int i = 0; i <= 300; ++i)
        push.push_back({4.0 * i, 500e3 + 3000e3 * (1 - std::exp(-i / 60.0)), 0});
    for (int count : {1000, 20000})
    {
        const auto rain = worldwide(count, 3e5, 8000, 1800, 7200);
        // Processor time, because other programs may be running.
        const std::clock_t start = std::clock();
        const Air air(rain, push, 4 * 3600);
        const std::clock_t built = std::clock();
        for (int i = 0; i < 1000; ++i)
            air.rings(14.4 * i);
        const std::clock_t read = std::clock();
        const double seconds = double(built - start) / CLOCKS_PER_SEC;
        std::printf("%d landings, 301 piston samples, 4 h: built in %.0f ms, all rings read in %.0f us\n", count,
                    seconds * 1e3, double(read - built) / CLOCKS_PER_SEC * 1e3);
        balanced("speed run: energy", air.budget());
#ifdef NDEBUG
        truth("fast enough", seconds < 2);
#endif
    }
}

// Runs everything, or only the group named on the command line.
int main(int argc, char **argv)
{
    const struct
    {
        const char *name;
        void (*run)();
    } groups[] = {{"still", stillAir},    {"sod", sod},        {"piston", planarPiston}, {"sedov", sedov},
                  {"antipode", antipode}, {"blast", bigBlast}, {"chicxulub", chicxulub}, {"reentry", reentry}, {"giants", giants}, {"summaries", summaries},
                  {"few", fewLandings},   {"soon", notTooSoon},   {"odd", oddInputs},  {"speed", speed}};
    for (const auto &g : groups)
        if (argc < 2 || std::string(argv[1]) == g.name)
            g.run();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures || !checks ? 1 : 0;
}
