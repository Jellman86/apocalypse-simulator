// The model against evidence it was not built from: real events, bomb tests, and other people's simulations. Each input
// is the one the source gives, or says so. Each tolerance is the error found, rounded up, so a large one is a known
// disagreement and not a pass mark. Docs/EVIDENCE.md explains every case and links the sources.
//
//   evidence_tests                 checks everything. The sea needs Content/Data/Relief.bin, so run it in the project folder
//   evidence_tests airbursts       checks one group: airbursts, impacts, nuclear, clouds or sea
//   evidence_tests table [group]   prints every comparison as published <tab> model <tab> name, for Art/evidence.py

#include "ImpactCore/Blast.h"
#include "ImpactCore/Cloud.h"
#include "ImpactCore/Nuclear.h"
#include "ImpactCore/Reentry.h"
#include "ImpactCore/Sea.h"
#include "ImpactCore/Simulation.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace impact;

static int failures = 0;
static int checks = 0;
static bool table = false;

static constexpr double kPi = 3.14159265358979323846;
static constexpr double kFt = 0.3048, kMile = 1609.344, kPsi = 6894.757;

static void near(const std::string &what, double got, double want, double relative)
{
    ++checks;
    if (table)
        std::printf("%.6g\t%.6g\t%s\n", want, got, what.c_str());
    if (!(std::abs(got - want) <= std::abs(want) * relative))
    {
        ++failures;
        std::printf("FAIL %s: got %.6g, want %.6g (+/- %.1f%%)\n", what.c_str(), got, want, relative * 100);
    }
}

// For a published range: the model must lie inside it, or outside by no more than this factor.
static void within(const std::string &what, double got, double low, double high, double factor = 1)
{
    ++checks;
    if (table)
        std::printf("%.6g to %.6g\t%.6g\t%s\n", low, high, got, what.c_str());
    if (!(got >= low / factor && got <= high * factor))
    {
        ++failures;
        std::printf("FAIL %s: got %.6g, want %.6g to %.6g, or %.2f times outside\n", what.c_str(), got, low, high, factor);
    }
}

static void truth(const std::string &what, bool ok)
{
    ++checks;
    if (!ok)
    {
        ++failures;
        std::printf("FAIL %s\n", what.c_str());
    }
}

// ---- Asteroids -------------------------------------------------------------------------------------------------------

static Simulation rock(double diameterM, double density, double kmS, double angle, double ground = 2500)
{
    return Simulation({diameterM, density, kmS * 1000, angle, ground, 0, 0});
}

static constexpr double kAside = kPi / 2; // from the direction of flight

// Where the wind is at least this strong.
static double areaOfWind(const Simulation &s, double mps)
{
    constexpr int sides = 72;
    double area = 0;
    for (int i = 0; i < sides; ++i)
        for (double d = 50; d < 200e3; d += 100)
            if (s.effectsAt(d, 2 * kPi * (i + 0.5) / sides).windMps >= mps)
                area += d * 100 * 2 * kPi / sides;
    return area / 1e6; // km2
}

// The same with its blast simulated, as the app does in the background. Takes up to a minute.
static Simulation simulated(const Simulation &s)
{
    BlastRun run(s.scenario());
    run.wait();
    Simulation out = s;
    out.use(run.map());
    return out;
}

static void airbursts()
{
    // Tunguska 1908. NASA/TM-220174 (2018), https://ntrs.nasa.gov/citations/20190002302: a stone 50 to 80 m wide, 10 to
    // 20 Mt, best fit 15 Mt with the blast from 11.5 km. Half the trees fall at 35 to 55 m/s. The forest fell over 2150
    // km2: Boyarkina et al. (1964), as given in https://arxiv.org/abs/1302.6273. The angle is from Sandia National
    // Laboratories, https://newsreleases.sandia.gov/?p=102284. Density and speed are ours. The same asteroid as in the app.
    const Simulation tunguska = rock(60, 3000, 20, 35);
    truth("Tunguska: bursts in the air", tunguska.summary().outcome == Outcome::Airburst);
    within("Tunguska: energy, Mt", tunguska.summary().entryEnergyMt, 10, 20);
    near("Tunguska: height of the burst, km", tunguska.summary().burstAltitudeM / 1000, 11.5, 0.31);
    const Simulation forest = simulated(tunguska);
    near("Tunguska: forest felled, km2, if trees fall at 35 m/s", areaOfWind(forest, 35), 2150, 0.22);
    near("Tunguska: forest felled, km2, if trees fall at 55 m/s", areaOfWind(forest, 55), 2150, 0.85);
    near("Tunguska: forest felled, km2, at 35 m/s, by the formula", areaOfWind(tunguska, 35), 2150, 0.55);
    // Windows broke 300 to 400 km away: Jenniskens et al. (2019), Icarus 327, 4, as given by Glazachev et al. (2021).
    within("Tunguska: windows break out to, km", forest.radiusOfOverpressure(kWindowBreakPa, kAside) / 1000, 300, 400);
    within("Tunguska: windows break out to, km, by the formula", tunguska.radiusOfOverpressure(kWindowBreakPa, kAside) / 1000, 300, 400, 1.72);
    // The forest fell in the shape of a butterfly, 70 km from wing tip to wing tip and 55 km long, as given in
    // https://arxiv.org/abs/1302.6273.
    const auto felled = [&](double bearing) {
        double furthest = 0;
        for (double d = 0; d < 100e3; d += 100)
            if (forest.windAt(d, bearing) >= 35)
                furthest = d / 1000;
        return furthest;
    };
    truth("Tunguska: the wings stand out to the sides", felled(kAside) > 1.2 * felled(0) && felled(kAside) > 1.1 * felled(kPi));

    // Chelyabinsk 2013. Size, density, speed and angle: Popova et al. (2013), Science 342, 1069. Pressure in the city,
    // 40 km from below the burst, from broken windows, and height of the brightest flash: Brown et al. (2013), Nature
    // 503, 238. Glass broke out to 120 km: Popova et al., Fig. 3.
    const Simulation chelyabinsk = rock(19.8, 3300, 19.16, 18.3);
    within("Chelyabinsk: energy, Mt", chelyabinsk.summary().entryEnergyMt, 0.35, 0.99);
    near("Chelyabinsk: height of the burst, km", chelyabinsk.summary().burstAltitudeM / 1000, 29.5, 0.05);
    const Simulation city = simulated(chelyabinsk);
    // Smaller cells still raise both a little, so these are not settled to better than about a tenth.
    near("Chelyabinsk: pressure in the city, kPa", city.overpressureAt(40e3, kAside) / 1000, 3.2, 0.27);
    near("Chelyabinsk: glass breaks out to, km", city.radiusOfOverpressure(kWindowBreakPa, kAside) / 1000, 120, 0.30);
    near("Chelyabinsk: pressure in the city, kPa, by the formula", chelyabinsk.overpressureAt(40e3, kAside) / 1000, 3.2, 0.49);
    near("Chelyabinsk: glass breaks out to, km, by the formula", chelyabinsk.radiusOfOverpressure(kWindowBreakPa, kAside) / 1000, 120, 0.35);

    // Carancas, Peru, 2007: a stone of 3 to 9 t came in at about 12 km/s and dug a crater 13.5 m wide. Brown et al.
    // (2008), JGR 113, E09007. The model, like the paper it follows, lets every stone of that size burst high up.
    truth("Carancas: the model misses this crater", rock(1.5, 3400, 12, 45).summary().outcome == Outcome::Airburst);
}

