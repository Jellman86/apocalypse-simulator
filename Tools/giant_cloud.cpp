// How high and how wide the clouds of giant bombs get, from the same simulation that draws them (Cloud.h), for the
// numbers that have to be there before it has run:
//   cmake --build out
//   c++ -std=c++20 -O2 -ISource/ImpactCore/Public Tools/giant_cloud.cpp out/libImpactCore.a -o out/giant_cloud
//   out/giant_cloud > GiantCloud.inc, and that goes to Source/ImpactCore/Private
#include "ImpactCore/Cloud.h"
#include "ImpactCore/Nuclear.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <thread>
#include <vector>
using namespace impact;

int main()
{
    constexpr std::array<double, 9> megatons{100, 178, 316, 562, 1000, 1778, 3162, 5623, 10000};
    constexpr std::array<double, 5> burstKm{0, 6, 12, 25, 45};
    struct Size
    {
        double topKm = 0, thenKm = 0, radiusKm = 0;
    };
    std::array<std::array<Size, burstKm.size()>, megatons.size()> sizes;
    const auto work = [&](std::size_t first) {
        for (std::size_t i = first; i < sizes.size() * burstKm.size(); i += 4)
        {
            NuclearScenario s;
            s.yieldKt = 1000 * megatons[i / burstKm.size()], s.burstHeightM = 1000 * burstKm[i % burstKm.size()];
            CloudRun run(CloudCause::fromNuclear(Nuclear(s)), 128, 2);
            run.wait();
            const auto film = run.film();
            Size &out = sizes[i / burstKm.size()][i % burstKm.size()];
            // On its way up. Once the dust has spread over hundreds of kilometres, the little of it that is left far
            // above hides what is behind it too.
            const auto turns = std::ranges::max_element(film->frames, {}, &CloudFilm::Frame::smokeMiddleM);
            const auto edge = [](const CloudFilm::Frame &f) { return std::max(f.cloudRadiusM, f.smokeRadiusM) / 1000; };
            for (auto f = film->frames.begin(); f <= turns; ++f)
                if (const double top = std::max(f->cloudTopM, f->smokeTopM) / 1000; top > out.topKm)
                    out.topKm = top, out.thenKm = edge(*f);
            out.radiusKm = edge(film->between(film->frameAt(CloudRun::kUntil)));
            std::fprintf(stderr, "%6.0f Mt at %2.0f km: up to %.0f km, with %.0f km to the edge then and %.0f after ten minutes\n",
                         megatons[i / burstKm.size()], burstKm[i % burstKm.size()], out.topKm, out.thenKm, out.radiusKm);
        }
    };
    std::vector<std::thread> threads;
    for (std::size_t i = 0; i < 4; ++i)
        threads.emplace_back(work, i);
    for (std::thread &t : threads)
        t.join();
    // The box of the simulation holds no more than about 850 km upwards and 550 km outwards. So more energy never makes
    // a smaller cloud here.
    for (std::size_t y = 1; y < sizes.size(); ++y)
        for (std::size_t h = 0; h < burstKm.size(); ++h)
            sizes[y][h].topKm = std::max(sizes[y][h].topKm, sizes[y - 1][h].topKm), sizes[y][h].thenKm = std::max(sizes[y][h].thenKm, sizes[y - 1][h].thenKm),
            sizes[y][h].radiusKm = std::max(sizes[y][h].radiusKm, sizes[y - 1][h].radiusKm);
    std::printf("// Made by Tools/giant_cloud.cpp. Do not edit.\n");
    std::printf("constexpr double kGiantCloudMt[%zu] = {", megatons.size());
    for (std::size_t y = 0; y < sizes.size(); ++y)
        std::printf("%s%g", y ? ", " : "", megatons[y]);
    std::printf("};\nconstexpr double kGiantCloudBurstKm[%zu] = {", burstKm.size());
    for (std::size_t h = 0; h < burstKm.size(); ++h)
        std::printf("%s%g", h ? ", " : "", burstKm[h]);
    std::printf("};\n// In km: the highest it gets, and from its axis to its edge then and after ten minutes.\nconstexpr double "
                "kGiantCloud[%zu][%zu][3] = {\n",
                megatons.size(), burstKm.size());
    for (const auto &row : sizes)
    {
        std::printf("    {");
        for (std::size_t h = 0; h < row.size(); ++h)
            std::printf("%s{%.0f, %.0f, %.0f}", h ? ", " : "", row[h].topKm, row[h].thenKm, row[h].radiusKm);
        std::printf("},\n");
    }
    std::printf("};\n");
}
