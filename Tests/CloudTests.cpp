// The simulated mushroom cloud against exact answers, and against what is known of real ones.
#include "ImpactCore/Cloud.h"
#include "ImpactCore/Nuclear.h"
#include "ImpactCore/Simulation.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace impact;

static int failures = 0;
static int checks = 0;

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

static double wind(const CloudFlow &flow)
{
    double most = 0;
    for (int k = 0; k < flow.layers(); ++k)
        for (int i = 0; i < flow.columns(); ++i)
        {
            const CloudFlow::Cell c = flow.cell(i, k);
            most = std::max<double>(most, std::hypot(c.outwards, c.up));
        }
    return most;
}

// Air at rest has to stay at rest, damp or dry, and make no clouds of its own.
static void still()
{
    for (const double damp : {0.0, 0.77, 0.95})
    {
        CloudFlow flow(200, 64, damp);
        for (int i = 0; i < 400; ++i)
        {
            flow.step(5);
            if (i == 200)
                flow.settle(800);
        }
        const CloudFlow::Totals t = flow.totals();
        truth("still air: no wind", wind(flow) < 0.01);
        truth("still air: no fog", t.dropsKg == 0 && t.dustKg == 0);
        near("still air: warm at the ground", flow.cell(3, 0).kelvin, 288.15 - 0.0065 * 100, 1e-3);
    }
}

// A strong explosion in even air: Taylor (1950) and Sedov (1959) have R = 1.033 (E t^2 / density)^(1/5) for the shock.
static void shock()
{
    const double energy = 4.184e12, high = 85;
    CloudFlow flow(1, 128, 0);
    flow.add(high, 1.5, energy, 1, 0);
    const double before = flow.totals().energyJ;
    near("explosion: all of the energy is there", before, energy, 1e-4);
    while (flow.seconds() < 0.008)
        flow.step(0.008 - flow.seconds() + 1e-9);
    const int level = static_cast<int>(high);
    int front = 0;
    for (int i = 0; i < flow.columns(); ++i)
        if (flow.cell(i, level).overpressurePa > flow.cell(front, level).overpressurePa)
            front = i;
    const double want = 1.033 * std::pow(energy * 0.008 * 0.008 / 1.215, 0.2);
    std::printf("shock: at %d m, theory %.1f m\n", front, want);
    near("explosion: how far the shock is", front + 0.5, want, 0.04);
    // Upwards and downwards as far as sideways.
    int top = 0;
    for (int k = level; k < flow.layers(); ++k)
        if (flow.cell(0, k).overpressurePa > flow.cell(0, level + top).overpressurePa)
            top = k - level;
    near("explosion: as far up as sideways", top, front, 0.05);
    const CloudFlow::Totals t = flow.totals();
    near("explosion: energy kept", t.energyJ, before, 1e-3);
    near("explosion: smoke kept", t.smokeKg, 1, 1e-4);
}

// How much of the nitric oxide turns brown.
static void brown()
{
    // A thousandth of it in air at 25 °C and one atmosphere, by hand: 2.46e25 molecules in a cubic metre, 1.95e-50 m6/s, so half of it is left after 201 s.
    BrownGas gas{1};
    for (int i = 0; i < 201; ++i)
        gas.wait(1, 298.15, 0.2095 * 2.4614e25, 2.4614e22);
    near("brown: half of it", gas.share, 0.5, 0.01);
    for (int i = 0; i < 402; ++i)
        gas.wait(1, 298.15, 0.2095 * 2.4614e25, 2.4614e22);
    near("brown: three quarters after three times as long", gas.share, 0.75, 0.01);
    BrownGas hot{1};
    hot.wait(1000, 1500, 5e24, 2.5e22);
    near("brown: none in fire", hot.share, 0, 0);

    const auto after = [](double yieldKt, double heightM) {
        NuclearScenario s;
        s.yieldKt = yieldKt, s.burstHeightM = heightM;
        const CloudCause cause = CloudCause::fromNuclear(Nuclear(s));
        CloudRun run(cause, 64, 2);
        run.wait();
        const auto film = run.film();
        const std::size_t f = static_cast<std::size_t>(film->frameAt(120) + 0.5);
        const CloudFilm::Frame &now = film->frames[f];
        double kg = 0;
        for (int k = 0; k < CloudFilm::kRows; ++k)
            for (int i = 0; i < CloudFilm::kColumns; ++i)
            {
                const double wide = now.radiusM / CloudFilm::kColumns;
                kg += static_cast<double>(film->matter[(f * CloudFilm::kRows + static_cast<std::size_t>(k)) * CloudFilm::kColumns + static_cast<std::size_t>(i)][2]) * 2 * 3.14159265 * (i + 0.5) * wide * wide * (now.topM - now.baseM) / CloudFilm::kRows;
            }
        return kg / BrownGas{cause.oxides, 1}.kg();
    };
    const double low = after(300, 1500), top = after(300, 45e3);
    truth("brown: a hundredth or two after two minutes", low > 0.008 && low < 0.04);
    truth("brown: next to nothing high up, where the air is thin", top < 0.01 * low);
}