static void groundBlast()
{
    // Robertson et al. (2017), IAA-PDC-17-06-01, https://ntrs.nasa.gov/citations/20170010198: a flow simulation of an
    // iron asteroid of 1 Gt falling straight down onto sandstone. The model comes from other flow simulations, of stones
    // and comets, and reaches almost three times as far. Size and speed are ours, for the same energy.
    const Simulation iron = rock(172, 7800, 20, 90);
    near("1 Gt impact: energy, Mt", iron.summary().entryEnergyMt, 1000, 0.01);
    near("1 Gt impact: 4 psi reaches, km", iron.radiusOfOverpressure(4 * kPsi) / 1000, 12, 1.81);
    near("1 Gt impact: 1 psi reaches, km", iron.radiusOfOverpressure(kPsi) / 1000, 30, 1.74);
    // "A magnitude ~8 earthquake in an earthquake-prone region or ~7 in a region with few earthquakes."
    within("1 Gt impact: magnitude", iron.summary().seismicMagnitude.best, 7, 8, 1.07);

    // The authors of the older formulas have a program, https://impact.ese.ic.ac.uk/ImpactEffects. Its answer here, on 27
    // December 2026.
    near("100 m stone: pressure 20 km away, kPa", rock(100, 3000, 17, 45).overpressureAt(20e3) / 1000, 15.27, 0.60);
}

static void craters()
{
    // Kamil, Egypt: a crater 45 m wide, dug by iron 1.3 m wide that came in at 18 km/s and 45 degrees and landed at
    // about 3.5 km/s. Folco et al. (2011), Geology 39, 179. They used the formulas of this model, so this is no
    // independent test.
    const Simulation kamil = rock(1.3, 7800, 18, 45);
    near("Kamil: speed on the ground, km/s", kamil.summary().finalSpeedMps / 1000, 3.5, 0.04);
    near("Kamil: crater, m", kamil.summary().craterDiameterM.best, 45, 0.12);

    // Meteor Crater, 1.2 km wide. Of 9.0 Mt above the air, 2.5 Mt reached the ground: Melosh & Collins (2005), as given
    // by Boslough & Crawford (2008), Int. J. Impact Eng. 35, 1441.
    const Summary &barringer = rock(40, 8000, 20, 45).summary();
    near("Meteor Crater: width, m", barringer.craterDiameterM.best, 1200, 0.03);
    near("Meteor Crater: share of the energy that lands", barringer.surfaceEnergyJ / barringer.entryEnergyJ, 2.5 / 9.0, 0.12);
    // Shoemaker (1959), USGS Open-File Report 59-108, had 63,000 tons at 15 km/s. Slowed and torn apart by the air, that
    // makes no such crater in the model.
    const double wide = std::cbrt(6 * 63000 * 907.185 / (kPi * 7800));
    truth("Meteor Crater: too small with the inputs of 1959",
          rock(wide, 7800, 15, 45).summary().craterDiameterM.best == 0 &&
              rock(wide, 7800, 15, 90).summary().craterDiameterM.best < 0.7 * 1200);

    // Chicxulub, 180 to 200 km wide: Schulte et al. (2010), Science 327, 1214. Collins et al. (2020), Nature
    // Communications 11, 1480, simulated it with 17 km at 60 degrees or 21 km at 30 degrees, 2630 kg/m3 and 12 km/s.
    within("Chicxulub at 60 degrees: crater, km", rock(17e3, 2630, 12, 60, 2630).summary().craterDiameterM.best / 1000, 180, 200, 1.21);
    within("Chicxulub at 30 degrees: crater, km", rock(21e3, 2630, 12, 30, 2630).summary().craterDiameterM.best / 1000, 180, 200, 1.24);
}

static void debris()
{
    // Thickness of the layer left by Chicxulub. Schulte et al. (2010), Table S1.
    const Simulation c = rock(18e3, 2700, 20, 45, 2750);
    const struct
    {
        double km, low, high, factor; // metres
    } layer[] = {{300, 10, 80, 1}, {700, 0.1, 10, 1}, {2250, 0.01, 0.1, 1}, {4500, 0.01, 0.1, 1}, {9500, 0.001, 0.01, 1}};
    for (const auto &l : layer)
        within("Chicxulub: debris at " + std::to_string(int(l.km)) + " km, m", c.effectsAt(l.km * 1000).ejectaThicknessM, l.low, l.high, l.factor);

    // Ries: at most 121 m between 18.8 and 27.55 km from the centre, less than 40 m beyond, and none after 43.6 km.
    // Wulf et al. (2014), EGU2014-6040. The impact is that of Collins et al. (2005).
    const Simulation ries = rock(1750, 2700, 20, 45, 2750);
    near("Ries: thickest debris, m", ries.effectsAt(18.8e3).ejectaThicknessM, 121.2, 0.20);
    within("Ries: debris at 30 km, m", ries.effectsAt(30e3).ejectaThicknessM, 1, 40);
    truth("Ries: thins steadily, without the ridge that was found", ries.effectsAt(16e3).ejectaThicknessM > ries.effectsAt(18.8e3).ejectaThicknessM);
}

