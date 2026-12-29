#include "ImpactCore/Report.h"
#include "ImpactCore/Splash.h"
#include "ImpactCore/Zones.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <utility>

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

static const Scenario &preset(const std::string &id)
{
    for (const Preset &p : presets())
        if (id == p.id)
            return p.scenario;
    std::printf("missing preset %s\n", id.c_str());
    std::exit(2);
}

// Collins et al. (2005) Table 6: effects 200 km from three impacts at 20 km/s and 45 degrees. All but the air blast and
// how often it happens, which come from newer work.
static void table6()
{
    const double r = 200e3;
    {
        const Simulation s({40, 8000, 20000, 45, 2500, 0, 0});
        const Effects e = s.effectsAt(r);
        near("iron: speed lost", 1 - s.summary().finalSpeedMps / 20000, 0.50, 0.04);
        near("iron: energy", s.summary().surfaceEnergyJ, 1.3e16, 0.06);
        near("iron: crater", s.summary().craterDiameterM.best, 1200, 0.05);
        truth("iron: simple crater", !s.summary().complexCrater);
        truth("iron: no fireball", s.summary().fireballRadiusM == 0);
        near("iron: magnitude", s.summary().seismicMagnitude.best, 4.9, 0.02);
        // The table divides distance by the speed of sound. This model lets the early shock outrun sound.
        truth("iron: blast slightly ahead of sound", e.blastArrivalSeconds < 606 && e.blastArrivalSeconds > 606 * 0.97);
        near("iron: seismic arrival", e.seismicArrivalSeconds, 40, 0.001);
        truth("iron: ejecta blocked", e.ejectaThicknessM == 0);
        truth("iron: ejecta blanket near the rim", s.effectsAt(1000).ejectaThicknessM > 1);
    }
    {
        const Simulation s({1750, 2700, 20000, 45, 2750, 0, 0});
        const Effects e = s.effectsAt(r);
        near("Ries: energy", s.summary().surfaceEnergyJ, 1.5e21, 0.02);
        near("Ries: crater", s.summary().craterDiameterM.best, 23700, 0.02);
        truth("Ries: complex crater", s.summary().complexCrater);
        near("Ries: fireball", s.summary().fireballRadiusM, 23000, 0.02);
        near("Ries: peak radiation", s.summary().fireballPeakSeconds, 1.2, 0.05);
        near("Ries: exposure", e.thermalExposureJm2.best, 14.8e6, 0.03);
        near("Ries: irradiation", s.summary().irradiationSeconds, 300, 0.02);
        near("Ries: magnitude", s.summary().seismicMagnitude.best, 8.3, 0.01);
        near("Ries: ejecta arrival", e.ejectaArrivalSeconds, 206, 0.01);
        // Eq. 47 as printed gives about 15% less than the paper's own table.
        near("Ries: ejecta", e.ejectaThicknessM, 0.09, 0.20);
        near("Ries: fragments", e.ejectaFragmentM, 0.024, 0.05);
    }
    {
        const Simulation s({18000, 2700, 20000, 45, 2750, 0, 0});
        const Effects e = s.effectsAt(r);
        near("Chicxulub: energy", s.summary().surfaceEnergyJ, 1.65e24, 0.01);
        near("Chicxulub: crater", s.summary().craterDiameterM.best, 186000, 0.01);
        near("Chicxulub: fireball", s.summary().fireballRadiusM, 236000, 0.01);
        near("Chicxulub: magnitude", s.summary().seismicMagnitude.best, 10.4, 0.01);
        near("Chicxulub: ejecta", e.ejectaThicknessM, 137, 0.20);
    }
}

