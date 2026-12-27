// Command-line front end for the physics core.
#include "ImpactCore/Blast.h"
#include "ImpactCore/Reentry.h"
#include "ImpactCore/Report.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace impact;

static int usage()
{
    std::puts("Usage: impactor [--preset NAME] [options] [--format text|json|effects-csv|entry-csv]\n"
              "\n"
              "  --diameter M        impactor diameter in metres\n"
              "  --density KGM3      impactor density\n"
              "  --speed KMS         speed at the top of the atmosphere, km/s\n"
              "  --angle DEG         entry angle above horizontal\n"
              "  --target KGM3       density of the ground\n"
              "  --water M           water depth, 0 for land\n"
              "  --strength MPA      impactor strength, 0 to estimate from density\n"
              "  --distance KM       observer distance (text and json)\n"
              "  --simulate          work out the blast of an asteroid that bursts in the air, and how falling\n"
              "                      debris heats the sky, as the app does. Takes up to a minute or two\n"
              "\nPresets:");
    for (const Preset &p : presets())
        std::printf("  %-12s %s\n", p.id, p.name);
    return 2;
}

static void printText(const Simulation &sim, double distanceM)
{
    const Summary &m = sim.summary();
    std::printf("Energy             %.4g Mt TNT, about once every %.2g years\n", m.entryEnergyMt, m.recurrenceYears);
    if (m.breaksUp)
        std::printf("Breaks up          %.1f km altitude\n", m.breakupAltitudeM / 1000);
    if (m.outcome == Outcome::Airburst)
        std::printf("Airburst           %.1f km altitude\n", m.burstAltitudeM / 1000);
    else
    {
        std::printf("Surface speed      %.1f km/s\n", m.finalSpeedMps / 1000);
        std::printf("Crater             %.4g km wide (%.3g to %.3g), %.0f m deep, %s\n", m.craterDiameterM.best / 1000,
                    m.craterDiameterM.low / 1000, m.craterDiameterM.high / 1000, m.craterDepthM,
                    m.complexCrater ? "complex" : "simple");
        if (m.fireballRadiusM > 0)
            std::printf("Fireball           %.3g km radius\n", m.fireballRadiusM / 1000);
        if (m.hasSeismic)
            std::printf("Seismic magnitude  %.1f (%.1f to %.1f)\n", m.seismicMagnitude.best, m.seismicMagnitude.low,
                        m.seismicMagnitude.high);
    }
    std::printf("Windows break to   %.4g km\n", sim.radiusOfOverpressure(kWindowBreakPa) / 1000);

    const Effects e = sim.effectsAt(distanceM);
    std::printf("\nAt %.4g km:\n", distanceM / 1000);
    if (e.insideCrater)
        std::puts("  Inside the crater");
    std::printf("  Blast    %.3g kPa, %.3g m/s wind after %.0f s. %s\n", e.overpressurePa / 1000, e.windMps,
                e.blastArrivalSeconds, e.blastDamage);
    if (m.fireballRadiusM > 0)
        std::printf("  Heat     %.3g MJ/m2 (%.2g to %.2g). %s\n", e.thermalExposureJm2.best / 1e6,
                    e.thermalExposureJm2.low / 1e6, e.thermalExposureJm2.high / 1e6, e.thermalDamage);
    else
        std::printf("  Heat     %s\n", e.thermalDamage);
    std::printf("  Shaking  %.1f of 12: %s\n", e.shakingIntensity, e.shaking);
    if (e.ejectaThicknessM > 0)
        std::printf("  Ejecta   %.3g m after %.0f s\n", e.ejectaThicknessM, e.ejectaArrivalSeconds);
    if (sim.sky())
    {
        std::printf("  Air      %.3g C warmer after %.3g h\n", e.airWarmingK, e.airWarmestSeconds / 3600);
        std::printf("  Sky      %.3g kW/m2 of heat after %.3g h\n", e.skyFluxWm2 / 1000, e.skyFluxSeconds / 3600);
    }
    if (!m.notes.empty())
        std::puts("\nModel limits:");
    for (const std::string &note : m.notes)
        std::printf("  - %s\n", note.c_str());
}

int main(int argc, char **argv)
{
    Scenario scenario;
    double distanceM = 50e3;
    std::string format = "text";
    char **last = std::remove_if(argv + 1, argv + argc, [](const char *word) { return !std::strcmp(word, "--simulate"); });
    const bool simulate = last != argv + argc;
    argc = static_cast<int>(last - argv);
    // The preset is applied first so that other options override it wherever they appear.
    for (int i = 1; i + 1 < argc; ++i)
        if (!std::strcmp(argv[i], "--preset"))
        {
            bool found = false;
            for (const Preset &p : presets())
                if (!std::strcmp(argv[i + 1], p.id))
                {
                    scenario = p.scenario;
                    found = true;
                }
            if (!found)
                return usage();
        }
    for (int i = 1; i < argc; i += 2)
    {
        if (i + 1 >= argc)
            return usage();
        const std::string option = argv[i];
        if (option == "--preset")
            continue;
        if (option == "--format")
        {
            format = argv[i + 1];
            continue;
        }
        char *end = nullptr;
        const double value = std::strtod(argv[i + 1], &end);
        if (end == argv[i + 1] || *end)
            return usage();
        if (option == "--diameter") scenario.diameterM = value;
        else if (option == "--density") scenario.densityKgM3 = value;
        else if (option == "--speed") scenario.speedMps = value * 1000;
        else if (option == "--angle") scenario.angleDeg = value;
        else if (option == "--target") scenario.targetDensityKgM3 = value;
        else if (option == "--water") scenario.waterDepthM = value;
        else if (option == "--strength") scenario.strengthPa = value * 1e6;
        else if (option == "--distance") distanceM = value * 1000;
        else return usage();
    }
    const std::string problem = validate(scenario);
    if (!problem.empty() || !(distanceM >= 0))
    {
        std::fprintf(stderr, "%s\n", problem.empty() ? "Distance must not be negative." : problem.c_str());
        return 1;
    }

    Simulation sim(scenario);
    if (simulate && BlastRun::suits(sim))
    {
        BlastRun run(scenario);
        run.wait();
        sim.use(run.map());
    }
    if (simulate && Reentry::suits(sim))
        sim.use(std::make_shared<const Reentry>(sim));
    if (format == "text")
        printText(sim, distanceM);
    else if (format == "json")
        std::fputs(toJson(sim, {distanceM}).c_str(), stdout);
    else if (format == "effects-csv")
        std::fputs(effectsCsv(sim, logDistances(100, 1e7, 251)).c_str(), stdout);
    else if (format == "entry-csv")
        std::fputs(entryCsv(sim).c_str(), stdout);
    else
        return usage();
    return 0;
}