static void sky()
{
    // Heat at the ground from the debris of Chicxulub, far from the crater. Goldin & Melosh (2009), LPSC 40, abstract
    // 2342, let 5 kg/m2 of droplets fall within an hour and found about 6 kW/m2 at most, and more than 1.4 kW/m2 for 25
    // minutes. AirTests.cpp runs their case. This one is the app's own Chicxulub, where 3 kg/m2 falls in several hours.
    const Reentry debris(rock(18e3, 2700, 20, 45, 2750));
    const double far = 9500e3;
    near("Chicxulub: heat from the sky at 9,500 km, kW/m2", debris.at(far).groundFluxWm2.value / 1000, 6, 0.15);
    double above = 0;
    for (double t = 0; t < Reentry::kDay; t += 30)
    {
        const auto sky = debris.air()->skyAt(far, kAside, t);
        const auto air = debris.air()->airAt(far, t);
        above += (sky ? sky->groundFluxWm2 : 0) + (air ? air->groundFluxWm2 : 0) > 1400 ? 0.5 : 0;
    }
    near("Chicxulub: minutes above 1.4 kW/m2 at 9,500 km", above, 25, 0.7);
}

// How strongly an earthquake is felt. Allen, Wald & Worden (2012), J. Seismol. 16, 409, for the
// distance to the source, as in https://docs.openquake.org/oq-engine/3.14/_modules/openquake/hazardlib/gsim/allen_2012_ipe.html
static double felt(double magnitude, double km)
{
    const double near = -0.209 + 2.042 * std::exp(magnitude - 5);
    return 2.085 + 1.428 * magnitude - 1.402 * std::log(std::hypot(km, near)) + (km > 50 ? 0.078 * std::log(km / 50) : 0);
}

static void shaking()
{
    for (double diameter : {172.0, 300.0, 600.0})
    {
        const Simulation s = rock(diameter, 3000, 20, 45);
        const double m = s.summary().seismicMagnitude.best;
        for (double km : {30.0, 100.0, 300.0})
        {
            char name[80];
            std::snprintf(name, sizeof name, "shaking of magnitude %.1f at %.0f km, of 12", m, km);
            const double want = felt(m, km);
            near(name, s.effectsAt(km * 1000).shakingIntensity, want, 0.6 / want);
        }
    }
    // Magnitude 10 to 11: DePalma et al. (2019), PNAS 116, 8190.
    within("Chicxulub: magnitude", rock(18e3, 2700, 20, 45, 2750).summary().seismicMagnitude.best, 10, 11);
}

static void howOften()
{
    // Nesvorny et al. (2024), https://arxiv.org/abs/2312.09406, section 6 and 7, for the whole Earth. 2600 kg/m3 and
    // 20 km/s are ours. The model uses a later count by the same authors, so these three only show that it does.
    near("1 km asteroid: every so many years", rock(1000, 2600, 20, 45).summary().recurrenceYears, 650e3, 0.02);
    near("10 m asteroid: every so many years", rock(10, 2600, 20, 45).summary().recurrenceYears, 10, 0.01);
    near("140 m asteroid: every so many years", rock(140, 2600, 20, 45).summary().recurrenceYears, 21400, 0.01);
    // Another count of the same surveys: Harris & Chodas (2021), as given in that paper.
    near("140 m asteroid, by others: every so many years", rock(140, 2600, 20, 45).summary().recurrenceYears, 37000, 0.43);
    // NASA/TM-220174 again, for 10 to 20 Mt.
    within("Tunguska, 16 Mt: every so many years", rock(60, 3000, 20, 35).summary().recurrenceYears, 2000, 4000);
    near("Chelyabinsk: every so many years", rock(19.8, 3300, 19.16, 18.3).summary().recurrenceYears, 100, 0.01);
}

static void impacts() // that reach the ground
{
    groundBlast();
    craters();
    debris();
    sky();
    shaking();
    howOften();
}

// ---- Nuclear ---------------------------------------------------------------------------------------------------------

static NuclearScenario bomb(double kt, double heightFt, double visibilityMiles = 12)
{
    NuclearScenario s;
    s.yieldKt = kt;
    s.burstHeightM = heightFt * kFt;
    s.visibilityM = visibilityMiles * kMile;
    return s;
}

// Office of Technology Assessment (1979), The Effects of Nuclear War,
// https://atomicarchive.com/resources/documents/pdfs/7906.pdf
static void congress()
{
    const Nuclear air(bomb(1000, 8000)); // Table 3
    const struct
    {
        double psi, miles, mph, error, windError;
    } rows[] = {{20, 0.8, 0, 0.09, 0}, {10, 3.0, 290, 0.17, 0.18}, {5, 4.4, 160, 0.08, 0.04}, {3, 5.9, 95, 0.07, 0.08}, {1, 11.6, 35, 0.01, 0.10}};
    for (const auto &r : rows)
    {
        const std::string name = "1 Mt at 8000 ft, " + std::to_string(int(r.psi)) + " psi: ";
        const double at = air.radiusOfOverpressure(r.psi * kPsi);
        near(name + "reach, miles", at / kMile, r.miles, r.error);
        if (r.mph > 0) // the first row lies where the wind still points down
            near(name + "wind, mph", air.effectsAt(at).blast->windMps * 3600 / kMile, r.mph, r.windError);
    }
    const Nuclear ground(bomb(1000, 0)); // page 27
    for (const auto &[psi, miles, error] : {std::tuple{12.0, 1.7, 0.05}, {5.0, 2.7, 0.08}, {2.0, 4.7, 0.13}, {1.0, 7.4, 0.20}})
        near("1 Mt on the ground, " + std::to_string(int(psi)) + " psi: reach, miles", ground.radiusOfOverpressure(psi * kPsi) / kMile, miles, error);
    near("1 Mt on the ground: crater, ft", 2 * ground.summary().craterRadiusM.best / kFt, 1000, 0.04);
    near("1 Mt on the ground: crater depth, ft", ground.summary().craterDepthM.best / kFt, 200, 0.12);

    // Pages 21 and 31: burns by 1 Mt when one can see 10 miles, and 2 miles.
    const Nuclear clear(bomb(1000, 0, 10)), hazy(bomb(1000, 0, 2));
    near("1 Mt on the ground: first-degree burns, miles", clear.radiusOfBurn(NuclearBurn::First) / kMile, 7, 0.07);
    near("1 Mt on the ground: second-degree burns, miles", clear.radiusOfBurn(NuclearBurn::Second) / kMile, 6, 0.02);
    near("1 Mt on the ground: third-degree burns, miles", clear.radiusOfBurn(NuclearBurn::Third) / kMile, 5, 0.03);
    near("1 Mt on the ground in haze: second-degree burns, miles", hazy.radiusOfBurn(NuclearBurn::Second) / kMile, 2.7, 0.08);
    // Page 72 has 5.2 nautical miles for third-degree burns by a burst in the air.
    near("1 Mt at 8000 ft: third-degree burns, miles", Nuclear(bomb(1000, 8000, 10)).radiusOfBurn(NuclearBurn::Third) / kMile, 5.2 * 1.15078, 0.26);
}