// Glazachev et al. (2021), Fig. 4: how far from the centre the lines of equal pressure of their formula run, read off
// the two maps to about 1 km.
static void blastLaw()
{
    const double side = std::acos(-1.0) / 2, back = 2 * side, front = 0;
    const struct
    {
        const char *name;
        Scenario rock;
        double atm, bearing, km;
    } lines[] = {{"30 m stone, 0.01 atm to the side", {30, 3320, 20000, 45, 2500, 0, 0}, 0.01, side, 77},
                 {"30 m stone, 0.01 atm behind", {30, 3320, 20000, 45, 2500, 0, 0}, 0.01, back, 61},
                 {"30 m stone, 0.01 atm ahead", {30, 3320, 20000, 45, 2500, 0, 0}, 0.01, front, 61},
                 {"30 m stone, 0.02 atm to the side", {30, 3320, 20000, 45, 2500, 0, 0}, 0.02, side, 49},
                 {"30 m stone, 0.05 atm to the side", {30, 3320, 20000, 45, 2500, 0, 0}, 0.05, side, 24},
                 {"1 km comet, 1 atm to the side", {1000, 1000, 50000, 45, 2500, 0, 0}, 1, side, 95},
                 {"1 km comet, 1 atm ahead", {1000, 1000, 50000, 45, 2500, 0, 0}, 1, front, 73},
                 {"1 km comet, 2 atm to the side", {1000, 1000, 50000, 45, 2500, 0, 0}, 2, side, 61},
                 {"1 km comet, 2 atm behind", {1000, 1000, 50000, 45, 2500, 0, 0}, 2, back, 84},
                 {"1 km comet, 2 atm ahead", {1000, 1000, 50000, 45, 2500, 0, 0}, 2, front, 46}};
    for (const auto &l : lines)
        near(l.name, Simulation(l.rock).radiusOfOverpressure(l.atm * 101325, l.bearing) / 1000, l.km, 0.025);

    for (const double d : {5.0, 19.8, 60.0, 90.0, 300.0, 20000.0})
        for (const double angle : {10.0, 45.0, 80.0, 90.0})
        {
            const Simulation s({d, 3000, 19000, angle, 2500, 0, 0});
            // The circle has as much inside as the oval, both ways of asking agree, and left is like right.
            const double most = s.blast().pressure(0);
            for (const double pressure : {0.02 * most, 0.3 * most})
            {
                const double round = s.blast().reach(pressure);
                double area = 0;
                bool agree = true;
                for (int i = 0; i < 720; ++i)
                {
                    const double bearing = 2 * back * (i + 0.5) / 720, share = s.blast().share(bearing), r = s.blast().reach(pressure, share);
                    area += r * r / 720;
                    agree = agree && std::abs(s.blast().share(-bearing) - share) < 1e-9 * share &&
                            (r <= 0 || r > 2e7 || std::abs(s.blast().pressure(r, share) - pressure) < 1e-6 * pressure);
                }
                truth("blast: reach turns pressure round, and left is like right", agree);
                if (round < 5e6)
                    near("blast: same area", area, round * round, round > 3 * s.blast().heightM ? 0.001 : 0.35);
            }
            if (angle == 90)
                near("blast: round if it falls straight down", s.blast().side, s.blast().front, 1e-9);
        }

    // No jumps: a little more of an asteroid never makes for much more or less blast. And more of it reaches further.
    double last = 0;
    bool smooth = true;
    for (double d = 10; d < 400; d *= 1.01)
    {
        const double r = Simulation({d, 3000, 17000, 45, 2500, 0, 0}).radiusOfOverpressure(kWindowBreakPa);
        smooth = smooth && (last == 0 || (r > last && r < 1.04 * last));
        last = r;
    }
    truth("blast: grows smoothly with size", smooth);
}

// The paper's worked airburst: 75 m stony body, breakup near 66 km, burst near 5 km. It does not state the speed;
// 17 km/s is the program's usual default.
static void paperAirburst()
{
    const Simulation s({75, 2000, 17000, 45, 2500, 0, 0});
    truth("airburst: outcome", s.summary().outcome == Outcome::Airburst);
    near("airburst: breakup", s.summary().breakupAltitudeM, 66000, 0.02);
    near("airburst: burst", s.summary().burstAltitudeM, 5000, 0.10);
    truth("airburst: no crater", s.summary().craterDiameterM.high == 0 && s.groundHeight(0, 1e4) == 0);
    truth("airburst: no seismic claim", !s.summary().hasSeismic);
}

// Integrate the drag equation (Eq. 7) step by step and compare with the closed forms.
static void entryMatchesIntegration()
{
    const Scenario cases[] = {{40, 8000, 20000, 45, 2500, 0, 0},
                              {75, 2000, 17000, 45, 2500, 0, 0},
                              {300, 2600, 20000, 30, 2500, 0, 0},
                              {20, 7800, 14000, 70, 2500, 0, 5e8}};
    for (const Scenario &c : cases)
    {
        const Simulation s(c);
        const double bottom = s.summary().burstAltitudeM;
        const double sine = std::sin(c.angleDeg * std::acos(-1.0) / 180);
        const int n = 200000;
        const double dz = (150e3 - bottom) / n;
        double logSpeed = std::log(c.speedMps);
        for (int i = 0; i < n; ++i)
        {
            const double z = 150e3 - (i + 0.5) * dz;
            const double w = s.widthAt(z);
            logSpeed -= dz * 3 * std::exp(-z / 8000) * 2 * w * w / (4 * c.densityKgM3 * std::pow(c.diameterM, 3) * sine);
        }
        near("entry: closed form vs integration", s.speedAt(bottom), std::exp(logSpeed), 0.002);
    }
}