// What the front end relies on.
static void film()
{
    NuclearScenario s;
    s.yieldKt = 20;
    s.burstHeightM = 500;
    CloudRun run(CloudCause::fromNuclear(Nuclear(s)), 64);
    run.wait();
    const auto film = run.film();
    truth("film: finished", film && run.progress().finished);
    if (!film)
        return;
    const std::size_t points = static_cast<std::size_t>(CloudFilm::kColumns * CloudFilm::kRows * CloudFilm::kFrames);
    truth("film: complete", film->frames.size() == CloudFilm::kFrames && film->matter.size() == points && film->motion.size() == points);
    bool steady = true, sound = true;
    for (std::size_t i = 1; i < film->frames.size(); ++i)
    {
        const CloudFilm::Frame &a = film->frames[i - 1], &b = film->frames[i];
        steady &= b.seconds > a.seconds && b.radiusM >= 0.89 * a.radiusM && b.topM >= 0.96 * a.topM && b.baseM <= a.baseM;
    }
    for (const auto *list : {&film->matter, &film->motion})
        for (const CloudFilm::Point &p : *list)
            for (const float v : p)
                sound &= std::isfinite(v);
    truth("film: no jumps", steady);
    truth("film: only numbers", sound);
    near("film: ends when it should", film->frames.back().seconds, CloudRun::kUntil, 1e-6);
    for (const double at : {3.0, 17.25, 46.9})
        near("film: a moment and its place", film->frameAt(std::exp((1 - at + std::floor(at)) * std::log(film->frames[static_cast<std::size_t>(at)].seconds) + (at - std::floor(at)) * std::log(film->frames[static_cast<std::size_t>(at) + 1].seconds))), at, 1e-6);
    near("film: before it", film->frameAt(0), 0, 0);
    near("film: after it", film->frameAt(1e6), CloudFilm::kFrames - 1, 0);

    // Dug out of a crater, and so with far more dust.
    s.burstHeightM = 0;
    truth("cause: dust from a crater", CloudCause::fromNuclear(Nuclear(s)).dustKg > 1e6);
    CloudRun stopped(CloudCause::fromNuclear(Nuclear(s)));
    stopped.cancel();
    stopped.wait();
    truth("cause: stopped", !stopped.film() && !stopped.progress().finished);
}

static std::shared_ptr<const CloudFilm> cloudOf(double kt, double heightM, int columns, double latitudeDeg, double longitudeDeg)
{
    NuclearScenario s;
    s.yieldKt = kt;
    s.burstHeightM = heightM;
    CloudCause cause = CloudCause::fromNuclear(Nuclear(s));
    cause.damp = dampAt(latitudeDeg, longitudeDeg);
    CloudRun run(cause, columns);
    run.wait();
    std::printf("%.0f kt at %.0f m: %.1f s of work\n", kt, heightM, run.progress().workSeconds);
    return run.film();
}