// Clouds, craters and fireballs of US tests: DASA 1251 (1963 and 1964), https://archive.org/details/DTIC_ADA079309 and
// .../DTIC_ADA079310. Yields: DOE/NV-209 Rev 16 (2015), https://www.osti.gov/servlets/purl/1351809. Every shot is here
// whose sheet could be read without doubt. Heights are in feet, the cloud top above sea level.
static const struct BombTest
{
    const char *name;
    double kt, burst, site, top;
} kBombTests[] = {
    {"Wheeler", 0.197, 500, 4230, 17000},
    {"Ray", 0.2, 100, 4026, 12800},
    {"Ranger Able", 1, 1060, 3140, 17000},
    {"Ranger Easy", 1, 1080, 3140, 12500},
    {"Tumbler Able", 1, 793, 3077, 16200},
    {"Wasp", 1, 762, 4195, 21500},
    {"Laplace", 1, 750, 4186, 20000},
    {"Jangle Sugar", 1.2, 3.5, 4215, 15000},
    {"Santa Fe", 1.3, 1500, 4186, 18000},
    {"Hornet", 4, 300, 4007, 37000},
    {"Franklin Prime", 4.7, 750, 4186, 32000},
    {"Baker 2", 8, 1100, 3140, 28000},
    {"Morgan", 8, 500, 4214, 40000},
    {"Owens", 9.7, 500, 4215, 35000},
    {"Snapper Fox", 11, 300, 4309, 41000},
    {"Dixie", 11, 6022, 4025, 45000},
    {"Doppler", 11, 1500, 4230, 38000},
    {"Fizeau", 11, 500, 4030, 40000},
    {"Newton", 12, 1500, 4186, 32000},
    {"Charleston", 12, 1500, 4215, 32000},
    {"How", 14, 300, 4192, 41800},
    {"Erie", 14.9, 300, 0, 32000},
    {"Snapper George", 15, 300, 4027, 37000},
    {"Grable", 15, 524, 3077, 35000},
    {"Annie", 16, 300, 4026, 41000},
    {"Shasta", 17, 500, 4387, 32000},
    {"Snapper Dog", 19, 1040, 4193, 44000},
    {"Stokes", 19, 1500, 4186, 37000},
    {"Whitney", 19, 500, 4486, 30000},
    {"Buster Dog", 21, 1417, 4193, 46000},
    {"Badger", 23, 300, 4491, 36000},
    {"Nancy", 24, 300, 4309, 41500},
    {"Encore", 27, 2423, 3077, 42000},
    {"Buster Easy", 31, 1314, 4224, 50000},
    {"Tumbler Charlie", 31, 3447, 4193, 42000},
    {"Harry", 32, 300, 4006, 42500},
    {"Smoky", 44, 700, 4479, 38000},
    {"Greenhouse Easy", 47, 300, 0, 41000},
    {"Hood", 74, 1500, 4230, 48000},
    {"Greenhouse Dog", 81, 300, 0, 56000},
    {"Koon", 110, 13.6, 0, 53000},
    {"Nectar", 1690, 7, 0, 71000},
    {"Zuni", 3500, 9, 0, 79000},
    {"Cherokee", 3800, 4350, 0, 94000},
    {"Navajo", 4500, 15, 0, 85000},
    {"Tewa", 5000, 15, 0, 99000},
    {"Union", 6900, 7, 0, 94000},
    {"Mike", 10400, 0, 0, 98000},
    {"Romeo", 11000, 7, 0, 110000},
    {"Yankee", 13500, 7, 0, 110000},
    {"Bravo", 15000, 7, 0, 114000},
};

