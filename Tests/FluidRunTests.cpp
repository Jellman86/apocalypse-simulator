// Checks the recorded run and the surface drawn from it.
#include "ImpactCore/Report.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

using namespace impact;

static int checks = 0, failures = 0;
static void check(bool ok, const char *what)
{
    ++checks;
    failures += !ok;
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}

static double height(const FluidMesh::Vertex &v)
{
    const double up = v.z + kEarthRadiusM;
    return std::sqrt(double(v.x) * v.x + double(v.y) * v.y + up * up) - kEarthRadiusM;
}

static void wait(double seconds) { std::this_thread::sleep_for(std::chrono::duration<double>(seconds)); }

int main()
{
    Scenario c{300000, 2700, 20000, 45, 2750, 0, 0};
    FluidSettings f;
    f.cellsAcross = 5, f.halfWidth = 6, f.depth = 4;

    // Undisturbed ground
    {
        FluidSettings still = f;
        still.asteroid = false;
        FluidRun run(c, still);
        FluidMesh mesh;
        while (run.mesh(0, mesh, 4) < 0)
            wait(0.01);
        double worst = 0, tilt = 1, hottest = 0, lowDepth = 9, highDepth = 0, map = 0;
        for (const FluidMesh::Vertex &v : mesh.vertices)
        {
            worst = std::max(worst, std::abs(height(v)));
            const double r = std::sqrt(double(v.x) * v.x + double(v.y) * v.y + (v.z + kEarthRadiusM) * (v.z + kEarthRadiusM));
            tilt = std::min(tilt, (v.nx * v.x + v.ny * v.y + v.nz * (v.z + kEarthRadiusM)) / r);
            hottest = std::max(hottest, double(v.temperatureK));
            lowDepth = std::min(lowDepth, double(v.depth)), highDepth = std::max(highDepth, double(v.depth));
            map = std::max(map, std::hypot(v.fromX - v.x / r, v.fromY - v.y / r) * kEarthRadiusM);
        }
        const double dx = run.progress().spacingM;
        std::printf("      %zu vertices, height within %.2f spacings, tilt %.1f deg, up to %.0f K, depth %.2f to %.2f, map off by %.2f\n", mesh.vertices.size(), worst / dx,
                    std::acos(std::min(1.0, tilt)) * 57.3, hottest, lowDepth, highDepth, map / dx);
        check(mesh.vertices.size() > 1000 && mesh.lumps.empty(), "flat ground has a surface and no spray");
        check(worst < 0.15 * dx, "it lies at ground level");
        check(tilt > std::cos(0.12), "it faces upwards");
        check(hottest < 330, "it is cold");
        check(map < 0.6 * dx, "it is in the right place on the map");
    }

    // An impact, looked at while it is still being worked out
    FluidRun run(c, f);
    FluidMesh mesh;
    int looks = 0;
    bool sane = true;
    std::vector<std::pair<double, std::shared_ptr<const Air>>> skies; // every version, with how far the run had got
    const auto begin = std::chrono::steady_clock::now();
    while (!run.progress().finished)
    {
        if (const auto air = run.air(); air && (skies.empty() || skies.back().second != air))
            skies.emplace_back(run.progress().seconds, air);
        const double at = run.mesh(run.progress().seconds * 0.7, mesh, 2);
        for (const FluidMesh::Vertex &v : mesh.vertices)
            sane = sane && std::isfinite(v.x + v.y + v.z + v.nx + v.temperatureK + v.shockPa + v.depth);
        for (const std::uint32_t i : mesh.triangles)
            sane = sane && i < mesh.vertices.size();
        looks += at > 0;
        wait(0.05);
    }
    const FluidProgress p = run.progress();
    std::printf("      %zu particles took %.1f s (%.1f s of waiting), looked %d times\n", p.particles, p.workSeconds, std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count(),
                looks);
    check(looks > 3 && sane, "it can be looked at while running");
    check(std::abs(p.energyDrift) < 0.02, "energy is conserved");
    check(p.widestCavityM > 600e3 && p.widestCavityM < 1700e3 && p.fallingKg > 0, "the results are filled in");
    const double asteroid = Simulation(c).summary().massKg;
    std::printf("      melted %.1f, vaporised %.2f, landing far away %.2f, escaping %.2f asteroid masses\n", p.meltedKg / asteroid, p.vaporisedKg / asteroid, p.fallingKg / asteroid,
                p.escapedKg / asteroid);
    // Manske et al. (2025), arXiv:2506.18718: 5.8 asteroid volumes for cold mantle at 15 km/s, several times that where
    // the mantle is hot. Vapour is a small part of it.
    check(p.meltedKg > 5 * asteroid && p.meltedKg < 40 * asteroid && p.vaporisedKg > 0 && p.vaporisedKg < 0.3 * p.meltedKg, "melt and vapour are in the published range");
    check(run.air() && run.air()->budget().landedJ > 0, "debris heats the air");

    // A sky worked out early on and the final one must agree about when debris came down. The amount grows a
    // hundredfold in minutes, so compare the times at which each amount is reached, not the amounts at one time.
    const auto fallen = [](const Air &air, double seconds) {
        double sum = 0;
        for (double d = 1e6; d < 5e6; d += 0.25e6)
            for (int b = 0; b < 12; ++b)
                if (const auto s = air.skyAt(d, b * 0.5236, seconds))
                    sum += s->rockKgM2 * std::sin(d / kEarthRadiusM);
        return sum;
    };
    double worst = 0;
    int compared = 0;
    for (const auto &[known, air] : skies)
        if (const double early = fallen(*air, known); early > 1000)
        {
            double when = 0;
            while (when < 4 * known && fallen(*run.air(), when) < early)
                when += 2;
            std::printf("      %.3g had fallen by %.0f s, and by %.0f s in the final sky\n", early, known, when);
            worst = std::max(worst, std::abs(when / known - 1));
            ++compared;
        }
    check(compared > 1 && worst < 0.25, "the sky at a given moment does not depend on when it is worked out");

    const std::string json = fluidJson(c, f, p, run.air().get());
    const std::string table = airCsv(*run.air(), {1e6, 5e6, 1e7});
    check(json.find("nan") == std::string::npos && json.find("inf") == std::string::npos && json.find("\"finished\": true") != std::string::npos, "the report is complete");
    // 24 times, two distances outside the patch, three bearings; the third may be behind the piston.
    check(std::count(table.begin(), table.end(), '\n') >= 1 + 24 * 6, "the air table is complete");

    // Every edge of a surface belongs to two triangles, or to one at the rim of the patch.
    run.mesh(60, mesh, 4);
    std::map<std::pair<std::uint32_t, std::uint32_t>, int> edges;
    double outward = 0, hot = 0;
    for (size_t t = 0; t < mesh.triangles.size(); t += 3)
    {
        const std::uint32_t *i = &mesh.triangles[t];
        for (int k = 0; k < 3; ++k)
            ++edges[{i[k], i[(k + 1) % 3]}];
        const FluidMesh::Vertex &a = mesh.vertices[i[0]], &b = mesh.vertices[i[1]], &d = mesh.vertices[i[2]];
        const double ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z, vx = d.x - a.x, vy = d.y - a.y, vz = d.z - a.z;
        outward += (uy * vz - uz * vy) * a.nx + (uz * vx - ux * vz) * a.ny + (ux * vy - uy * vx) * a.nz > 0;
    }
    size_t open = 0, doubled = 0;
    for (const auto &[edge, count] : edges)
    {
        doubled += count > 1;
        open += !edges.count({edge.second, edge.first});
    }
    for (const FluidMesh::Vertex &v : mesh.vertices)
        hot = std::max(hot, double(v.temperatureK));
    const double share = 3 * outward / static_cast<double>(mesh.triangles.size());
    std::printf("      %zu vertices, %zu triangles, %zu lumps of spray; %zu open edges, %zu shared twice the same way; %.1f%% face outwards; up to %.0f K\n", mesh.vertices.size(),
                mesh.triangles.size() / 3, mesh.lumps.size(), open, doubled, 100 * share, hot);
    check(open < edges.size() / 30, "the surface has no holes apart from its rim");
    check(share > 0.97, "triangles face outwards");
    check(hot > 2000, "the impact site is incandescent");

    // The spray that flies on after the end has to set off at the right speed. Only the way it covered between two
    // snapshots is recorded, so compare with a second run. Lumps near the ground may still be resting on others.
    {
        FluidMesh sooner, later;
        run.mesh(p.seconds, sooner, 4);
        run.mesh(p.seconds + 60, later, 4);
        std::map<std::uint32_t, const FluidMesh::Lump *> was;
        for (const FluidMesh::Lump &l : sooner.lumps)
            was[l.id] = &l;
        Fluid exact(c, f);
        while (exact.time() < p.seconds)
            exact.step();
        double bias = 0, scatter = 0, n = 0, low = 0;
        for (const FluidParticle &q : exact.particles())
            if (const auto l = was.find(q.id); l != was.end())
            {
                const double up = q.z + kEarthRadiusM, r = std::hypot(std::hypot(q.x, q.y), up);
                const double dx = l->second->vx - q.vx, dy = l->second->vy - q.vy, dz = l->second->vz - q.vz;
                if (r - kEarthRadiusM < 3 * exact.spacing())
                    ++low;
                else
                    bias += (dx * q.x + dy * q.y + dz * up) / r, scatter += std::sqrt(dx * dx + dy * dy + dz * dz), ++n;
            }
        std::printf("      %.0f lumps in free flight at the end (%.0f more near the ground): on average %.1f m/s too fast upwards, %.1f m/s off in all\n", n, low, bias / n, scatter / n);
        check(n > 20 && std::abs(bias / n) < 3 && scatter / n < 10, "spray leaves the simulation at the right speed");
        check(!later.lumps.empty(), "and flies on");
    }

    // After the end, spray flies on and comes down, and the ground stays as it was.
    run.mesh(p.seconds, mesh, 4);
    const size_t vertices = mesh.vertices.size(), spray = mesh.lumps.size();
    run.mesh(p.seconds + 1, mesh, 4);
    const size_t soon = mesh.lumps.size();
    run.mesh(p.seconds + 3600, mesh, 4);
    std::printf("      spray at the end %zu, a second later %zu, an hour later %zu\n", spray, soon, mesh.lumps.size());
    check(mesh.vertices.size() == vertices && soon + 3 >= spray && soon <= spray && mesh.lumps.size() < spray, "spray lands after the end");

    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 10; ++i)
        run.mesh(30 + 40 * i, mesh, 4);
    std::printf("      building a surface takes %.0f ms\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() * 100);

    // Stopping early must not hang.
    const auto stop = std::chrono::steady_clock::now();
    {
        FluidRun brief(c, f);
        wait(0.3);
        brief.cancel();
        wait(0.5);
        check(!brief.progress().finished, "a run cut short does not count as finished");
    }
    check(std::chrono::duration<double>(std::chrono::steady_clock::now() - stop).count() < 5, "it can be stopped part way");
    {
        FluidRun brief(c, f);
        for (int i = 0; i < 100 && brief.progress().seconds <= 0; ++i)
            wait(0.1);
        const double planned = brief.progress().until;
        brief.finish();
        for (int i = 0; i < 200 && !brief.progress().finished; ++i)
            wait(0.1);
        const FluidProgress q = brief.progress();
        std::printf("      finished early at %.1f s of %.0f s\n", q.seconds, planned);
        check(q.finished && q.cut && q.seconds > 0 && q.until == q.seconds && q.until < planned, "it can be told to finish with what it has");
        check(brief.air() && !brief.zones().empty() && q.rimDiameterM == 0 && brief.mesh(q.until, mesh, 4) == q.until, "which includes the air and the ground so far, but no finished crater");
    }
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