// Eq. 11 is a fit to Eq. 10; confirm breakup really is where ram pressure meets strength.
static void breakupBalance()
{
    for (double d : {20.0, 60.0, 200.0, 800.0})
        for (double rho : {1500.0, 3000.0, 7800.0})
        {
            const Simulation s({d, rho, 18000, 45, 2500, 0, 0});
            if (!s.summary().breaksUp)
                continue;
            const double z = s.summary().breakupAltitudeM;
            const double ram = std::exp(-z / 8000) * std::pow(s.speedAt(z), 2);
            near("breakup: ram pressure equals strength", ram, s.summary().strengthPa, 0.10);
        }
}

// Order-of-magnitude checks against real events.
static void observedEvents()
{
    const Simulation chelyabinsk(preset("chelyabinsk"));
    truth("Chelyabinsk: airburst", chelyabinsk.summary().outcome == Outcome::Airburst);
    near("Chelyabinsk: about 500 kt", chelyabinsk.summary().entryEnergyMt, 0.5, 0.25);
    truth("Chelyabinsk: bursts at 20-40 km",
          chelyabinsk.summary().burstAltitudeM > 20e3 && chelyabinsk.summary().burstAltitudeM < 40e3);

    // Brown et al. (2013) inferred 3.2 +/- 0.6 kPa from broken windows in the city, 40 km to the side of the path. Ask
    // only for a factor of two.
    const double side = std::acos(-1.0) / 2, chelyabinskPa = chelyabinsk.overpressureAt(40e3, side);
    truth("Chelyabinsk: overpressure within 2x of measured", chelyabinskPa > 1600 && chelyabinskPa < 6400);
    const double windows = chelyabinsk.radiusOfOverpressure(kWindowBreakPa, side);
    truth("Chelyabinsk: breaks windows tens of km away, not hundreds", windows > 40e3 && windows < 150e3);

    const Simulation tunguska(preset("tunguska"));
    truth("Tunguska: airburst", tunguska.summary().outcome == Outcome::Airburst);
    truth("Tunguska: 3-20 Mt", tunguska.summary().entryEnergyMt > 3 && tunguska.summary().entryEnergyMt < 20);
    truth("Tunguska: bursts at 5-15 km",
          tunguska.summary().burstAltitudeM > 5e3 && tunguska.summary().burstAltitudeM < 15e3);

    const Simulation barringer(preset("barringer"));
    near("Meteor Crater: 1.2 km", barringer.summary().craterDiameterM.best, 1200, 0.10);
}

static void water()
{
    Scenario c{500, 3000, 20000, 45, 2700, 0, 0};
    const Simulation land(c);
    c.waterDepthM = 4000;
    const Simulation sea(c);
    // Eq. 65 by hand: exp(-3 * 1000 * 0.877 * 4000 / (2 * 3000 * 500 * sin 45)) = 0.00699
    near("water: seafloor speed", std::sqrt(sea.summary().groundEnergyJ / sea.summary().surfaceEnergyJ), 0.00699, 0.01);
    truth("water: smaller crater in rock", sea.summary().craterDiameterM.best < land.summary().craterDiameterM.best);
    near("water: blast unchanged", sea.overpressureAt(50e3), land.overpressureAt(50e3), 1e-9);
    truth("water: tsunami limit disclosed", std::any_of(sea.summary().notes.begin(), sea.summary().notes.end(),
        [](const std::string &n) { return n.find("sunami") != std::string::npos; }));
}

static bool sane(double v) { return std::isfinite(v) && v >= 0; }