static void bombTests()
{
    double small = 0, large = 0, scatter = 0, most = 0;
    int smalls = 0, larges = 0;
    for (const BombTest &s : kBombTests)
    {
        const NuclearSummary m = Nuclear(bomb(s.kt, s.burst)).summary();
        const double error = std::log((m.cloudTopM / kFt - s.burst) / (s.top - s.site - s.burst));
        if (table)
            std::printf("%.0f\t%.0f\tcloud of %s, %g kt: ft above the burst\n", s.top - s.site - s.burst, m.cloudTopM / kFt - s.burst, s.name, s.kt);
        (s.kt < 1000 ? small : large) += error;
        ++(s.kt < 1000 ? smalls : larges);
        scatter += error * error, most = std::max(most, std::abs(error));
    }
    const double all = smalls + larges, mean = (small + large) / all;
    near("clouds below 1 Mt: height over that seen", std::exp(small / smalls), 1, 0.15);
    near("clouds above 1 Mt: height over that seen", std::exp(large / larges), 1, 0.07);
    near("clouds: scatter around that", std::exp(std::sqrt(scatter / all - mean * mean)), 1, 0.20);
    near("clouds: the worst is out by a factor of", std::exp(most), 1, 0.76);

    // Craters. The model is for dry soil, Jangle Sugar's case. The others lay on coral full of water, which slumps.
    const auto crater = [](const char *name, double kt, double burstFt, double across, double deep, double error, double deepError) {
        const NuclearSummary m = Nuclear(bomb(kt, burstFt)).summary();
        near(std::string(name) + ": crater, ft", 2 * m.craterRadiusM.best / kFt, across, error);
        near(std::string(name) + ": crater depth, ft", m.craterDepthM.best / kFt, deep, deepError);
    };
    crater("Jangle Sugar on soil", 1.2, 3.5, 90, 21, 0.02, 0.17);
    crater("Mike on coral", 10400, 0, 6240, 164, 0.69, 1.8);
    crater("Bravo on coral", 15000, 7, 6000, 240, 0.66, 1.1);
    crater("Koon on coral", 110, 13.6, 800, 75, 0.58, 0.23);

    const Nuclear bravo(bomb(15000, 7));
    within("Bravo: brightest after, s", bravo.summary().brightestSeconds, 3.54, 3.95);
    near("Bravo: fireball then, radius in ft", bravo.frameAt(bravo.summary().brightestSeconds).fireballRadiusM / kFt, 9512, 0.06);

    // Redwing Cherokee burst 4350 ft up and left no fallout on the islands. The model's limit, from Glasstone & Dolan,
    // is 4870 ft, good to 30%. So it has fallout, but says that there may be little.
    const NuclearSummary cherokee = Nuclear(bomb(3800, 4350)).summary();
    truth("Cherokee: the model wrongly has fallout, and says it is not sure", cherokee.makesFallout && cherokee.nearFalloutLimit);
}

static void otherExplosions()
{
    // Nagasaki, 21 kt at 503 m. Glasstone & Dolan sec. 5.53: homes collapsed out to 7500 ft at about 3 psi, and were
    // repairable at 9000 ft and about 2 psi.
    const Nuclear nagasaki(bomb(21, 503 / kFt));
    near("Nagasaki: pressure at 7500 ft, psi", nagasaki.effectsAt(7500 * kFt).blast->overpressurePa / kPsi, 3, 0.03);
    near("Nagasaki: pressure at 9000 ft, psi", nagasaki.effectsAt(9000 * kFt).blast->overpressurePa / kPsi, 2, 0.13);

    // Beirut 2020: heard on video 1.276 s after the flash 630 m away, for 0.5 kt of TNT. Rigby et al. (2020), Shock
    // Waves 30, 671. About half of a nuclear explosion goes into blast (Glasstone & Dolan sec. 1.24), so 1 kt here.
    near("Beirut: blast arrives 630 m away, s", Nuclear(bomb(1, 0)).effectsAt(630).blast->arrivalSeconds, 1.276, 0.06);

    // Tsar Bomba 1961, 50 Mt at 4 km: https://nuclearweaponarchive.org/Russia/TsarBomba.html. Windows broke in places
    // out to 900 km, where layers of the air bend sound back down. The model has none of that.
    const Nuclear tsar(bomb(50000, 4000 / kFt));
    near("Tsar Bomba: cloud, km", tsar.summary().cloudTopM / 1000, 64, 0.33);
    near("Tsar Bomba: windows break out to, km", tsar.radiusOfOverpressure(kWindowBreakPa) / 1000, 900, 0.60);
}

// The mushroom clouds that come out of the simulation, against those that were seen. Nothing in it is fitted to them.
static void clouds()
{
    // Every one of them takes a few minutes, so that is for the table only. The smallest take the longest.
    std::vector<const BombTest *> chosen;
    for (const BombTest &s : kBombTests)
        if (table || (s.kt >= 8 && (&s - kBombTests) % 4 == 2))
            chosen.push_back(&s);
    std::vector<double> ratios(chosen.size());
    std::atomic<std::size_t> next{0};
    std::vector<std::thread> crew;
    for (unsigned i = 0; i < std::clamp(std::thread::hardware_concurrency() / 2, 1U, 4U); ++i)
        crew.emplace_back([&] {
            for (std::size_t k; (k = next++) < chosen.size();)
            {
                const BombTest &s = *chosen[k];
                CloudCause cause = CloudCause::fromNuclear(Nuclear(bomb(s.kt, s.burst)));
                cause.damp = s.site > 0 ? dampAt(37, -116) : dampAt(11.5, 163.8); // Nevada, or Bikini and Enewetak
                CloudRun run(cause, 64, 1);
                run.wait();
                double top = 0;
                for (const CloudFilm::Frame &f : run.film()->frames)
                    top = std::max(top, f.cloudTopM);
                ratios[k] = top / kFt / (s.top - s.site);
            }
        });
    for (std::thread &t : crew)
        t.join();
    double sum = 0, squares = 0, small = 0;
    int counted = 0, smalls = 0;
    for (std::size_t k = 0; k < chosen.size(); ++k)
    {
        const BombTest &s = *chosen[k];
        if (table)
            std::printf("%.0f\t%.0f\tsimulated cloud of %s, %g kt: ft above the ground\n", s.top - s.site, ratios[k] * (s.top - s.site), s.name, s.kt);
        const double error = std::log(ratios[k]);
        if (s.kt < 8)
        {
            small += error, ++smalls;
            continue;
        }
        sum += error, squares += error * error, ++counted;
    }
    const double mean = sum / counted;
    near("simulated clouds from 8 kt: height over that seen", std::exp(mean), 1, 0.1);
    near("simulated clouds from 8 kt: scatter around that", std::exp(std::sqrt(squares / counted - mean * mean)), 1, 0.3);
    if (smalls)
        near("simulated clouds below 8 kt: height over that seen", std::exp(small / smalls), 1, 0.3);
}

static void nuclear()
{
    congress();
    bombTests();
    otherExplosions();
}

// ---- Sea -------------------------------------------------------------------------------------------------------------

struct Gauge
{
    double latitude, longitude, heightM;
};