static void fogs()
{
    // A white dome of fog behind the shock where the air is damp, for a moment. Bikini 1946, 23 kt at 520 ft: from 1 to 2 s
    // until "another second or so" later, [GD] Sec. 2.50. This one lasts about 4 s.
    const auto fog = [](const CloudFilm &film, bool last) {
        double at = 0;
        for (const CloudFilm::Frame &f : film.frames)
            if (f.fogRadiusM > 0 && (last || at == 0))
                at = f.seconds;
        return at;
    };
    const auto able = cloudOf(23, 520 * 0.3048, 96, 11.6, 165.4), desert = cloudOf(23, 520 * 0.3048, 96, 25, 20);
    std::printf("fog from %.1f to %.1f s\n", fog(*able, false), fog(*able, true));
    near("damp air: fog appears, s", fog(*able, false), 1.5, 0.33);
    truth("damp air: and goes", fog(*able, true) < 7);
    truth("dry air: none", fog(*desert, true) == 0);
}

static void small()
{
    // Tumbler-Snapper Dog, 19 kt, 1040 ft up over Nevada: its cloud went to 44,000 ft above the sea, and the ground
    // there is at 4193 ft. DASA 1251 volume I. This is one of the worst of those in EvidenceTests.cpp, and a quarter too low.
    const auto film = cloudOf(19, 1040 * 0.3048, 96, 37, -116);
    double top = 0;
    for (const CloudFilm::Frame &f : film->frames)
        top = std::max(top, f.cloudTopM);
    std::printf("Snapper Dog: %.0f m\n", top);
    near("19 kt: height of the cloud", top, (44000 - 4193) * 0.3048, 0.26);
}

static void large()
{
    // How the cloud of a megaton climbs: Glasstone & Dolan (1977), Table 2.12.
    const auto film = cloudOf(1000, 2000, 128, 11.6, 165.4);
    for (const auto &[seconds, miles] : {std::pair{42.0, 4.0}, {66.0, 6.0}, {150.0, 10.0}, {228.0, 12.0}})
    {
        const CloudFilm::Frame f = film->between(film->frameAt(seconds));
        std::printf("1 Mt after %3.0f s: %.1f km, known %.1f km\n", seconds, f.cloudTopM / 1000, miles * 1.609);
        near("1 Mt: height after " + std::to_string(static_cast<int>(seconds)) + " s", f.cloudTopM, miles * 1609, 0.18);
    }
    // And how wide it is once it has stopped: their Fig. 2.16.
    const CloudFilm::Frame f = film->between(film->frameAt(350));
    std::printf("1 Mt after 350 s: %.1f km wide\n", 2 * f.cloudRadiusM / 1000);
}

// The largest there are, on a coarse grid. They swing back and must not bounce, and their waves reach very thin air.
static void huge()
{
    for (const double megatons : {5.0, 50.0})
    {
        const auto film = cloudOf(1000 * megatons, 4000, 64, 11.6, 165.4);
        const std::string name = std::to_string(static_cast<int>(megatons)) + " Mt";
        double highest = 0, lowest = 1e9, widest = 0;
        bool sound = film->frames.size() == static_cast<size_t>(CloudFilm::kFrames), calm = true;
        for (const CloudFilm::Frame &f : film->frames)
        {
            sound &= std::isfinite(f.hottestK) && f.hottestK > 150 && f.cloudTopM > 0;
            if (f.seconds < 150)
                continue;
            highest = std::max(highest, f.cloudTopM);
            lowest = f.cloudTopM > highest - 1 ? 1e9 : std::min(lowest, f.cloudTopM);
            calm &= f.cloudTopM < lowest + 2.1 * f.cellM && f.cloudRadiusM > 0.95 * widest;
            widest = std::max(widest, f.cloudRadiusM);
        }
        for (const std::vector<CloudFilm::Point> *all : {&film->matter, &film->motion})
            for (const CloudFilm::Point &p : *all)
                for (const float v : p)
                    sound &= std::isfinite(v);
        std::printf("%s: %.1f km high, %.1f km after it sank back, %.0f km wide\n", name.c_str(), highest / 1000, film->frames.back().cloudTopM / 1000, 2 * widest / 1000);
        truth(name + ": there is a cloud to the end", sound);
        truth(name + ": sinks back and only spreads", calm && film->frames.back().cloudTopM < highest);
    }
}