// The sliders can reach any of these, so nothing may blow up or go negative.
static void sweep()
{
    bool ok = true;
    for (double d : {1.0, 10.0, 55.0, 160.0, 999.0, 1001.0, 12000.0, 500000.0})
        for (double rho : {500.0, 1000.0, 3300.0, 8000.0})
            for (double v : {5000.0, 11200.0, 20000.0, 72000.0})
                for (double a : {5.0, 45.0, 90.0})
                    for (double w : {0.0, 50.0, 8000.0})
                    {
                        const Scenario c{d, rho, v, a, 2500, w, 0};
                        truth("sweep: valid", validate(c).empty());
                        const Simulation s(c);
                        const Summary &m = s.summary();
                        bool good = sane(m.finalSpeedMps) && m.finalSpeedMps <= v * 1.0001 && sane(m.craterDiameterM.best) &&
                                    sane(m.craterDepthM) && sane(m.fireballRadiusM) && sane(m.burstAltitudeM) &&
                                    m.surfaceEnergyJ <= m.entryEnergyJ * 1.001 && m.groundEnergyJ <= m.surfaceEnergyJ * 1.0001;
                        double lastTime = -1, lastPressure = std::numeric_limits<double>::infinity();
                        for (double r = 0; r < 2.0e7; r = r * 1.7 + 100)
                        {
                            const Effects e = s.effectsAt(r);
                            good = good && sane(e.overpressurePa) && sane(e.windMps) && sane(e.thermalExposureJm2.best) &&
                                   sane(e.ejectaThicknessM) && sane(e.ejectaArrivalSeconds) && sane(e.ejectaFragmentM) &&
                                   e.blastArrivalSeconds >= lastTime && std::isfinite(s.groundHeight(r, 1e6));
                            good = good && e.overpressurePa <= lastPressure;
                            lastTime = e.blastArrivalSeconds;
                            lastPressure = e.overpressurePa;
                        }
                        double lastBlast = 0;
                        for (double t : {-1e4, -5.0, 0.0, 0.5, 30.0, 600.0, 1e5})
                        {
                            const Frame f = s.frameAt(t);
                            good = good && sane(f.impactor.altitudeM) && sane(f.impactor.speedMps) && f.blastRadiusM >= lastBlast &&
                                   sane(f.fireballRadiusM) && sane(f.ejectaRadiusM);
                            lastBlast = f.blastRadiusM;
                        }
                        if (!good && ok)
                            std::printf("  first bad case: d=%g rho=%g v=%g a=%g w=%g\n", d, rho, v, a, w);
                        ok = ok && good;
                    }
    truth("sweep: finite, ordered and energy-conserving", ok);
}

static void timeAndShape()
{
    const Simulation s(preset("ries"));
    const Summary &m = s.summary();
    near("frame: blast front matches arrival time", s.frameAt(s.blastArrival(80e3)).blastRadiusM, 80e3, 0.005);
    near("shape: rim height", s.groundHeight(m.craterDiameterM.best / 2, 1e6), m.rimHeightM, 0.02);
    double lowest = 0;
    for (double r = 0; r < m.craterDiameterM.best / 2; r += 50)
        lowest = std::min(lowest, s.groundHeight(r, 1e6));
    near("shape: depth", m.rimHeightM - lowest, m.craterDepthM, 0.02);
    truth("shape: flat before impact", s.groundHeight(0, -1) == 0);
    truth("shape: transient crater is deeper", s.groundHeight(0, m.excavationSeconds) < lowest);
    near("entry: ends at the ground", s.entry().back().altitudeM + 1, 1, 1e-6);
    near("entry: ends at time zero", s.entry().back().timeSeconds + 1, 1, 1e-6);

    // Complex craters collapse like a fluid: the centre overshoots the old ground level, then settles.
    const Simulation big(preset("chicxulub"));
    const Summary &b = big.summary();
    double peak = -1e9, jump = 0, last = big.groundHeight(0, b.excavationSeconds);
    for (double t = b.excavationSeconds; t <= b.settledSeconds; t += 1)
    {
        const double h = big.groundHeight(0, t);
        peak = std::max(peak, h);
        jump = std::max(jump, std::abs(h - last));
        last = h;
    }
    std::printf("Chicxulub central peak reaches %.1f km\n", peak / 1000);
    truth("collapse: centre rebounds above ground level", peak > 0 && peak < b.transientDepthM);
    truth("collapse: moves smoothly", jump < 0.05 * b.transientDepthM);
    double worst = 0;
    std::vector<double> radii;
    for (double r = 0; r < 4 * b.craterDiameterM.best; r += 500)
        radii.push_back(r);
    const double takeover = b.excavationSeconds + 1.6 * std::sqrt(b.transientDiameterM.best / 2 / 2.405 / 9.81);
    for (double t : {b.excavationSeconds, takeover, b.settledSeconds})
    {
        const auto before = big.groundProfile(radii, t - 0.01), after = big.groundProfile(radii, t + 0.01);
        for (size_t i = 0; i < radii.size(); ++i)
            worst = std::max(worst, std::abs(after[i] - before[i]));
    }
    truth("collapse: no jumps between stages", worst < 0.002 * b.transientDepthM);

    const double p = 6900;
    near("blast: radius inverts pressure", s.overpressureAt(s.radiusOfOverpressure(p)), p, 0.001);
    const Range &c = m.craterDiameterM;
    truth("ranges bracket the estimate", c.low < c.best && c.best < c.high);
}