// Tohoku 2011: highest wave at every deep-sea recorder and every tide gauge outside Japan in the NOAA NCEI Global
// Historical Tsunami Database, doi:10.7289/V5PN93H7, event 5413.
static const Gauge kDeepSea[] = {
    {19.63, -156.51, 0.31}, {11.57, 154.59, 0.11}, {52.65, -156.94, 0.10}, {50.17, 171.84, 0.27},
    {44.45, 155.74, 0.54}, {30.55, 152.12, 0.74}, {42.62, 152.58, 0.67}, {38.71, 148.67, 1.78},
    {-8.49, -125.01, 0.18}, {-19.30, -74.75, 0.10}, {-17.98, -86.39, 0.09}, {-7.40, -93.50, 0.13},
    {49.63, -169.87, 0.22}, {48.94, 178.27, 0.27}, {12.88, 132.33, 0.07}, {4.05, 146.59, 0.13},
    {51.07, -164.02, 0.01}, {-5.29, 165.00, 0.20}, {-14.80, 153.58, 0.04}, {-15.80, 158.50, 0.04},
    {-9.50, -176.23, 0.14}, {39.34, -127.01, 0.19}, {32.25, -120.70, 0.10}, {16.03, -107.00, 0.15},
    {10.84, -100.08, 0.20}, {5.00, -90.85, 0.11},};
static const Gauge kTideGauges[] = {
    {-2.04, 147.37, 1.03}, {-2.04, 147.40, 1.08}, {1.37, 172.93, 0.27}, {-0.53, 166.91, 0.27},
    {21.95, -159.36, 0.88}, {19.73, -155.06, 1.33}, {20.04, -155.83, 1.04}, {20.89, -156.48, 2.00},
    {20.79, -156.99, 0.86}, {21.31, -157.87, 0.71}, {21.32, -158.12, 0.70}, {23.87, -166.28, 0.38},
    {16.74, -169.53, 0.18}, {13.15, 123.75, 0.29}, {8.73, 167.73, 0.66}, {52.94, -168.87, 0.84},
    {28.21, -177.36, 1.57}, {51.86, -176.63, 1.10}, {9.52, 138.13, 0.20}, {19.29, 166.62, 0.50},
    {15.23, 145.74, 0.80}, {52.73, 174.10, 1.57}, {53.88, -166.53, 0.51}, {57.12, -170.28, 0.61},
    {55.34, -160.50, 0.61}, {55.06, -162.32, 0.54}, {54.25, -133.03, 0.54}, {-2.82, -171.72, 0.16},
    {1.98, -157.47, 0.53}, {43.87, 146.82, 2.29}, {44.03, 145.86, 1.03}, {44.93, 147.63, 0.53},
    {46.67, 141.85, 0.09}, {47.05, 142.04, 0.07}, {46.63, 142.77, 0.42}, {47.41, 142.85, 0.16},
    {49.22, 143.12, 0.44}, {54.12, 159.98, 0.82}, {53.02, 158.65, 0.15}, {55.20, 166.00, 0.25},
    {44.36, 135.82, 0.15}, {45.89, 142.08, 0.19}, {-17.76, 168.31, 0.80}, {-15.52, 167.19, 0.54},
    {-17.60, 177.44, 0.29}, {-18.48, -70.32, 2.45}, {40.77, -124.22, 0.97}, {38.91, -123.71, 1.74},
    {41.75, -124.18, 2.47}, {42.74, -124.50, 2.02}, {-9.43, 159.96, 0.21}, {47.91, -124.64, 0.71},
    {48.37, -124.61, 0.43}, {44.62, -124.04, 0.43}, {43.35, -124.19, 0.71}, {46.91, -124.11, 0.46},
    {56.25, -134.65, 0.42}, {36.60, -121.89, 0.70}, {37.81, -122.47, 0.62}, {-37.55, 178.16, 0.39},
    {-34.41, 173.05, 0.38}, {-17.53, -149.57, 0.42}, {14.80, 120.30, 0.10}, {-8.91, -140.10, 1.56},
    {-21.14, -175.18, 0.60}, {-21.20, -159.78, 0.29}, {-29.28, -177.89, 0.31}, {35.18, -120.75, 2.02},
    {-14.28, -170.69, 0.53}, {1.44, 125.19, 0.10}, {16.84, -99.90, 1.05}, {34.41, -119.68, 1.02},
    {19.05, -104.33, 1.70}, {22.88, -109.90, 0.17}, {-23.12, -134.97, 0.24}, {37.77, -122.30, 0.51},
    {56.85, -154.30, 0.18}, {46.21, -123.77, 0.18}, {48.86, -122.76, 0.07}, {60.48, -145.87, 0.09},
    {55.46, -133.13, 0.31}, {58.20, -136.36, 0.21}, {48.55, -123.01, 0.10}, {45.55, -123.91, 0.35},
    {58.30, -134.41, 0.21}, {55.33, -131.63, 0.11}, {57.73, -152.51, 0.35}, {32.87, -117.26, 0.39},
    {33.72, -118.27, 0.49}, {38.07, -122.25, 0.07}, {64.50, -165.40, 0.04}, {57.20, -153.31, 0.38},
    {34.47, -120.67, 0.15}, {38.95, -123.73, 1.74}, {38.00, -122.97, 1.35}, {49.23, -124.81, 0.68},
    {48.12, -123.44, 0.59}, {38.06, -122.04, 0.04}, {55.99, -160.58, 0.15}, {48.10, -122.76, 0.16},
    {37.51, -122.21, 0.12}, {37.93, -122.40, 0.35}, {32.71, -117.17, 0.63}, {-39.88, -73.42, 1.59},
    {34.01, -118.50, 0.85}, {47.60, -122.33, 0.04}, {59.47, -151.68, 0.10}, {60.12, -149.43, 0.47},
    {57.05, -135.34, 0.40}, {59.44, -135.33, 0.21}, {46.27, -123.45, 0.06}, {47.27, -122.43, 0.06},
    {50.51, -128.03, 0.77}, {46.70, -123.97, 0.33}, {61.13, -146.32, 0.08}, {46.16, -123.41, 0.05},
    {59.55, -139.73, 0.35}, {-36.70, -73.11, 2.09}, {-12.07, -77.17, 1.44}, {-20.20, -70.15, 1.04},
    {-26.28, -80.12, 0.51}, {-27.06, -70.82, 2.14}, {-29.95, -71.34, 2.42}, {-16.21, -73.62, 0.63},
    {-2.22, -80.91, 1.61}, {-27.15, -109.45, 0.73}, {-0.75, -90.31, 2.26}, {-43.97, 168.62, 0.37},
    {-43.95, -176.56, 0.60}, {-44.02, -176.37, 0.91}, {-43.55, 172.67, 0.48}, {13.57, -89.84, 0.48},
    {-42.55, 147.93, 0.36}, {9.42, -84.17, 0.50}, {-0.43, -90.28, 0.86}, {-14.95, -147.71, 0.31},
    {-29.25, -177.90, 0.47}, {-23.16, 150.79, 0.41}, {-34.47, 150.91, 0.36}, {-41.05, 145.91, 0.16},
    {7.33, 134.46, 0.16}, {7.10, 171.37, 0.51}, {-16.72, -151.03, 0.34}, {-23.34, -149.48, 0.18},
    {-23.65, -70.40, 0.96}, {-33.58, -71.62, 0.89}, {-33.03, -71.63, 1.54}, {-35.36, -72.46, 1.93},
    {-41.48, -72.97, 0.15}, {13.82, 120.20, 0.18}, {-18.13, 178.42, 0.21}, {13.33, -87.82, 0.05},
    {-39.48, 176.92, 0.46}, {-46.09, 166.59, 0.09}, {-13.86, 136.42, 0.04}, {-38.34, 141.61, 0.12},
    {-45.81, 170.63, 0.11}, {48.65, -123.45, 0.79}, {-54.93, -67.61, 0.18}, {-37.64, 176.18, 0.28},
    {-41.28, 174.78, 0.17}, {-45.47, -72.82, 0.26}, {21.43, -157.79, 0.27}, {46.70, -123.96, 0.22},
    {-35.84, 174.50, 0.34}, {-36.83, 175.71, 0.78}, {-37.63, 176.19, 0.52}, {-43.73, -176.27, 0.78},
    {-38.07, 174.82, 0.20}, {-39.07, 174.03, 0.38}, {-40.84, 174.94, 0.22}, {-41.05, 173.03, 0.33},
    {-41.91, 171.43, 0.47}, {-43.57, 172.77, 0.55}, {-43.61, 172.72, 0.55}, {-44.39, 171.25, 0.78},
    {-45.95, 170.39, 0.52}, {-46.65, 168.41, 0.28}, {-36.92, 174.46, 0.34}, {-36.36, 174.18, 0.17},
    {-37.13, 175.52, 0.29}, {-42.41, 173.70, 0.38}, {-77.85, 166.77, 0.05}, {-22.97, -42.01, 0.11},
    {52.16, -128.14, 0.21}, {49.15, -125.91, 0.62}, {1.06, 127.47, 0.10}, {-2.53, 140.70, 0.85},
    {-1.85, 138.73, 0.93}, {-0.50, 130.52, 0.47}, {-0.08, 129.43, 0.22},};

