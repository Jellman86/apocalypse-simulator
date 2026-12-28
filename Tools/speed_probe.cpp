// How long the main simulations take on this computer, one after the other, as the app runs them. For Docs/SPEED.md.
// Run it from the root of the project, with nothing else going on. Usage: speed_probe [threads, 0 to choose]
// [part of the name of one of them]
#include "ImpactCore/Blast.h"
#include "ImpactCore/Cloud.h"
#include "ImpactCore/FluidRun.h"
#include "ImpactCore/Nuclear.h"
#include "ImpactCore/Sea.h"
#include "ImpactCore/SuddenStop.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <memory>
#include <thread>

using namespace impact;

namespace
{
const char *wanted = "";
void clocked(const char *name, const std::function<void()> &work)
{
    if (!std::strstr(name, wanted))
        return;
    const auto from = std::chrono::steady_clock::now();
    const std::clock_t busy = std::clock();
    work();
    std::printf("%-46s %6.1f s, %6.1f s on all cores together\n", name, std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count(), static_cast<double>(std::clock() - busy) / CLOCKS_PER_SEC);
    std::fflush(stdout);
}
Scenario preset(const char *id)
{
    for (const Preset &p : presets())
        if (!std::strcmp(p.id, id))
            return p.scenario;
    std::abort();
}
template <typename Run> void finish(const Run &run)
{
    while (!run.progress().finished)
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
}
} // namespace

int main(int argc, char **argv)
{
    const int threads = argc > 1 ? std::atoi(argv[1]) : 0;
    wanted = argc > 2 ? argv[2] : "";
    clocked("Mushroom cloud of 300 kt", [&] {
        NuclearScenario s;
        s.yieldKt = 300;
        CloudRun run(CloudCause::fromNuclear(Nuclear(s)), 192, threads);
        run.wait();
    });
    clocked("Air blast of Tunguska in 3D", [&] {
        BlastRun run(preset("tunguska"), {1, threads});
        run.wait();
    });
    const std::shared_ptr<const Relief> relief = [] { auto r = Relief::load("Content/Data/Relief.bin"); return r ? std::make_shared<const Relief>(std::move(*r)) : nullptr; }();
    if (relief)
        clocked("Tsunami around the world, for one day", [&] {
            Scenario s = preset("chicxulub");
            s.diameterM = 2000, s.waterDepthM = 4000;
            const Sea sea(s, 30, -40, relief, SeaSource::fromLaws(Simulation(s))); // chooses its own threads
            finish(sea);
        });
    if (relief)
        clocked("The Earth stops at once, for five days", [&] {
            StopSettings settings;
            settings.threads = threads;
            const SuddenStop stop(relief, StillEarth::make(*relief), 0, settings);
            finish(stop);
        });
    clocked("Chicxulub: rock, air and debris", [&] {
        const Scenario s = preset("chicxulub");
        FluidSettings settings = FluidRun::settings(s, 7);
        settings.threads = threads;
        const FluidRun run(s, settings);
        finish(run);
    });
}