// The hole in a deep sea. The waves it leaves must keep its water and its energy, and be as high as others found.
static void splash()
{
    near("splash: Bessel function", bessel0(2.404825557695773) + 1, 1, 1e-4);
    near("splash: Bessel function, far out", bessel0(400.0), -0.038825, 0.001); // Hankel's expansion takes over at 259
    truth("splash: none on land", !Simulation(preset("chelyabinsk")).splash() && !Simulation(preset("ries")).splash());
    truth("splash: none in a shallow sea", !Simulation(preset("chicxulub")).splash());
    const Simulation s(preset("eltanin"));
    truth("splash: in a deep one", s.splash() != nullptr);

    for (const auto &[width, water] : {std::pair{17000.0, 4500.0}, std::pair{6000.0, 4500.0}, std::pair{27000.0, 4500.0}, std::pair{400.0, 3000.0}})
    {
        const Splash hole(width, water);
        const double radius = hole.radiusM(), opened = hole.openingSeconds();
        constexpr int n = 4000;
        std::vector<double> at;
        for (int i = 0; i < n; ++i)
            at.push_back((i + 0.5) * hole.reachM() / n);
        struct Sums
        {
            double below = 0, all = 0, energy = 0, top = 0, topAt = 0;
        };
        const auto sums = [&](double t) {
            const std::vector<double> z = hole.profile(at, t);
            Sums out;
            for (std::size_t i = 0; i < z.size(); ++i)
            {
                out.all += z[i] * at[i], out.below += std::max(0.0, -z[i]) * at[i], out.energy += z[i] * z[i] * at[i];
                if (z[i] > out.top && at[i] > 3 * radius)
                    out.top = z[i], out.topAt = at[i];
            }
            return out;
        };
        near("splash: as deep as a crater, or as the sea", -hole.profile({0}, opened)[0], std::min(water, width / std::sqrt(8.0)), 1e-6);
        const Sums open = sums(opened), start = sums(opened * 1.0001);
        // What lies further out than the picture goes, a twentieth, is missing here.
        near("splash: the water around it came out of it", (open.all + open.below) / open.below, 0.95, 0.03);
        near("splash: the waves start out as the hole", start.energy, open.energy, 0.02);
        // Waves carry half their energy as height and half as motion.
        for (const double t : {6.0, 10.0})
            near("splash: half of the energy stays in the height", sums(opened * t).energy / open.energy, 0.5, 0.03);
        // Wuennemann, Collins & Weiss (2010), RG4006, Eq. 7: experiments and simulations stay below this. Waves that never
        // break should come out close to it.
        const Sums later = sums(opened * 15);
        near("splash: waves as high as the published limit", later.top / (std::min(0.28 * radius, water) * radius / later.topAt), 1, 0.45);
        truth("splash: calm before and after", hole.profile({0}, -1)[0] == 0 && hole.profile({0}, hole.calmSeconds())[0] == 0);
    }

    // Water flies as rock does, and no more of it than was in the hole.
    bool good = true, seen = false;
    const double held = 1000 * std::acos(-1.0) * std::pow(2 * s.splash()->radiusM(), 3) / 22.6;
    for (double t = 0.01; t < 3600; t *= 1.15)
    {
        const std::vector<Debris> sheet = s.debrisAt(t);
        double mass = 0;
        for (std::size_t i = 1; i + 1 < sheet.size(); ++i)
        {
            seen = true;
            good = good && sheet[i].temperatureK <= 300.001 && sheet[i].opacity >= 0 && sheet[i].opacity <= 1;
            mass += sheet[i].massKgM2 * 2 * std::acos(-1.0) * sheet[i].distanceM * std::hypot(sheet[i + 1].distanceM - sheet[i - 1].distanceM, sheet[i + 1].heightM - sheet[i - 1].heightM) / 2;
        }
        good = good && mass <= held * 1.05;
    }
    truth("splash: cold spray, limited by what the hole held", good && seen);
    truth("splash: spray lands further out as time goes on", s.frameAt(60).sprayRadiusM > s.frameAt(20).sprayRadiusM && s.frameAt(20).sprayRadiusM > 0);
}