// The same tsunami on open coasts outside Japan: how high above the sea the marks were that it left, by the surveys made
// afterwards. All 426 heights of that kind in the same database, joined by geometric mean into squares of 0.2 degrees.
static const Gauge kSurveys[] = {
    {-2.62, 140.76, 1.28}, {-2.60, 140.71, 0.93}, {-2.46, 140.37, 1.30}, {22.16, -159.32, 3.15},
    {22.22, -159.39, 3.95}, {21.53, -158.23, 3.09}, {21.51, -158.15, 2.41}, {21.64, -158.06, 3.64},
    {21.65, -157.93, 2.83}, {21.56, -157.87, 1.52}, {21.29, -157.72, 1.70}, {21.38, -158.15, 2.09},
    {20.91, -156.39, 2.13}, {20.73, -156.46, 1.29}, {20.89, -156.47, 1.93}, {20.60, -156.42, 2.44},
    {19.70, -156.03, 2.46}, {19.88, -155.92, 2.73}, {20.09, -155.86, 2.09}, {19.73, -155.06, 1.49},
    {19.48, -154.84, 2.22}, {19.26, -155.19, 1.67}, {19.12, -155.51, 2.41}, {19.51, -155.94, 2.73},
    {19.11, -155.91, 2.38}, {19.99, -155.24, 1.85}, {18.96, -155.63, 2.55}, {19.64, -156.00, 2.83},
    {19.38, -155.90, 3.09}, {21.96, -159.35, 1.83}, {-0.73, -90.29, 2.39}, {-0.49, -90.33, 1.44},
    {-0.83, -89.53, 1.62}, {-0.77, -89.46, 2.89}, {-0.90, -89.61, 2.33}, {-0.70, -89.28, 2.50},
    {-0.60, -90.54, 1.95}, {-0.53, -90.47, 3.28}, {-0.35, -90.58, 1.00}, {-0.22, -90.61, 1.30},
    {-0.20, -90.65, 2.55}, {-0.61, -90.89, 2.26}, {-0.56, -90.96, 2.80}, {-0.33, -91.30, 1.77},
    {-0.69, -91.25, 2.53}, {-0.96, -90.97, 1.33}, {-9.76, -139.11, 2.25}, {-9.74, -138.93, 2.46},
    {-9.81, -139.04, 2.67}, {-9.36, -140.06, 2.58}, {-9.44, -140.05, 2.58}, {-8.88, -140.09, 3.18},
    {-17.51, -149.47, 1.70}, {-17.56, -149.33, 1.62}, {-17.51, -149.83, 1.21}, {44.06, 145.87, 2.03},
    {43.73, 145.53, 1.40}, {43.87, 146.82, 1.89}, {43.83, 146.75, 1.50},};