// An asteroid makes a cloud if it leaves enough heat in the air, on its way down or where it strikes.
static void asteroid()
{
    Scenario s;
    s.diameterM = 70, s.densityKgM3 = 7800, s.speedMps = 24000, s.angleDeg = 45;
    const Simulation run(s);
    const auto cause = CloudCause::fromImpact(run);
    truth("70 m of iron: a cloud", cause.has_value());
    if (cause)
    {
        near("half of the energy at the ground", cause->energyJ, 0.5 * run.summary().surfaceEnergyJ, 1e-9);
        truth("with dust from its crater", cause->dustKg > 0 && cause->craterM > 100 && !cause->water && cause->heightM == 0);
        near("and what it was made of", cause->rockKg, run.summary().massKg, 1e-9);
        // What it lost on the way, less what shone away.
        const double lost = run.summary().entryEnergyJ - run.summary().surfaceEnergyJ, left = cause->allJ() - cause->energyJ;
        truth("less heat on the way than it lost there", left > 0.5 * lost && left < lost);
        truth("from the ground up", !cause->way.empty() && cause->way.front().heightM < 1000 && std::ranges::is_sorted(cause->way, {}, &CloudCause::Heat::heightM));
    }
    s.waterDepthM = 4000;
    const auto sea = CloudCause::fromImpact(Simulation(s));
    truth("at sea: over water", sea && sea->water);
    s.waterDepthM = 0, s.speedMps = 13000;
    const auto slow = CloudCause::fromImpact(Simulation(s));
    truth("too slow to turn rock into gas: only the heat of its way down", slow && slow->energyJ == 0 && !slow->way.empty());
    s.speedMps = 24000, s.diameterM = 2000, s.densityKgM3 = 2700;
    truth("two kilometres: as well", CloudCause::fromImpact(Simulation(s)).has_value());
    s.diameterM = 4000;
    truth("too big for flat ground: none", !CloudCause::fromImpact(Simulation(s)));
    // Boslough (2015): no plume at Chelyabinsk, whose heat was spread along a flat path, but one is expected at Tunguska.
    const auto real = [](const char *id) { return Simulation(std::ranges::find_if(presets(), [id](const Preset &p) { return std::string_view(p.id) == id; })->scenario); };
    truth("Chelyabinsk: none", !CloudCause::fromImpact(real("chelyabinsk")));
    const Simulation forest = real("tunguska");
    const auto burst = CloudCause::fromImpact(forest);
    truth("Tunguska: a cloud from the air alone", burst && burst->energyJ == 0 && burst->dustKg == 0 && burst->craterM == 0);
    if (!burst)
        return;
    near("that starts on the path", burst->leanAt(30e3, 30e3), 1 / std::tan(forest.scenario().angleDeg * 3.14159265358979 / 180), 1e-9);
    near("and gets steeper as it rises", burst->leanAt(30e3, 90e3), burst->lean / 3, 1e-9);
    const double lost = forest.summary().entryEnergyJ;
    truth("less heat than all of its energy", burst->allJ() > 0.5 * lost && burst->allJ() < lost);
    CloudRun rising(*burst, 64);
    rising.wait();
    const auto film = rising.film();
    truth("a film", film != nullptr);
    if (!film)
        return;
    const auto highest = std::ranges::max_element(film->frames, {}, &CloudFilm::Frame::smokeMiddleM);
    std::printf("Tunguska: middle from %.0f km to %.0f km after %.0f s, top %.0f km\n", film->frames.front().smokeMiddleM / 1e3, highest->smokeMiddleM / 1e3, highest->seconds,
                std::ranges::max(film->frames, {}, &CloudFilm::Frame::cloudTopM).cloudTopM / 1e3);
    // Bright nights over Europe came from dust above 50 km or so, where the Sun still shone. The published simulations throw it higher than ours.
    truth("high above the weather", highest->smokeMiddleM > 35e3 && highest->smokeMiddleM < 300e3);
}