static void visuals()
{
    // Debris must fly the same orbits as the arrival times, and never hold more rock than the crater lost.
    for (const char *id : {"barringer", "ries", "chicxulub", "giant"})
    {
        const Simulation s(preset(id));
        const Summary &m = s.summary();
        bool good = true, seen = false;
        double hottest = 0;
        const double cavityMass = s.scenario().targetDensityKgM3 * std::acos(-1.0) * std::pow(m.transientDiameterM.best, 3) / 22.6;
        for (double t = 0.01; t < 7200; t *= 1.15)
        {
            const auto sheet = s.debrisAt(t);
            double mass = 0;
            for (size_t i = 0; i < sheet.size(); ++i)
            {
                const Debris &d = sheet[i];
                seen = true;
                good = good && sane(d.distanceM) && sane(d.heightM) && sane(d.massKgM2) && d.opacity >= 0 && d.opacity <= 1 &&
                       d.temperatureK > 0 && d.temperatureK <= 2000.001;
                hottest = std::max(hottest, d.temperatureK);
                if (i > 0 && i + 1 < sheet.size())
                    mass += d.massKgM2 * 2 * std::acos(-1.0) * d.distanceM *
                            std::hypot(sheet[i + 1].distanceM - sheet[i - 1].distanceM, sheet[i + 1].heightM - sheet[i - 1].heightM) / 2;
            }
            good = good && mass <= cavityMass * 1.05;
        }
        truth((std::string("debris: sane and mass-limited, ") + id).c_str(), good && seen);
        truth((std::string("debris: glows only if rock melted, ") + id).c_str(), (hottest > 800) == (m.meltVolumeM3 > 0));
    }
    // Short flights must match a flat-ground parabola: peak height is a quarter of the range at 45 degrees.
    const Simulation small(preset("barringer"));
    double top = 0, reach = 0;
    for (double t = 0.05; t < 60; t += 0.05)
        for (const Debris &d : small.debrisAt(t))
        {
            top = std::max(top, d.heightM);
            reach = std::max(reach, d.distanceM);
        }
    truth("debris: arc height follows a 45 degree launch", top > 0.15 * reach && top < 0.25 * reach);

    const Colour red = glowColour(1000), white = glowColour(3000), none = glowColour(700);
    truth("glow: red when cool, whiter when hot, dark below 800 K",
          red.g < 0.3 * red.r && white.g > 0.4 * white.r && none.r == 0 && white.r > red.r);
    // Reference values from Planck's law and the CIE 1931 observer.
    const Colour warm = glowColour(1500), hot = glowColour(2300);
    truth("glow: colours match the eye's response", std::abs(warm.g / warm.r - 0.145) < 0.01 && std::abs(hot.g / hot.r - 0.336) < 0.01 &&
                                                        std::abs(hot.b / hot.r - 0.040) < 0.01 && std::abs(white.g / white.r - 0.484) < 0.02 && std::abs(white.b / white.r - 0.154) < 0.02);
    for (const double inside : {1600.0, 2300.0, 8000.0})
    {
        // The same cloud solved in full: radiation passing between layers of droplets that cool at their own rate
        // (grey, Eddington's approximation). Vapour stays at 2300 K until it has all condensed.
        const double sigma = 5.670374e-8, opacity = 1.5 / (2700 * 250e-6), heat = 1200;
        const size_t n = 130;
        std::vector<double> thick(n), kelvin(n, inside), leak(n + 1, 0.0), glow(n), pivot(n), field(n);
        for (size_t i = 0; i < n; ++i)
            thick[i] = 0.1 * std::pow(1.04, double(i));
        leak[0] = 1 / (0.5 + 0.375 * thick[0]);
        for (size_t i = 1; i < n; ++i)
            leak[i] = 4.0 / 3 / (0.5 * (thick[i] + thick[i - 1]));
        const double step = 0.25 * heat / (16 * opacity * sigma * std::pow(std::min(inside, 2300.0), 3));
        double now = 0;
        for (const double until : {1.0, 10.0, 60.0})
        {
            while (now < until)
            {
                const double dt = std::min(step, until - now);
                for (size_t i = 0; i < n; ++i)
                {
                    glow[i] = sigma * std::pow(std::min(kelvin[i], 2300.0), 4);
                    const double carry = i ? leak[i] / pivot[i - 1] : 0;
                    pivot[i] = leak[i] + leak[i + 1] + 4 * thick[i] - carry * leak[i];
                    field[i] = 4 * thick[i] * glow[i] + (i ? carry * field[i - 1] : 0);
                }
                for (size_t i = n; i-- > 0;)
                    field[i] = (field[i] + (i + 1 < n ? leak[i + 1] * field[i + 1] : 0)) / pivot[i];
                for (size_t i = 0; i < n; ++i)
                    kelvin[i] += dt * opacity * 4 * (field[i] - glow[i]) / heat;
                now += dt;
            }
            const double skin = std::pow(leak[0] * field[0] / sigma, 0.25);
            truth("glow: a cloud's skin cools as the full solution says", std::abs(cloudSkinTemperature(inside, until) / skin - 1) < (until > 1 ? 0.03 : 0.09));
        }
    }
    const Simulation big(preset("chicxulub"));
    truth("melt: skin cools with time", big.frameAt(1).meltTemperatureK > big.frameAt(400).meltTemperatureK &&
                                            big.frameAt(400).meltTemperatureK > 800);
    truth("shock: compression between 1 and 6", big.frameAt(1).shockCompression < 6 && big.frameAt(4000).shockCompression > 1);
}

