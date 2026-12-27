// Runs the ocean simulation for one impact and prints what reaches some coastal cities. Run it from the project folder.
// Usage: sea_probe latitude longitude [diameter m] [speed km/s] [angle] [hours] [picture.ppm] [columns]
// The picture shows the highest water everywhere: blue 1 cm, cyan 20 cm, green 3 m, yellow 60 m, red 1 km and more.
#include "ImpactCore/Sea.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace impact;

static bool draw(const char *path, const Sea &sea, const Relief &relief)
{
    constexpr int columns = 1440, rows = 720;
    std::vector<float> peak, arrival;
    sea.peaks(columns, rows, peak, arrival);
    std::FILE *file = std::fopen(path, "wb");
    if (!file)
        return false;
    std::fprintf(file, "P6 %d %d 255\n", columns, rows);
    for (int j = rows - 1; j >= 0; --j)
        for (int i = 0; i < columns; ++i)
        {
            const Place p = relief.at((j + 0.5) * 180 / rows - 90, (i + 0.5) * 360 / columns - 180);
            const double grey = p.ocean ? 0.12 : 0.35 + 0.4 * std::clamp(p.heightM / 5000, 0.0, 1.0);
            const double t =
                4 * std::clamp(std::log10(std::max(peak[static_cast<std::size_t>(j * columns + i)], 1e-6F) / 0.01) / 5,
                               0.0, 1.0);
            double rgb[3] = {grey, grey, p.ocean ? 2 * grey : grey};
            if (t > 0) // blue, cyan, green, yellow, red
                rgb[0] = std::clamp(t - 2, 0.0, 1.0), rgb[1] = std::clamp(std::min(t, 4 - t), 0.0, 1.0),
                rgb[2] = std::clamp(2 - t, 0.0, 1.0);
            for (double c : rgb)
                std::fputc(static_cast<int>(255 * c), file);
        }
    return std::fclose(file) == 0;
}

int main(int argc, char **argv)
{
    const auto number = [&](int i, double otherwise) { return argc > i ? std::atof(argv[i]) : otherwise; };
    const auto relief = Relief::load("Content/Data/Relief.bin");
    if (argc < 3 || !relief)
    {
        std::fprintf(stderr, "%s\n",
                     argc < 3 ? "usage: sea_probe latitude longitude [diameter m] [speed km/s] [angle] [hours] "
                                "[picture.ppm] [columns]"
                              : "Content/Data/Relief.bin is missing");
        return 2;
    }
    const double latitude = number(1, 0), longitude = number(2, 0);
    const Place zero = relief->at(latitude, longitude);
    Scenario s;
    s.diameterM = number(3, 1000);
    s.speedMps = 1000 * number(4, 20);
    s.angleDeg = number(5, 45);
    s.waterDepthM = zero.ocean ? -zero.heightM : 0;
    if (const std::string problem = validate(s); !problem.empty())
    {
        std::fprintf(stderr, "%s\n", problem.c_str());
        return 2;
    }
    SeaSettings settings;
    settings.hours = number(6, 24);
    settings.columns = static_cast<int>(number(8, settings.columns));

    const std::clock_t from = std::clock();
    Sea sea(s, latitude, longitude, std::make_shared<const Relief>(*relief), SeaSource::fromLaws(Simulation(s)),
            settings);
    while (!sea.progress().finished)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    const SeaProgress p = sea.progress();
    const char *waves[] = {"none: no water here", "simulated", "estimated from a published law"};
    std::printf("%.0f m of water at ground zero. Wave from the crater: %s\n", s.waterDepthM,
                waves[static_cast<int>(p.craterWave)]);
    std::printf("%.1f h in %.1f s of CPU time (%.1f s real), cells of %.1f km, recording %.1f MB\n", p.seconds / 3600,
                static_cast<double>(std::clock() - from) / CLOCKS_PER_SEC, p.workSeconds, p.cellM / 1000,
                static_cast<double>(p.bytes) / 1e6);
    std::printf("water %+.1e of the sea unaccounted for, waves of %.2e J at most and %.2e J at the end\n\n",
                p.waterErrorM3 / p.waterM3, p.greatestEnergyJ, p.energyJ);

    struct City
    {
        const char *name;
        double latitude, longitude;
    };
    std::printf("%-16s %9s %9s %24s %28s %9s\n", "", "coast km", "arrival h", "offshore m, in depth m",
                "at the shore m (range)", "inland km");
    for (const City &c : {City{"New York", 40.71, -74.01},
                          {"Miami", 25.77, -80.19},
                          {"Houston", 29.76, -95.37},
                          {"Rio de Janeiro", -22.91, -43.17},
                          {"Lisbon", 38.72, -9.14},
                          {"London", 51.51, -0.13},
                          {"Lagos", 6.45, 3.4},
                          {"Cape Town", -33.92, 18.42},
                          {"Mumbai", 18.98, 72.83},
                          {"Singapore", 1.29, 103.85},
                          {"Tokyo", 35.68, 139.77},
                          {"Sydney", -33.87, 151.21},
                          {"Honolulu", 21.31, -157.86},
                          {"San Francisco", 37.77, -122.42},
                          {"Lima", -12.05, -77.05},
                          {"Reykjavik", 64.15, -21.94}})
    {
        const SeaAt a = sea.at(c.latitude, c.longitude);
        std::printf("%-16s %9.0f ", c.name, a.coastKm);
        if (a.arrivalSeconds < 0)
            std::printf("%9s\n", "-");
        else
            std::printf("%9.2f %13.2f in %6.0f %12.2f (%.2f to %.2f) %9.1f\n", a.arrivalSeconds / 3600, a.peakM.best,
                        a.seaDepthM, a.shoreM.best, a.shoreM.low, a.shoreM.high, a.inlandKm);
    }
    if (argc > 7 && !draw(argv[7], sea, *relief))
    {
        std::fprintf(stderr, "could not write %s\n", argv[7]);
        return 1;
    }
    return 0;
}