// How far a slipping fault lifts the ground, per metre of slip straight up its slope. Okada (1985), Bull. Seismol. Soc.
// Am. 75, 1135, Eq. 26 for equal elastic constants. x runs along the fault from one end, y away from its lower edge
// towards the upper, `deep` is the depth of the lower edge.
static double lifted(double x, double y, double deep, double dip, double length, double width)
{
    const double c = std::cos(dip), s = std::sin(dip), p = y * c + deep * s, q = y * s - deep * c;
    const auto corner = [&](double xi, double eta) {
        const double r = std::sqrt(xi * xi + eta * eta + q * q), wide = std::hypot(xi, q);
        const double i5 = std::abs(xi) < 1e-9 ? 0 : std::atan((eta * (wide + q * c) + wide * (r + wide) * s) / (xi * (r + wide) * c)) / c;
        return -((eta * s - q * c) * q / (r * (r + xi)) + s * std::atan(xi * eta / (q * r)) - i5 * s * c) / (2 * kPi);
    };
    return corner(x, p) - corner(x, p - width) - corner(x - length, p) + corner(x - length, p - width);
}

static std::shared_ptr<const Relief> relief;

static void finish(const Sea &sea)
{
    while (!sea.progress().finished)
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
}

static void tohoku()
{
    near("fault: Okada's own check, case 2", lifted(2, 3, 4, 70 * kPi / 180, 3, 2), -3.564e-2, 1e-4);

    // Source 1 of MacInnes et al. (2013), Bull. Seismol. Soc. Am. 103, 1474: a single fault of 300 by 150 km around the
    // Global CMT solution (37.52 N, 143.05 E, 20 km deep, strike 203, dip 10, slip along 88 degrees), 5.3e22 N m, 40 GPa.
    const double length = 300e3, width = 150e3, dip = 10 * kPi / 180, strike = 203 * kPi / 180;
    const double slip = 5.3e22 / (4e10 * length * width) * std::sin(88 * kPi / 180), deep = 20e3 + width / 2 * std::sin(dip);
    SeaSource s;
    s.ground = [=](double r, double bearing, double seconds) {
        const double x = r * std::cos(bearing - strike) + length / 2, y = width / 2 * std::cos(dip) - r * std::sin(bearing - strike);
        return slip * lifted(x, y, deep, dip, length, width) * std::min(seconds / 30, 1.0);
    };
    s.groundReachM = 600e3, s.groundSeconds = 30;
    SeaSettings settings;
    settings.hours = 24;
    const Sea sea(Scenario{}, 37.52, 143.05, relief, s, settings);
    finish(sea);

    // Heights below 5 cm are left out: the database gives them to one digit.
    const auto compare = [&](const std::string &name, const std::vector<Gauge> &gauges, bool shore, double meanError, double spread) {
        std::vector<double> logs;
        int inside = 0;
        for (const Gauge &g : gauges)
        {
            const SeaAt at = sea.at(g.latitude, g.longitude);
            if (g.heightM < 0.05 || at.arrivalSeconds < 0)
                continue;
            const Range &model = shore ? at.shoreM : at.peakM;
            if (table)
                std::printf("%.3g\t%.3g\t%s at %.2f %.2f, m\n", g.heightM, model.best, name.c_str(), g.latitude, g.longitude);
            logs.push_back(std::log(model.best / g.heightM));
            inside += g.heightM >= model.low && g.heightM <= model.high;
        }
        double mean = 0, square = 0;
        for (double l : logs)
            mean += l / static_cast<double>(logs.size()), square += l * l / static_cast<double>(logs.size());
        near(name + ": height over that measured", std::exp(mean), 1, meanError);
        near(name + ": scatter around that", std::exp(std::sqrt(square - mean * mean)), 1, spread);
        return static_cast<double>(inside) / static_cast<double>(logs.size());
    };
    compare("Tohoku 2011, deep sea", {std::begin(kDeepSea), std::end(kDeepSea)}, false, 0.07, 0.45);
    const double inside = compare("Tohoku 2011, tide gauges", {std::begin(kTideGauges), std::end(kTideGauges)}, true, 1.45, 1.40);
    near("Tohoku 2011, tide gauges: share within the printed range", inside, 1, 0.42);
    const double coasts = compare("Tohoku 2011, surveyed coasts", {std::begin(kSurveys), std::end(kSurveys)}, true, 0.12, 0.60);
    near("Tohoku 2011, surveyed coasts: share within the printed range", coasts, 1, 0.33);
}

static void chicxulub()
{
    // Range et al. (2022), AGU Advances 3, e2021AV000627: 14 km, 2650 kg/m3, 12 km/s, straight down into 1 km of water.
    // Four hours later 3.9e19 J was left in the waves. Offshore of many North Atlantic coasts they were over 10 m high.
    // Their continents were those of the time. On a finer grid than usual, or the crater would only be estimated.
    const Scenario scenario{14e3, 2650, 12000, 90, 2500, 1000, 0};
    SeaSettings settings;
    settings.hours = 4, settings.columns = 2304;
    const Sea sea(scenario, 23.5, -90, relief, SeaSource::fromLaws(Simulation(scenario)), settings);
    finish(sea);
    truth("Chicxulub: simulated", sea.progress().craterWave == CraterWave::Simulated);
    near("Chicxulub: energy of the waves after 4 hours, J", sea.progress().energyJ, 3.9e19, 3.6);
    within("Chicxulub: waves in the Gulf of Mexico, m", sea.at(25, -92).peakM.best, 100, 1500);
    truth("Chicxulub: over 10 m off Florida", sea.at(30, -78).peakM.best > 10);
}

static void seas()
{
    if (auto loaded = Relief::load("Content/Data/Relief.bin"))
        relief = std::make_shared<const Relief>(std::move(*loaded));
    truth("Content/Data/Relief.bin is there", relief != nullptr);
    if (!relief)
        return;
    tohoku();
    chicxulub();
}

int main(int argc, char **argv)
{
    std::vector<std::string> wanted(argv + 1, argv + argc);
    if (!wanted.empty() && wanted[0] == "table")
        table = true, wanted.erase(wanted.begin());
    const struct
    {
        const char *name;
        void (*run)();
    } groups[] = {{"airbursts", airbursts}, {"impacts", impacts}, {"nuclear", nuclear}, {"clouds", clouds}, {"sea", seas}};
    for (const auto &g : groups)
        if (wanted.empty() || wanted[0] == g.name)
            g.run();
    std::fprintf(table ? stderr : stdout, "%d checks, %d failures\n", checks, failures);
    return failures || !checks ? 1 : 0;
}