static void inputs()
{
    Scenario c;
    truth("inputs: defaults valid", validate(c).empty());
    c.angleDeg = 0;
    truth("inputs: grazing rejected", !validate(c).empty());
    c = {};
    c.diameterM = std::nan("");
    truth("inputs: NaN rejected", !validate(c).empty());
    c = {};
    c.speedMps = 1e6;
    truth("inputs: unbound speed rejected", !validate(c).empty());
}

static void reports()
{
    const Simulation s(preset("tunguska"));
    const auto distances = logDistances(1000, 100e3, 5);
    near("report: last distance", distances.back(), 100e3, 1e-9);
    const std::string csv = effectsCsv(s, distances);
    truth("report: one CSV row per distance", std::count(csv.begin(), csv.end(), '\n') == 6);
    const auto header = csv.substr(0, csv.find('\n'));
    const auto last = csv.substr(csv.rfind('\n', csv.size() - 2) + 1);
    truth("report: CSV columns line up",
          std::count(header.begin(), header.end(), ',') == std::count(last.begin(), last.end(), ','));
    const std::string json = toJson(s, distances);
    truth("report: JSON braces balance", std::count(json.begin(), json.end(), '{') == std::count(json.begin(), json.end(), '}'));
    const Site place{-33.9, 18.4, 250};
    truth("report: JSON names the place only when given one", toJson(s, distances, &place).find("\"latitude_deg\": -33.9, \"longitude_deg\": 18.4, \"heading_deg\": 250") != std::string::npos &&
                                                                  json.find("latitude") == std::string::npos);
    truth("report: JSON has no NaN", json.find("nan") == std::string::npos && json.find("inf") == std::string::npos);
}

// Felt at a place: the published relations, and that the numbers agree with the words beside them.
void damage()
{
    Scenario giant = presets()[4].scenario;
    const Simulation s(giant);
    double lastG = 1e9, lastSpeed = 1e9;
    bool falling = true;
    const auto says = [&](double d, const char *part) { return std::string(s.effectsAt(d).shaking).find(part) != std::string::npos; };
    for (const double d : logDistances(200e3, 2e7, 60))
    {
        const Effects e = s.effectsAt(d);
        falling = falling && e.groundAccelerationMps2 <= lastG && e.groundSpeedMps <= lastSpeed && e.groundAccelerationMps2 > 0;
        lastG = e.groundAccelerationMps2, lastSpeed = e.groundSpeedMps;
    }
    truth("shaking: weaker further away", falling);
    // The words on the rings of the map, and beside the number for a place on them, must say the same.
    for (const Zone &z : zones(s))
        if (z.kind == ZoneKind::Shaking && std::string(z.limit) == "intensity 8 of 12")
            truth("shaking: words at intensity 8", says(z.radiusM, "Ordinary buildings partly collapse"));
        else if (z.kind == ZoneKind::Shaking && std::string(z.limit) == "intensity 6 of 12")
            truth("shaking: words at intensity 6", says(z.radiusM, "Everybody feels it, slight damage"));
        else if (z.kind == ZoneKind::Shaking)
            truth("shaking: words at intensity 4", says(z.radiusM, "Many people feel it indoors"));
    // Worden et al. (2012): intensity 6 goes with 0.12 g and 10 cm/s, to the two figures they print.
    const Effects *six = nullptr;
    std::vector<Effects> all;
    for (const double d : logDistances(200e3, 2e7, 4000))
        all.push_back(s.effectsAt(d));
    for (const Effects &e : all)
        if (!six || std::abs(e.shakingIntensity - 6) < std::abs(six->shakingIntensity - 6))
            six = &e;
    near("shaking: acceleration at intensity 6", six->groundAccelerationMps2 / 9.81, 0.115, 0.03);
    near("shaking: speed at intensity 6", six->groundSpeedMps, 0.098, 0.05);

    truth("burns: none from sunshine", !secondsToBurn(1100));
    truth("burns: none from what skin can stand", !secondsToBurn(2500) && secondsToBurn(2501));
    truth("burns: hours just above that, and no jump", *secondsToBurn(2501) > 3600 && *secondsToBurn(2550) > 600 && *secondsToBurn(3000) > 100 && *secondsToBurn(3000) < 180);
    {
        double last = *secondsToBurn(2501);
        bool falls = true;
        for (double flux = 2502; flux < 20000; flux *= 1.001)
            falls = falls && *secondsToBurn(flux) < last, last = *secondsToBurn(flux);
        truth("burns: the stronger the sooner", falls);
    }
    {
        // Light of the fireball over Chelyabinsk: satellites measured 3.75e14 J (CNEOS, https://cneos.jpl.nasa.gov/fireballs/).
        const auto named = [](const char *id) { return std::find_if(presets().begin(), presets().end(), [id](const Preset &p) { return !std::strcmp(p.id, id); })->scenario; };
        const Simulation c(named("chelyabinsk"));
        double joules = 0, most = 0;
        for (double t = -10; t < 20; t += 0.01)
        {
            const double w = c.shineAt(t).watts;
            joules += 0.01 * w, most = std::max(most, w);
        }
        std::printf("Chelyabinsk: %.3g J of light, at most %.3g W, %.0f W/m2 below it\n", joules, most, c.shineAt(0).wattsPerM2(c.shineAt(0).altitudeM));
        truth("light of Chelyabinsk: within half of what was measured", joules / 3.75e14 > 0.67 && joules / 3.75e14 < 1.5);
        const std::vector<Simulation::Wake> trail = c.wake();
        double dust = 0, widest = 0;
        for (std::size_t i = 1; i < trail.size(); ++i)
        {
            const double way = std::hypot(trail[i].altitudeM - trail[i - 1].altitudeM, trail[i].downrangeM - trail[i - 1].downrangeM);
            dust += 0.5 * way * (trail[i].dustKgPerM + trail[i - 1].dustKgPerM), widest = std::max(widest, trail[i].radiusM);
        }
        std::printf("Its trail: %.3g kg, %.0f m from the middle to the edge, down to %.1f km\n", dust, widest, trail.back().altitudeM / 1000);
        near("all of it ends up in the trail", dust / (2 * c.entry().front().energyJ / std::pow(c.entry().front().speedMps, 2)), 1, 0.1);
        truth("none under Chicxulub", Simulation(named("chicxulub")).wake().empty());
    }
    near("burns: 5 kW/m2", *secondsToBurn(5000), 40, 0.02);
    truth("burns: between two rows", *secondsToBurn(7000) > 20 && *secondsToBurn(7000) < 30);
    near("burns: far off the table", *secondsToBurn(1.2e6), 0.11, 1e-6);
}

