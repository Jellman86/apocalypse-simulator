// Runs the fluid simulation and prints how it behaves: speed, energy conservation, crater growth, debris and
// the air blast. Usage: fluid_probe [diameter km] [speed km/s] [angle] [particles across] [seconds]
#include "ImpactCore/Fluid.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>

using namespace impact;

int main(int argc, char **argv)
{
    Scenario c{500000, 2700, 20000, 45, 2750, 0, 0};
    FluidSettings f;
    const auto number = [&](int i, double otherwise) { return argc > i ? std::atof(argv[i]) : otherwise; };
    c.diameterM = 1000 * number(1, 500);
    c.speedMps = 1000 * number(2, 20);
    c.angleDeg = number(3, 45);
    f.cellsAcross = number(4, 8);
    const std::string problem = validate(c);
    if (!problem.empty() || f.cellsAcross < 3 || f.cellsAcross > 20)
    {
        std::fprintf(stderr, "%s\n", problem.empty() ? "particles across must be 3 to 20" : problem.c_str());
        return 2;
    }
    const Summary law = Simulation(c).summary();
    const double until = number(5, 3 * law.excavationSeconds);
    std::printf("scaling law: transient crater %.0f km (%.0f to %.0f) in about %.0f s\n", law.transientDiameterM.best / 1e3,
                law.transientDiameterM.low / 1e3, law.transientDiameterM.high / 1e3, law.excavationSeconds);

    const auto now = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    Fluid sim(c, f);
    std::printf("%zu particles, %.1f km apart\n", sim.size(), sim.spacing() / 1e3);
    const double before = sim.totals().sum(), energy = 0.5 * law.massKg * c.speedMps * c.speedMps;
    int steps = 0;
    double spent = 0;
    for (int i = 1; i <= 12; ++i)
    {
        const double from = now();
        for (; sim.time() < until * i / 12; ++steps)
            sim.step();
        spent += now() - from;
        double landing = 0;
        for (const Landing &l : sim.landings(true))
            landing += l.massKg;
        const Piston edge = sim.pistons().back();
        std::printf("t %5.0f s  steps %5d  wall %5.1f s  cavity %5.0f km  energy drift %+.3f%%  sheet at %5.0f km  coming down %.1e kg  escaping %.1e kg\n",
                    sim.time(), steps, spent, sim.cavityDiameter() / 1e3, 100 * (sim.totals().sum() - before) / energy, edge.radiusM / 1e3, landing,
                    sim.escapedKg());
        std::fflush(stdout);
    }
    std::printf("%.1f ms per step, %.0f times real time\n", 1000 * spent / steps, sim.time() / spent);

    const double start = now();
    AirSettings a;
    a.patchRadiusM = sim.patchRadius();
    const Air air(sim.landings(true), sim.pistons(), 4 * 3600, a);
    std::printf("air model took %.2f s\n", now() - start);
    for (const double hours : {0.25, 1.0, 2.0, 4.0})
        for (const double km : {5000.0, 10000.0, 18000.0})
        {
            const auto ring = air.airAt(km * 1000, hours * 3600);
            const auto sky = air.skyAt(km * 1000, 0, hours * 3600);
            if (ring && sky)
                std::printf("%4.2f h  %5.0f km  blast %+8.0f Pa  wind %6.0f m/s  air %5.0f K  sky %5.0f K  heat %8.0f W/m2, %.1e J/m2 so far\n", hours, km,
                            ring->overpressurePa, ring->windMps, ring->temperatureK, sky->temperatureK, sky->groundFluxWm2, sky->groundHeatJm2);
        }
}
