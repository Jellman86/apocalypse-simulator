// Simulates the blast of an asteroid that bursts in the air and prints what reaches the ground, beside the formula.
// Usage: blast_probe [diameter m] [density kg/m3] [speed km/s] [angle] [detail] [picture.ppm]
// The picture shows the strongest wind, seen from above. The asteroid flies to the right, and each pixel is 500 m wide.
// The lines are 10, 20, 35 and 55 m/s.
#include "ImpactCore/Blast.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace impact;

static bool draw(const char *path, const BlastMap &map)
{
    constexpr int size = 300;
    std::FILE *file = std::fopen(path, "wb");
    if (!file)
        return false;
    std::fprintf(file, "P6 %d %d 255\n", size, size);
    const auto wind = [&](int i, int j) {
        const double x = 500 * (i - size / 2), y = 500 * (j - size / 2);
        return map.at(std::hypot(x, y), std::atan2(y, x)).windMps;
    };
    for (int j = 0; j < size; ++j)
        for (int i = 0; i < size; ++i)
        {
            const float here = wind(i, j);
            bool line = false;
            for (const float edge : {10.F, 20.F, 35.F, 55.F})
                line |= (here >= edge) != (wind(i + 1, j) >= edge) || (here >= edge) != (wind(i, j + 1) >= edge);
            const int shade = line ? 255 : static_cast<int>(200 * std::sqrt(std::min(here / 80, 1.F)));
            std::fputc(shade, file), std::fputc(line ? 255 : shade / 2, file), std::fputc(line ? 255 : shade / 5, file);
        }
    return std::fclose(file) == 0;
}

int main(int count, char **words)
{
    const auto number = [&](int at, double otherwise) { return count > at ? std::atof(words[at]) : otherwise; };
    const Scenario scenario{number(1, 60), number(2, 3000), 1000 * number(3, 20), number(4, 35), 2500, 0, 0};
    if (const std::string wrong = validate(scenario); !wrong.empty())
        return std::fprintf(stderr, "%s\n", wrong.c_str()), 1;
    Simulation impact(scenario);
    if (!BlastRun::suits(impact))
        return std::fprintf(stderr, "This one does not burst in the air.\n"), 1;
    const double aside = std::acos(-1.0) / 2;
    const auto show = [&](const char *name) {
        std::printf("%s: worst %.1f km short of the aim\n", name, impact.summary().blastShortM / 1000);
        std::printf("  %8s %21s %21s %21s %10s\n", "km", "ahead kPa, m/s, s", "aside", "behind", "average kPa");
        for (const double km : {0., 5., 10., 20., 30., 40., 60., 80., 120., 200., 400.})
        {
            std::printf("  %8.0f", km);
            for (const double way : {0., aside, 2 * aside})
                std::printf("   %6.2f %5.1f %5.0f", impact.overpressureAt(km * 1000, way) / 1000, impact.windAt(km * 1000, way), impact.blastArrival(km * 1000, way));
            std::printf("   %6.2f\n", impact.overpressureAt(km * 1000) / 1000);
        }
        std::printf("  glass breaks out to %.0f km ahead, %.0f aside, %.0f behind\n", impact.radiusOfOverpressure(kWindowBreakPa, 0) / 1000, impact.radiusOfOverpressure(kWindowBreakPa, aside) / 1000, impact.radiusOfOverpressure(kWindowBreakPa, 2 * aside) / 1000);
    };
    show("formula");

    BlastRun run(scenario, {number(5, 1), 0});
    std::shared_ptr<const BlastMap> last;
    for (bool finished = false; !finished;)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        const BlastProgress now = run.progress();
        finished = now.finished;
        if (const auto map = run.map(); map != last)
        {
            last = map;
            impact.use(map);
            show("simulated");
            std::printf("  %.2f Mt in the air, cells of %.0f m, %.1f million of them, %.0f MB, %.0f s of work; wind over 35 m/s on %.0f km2, over 55 on %.0f\n", now.energyMt, map->cellM(), static_cast<double>(now.cells) / 1e6, static_cast<double>(now.bytes) / 1e6,
                        now.workSeconds, map->windArea(35) / 1e6, map->windArea(55) / 1e6);
            std::fflush(stdout);
        }
    }
    return count > 6 && !draw(words[6], *last) ? 1 : 0;
}