// The rings on the map must agree with the numbers for a place standing on them.
static void rings()
{
    for (const Preset &p : presets())
    {
        const Simulation sim(p.scenario);
        const std::vector<Zone> all = zones(sim);
        std::printf("%s:", p.id);
        double before = 0;
        ZoneKind kind = ZoneKind::Ground;
        for (const Zone &z : all)
        {
            std::printf(" %s %.3g km after %.3g s;", z.name, z.radiusM / 1000, z.seconds);
            truth("ring has a size and a time", z.radiusM > 0 && z.seconds > 0 && *z.name);
            truth("milder harm reaches further", z.kind != kind || z.kind == ZoneKind::Ground || z.radiusM >= before);
            kind = z.kind, before = z.radiusM;
            const Effects in = sim.effectsAt(0.999 * z.radiusM), out = sim.effectsAt(1.001 * z.radiusM);
            const bool everywhere = z.radiusM > 2e7;
            const std::string name = z.name;
            if (name == "Most windows shatter")
                truth("windows", in.overpressurePa >= 6900 && (everywhere || out.overpressurePa < 6900));
            if (name == "Second-degree burns")
                truth("burns", !std::string(in.thermalDamage).starts_with("First") && std::string(out.thermalDamage).starts_with("First"));
            if (name == "Everybody feels it, slight damage")
                truth("shaking", in.shakingIntensity >= 6 && (everywhere || out.shakingIntensity < 6));
            if (name == "Debris 10 cm deep")
                truth("debris", in.ejectaThicknessM >= 0.1 && out.ejectaThicknessM < 0.1);
            if (name == "Crater")
                truth("crater", in.insideCrater && !out.insideCrater);
        }
        std::printf("\n");
        truth("something reaches somewhere", !all.empty());
    }
    near("reach of a simple law", reach([](double d) { return 1e6 / d; }, 10), 1e5, 1e-5);
    truth("reach everywhere", reach([](double) { return 1.0; }, 0.5) > 2e7);
    truth("reach nowhere", reach([](double) { return 1.0; }, 2) == 0);
}

int main()
{
    table6();
    rings();
    damage();
    paperAirburst();
    blastLaw();
    entryMatchesIntegration();
    breakupBalance();
    observedEvents();
    water();
    sweep();
    timeAndShape();
    splash();
    visuals();
    inputs();
    reports();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
