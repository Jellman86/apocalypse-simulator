// Prints what a nuclear explosion does at a range of distances.
// Usage: nuclear_probe [preset id | yield in kt] [burst height m, or "best"] [fission share] [visibility km] [wind m/s]
#include "ImpactCore/Nuclear.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace impact;

int main(int argc, char **argv)
{
    NuclearScenario c;
    const std::string first = argc > 1 ? argv[1] : "hiroshima";
    bool known = false;
    for (const NuclearPreset &preset : nuclearPresets())
        if (first == preset.id)
        {
            c = preset.scenario;
            known = true;
        }
    if (!known)
        c.yieldKt = std::atof(first.c_str());
    std::string problem = validate(c);
    if (argc > 2 && problem.empty())
        c.burstHeightM = std::string(argv[2]) == "best" ? furthestReachBurstHeight(c.yieldKt) : std::atof(argv[2]);
    if (argc > 3) c.fissionShare = std::atof(argv[3]);
    if (argc > 4) c.visibilityM = 1000 * std::atof(argv[4]);
    if (argc > 5) c.windMps = std::atof(argv[5]);
    problem = validate(c);
    if (!problem.empty())
    {
        std::fprintf(stderr, "%s\nPresets:", problem.c_str());
        for (const NuclearPreset &preset : nuclearPresets())
            std::fprintf(stderr, " %s", preset.id);
        std::fprintf(stderr, "\n");
        return 2;
    }

    const Nuclear n(c);
    const NuclearSummary &m = n.summary();
    std::printf("%g kt at %.0f m, %.0f%% fission, visibility %.0f km\n", c.yieldKt, c.burstHeightM, 100 * m.fissionShare, c.visibilityM / 1000);
    std::printf("fireball %.0f m%s, brightest at %.2f s, 80%% of the heat by %.1f s, dark after %.0f s\n", m.fireballRadiusM,
                m.fireballTouchesGround ? " (touches the ground)" : "", m.brightestSeconds, m.heatSeconds, m.fadedSeconds);
    std::printf("crater radius %.0f to %.0f m, depth %.0f to %.0f m\n", m.craterRadiusM.low, m.craterRadiusM.high, m.craterDepthM.low, m.craterDepthM.high);
    std::printf("cloud top %.1f km, base %.1f km, radius %.1f km\n", m.cloudTopM / 1000, m.cloudBaseM / 1000, m.cloudRadiusM / 1000);
    for (const std::string &note : m.notes)
        std::printf("note: %s\n", note.c_str());

    std::printf("\n    km      psi   q psi  wind m/s  arrives s  lasts s   cal/cm2  neutron Gy    gamma Gy  burn\n");
    for (const double km : {0.0, 0.2, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0, 4.0, 5.0, 7.0, 10.0, 15.0, 20.0, 30.0, 50.0, 80.0, 120.0, 200.0})
    {
        const NuclearEffects e = n.effectsAt(1000 * km);
        const NuclearBlast b = e.blast.value_or(NuclearBlast{});
        std::printf("%6.2f %8.3g %7.2g %9.0f %10.2f %8.2f %9.3g", km, b.overpressurePa / kPascalPerPsi, b.dynamicPressurePa / kPascalPerPsi, b.windMps,
                    b.arrivalSeconds, b.seconds, e.heat.exposureCalCm2());
        if (e.dose)
            std::printf(" %11.3g %11.3g", e.dose->neutronGy.best, e.dose->gammaGy.best);
        else
            std::printf("           -           -");
        std::printf("  %s\n", toString(e.heat.burn));
    }

    std::printf("\nreach (km): 20 psi %.2f, 5 psi %.2f, 2 psi %.2f, 1 psi %.2f; burns 3rd %.2f, 2nd %.2f, 1st %.2f",
                n.radiusOfOverpressure(20 * kPascalPerPsi) / 1000, n.radiusOfOverpressure(5 * kPascalPerPsi) / 1000,
                n.radiusOfOverpressure(2 * kPascalPerPsi) / 1000, n.radiusOfOverpressure(kPascalPerPsi) / 1000, n.radiusOfBurn(NuclearBurn::Third) / 1000,
                n.radiusOfBurn(NuclearBurn::Second) / 1000, n.radiusOfBurn(NuclearBurn::First) / 1000);
    if (const auto reach = n.radiusOfDose(5))
        std::printf("; 5 Gy %.2f", *reach / 1000);
    std::printf("\nburst height that spreads 5 psi furthest: %.0f m\n", furthestReachBurstHeight(c.yieldKt));

    if (n.falloutAt(0, 0))
    {
        std::printf("\nfallout, wind %.1f m/s\n    km   rate at 1 h Gy/h   arrives h   dose to 96 h Gy\n", c.windMps);
        for (const double km : {0.0, 5.0, 10.0, 20.0, 50.0, 100.0, 200.0, 400.0, 800.0})
        {
            const FalloutPoint f = *n.falloutAt(1000 * km, 0);
            std::printf("%6.0f %18.3g %11.2f %17.3g\n", km, f.rateAtOneHourGyH, f.arrivalSeconds / 3600, f.doseGy(0, 96 * 3600.0));
        }
    }

    std::printf("\n     s  fireball m       K  light  blast km  cloud top km  radius km\n");
    for (const double s : {0.001, 0.01, 0.1, 0.3, 1.0, 3.0, 10.0, 30.0, 60.0, 120.0, 300.0, 600.0})
    {
        const NuclearFrame f = n.frameAt(s);
        std::printf("%6g %11.0f %7.0f %6.3f %9.2f %13.2f %10.2f\n", s, f.fireballRadiusM, f.fireballK, f.lightShare, f.blastRadiusM.value_or(0) / 1000,
                    f.cloudTopM / 1000, f.cloudRadiusM / 1000);
    }

    const auto now = [] { return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    double sum = 0, from = now();
    for (int i = 0; i < 2000; ++i)
    {
        c.yieldKt *= 1.0000001;
        sum += Nuclear(c).summary().energyJ;
    }
    const double solve = (now() - from) / 2000;
    from = now();
    for (int i = 0; i < 20000; ++i)
        sum += n.effectsAt(i).heat.exposureJm2;
    const double effects = (now() - from) / 20000;
    from = now();
    for (int i = 0; i < 2000; ++i)
        sum += n.frameAt(0.01 * i).cloudTopM;
    std::printf("\ntime: solve %.1f us, effects %.2f us, frame %.1f us%s\n", solve, effects, (now() - from) / 2000, sum > 0 ? "" : "?");
    return 0;
}