// Asteroids of 240 to 1.8 million megatons throw their cloud out of the atmosphere. It rises like a ball, falls back, and spreads out where the
// air stops it. Nothing holds it up there, so a ball thrown as fast is the measure: it gets v^2 / 2 g high, and is back after 2 v / g.
static void plume()
{
    const struct
    {
        const char *name;
        double diameterM, densityKgM3, speedMps, leastM, mostM;
    } cases[] = {{"piece of a comet", 500, 500, 11100, 200e3, 800e3}, {"half a kilometre", 500, 2700, 20000, 500e3, 1500e3}, {"a kilometre", 1000, 2700, 20000, 800e3, 1e7}, {"three kilometres", 3000, 2700, 20000, 800e3, 1e7}};
    for (const auto &c : cases)
    {
        Scenario s;
        s.diameterM = c.diameterM, s.densityKgM3 = c.densityKgM3, s.speedMps = c.speedMps, s.angleDeg = 45;
        const auto cause = CloudCause::fromImpact(Simulation(s));
        truth("a cloud", cause.has_value());
        if (!cause)
            continue;
        CloudRun run(*cause, 64);
        run.wait();
        const auto film = run.film();
        truth("a whole film", film && static_cast<int>(film->frames.size()) == CloudFilm::kFrames);
        if (!film)
            continue;
        bool sound = true;
        for (const std::vector<CloudFilm::Point> *all : {&film->matter, &film->motion})
            for (const CloudFilm::Point &p : *all)
                for (const float x : p)
                    sound &= std::isfinite(x);
        truth("nothing that is not a number", sound);
        const auto highest = std::ranges::max_element(film->frames, {}, &CloudFilm::Frame::smokeMiddleM);
        const double top = std::ranges::max(film->frames, {}, &CloudFilm::Frame::cloudTopM).cloudTopM;
        const CloudFilm::Frame &last = film->frames.back();
        std::printf("%s: up to %.0f km, its middle to %.0f km after %.0f s, and %.0f km high and %.0f km wide after %.0f s\n", c.name, top / 1e3, highest->smokeMiddleM / 1e3, highest->seconds, last.smokeMiddleM / 1e3, 2 * last.cloudRadiusM / 1e3, last.seconds);
        truth("out of the atmosphere", top > c.leastM && top < c.mostM);
        truth("and back", last.smokeMiddleM < 0.8 * highest->smokeMiddleM);
        // The hot air goes on to push it for a while, so it takes longer than the ball. What leaves the box for good makes it seem shorter.
        const double ball = std::sqrt(2 * highest->smokeMiddleM / 9.81);
        if (c.diameterM <= 1000) // Of a larger one most is soon above the box.
            truth("about as long as a ball takes to its height, up to twice", highest->seconds > 0.8 * ball && highest->seconds < 2 * ball);
        truth("wider and wider", last.cloudRadiusM > 1.5 * highest->smokeMiddleM);
        // Hot air more than 100 km up is too thin to be seen, or it would hide the stars.
        for (std::size_t f = 0; f < film->frames.size(); ++f)
            for (std::size_t row = 0; row < CloudFilm::kRows; ++row)
                if (const CloudFilm::Frame &at = film->frames[f]; at.seconds > 100 && at.baseM + (static_cast<double>(row) + 0.5) / CloudFilm::kRows * (at.topM - at.baseM) > 100e3 + 3 * at.cellM)
                    for (std::size_t i = 0; i < CloudFilm::kColumns; ++i)
                        sound &= film->matter[(f * CloudFilm::kRows + row) * CloudFilm::kColumns + i][3] < 900;
        if (c.diameterM <= 1000) // The gas of a larger one is so much that it is still thick up there.
            truth("no glow where there is hardly any air", sound);
        // Under it, it is dark. Before it comes, and where it never does, it is not. With the Sun low on the far side it is dark sooner.
        const UnderCloud early = film->shadeAt(2, 300e3, 45, 0), under = film->shadeAt(600, 100e3, 45, 0), far = film->shadeAt(600, 5000e3, 45, 0), behind = film->shadeAt(60, 150e3, 20, 180), beside = film->shadeAt(60, 150e3, 20, 0);
        std::printf("light after 10 minutes 100 km away %.2g, horizon %.2g; after one minute 150 km away %.2g with the Sun behind it and %.2g if not\n", under.all(), under.horizon, behind.all(), beside.all());
        truth("daylight before it comes", early.all() > 0.9);
        truth("and far from it", far.all() > 0.99 && far.horizon > 0.99);
        truth("dark under it", under.all() < 0.05);
        truth("dark sooner where the Sun is behind it", behind.all() < 0.3 && (beside.all() > 0.8 || (c.diameterM > 1000 && beside.all() > behind.all())));
    }
}

