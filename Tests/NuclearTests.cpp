#include "ImpactCore/Nuclear.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <tuple>
#include <utility>

using namespace impact;

static int failures = 0;
static int checks = 0;

static void near(const std::string &what, double got, double want, double relative)
{
    ++checks;
    if (!(std::abs(got - want) <= relative * std::abs(want)))
    {
        ++failures;
        std::printf("FAIL %s: got %.6g, wanted %.6g within %.1f%%\n", what.c_str(), got, want, relative * 100);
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

constexpr double kFt = 0.3048, kYard = 0.9144, kMile = 1609.344, kPsi = kPascalPerPsi;

static NuclearScenario burst(double kt, double heightM, double fission = 1)
{
    NuclearScenario c;
    c.yieldKt = kt;
    c.burstHeightM = heightM;
    c.fissionShare = fission;
    return c;
}

static double ground(double slantM, double heightM) { return std::sqrt(slantM * slantM - heightM * heightM); }

// The tolerances below are the errors we found, rounded up. Docs/NUCLEAR.md lists them. [GD] is Glasstone & Dolan.

static void blast()
{
    // Worked examples in [GD] chapter III.
    near("125 kt at 5500 ft: 4 psi reaches 13,000 ft", Nuclear(burst(125, 5500 * kFt)).radiusOfOverpressure(4 * kPsi), 13000 * kFt, 0.04);
    near("125 kt: best height for 4 psi is 5500 ft", furthestReachBurstHeight(125, 4 * kPsi), 5500 * kFt, 0.10);
    near("80 kt at 860 ft: 1000 psi reaches 475 ft", Nuclear(burst(80, 860 * kFt)).radiusOfOverpressure(1000 * kPsi), 475 * kFt, 0.03);
    const Nuclear mid(burst(160, 3000 * kFt));
    near("160 kt at 3000 ft: dynamic pressure 3 psi at 6000 ft", mid.effectsAt(6000 * kFt).blast->dynamicPressurePa, 3 * kPsi, 0.13);
    near("160 kt at 3000 ft: blast lasts 1.0 s at 4000 ft", mid.effectsAt(4000 * kFt).blast->seconds, 1.0, 0.15);
    near("1 Mt at 5000 ft: arrives after 40 s at 10 miles", Nuclear(burst(1000, 5000 * kFt)).effectsAt(10 * kMile).blast->arrivalSeconds, 40, 0.04);

    // [GD] Fig. 3.73c, 1 kt. Its 1 psi for a burst on the ground is closer in than every later source, see below.
    const Nuclear onGround(burst(1, 0));
    near("1 kt on the ground, 15 psi", onGround.radiusOfOverpressure(15 * kPsi), 790 * kFt, 0.08);
    near("1 kt on the ground, 10 psi", onGround.radiusOfOverpressure(10 * kPsi), 1060 * kFt, 0.05);
    near("1 kt on the ground, 4 psi", onGround.radiusOfOverpressure(4 * kPsi), 1650 * kFt, 0.08);
    near("1 kt on the ground, 2 psi", onGround.radiusOfOverpressure(2 * kPsi), 2550 * kFt, 0.12);
    near("1 kt on the ground, 1 psi", onGround.radiusOfOverpressure(kPsi), 3820 * kFt, 0.24);
    // The same against three sources that do not depend on it. The standard explosion of the Defense Nuclear Agency
    // (1984), free air, with twice the energy for the ground:
    const auto standard = [](double r) {
        const double s = r / 445.42;
        return 3.04e11 / (r * r * r) + 1.13e9 / (r * r) + 7.9e6 / (r * std::sqrt(std::log(s + 3 * std::exp(-std::sqrt(s) / 3))));
    };
    for (const double psi : {15.0, 10.0, 5.0, 4.0, 2.0, 1.0, 0.5})
        near("DNA standard at " + std::to_string(psi) + " psi", standard(onGround.radiusOfOverpressure(psi * kPsi) / std::cbrt(2.0)), psi * kPsi, 0.05);
    // The US rules for storing explosives, DESR 6055.09. About half of a nuclear explosion goes into blast ([GD] Sec. 1.24),
    // so for half the weight in TNT:
    const double pounds = 0.5e6 * 2.2046226;
    for (const auto &[factor, psi] : {std::pair{18.0, 3.5}, {24.0, 2.3}, {30.0, 1.7}, {50.0, 0.9}})
        near("DESR 6055.09 at " + std::to_string(psi) + " psi", onGround.radiusOfOverpressure(psi * kPsi), factor * std::cbrt(pounds) * kFt, 0.03);
    // A Soviet handbook of 1987, read from its chart:
    for (const auto &[psi, feet, error] : {std::tuple{10.0, 1137.0, 0.10}, {5.0, 1651.0, 0.08}, {2.0, 2955.0, 0.06}, {1.0, 4990.0, 0.07}})
        near("Soviet handbook at " + std::to_string(psi) + " psi", onGround.radiusOfOverpressure(psi * kPsi), feet * kFt, error);
    const auto furthest = [](double psi) { return Nuclear(burst(1, furthestReachBurstHeight(1, psi * kPsi))).radiusOfOverpressure(psi * kPsi); };
    near("1 kt at the best height, 15 psi", furthest(15), 1180 * kFt, 0.14);
    near("1 kt at the best height, 10 psi", furthest(10), 1430 * kFt, 0.08);
    near("1 kt at the best height, 4 psi", furthest(4), 2600 * kFt, 0.04);
    near("1 kt at the best height, 2 psi", furthest(2), 4200 * kFt, 0.04);
    near("1 kt at the best height, 1 psi", furthest(1), 7030 * kFt, 0.10);

    // [GD] Table 3.07: wind and dynamic pressure of an ideal shock front.
    const Nuclear big(burst(1000, 0));
    near("dynamic pressure at 10 psi", big.effectsAt(big.radiusOfOverpressure(10 * kPsi)).blast->dynamicPressurePa, 2.2 * kPsi, 0.04);
    for (const auto &[psi, mph] : {std::pair{50.0, 934.0}, {20.0, 502.0}, {10.0, 294.0}, {5.0, 163.0}, {2.0, 70.0}})
        near("wind at " + std::to_string(psi) + " psi", big.effectsAt(big.radiusOfOverpressure(psi * kPsi)).blast->windMps, mph * kMile / 3600, 0.02);

    // An air burst spreads moderate pressure further than a ground burst: the Mach stem.
    truth("Mach stem", Nuclear(burst(100, furthestReachBurstHeight(100))).radiusOfOverpressure(5 * kPsi) > 1.3 * Nuclear(burst(100, 0)).radiusOfOverpressure(5 * kPsi));
    near("best height grows as the cube root", furthestReachBurstHeight(1000), 10 * furthestReachBurstHeight(1), 1e-9);
    truth("best height stays usable", validate(burst(100000, furthestReachBurstHeight(100000))).empty());
    truth("no blast below the limit of the fit", !Nuclear(burst(0.01, 0)).effectsAt(1000e3).blast);
}

static void heat()
{
    // [GD] Fig. 7.42: slant range in miles for a heat in cal/cm2, burst at 200 W^0.4 ft.
    // The book's own equation and transmittance chart, which we use, reach further than this figure for large yields.
    const double figure[][4] = {{1, 3, 0.567, 0.03},   {1, 8, 0.343, 0.05},    {1, 25, 0.199, 0.04},  {10, 3, 1.78, 0.05},    {10, 8, 1.11, 0.03},
                                {10, 25, 0.62, 0.03},  {100, 3, 4.48, 0.04},   {100, 8, 3.06, 0.02},  {100, 50, 1.35, 0.02},  {1000, 3, 10.45, 0.06},
                                {1000, 8, 7.31, 0.09}, {1000, 25, 4.81, 0.07}, {10000, 3, 20.8, 0.15}, {10000, 8, 15.6, 0.20}, {10000, 50, 9.37, 0.10}};
    for (const auto &[kt, cal, miles, error] : figure)
    {
        const double height = 200 * std::pow(kt, 0.4) * kFt;
        const Nuclear n(burst(kt, height, 0.5));
        near("Fig. 7.42, " + std::to_string(kt) + " kt, " + std::to_string(cal) + " cal/cm2", std::hypot(n.radiusOfHeat(cal * kJm2PerCalCm2), height), miles * kMile, error);
    }
    // [GD] Sec. 7.85 example: a second after 500 kt, 40% of the heat has been sent. Its power is 0.59 of the peak in
    // the figure; Brode's Eq. 75 gives 0.70.
    const Nuclear half(burst(500, 5000 * kFt));
    near("500 kt: peak at 0.64 s", half.summary().brightestSeconds, 0.64, 0.01);
    near("500 kt: total heat is 175 kt", half.summary().heatEnergyJ, 175 * kJoulesPerKt, 0.001);
    near("500 kt: heat sent by 1 s", half.frameAt(1).heatSent, 0.40, 0.05);
    near("500 kt: power at 1 s", half.frameAt(1).lightShare, 0.59, 0.20);
    near("80% by ten times the peak", half.frameAt(half.summary().heatSeconds).heatSent, 0.8, 1e-9);
    // [GD] Table 7.101, share of the yield sent as heat near the ground.
    const double share[][3] = {{1, 40, 0.21}, {1, 100, 0.26}, {10, 200, 0.25}, {100, 400, 0.25}, {1000, 1000, 0.26}, {10000, 2000, 0.26}, {10000, 7000, 0.35}, {1000, 0, 0.18}};
    for (const auto &[kt, feet, want] : share)
    {
        const NuclearSummary m = Nuclear(burst(kt, feet * kFt)).summary();
        near("Table 7.101 at " + std::to_string(kt) + " kt", m.heatEnergyJ / m.energyJ, want, 0.03);
    }

    // Burn limits rise with yield: a longer pulse has time to cool ([GD] Fig. 12.65).
    const auto limit = [](double kt) {
        const Nuclear n(burst(kt, 200 * std::pow(kt, 0.4) * kFt));
        return n.effectsAt(n.radiusOfBurn(NuclearBurn::Second) * 0.9999).heat.exposureCalCm2();
    };
    near("second-degree burn at 1 kt", limit(1), 4.0, 0.01);
    near("second-degree burn at 1 Mt", limit(1000), 6.2, 0.01);

    // The curve of the Earth hides a fireball on the ground, and hides a high one only much further out.
    truth("hidden far away", Nuclear(burst(1000, 0)).effectsAt(250e3).heat.exposureJm2 == 0);
    truth("high burst still seen", Nuclear(burst(1000, 10000)).effectsAt(250e3).heat.visibleShare == 1);
    truth("haze", Nuclear([] { NuclearScenario c = burst(100, 1000); c.visibilityM = 5000; return c; }()).radiusOfHeat(1e5) < Nuclear(burst(100, 1000)).radiusOfHeat(1e5));
}

static void radiation()
{
    // Worked examples in [GD] chapter VIII, in rad. 1 rad = 0.01 Gy.
    const NuclearDose far = *Nuclear(burst(1000, 3200 * kFt, 0.5)).effectsAt(ground(4000 * kYard, 3200 * kFt)).dose;
    near("1 Mt, half fission, 4000 yards: neutrons 0.12", far.neutronGy.best, 0.0012, 0.02);
    near("1 Mt, half fission, 4000 yards: all 8.3", far.totalGy.best, 0.083, 0.14);
    // The book reads the upper curve for this one. Ours is the middle of the two, so it must lie below, within its spread.
    const NuclearDose small = *Nuclear(burst(10, 300 * kFt)).effectsAt(ground(1500 * kYard, 300 * kFt)).dose;
    truth("10 kt, 1500 yards: 160 is within the spread", small.neutronGy.low < 1.6 && small.neutronGy.best < 1.6 && small.neutronGy.high > 1.5);
    near("20 kt on the ground, 1000 yards: gamma 3675", Nuclear(burst(20, 0)).effectsAt(1000 * kYard).dose->gammaGy.best, 36.75, 0.12);
    truth("no source above 20 Mt", !Nuclear(burst(20001, 0)).effectsAt(1000).dose && !Nuclear(burst(20001, 0)).radiusOfDose(1));
    truth("source at 20 Mt", Nuclear(burst(20000, 0)).effectsAt(1000).dose.has_value());
    truth("health bands", radiationEffect(0) != radiationEffect(0.01) && radiationEffect(0.01) != radiationEffect(0.5) && radiationEffect(3) != radiationEffect(8) &&
                              radiationEffect(60) != radiationEffect(20));
    near("half fission from 100 kt", typicalFissionShare(100), 0.5, 1e-12);
    near("all fission to 20 kt", typicalFissionShare(20), 1.0, 1e-12);
}

static void observations()
{
    // Hiroshima and Nagasaki. The model reads high for heat and dose there, see Docs/NUCLEAR.md.
    const Nuclear hiroshima(nuclearPresets()[0].scenario), nagasaki(nuclearPresets()[1].scenario);
    const auto heatAt = [](const Nuclear &n, double miles) { return n.effectsAt(miles * kMile).heat.exposureCalCm2(); };
    near("Hiroshima, 1 mile: 8 to 9 cal/cm2", heatAt(hiroshima, 1), 8.5, 0.62);
    near("Hiroshima, 9000 ft: 3 cal/cm2", heatAt(hiroshima, 9000 / 5280.0), 3, 0.58);
    near("Hiroshima, 3200 ft: 45 cal/cm2", heatAt(hiroshima, 3200 / 5280.0), 45, 0.32);
    near("Nagasaki, 11,000 ft: 3.4 cal/cm2", heatAt(nagasaki, 11000 / 5280.0), 3.4, 0.20);
    // This one does not fit the one before: heat should fall by three times between the two, not by 1.6.
    near("Nagasaki, 1.17 miles: 5 to 6 cal/cm2", heatAt(nagasaki, 1.17), 5.5, 1.50);
    // Gamma dose in the open, Radiation Effects Research Foundation.
    for (const auto &[km, want] : {std::pair{1.0, 3.9}, {1.5, 0.49}, {2.0, 0.071}, {2.5, 0.012}})
    {
        const double got = hiroshima.effectsAt(1000 * km).dose->gammaGy.best;
        truth("Hiroshima gamma dose is high, by less than 2.5 times", got > want && got < 2.5 * want);
    }
    for (const auto &[km, want] : {std::pair{1.0, 7.8}, {1.5, 0.89}, {2.0, 0.13}, {2.5, 0.021}})
    {
        const double got = nagasaki.effectsAt(1000 * km).dose->gammaGy.best;
        truth("Nagasaki gamma dose is high, by less than 2.2 times", got > want && got < 2.2 * want);
    }
    // Multistorey brick buildings were destroyed to 4400 ft at Hiroshima and 5300 ft at Nagasaki (Manhattan Engineer
    // District, 1946). blastDamage() puts that at 42.6 kPa. All homes were seriously damaged to 6500 and 8000 ft.
    near("Hiroshima brick buildings", hiroshima.radiusOfOverpressure(42600), 4400 * kFt, 0.08);
    near("Nagasaki brick buildings", nagasaki.radiusOfOverpressure(42600), 5300 * kFt, 0.10);
    near("Hiroshima wooden homes", hiroshima.radiusOfOverpressure(26800), 6500 * kFt, 0.05);
    near("Nagasaki wooden homes", nagasaki.radiusOfOverpressure(26800), 8000 * kFt, 0.22);
    // Glass broke here and there out to 60,000 ft from Nagasaki; a tenth of it did at 7 miles.
    truth("glass at 60,000 ft", nagasaki.effectsAt(60000 * kFt).blast->overpressurePa > kWindowBreakPa);
    truth("no fallout from either", !hiroshima.falloutAt(5000, 0) && !nagasaki.falloutAt(5000, 0) && !hiroshima.summary().makesFallout);
    truth("no crater from either", hiroshima.summary().craterRadiusM.high == 0 && nagasaki.summary().craterDepthM.high == 0);
}

static void groundAndCloud()
{
    // [GD] Fig. 6.72 gives 61 and 28 ft for 1 kt on dry soil; sizes grow as W^0.3.
    const NuclearSummary m = Nuclear(burst(1000, 0)).summary();
    near("1 Mt crater radius, dry soil", m.craterRadiusM.best, 61 * std::pow(1000, 0.3) * kFt, 1e-9);
    truth("crater range is in order", m.craterRadiusM.low < m.craterRadiusM.best && m.craterRadiusM.best < m.craterRadiusM.high);
    truth("1 Mt at 450 ft makes no crater ([GD] Sec. 2.21)", Nuclear(burst(1000, 455 * kFt)).summary().craterRadiusM.high == 0);
    // Norment (1977), Table 1, in metres above the burst. [GD] Sec. 2.17 has 10 kt a fifth lower, at 19,000 ft.
    const NuclearSummary ten = Nuclear(burst(10, 1000 * kFt)).summary(), hundred = Nuclear(burst(100, 0)).summary();
    near("10 kt cloud top", ten.cloudTopM - 1000 * kFt, 7283, 0.001);
    near("10 kt cloud base", ten.cloudBaseM - 1000 * kFt, 3998, 0.001);
    near("100 kt cloud top", hundred.cloudTopM, 13551, 0.002);
    near("100 kt cloud base", hundred.cloudBaseM, 8107, 0.001);
    near("10 kt cloud radius", ten.cloudRadiusM, 5000 * kFt, 0.35);
    // Its Table 1 also gives DASA 1251's fit for 1 and 10 Mt.
    near("1 Mt cloud top", Nuclear(burst(1000, 0)).summary().cloudTopM, 21634, 0.09);
    near("1 Mt cloud base", Nuclear(burst(1000, 0)).summary().cloudBaseM, 13277, 0.20);
    near("10 Mt cloud top", Nuclear(burst(10000, 0)).summary().cloudTopM, 32519, 0.10);
    double last = 0;
    bool taller = true;
    for (double kt = 0.1; kt < 50000; kt *= 1.02)
    {
        const double top = Nuclear(burst(kt, 0)).summary().cloudTopM;
        taller = taller && top > last;
        last = top;
    }
    truth("a stronger bomb always has a taller cloud", taller);
    // Castle Bravo, on soaked coral: a much wider, shallower crater than the charts give. The cloud is from DASA 1251.
    const NuclearSummary bravo = Nuclear(nuclearPresets()[2].scenario).summary();
    near("Bravo cloud top", bravo.cloudTopM, 114000 * kFt, 0.08);
    near("Bravo crater radius", bravo.craterRadiusM.high, 3000 * kFt, 0.55);
    near("Bravo crater depth", bravo.craterDepthM.high, 250 * kFt, 1.20);
    truth("craters take a moment to open", bravo.craterSeconds > 1 && bravo.craterSeconds < 10);
    // [GD] Sec. 2.05 and 2.32: 1 Mt is 5700 ft across after 10 s and dark by 50 s.
    const Nuclear big(burst(1000, 6500 * kFt));
    near("1 Mt fireball at 10 s", big.frameAt(10).fireballRadiusM, 2850 * kFt, 0.001);
    near("20 kt fireball at 0.15 s ([GD] Fig. 2.121)", Nuclear(burst(20, 1000)).frameAt(0.15).fireballRadiusM, 643 * kFt, 0.005);
    bool inside = true;
    for (double kt : {20.0, 1e3, 1e4, 1e5, 1e6})
        for (double t = 0.05; t < 30; t *= 1.3)
            if (const NuclearFrame f = Nuclear(burst(kt, 0)).frameAt(t); f.blastRadiusM)
                inside &= f.fireballRadiusM <= 1.02 * *f.blastRadiusM;
    truth("no fireball outruns its shock wave", inside);
    near("1 Mt cloud after 66 s: 6 miles ([GD] Table 2.12)", big.frameAt(66).cloudTopM - big.scenario().burstHeightM, 6 * kMile, 0.12);
    near("1 Mt fireball dark by 50 s", big.summary().fadedSeconds, 50, 0.45);
    truth("fireball fades", big.frameAt(big.summary().fadedSeconds + 1).fireballK < 801 && big.frameAt(1e6).fireballK >= 288);
}

static void fallout()
{
    // The sample runs printed by Hanifen (1980), pages 72 to 75: 10 kt, all fission, shear 0.1 knots per 1000 ft.
    // Nautical miles of 6080 ft, roentgen per hour at one hour. The thesis steps by 0.05 miles.
    constexpr double nautical = 6080 * kFt, knot = nautical / 3600;
    struct Run
    {
        double knots, peak, reach[5];
    };
    for (const Run &run : {Run{1, 5531, {10.10, 8.10, 5.95, 4.15, 2.40}}, Run{3, 3153, {24.40, 18.60, 12.70, 7.90, 3.35}},
                           Run{5, 2193, {36.15, 26.80, 17.45, 9.95, 3.00}}, Run{10, 1244, {60.40, 42.65, 25.35, 11.70, 1.45}}})
    {
        NuclearScenario c = burst(10, 0);
        c.windMps = run.knots * knot;
        c.windShearMpsPerKm = 0.1 * knot / kFt;
        const Nuclear n(c);
        const double rates[] = {0.1, 0.3, 1, 3, 10};
        for (int i = 0; i < 5; ++i)
            truth("WSEG-10 sample run, reach", std::abs(*n.falloutReach(rates[i]) / nautical - run.reach[i]) < 0.052);
        double peak = 0;
        for (double x = 0; x < 1; x += 0.05)
            peak = std::max(peak, 100 * n.falloutAt(x * nautical, 0)->rateAtOneHourGyH);
        near("WSEG-10 sample run, highest rate", peak, run.peak, 0.002);
        if (run.knots == 5)
        {
            near("WSEG-10 sample run, 100 R/h at its widest", 100 * n.falloutAt(9.95 * nautical, 1.09 * nautical)->rateAtOneHourGyH, 100, 0.02);
            near("WSEG-10 sample run, 10 R/h at its widest", 100 * n.falloutAt(22.90 * nautical, 2.60 * nautical)->rateAtOneHourGyH, 10, 0.02);
        }
    }

    // [GD] Sec. 9.98 example: 10 Mt, half fission, 30 mph. 900, 310 and 180 rad/h at 100, 200 and 300 miles.
    NuclearScenario c = burst(10000, 0, 0.5);
    c.windMps = 30 * kMile / 3600;
    const Nuclear big(c);
    near("10 Mt at 100 miles", big.falloutAt(100 * kMile, 0)->rateAtOneHourGyH, 9.0, 0.05);
    near("10 Mt at 200 miles", big.falloutAt(200 * kMile, 0)->rateAtOneHourGyH, 3.1, 0.31);
    near("10 Mt at 300 miles", big.falloutAt(300 * kMile, 0)->rateAtOneHourGyH, 1.8, 0.13);
    near("10 Mt, arrival at 100 miles", big.falloutAt(100 * kMile, 0)->arrivalSeconds, 2.6 * 3600, 0.41);
    near("10 Mt, arrival at 200 miles", big.falloutAt(200 * kMile, 0)->arrivalSeconds, 6 * 3600, 0.17);
    near("10 Mt, arrival at 300 miles", big.falloutAt(300 * kMile, 0)->arrivalSeconds, 9.3 * 3600, 0.12);
    // Castle Bravo: fallout began 4 to 6 hours after the burst 100 miles away, with 3300 rad in 96 hours at the worst place.
    const FalloutPoint rongelap = *Nuclear(nuclearPresets()[2].scenario).falloutAt(100 * kMile, 0);
    truth("Bravo arrival", rongelap.arrivalSeconds > 4 * 3600 && rongelap.arrivalSeconds < 6 * 3600);
    near("Bravo dose", rongelap.doseGy(0, rongelap.arrivalSeconds + 96 * 3600), 33, 0.25);

    // 115 miles away and some 25 miles to the side, 220 rad was measured. The model gives nearly three times as much.
    const FalloutPoint side = *Nuclear(nuclearPresets()[2].scenario).falloutAt(std::sqrt(115.0 * 115 - 25 * 25) * kMile, 25 * kMile);
    near("Bravo dose to the side", side.doseGy(0, side.arrivalSeconds + 96 * 3600), 2.2, 1.9);

    // [GD] Table 9.19, decay from 1000 at one hour.
    const FalloutPoint one{1, 3600};
    for (const auto &[hours, want] : {std::pair{2.0, 400.0}, {10.0, 63.0}, {24.0, 23.0}, {48.0, 10.0}, {100.0, 4.0}, {1000.0, 0.24}})
        near("decay after " + std::to_string(hours) + " h", 1000 * one.rateGyH(hours * 3600), want, 0.10);
    double sum = 0;
    for (double t = 7200 + 5; t < 14 * 3600; t += 10)
        sum += one.rateGyH(t) * 10 / 3600;
    near("dose is the rate added up", one.doseGy(7200, 14 * 3600), sum, 1e-3);
    near("shelter divides the dose", one.doseGy(7200, 1e5, 20), one.doseGy(7200, 1e5) / 20, 1e-12);
    truth("nothing before it arrives", one.doseGy(0, 3599) == 0 && one.rateGyH(3599) == 0 && one.doseGy(5000, 4000) == 0);

    // Directions and limits.
    c.windToDeg = 45;
    const Nuclear turned(c);
    near("downwind bearing", turned.falloutToward(50e3, 45)->rateAtOneHourGyH, turned.falloutAt(50e3, 0)->rateAtOneHourGyH, 1e-12);
    truth("little upwind", turned.falloutToward(50e3, 225)->rateAtOneHourGyH < 0.01 * turned.falloutToward(50e3, 45)->rateAtOneHourGyH);
    truth("none for a high burst", !Nuclear(burst(100, 5000)).falloutAt(0, 0) && !Nuclear(burst(100, 5000)).falloutReach(1));
    truth("not covered below 1 kt", !Nuclear(burst(0.5, 0)).falloutAt(0, 0) && Nuclear(burst(0.5, 0)).summary().makesFallout);
    c.windMps = 0;
    truth("no wind is fine", std::isfinite(Nuclear(c).falloutAt(1000, 1000)->rateAtOneHourGyH));
}

static void input()
{
    truth("default is valid", validate(NuclearScenario{}).empty());
    for (const NuclearPreset &preset : nuclearPresets())
        truth(std::string("preset ") + preset.id, validate(preset.scenario).empty() && preset.latitudeDeg.has_value() == preset.longitudeDeg.has_value());
    truth("too small", !validate(burst(0.001, 0)).empty());
    truth("too large", !validate(burst(1.1e7, 0)).empty());
    truth("not a number", !validate(burst(std::nan(""), 0)).empty() && !validate(burst(1, std::nan(""))).empty() && !validate(burst(1, 0, std::nan(""))).empty());
    truth("too high", !validate(burst(1, 13000)).empty() && !validate(burst(1e5, 13000)).empty() && !validate(burst(1e6, 46000)).empty());
    truth("a giant can explode higher", validate(burst(1.01e5, 45000)).empty() && validate(burst(1e7, 45000)).empty());
    truth("below ground", !validate(burst(1, -1)).empty());
}

// Every yield and height a slider can reach: finite, never negative, fading with distance, and no jumps.
// The wave that is drawn behind the front is as long as the pressure lasts.
static void wave()
{
    for (const double kt : {1.0, 300.0, 10000.0})
        for (const double psi : {10.0, 1.0})
        {
            const Nuclear n(burst(kt, 0, typicalFissionShare(kt)));
            const double d = n.radiusOfOverpressure(psi * 6894.76), lasts = n.effectsAt(d).blast->seconds;
            truth("the blast wave is as long as its pressure lasts", std::abs(blastLengthM(kt, d) / (340.3 * lasts) - 1) < 0.02 && blastLengthM(kt, d) < d);
        }
}

// Above 100 Mt nothing was ever tested. What there is to compare with are other people's calculations and our own simulation on a finer grid.
static void giants()
{
    const auto within = [](const char *what, double got, double low, double high) {
        std::printf("%s: %.0f km\n", what, got / 1000);
        truth(what, got > low * 1000 && got < high * 1000);
    };
    // The explosion on the ground simulated with 40 instead of 24 cells to its length: 21.5, 31.9, 48.8, 158 and 199 km for 20, 10, 5, 2 and 1 psi. Close
    // in the formulas say more than any grid of ours.
    const Nuclear gnomon(burst(1e6, 0)), sundial(burst(1e7, 0));
    within("1,000 Mt on the ground, 20 psi", gnomon.radiusOfOverpressure(20 * kPsi), 21, 26);
    within("1,000 Mt on the ground, 10 psi", gnomon.radiusOfOverpressure(10 * kPsi), 31, 37);
    within("1,000 Mt on the ground, 5 psi", gnomon.radiusOfOverpressure(5 * kPsi), 48, 55);
    within("1,000 Mt on the ground, 2 psi", gnomon.radiusOfOverpressure(2 * kPsi), 140, 175);
    within("1,000 Mt on the ground, 1 psi", gnomon.radiusOfOverpressure(1 * kPsi), 180, 220);
    // Coates et al. (2023), NASA 20230008711, Fig. 6: an asteroid of 10,290 Mt that hits the ground. 40, 72, 126 and 226 km for 10, 4, 2 and 1 psi. Such
    // an impact leaves more of its energy in the ground than a bomb does, so a bomb reaches further: 68 to 307 km by the cube-root rule.
    within("10,000 Mt on the ground, 10 psi", sundial.radiusOfOverpressure(10 * kPsi), 40, 100);
    within("10,000 Mt on the ground, 4 psi", sundial.radiusOfOverpressure(4 * kPsi), 72, 160);
    within("10,000 Mt on the ground, 1 psi", sundial.radiusOfOverpressure(1 * kPsi), 200, 400);
    // Diaz & Rigby (2022): 460 to 530 Pa from top to bottom of the wave of the Tsar Bomba 1,000 km away, so about half of that at the top.
    const double tsar = Nuclear(burst(50000, 4000)).effectsAt(1e6).blast->overpressurePa;
    truth("Tsar Bomba 1,000 km away", tsar > 200 && tsar < 330);
    // Passell (1963), AD0404590, Figs. 8 and 9: 10 and 25 cal/cm2 within the first second, on a clear day, from 50 km up.
    for (const auto &[kt, ten, more] : {std::tuple{1.001e5, 103.0, 56.0}, {1e6, 255.0, 182.0}, {1e7, 550.0, 405.0}})
    {
        const Nuclear high(burst(kt, 45000));
        const std::string name = std::to_string(static_cast<int>(kt / 1000)) + " Mt, 45 km up: ";
        within((name + "10 cal/cm2").c_str(), high.radiusOfHeat(10 * 41840), 0.7 * ten, 1.6 * ten);
        within((name + "25 cal/cm2").c_str(), high.radiusOfHeat(25 * 41840), 0.7 * more, 1.9 * more);
    }
    // Nothing jumps where one way to work it out takes over from the other.
    bool same = true;
    for (const double height : {0.0, 3000.0, 12000.0})
        for (const double km : {5.0, 20.0, 60.0, 200.0, 900.0})
        {
            const NuclearEffects below = Nuclear(burst(1e5, height)).effectsAt(km * 1000), above = Nuclear(burst(1.0001e5, height)).effectsAt(km * 1000);
            same &= std::abs(above.heat.exposureJm2 - below.heat.exposureJm2) <= 0.01 * below.heat.exposureJm2 + 1e-9;
            if (below.blast && above.blast)
                same &= std::abs(above.blast->overpressurePa / below.blast->overpressurePa - 1) < 0.01;
        }
    truth("nothing jumps at 100 Mt", same);
    truth("the best height for the blast stays where there is air", furthestReachBurstHeight(1e7) < 20000 && furthestReachBurstHeight(1e6) > 3000);
    truth("and that for the heat is far above it", furthestBurnsBurstHeight(1e7) > 30000);
    truth("the cloud leaves the atmosphere", gnomon.summary().cloudLeaves && !Nuclear(burst(3e5, 0)).summary().cloudLeaves && !Nuclear(burst(5e4, 4000)).summary().cloudLeaves);
    truth("nobody knows its fallout", gnomon.summary().spreadsFallout && !gnomon.falloutAt(0, 0) && Nuclear(burst(1e5, 0)).falloutAt(0, 0));
}

static void everywhere()
{
    bool finite = true, fades = true, inverse = true, ordered = true, smooth = true, moving = true;
    for (double kt = 0.01; kt <= 1.001e7; kt *= std::sqrt(10.0))
    {
        const double yield = std::min(kt, kNuclearMostKt);
        for (const double height : {0.0, 1.0, 10.0, 50.0, 150.0, 400.0, 1000.0, 2500.0, 5000.0, 8000.0, 12000.0, 18000.0, 28000.0, 45000.0})
        {
            if (height > highestBurstM(yield))
                break;
            const Nuclear n(burst(yield, height, typicalFissionShare(yield)));
            double pressure = 1e99, heatJm2 = 1e99, dose = 1e99, arrival = 0;
            for (double d = 0; d < 3e6; d = d * 1.07 + 5)
            {
                const NuclearEffects e = n.effectsAt(d);
                const double p = e.blast ? e.blast->overpressurePa : 0, q = e.dose ? e.dose->totalGy.best : 0;
                fades &= p <= pressure * (1 + 1e-9) && e.heat.exposureJm2 <= heatJm2 * (1 + 1e-9) && q <= dose * (1 + 1e-9);
                finite &= std::isfinite(p) && std::isfinite(e.heat.exposureJm2) && std::isfinite(q) && e.heat.exposureJm2 >= 0 && q >= 0;
                if (e.blast)
                {
                    const NuclearBlast &b = *e.blast;
                    finite &= std::isfinite(b.windMps) && b.windMps >= 0 && std::isfinite(b.seconds) && b.seconds > 0;
                    fades &= b.arrivalSeconds >= arrival * (1 - 1e-9);
                    arrival = b.arrivalSeconds;
                }
                pressure = p, heatJm2 = e.heat.exposureJm2, dose = q;
            }
            double reach = 1e99;
            for (double psi = 0.02; psi < 2000; psi *= 1.5)
            {
                const double r = n.radiusOfOverpressure(psi * kPsi);
                ordered &= r <= reach;
                reach = r;
                if (r > 1 && r < 2.0e7) // no place on Earth is further away than that
                    inverse &= n.effectsAt(0.999 * r).blast->overpressurePa >= psi * kPsi && n.effectsAt(1.001 * r).blast.value_or(NuclearBlast{}).overpressurePa <= psi * kPsi;
            }
            ordered &= n.radiusOfBurn(NuclearBurn::Third) <= n.radiusOfBurn(NuclearBurn::Second) && n.radiusOfBurn(NuclearBurn::Second) <= n.radiusOfBurn(NuclearBurn::First);
            NuclearFrame before;
            for (double t = 0; t < 2000; t = t * 1.1 + 0.0005)
            {
                const NuclearFrame f = n.frameAt(t);
                moving &= f.fireballRadiusM >= before.fireballRadiusM && f.cloudTopM >= before.cloudTopM && f.heatSent >= before.heatSent && f.heatSent <= 1 &&
                          f.blastRadiusM.value_or(0) >= before.blastRadiusM.value_or(0) && f.cloudTopM >= f.cloudBaseM && f.cloudBaseM >= 0 && std::isfinite(f.fireballK);
                before = f;
            }
        }
        // Raise the burst in steps of 1% and look for a jump at fixed distances.
        for (const double scaled : {150.0, 500.0, 1500.0, 4000.0})
        {
            const double d = scaled * std::cbrt(yield);
            NuclearEffects last = Nuclear(burst(yield, 5)).effectsAt(d);
            double before = 0;
            for (double height = 5.05; height <= highestBurstM(yield); height *= 1.01)
            {
                const NuclearEffects e = Nuclear(burst(yield, height)).effectsAt(d);
                if (e.blast && last.blast)
                    smooth &= std::abs(std::log(e.blast->overpressurePa / last.blast->overpressurePa)) < 0.08;
                // Through a lot of haze a small change of the path is a few percent of the heat. Where the fireball of a giant comes over the
                // horizon it is more, but about the same with every step.
                const double step = last.heat.exposureJm2 > 0 && e.heat.exposureJm2 > 0 ? std::log(e.heat.exposureJm2 / last.heat.exposureJm2) : 0;
                if (e.heat.exposureJm2 > (yield > kNuclearGiantKt ? 100 : 1))
                    smooth &= std::abs(step) < 0.08 || std::abs(step - before) < 0.03;
                before = step;
                last = e;
            }
        }
    }
    truth("finite and never negative", finite);
    truth("pressure, heat and dose fade with distance, and the blast arrives later", fades);
    truth("radius undoes pressure", inverse);
    truth("a higher level never reaches further", ordered);
    truth("no jumps as the burst is raised", smooth);
    truth("fireball, blast and cloud only grow", moving);
}

int main()
{
    blast();
    heat();
    radiation();
    observations();
    groundAndCloud();
    fallout();
    input();
    wave();
    giants();
    everywhere();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