// Runs everything, or only the group named on the command line.
// Hansen (1959), NASA TR R-50, Table IV: air in equilibrium, by pressure (atm) and temperature. His Z is particles for every molecule of cold air,
// his E is the energy in units of Z R T.
static void glow()
{
    struct Row
    {
        double kelvin, atmospheres, z, energy;
    };
    for (const Row r : {Row{5000, 0.01, 1.358, 9.10}, Row{5000, 0.0001, 1.908, 21.5}, Row{8000, 0.01, 2.046, 17.32}, Row{8000, 0.0001, 2.446, 26.2}, Row{10000, 0.01, 2.462, 22.3}, Row{10000, 0.001, 3.202, 35.6}, Row{10000, 0.0001, 3.844, 47.1}, Row{15000, 0.1, 3.770, 32.8}})
    {
        const double kgM3 = 101325 * r.atmospheres * 0.028965 / (r.z * 8.314462 * r.kelvin);
        const HotAir air = HotAir::of(r.energy * 287.05 * r.kelvin, kgM3);
        near("hot air: temperature", air.kelvin, r.kelvin, 0.04);
        if (r.z > 2.4) // no molecules left, so what there is more than two atoms are electrons
            near("hot air: electrons", air.electrons, r.z / 2 - 1, 0.09);
    }
    // Between two pictures nothing gets mixed up.
    CloudFilm two;
    two.frames = {{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15}, {3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17}};
    const CloudFilm::Frame half = two.between(0.5);
    truth("halfway between two pictures", half.seconds == 2 && half.hottestK == 8 && half.thinK == 9 && half.fogRadiusM == 10 && half.smokeMiddleM == 14 && half.cellM == 15 && half.footM == 16);
    near("warm air is a perfect gas", HotAir::of(2.5 * 287.05 * 400, 1).kelvin, 400, 0.01);
    const HotAir white = HotAir::of(1.0e8, 1.1e-5), dull = HotAir::of(1.0e7, 1.1e-5);
    truth("a body of it never looks hotter than it is", white.looksK(1e9) <= white.kelvin && white.looksK(1e9) > 0.99 * white.kelvin);
    truth("and the thinner it is the duller", white.looksK(1e5) < white.looksK(1e6) && white.looksK(1e5) > 3000 && dull.looksK(1e5) < 900);
}

// The two large bombs that the USA set off high above Johnston Island in 1958, of 3.8 Mt each. [GD] Sec. 2.56 has the width of the first fireball, and
// Hoerlin (1976), Los Alamos report LA-6405, pp. 17 and 21, where the debris went.
static void high()
{
    const auto shot = [](double heightM) {
        NuclearScenario s;
        s.yieldKt = 3800, s.burstHeightM = heightM;
        CloudRun run(CloudCause::fromNuclear(Nuclear(s)), 128);
        run.wait();
        return run.film();
    };
    const auto teak = shot(76800), orange = shot(43000);
    near("Teak: 18 miles wide after 3.5 s", 2 * teak->between(teak->frameAt(3.5)).cloudRadiusM, 18 * 1609.344, 0.15);
    // It was 400 km up after five minutes. This gets twice as high, for nothing here stands for the magnetic field that slowed the real one down.
    const double middle = teak->between(teak->frameAt(300)).smokeMiddleM;
    truth("Teak: its debris rises hundreds of kilometres", middle > 400e3 && middle < 1000e3);
    double top = 0;
    for (const auto &f : orange->frames)
        top = std::max(top, f.smokeTopM);
    truth("Orange: its debris rises to 150 to 250 km", top > 150e3 && top < 250e3);
}

int main(int argc, char **argv)
{
    const struct
    {
        const char *name;
        void (*run)();
    } groups[] = {{"still", still}, {"shock", shock}, {"film", film}, {"brown", brown}, {"fogs", fogs}, {"small", small}, {"large", large}, {"huge", huge}, {"asteroid", asteroid}, {"plume", plume}, {"glow", glow}, {"high", high}};
    for (const auto &g : groups)
        if (argc < 2 || std::string(argv[1]) == g.name)
            g.run();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures || !checks ? 1 : 0;
}
