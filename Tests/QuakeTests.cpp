// Checks of the earthquake model against the papers it comes from and against real earthquakes. Docs/QUAKES.md explains
// them. Needs Content/Data, so run it from the project folder.
#include "ImpactCore/Quake.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace impact;

static int failures = 0, checks = 0;
static bool table = false;
constexpr double kPi = 3.14159265358979323846;

static void near(const std::string &what, double got, double want, double off)
{
    ++checks;
    const bool ok = std::abs(got - want) <= off;
    failures += !ok;
    if (!ok || table)
        std::printf("%s %s: got %.6g, want %.6g (+/- %.3g)\n", ok ? "ok  " : "FAIL", what.c_str(), got, want, off);
}

static void truth(const std::string &what, bool ok)
{
    ++checks;
    failures += !ok;
    if (!ok)
        std::printf("FAIL %s\n", what.c_str());
}

// Table 2 of Okada (1985), cases 2 and 3: length 3, width 2, lower edge at 4.
static void ground()
{
    const Shifts a = okada(2, 3, 4, 70 * kPi / 180, 3, 2);
    const double want[6] = {-8.689e-3, -4.298e-3, -2.747e-3, -4.682e-3, -3.527e-2, -3.564e-2};
    const double got[6] = {a.along.x, a.along.y, a.along.z, a.up.x, a.up.y, a.up.z};
    for (int i = 0; i < 6; ++i)
        near("Okada's case 2, number " + std::to_string(i + 1), got[i], want[i], 6e-6);
    const Shifts b = okada(0, 0, 4, 90 * kPi / 180, 3, 2);
    near("Okada's case 3, along the fault", b.along.x, 0, 1e-9);
    near("Okada's case 3, away from it", b.along.y, 5.253e-3, 6e-6);
    near("Okada's case 3, up", b.along.z, 0, 1e-9);
    // Nearly upright must be the same as upright.
    const Shifts c = okada(1.2, 0.7, 4, 89.999 * kPi / 180, 3, 2), d = okada(1.2, 0.7, 4, 90 * kPi / 180, 3, 2);
    near("an upright fault, sideways", c.along.x, d.along.x, 1e-6);
    near("an upright fault, upwards", c.up.z, d.up.z, 1e-6);

    // In pieces it moves the ground as in one. A fault that breaks through slides by as much as it slips.
    QuakeScenario s = typicalQuake(FaultKind::StrikeSlip, 7.5);
    const Quake quake(s, 40, 30);
    double moment = 0;
    for (const FaultPatch &p : quake.patches())
        moment += 30e9 * p.lengthM * p.widthM * p.slipM;
    near("the pieces add up", moment / quake.momentNm(), 1, 1e-9);
    const Position beside[2] = {positionAt(40, 30, 200, 90), positionAt(40, 30, 200, 270)};
    const double gap = quake.moved(beside[0].latitudeDeg, beside[0].longitudeDeg).northM - quake.moved(beside[1].latitudeDeg, beside[1].longitudeDeg).northM;
    double top = 0;
    for (const FaultPatch &p : quake.patches())
        if (p.depthM < p.widthM)
            top = std::max(top, p.slipM);
    near("the sides slide past each other", std::abs(gap) / top, 1, 0.05);
    truth("left-lateral", gap < 0);
    // Pushing up makes land rise.
    const Quake push(typicalQuake(FaultKind::Reverse, 7.5), 40, 30);
    const Position over = positionAt(40, 30, 3000, 90);
    truth("a pushed fault lifts the ground above it", push.moved(over.latitudeDeg, over.longitudeDeg).upM > 0.5);
    truth("nothing has moved at the start", push.moved(over.latitudeDeg, over.longitudeDeg, 0).upM == 0);
}

static void sizes()
{
    // [HK] The largest ever recorded.
    near("moment of Chile 1960, 1e23 N m", Quake(typicalQuake(FaultKind::Subduction, 9.5), -38, -73).momentNm() / 1e23, 2.24, 0.01);
    // Generic California sequence, from USGS Open-File Report 96-266: magnitude 5 and over after one of 7 in a week.
    near("aftershocks above 5 in the week after a 7", aftershocks(7, 5, 0, 7 * 86400.0), 4.24, 0.1);
    for (const FaultKind kind : {FaultKind::Subduction, FaultKind::Reverse, FaultKind::Normal, FaultKind::StrikeSlip})
        for (double m = 5; m <= greatestMagnitude(kind) + 1e-6; m += 0.5)
        {
            const QuakeScenario s = typicalQuake(kind, m);
            truth("valid", validate(s).empty());
            const Quake q(s, 10, 20);
            if (table)
                std::printf("%s %.1f: %.0f x %.0f km, slip %.2f m, most %.2f, %.0f s; intensity 8 to %.0f km, 6 to %.0f, 4 to %.0f\n", toString(kind), m, q.lengthM() / 1e3, q.widthM() / 1e3, q.slipM(), q.mostSlipM(), q.seconds(), q.reachOf(8) / 1e3, q.reachOf(6) / 1e3, q.reachOf(4) / 1e3);
            for (const FaultPatch &p : q.patches())
                truth("under the ground", p.depthM - p.widthM / 2 * std::sin(p.dipDeg * kPi / 180) > -1);
        }
    QuakeScenario bad = typicalQuake(FaultKind::StrikeSlip, 9);
    truth("too large for its kind", !validate(bad).empty());
}

static void waves()
{
    // iasp91 for a start at the surface: the first waves take 144.9 s to go 10 degrees, and the strong ones 258 s.
    QuakeScenario s = typicalQuake(FaultKind::StrikeSlip, 5);
    s.depthM = 1000;
    const Quake q(s, 0, 0);
    const QuakeHere far = q.at(10, 0);
    near("first waves at 10 degrees", far.firstSeconds, 144.9, 4);
    near("strong waves at 10 degrees", far.strongSeconds, 258, 8);
}

struct Real
{
    const char *name;
    double latitude, longitude, magnitude, depthKm;
    FaultKind kind;
    double strike, dip, rake, lengthKm, start; // length 0 = by magnitude
    double killed;
};

int main(int argc, char **argv)
{
    std::string only;
    for (int i = 1; i < argc; ++i)
        if (!std::strcmp(argv[i], "--table"))
            table = true;
        else
            only = argv[i];
    const auto run = [&](const char *name, void (*group)()) {
        if (only.empty() || only == name)
            group();
    };
    const auto faults = Faults::load("Content/Data/Faults.bin");
    const auto countries = Countries::load("Content/Data/Countries.bin");
    truth("the plates can be read", faults.has_value());
    truth("the countries can be read", countries.has_value());
    if (!faults || !countries)
        return 1;
    run("ground", ground);
    run("sizes", sizes);
    run("waves", waves);

    if (only.empty() || only == "plates")
    {
        // Slab2 puts the plate under Tokyo, Valdivia and Seattle at about these depths.
        for (const auto &[name, lat, lon] : {std::tuple{"Tohoku 2011", 38.297, 142.373}, {"Sumatra 2004", 3.295, 95.982}, {"Chile 1960", -38.143, -73.407}, {"Alaska 1964", 60.908, -147.339}, {"Maule 2010", -36.122, -72.898}, {"Cascadia", 45.0, -124.6}, {"Kamchatka 2025", 52.495, 160.240}, {"Nankai", 33.0, 136.0}})
        {
            const auto p = faults->at(lat, lon);
            truth(name, p.has_value());
            if (!p)
                continue;
            for (const double m : {8.0, 9.0})
            {
                const Quake q(typicalQuake(FaultKind::Subduction, m), lat, lon, &*faults);
                if (table)
                {
                    const FaultPatch &a = q.patches().front(), &b = q.patches().back();
                    std::printf("%s: %.1f km deep, strike %.0f, dip %.0f. M%.0f known %d: %.0f x %.0f km, slip %.1f/%.1f m, %.0f s, from %.1f %.1f (%.0f km) to %.1f %.1f (%.0f km)\n", name, p->depthM / 1e3, p->strikeDeg, p->dipDeg, m, q.onKnownPlate(), q.lengthM() / 1e3, q.widthM() / 1e3, q.slipM(), q.mostSlipM(), q.seconds(), a.middle.latitudeDeg, a.middle.longitudeDeg, a.depthM / 1e3, b.middle.latitudeDeg, b.middle.longitudeDeg, b.depthM / 1e3);
                }
                truth(std::string(name) + " is on a known plate", q.onKnownPlate());
            }
        }
        truth("no plate under London", !faults->at(51.5, 0));
        truth("Japan", countries->at(35.7, 139.7)->code == "JP");
        truth("the open sea", !countries->at(0, -30));
    }
    if (only.empty() || only == "deaths")
    {
        const auto people = People::load("Content/Data/People.bin");
        truth("the people can be read", people.has_value());
        if (!people)
            return 1;
        using K = FaultKind;
        const Real real[] = {
            {"Kobe 1995", 34.583, 135.018, 6.9, 17, K::StrikeSlip, 230, 89, 180, 0, 0.5, 6434},
            {"Izmit 1999", 40.748, 29.864, 7.6, 17, K::StrikeSlip, 91, 87, 164, 0, 0.5, 17118},
            {"Taiwan 1999", 23.772, 120.982, 7.7, 20, K::Reverse, 3, 30, 57, 0, 0.3, 2297},
            {"Gujarat 2001", 23.419, 70.232, 7.7, 16, K::Reverse, 66, 64, 60, 0, 0.5, 20005},
            {"Bam 2003", 28.995, 58.311, 6.6, 10, K::StrikeSlip, 175, 86, 175, 0, 0.5, 31000},
            {"Kashmir 2005", 34.539, 73.588, 7.6, 15, K::Reverse, 320, 29, 110, 0, 0.5, 76213},
            {"Yogyakarta 2006", -7.961, 110.446, 6.3, 12, K::StrikeSlip, 232, 86, -13, 0, 0.5, 6234},
            {"Sichuan 2008", 31.002, 103.322, 7.9, 14, K::Reverse, 223, 33, 110, 300, 0.9, 87652},
            {"L'Aquila 2009", 42.334, 13.334, 6.3, 9, K::Normal, 121, 43, -122, 0, 0.5, 309},
            {"Haiti 2010", 18.443, -72.571, 7.0, 13, K::StrikeSlip, 249, 72, 8, 0, 0.2, 316000},
            {"Chile 2010", -36.122, -72.898, 8.8, 23, K::Subduction, 17, 13, 108, 500, 0.5, 402},
            {"Christchurch 2011", -43.583, 172.680, 6.1, 6, K::Reverse, 64, 59, 156, 0, 0.5, 185},
            {"Tohoku 2011", 38.297, 142.373, 9.1, 29, K::Subduction, 192, 10, 88, 465, 0.5, 1474},
            {"Nepal 2015", 28.231, 84.731, 7.8, 10, K::Reverse, 293, 7, 108, 160, 0.05, 8957},
            {"Ecuador 2016", 0.382, -79.922, 7.8, 21, K::Subduction, 26, 23, 123, 0, 0.5, 663},
            {"Kumamoto 2016", 32.791, 130.754, 7.0, 10, K::StrikeSlip, 224, 66, -151, 0, 0.5, 273},
            {"Kaikoura 2016", -42.737, 173.054, 7.8, 15, K::Reverse, 219, 38, 128, 150, 0.1, 2},
            {"Sulawesi 2018", -0.256, 119.846, 7.5, 15, K::StrikeSlip, 350, 67, -17, 0, 0.9, 4340},
            {"Turkey 2023", 37.226, 37.014, 7.8, 10, K::StrikeSlip, 228, 89, -1, 300, 0.5, 56697},
            {"Morocco 2023", 31.058, -8.385, 6.8, 19, K::Reverse, 255, 69, 69, 0, 0.5, 2946},
        };
        double sum = 0, square = 0;
        int inside = 0, count = 0;
        for (const Real &r : real)
        {
            QuakeScenario s;
            s.magnitude = r.magnitude, s.kind = r.kind, s.depthM = 1000 * r.depthKm, s.strikeDeg = r.strike, s.dipDeg = r.dip, s.rakeDeg = r.rake, s.start = r.start;
            if (r.lengthKm > 0)
                s.lengthM = 1000 * r.lengthKm;
            const Quake::Reach reach = Quake(s, r.latitude, r.longitude, &*faults).reach(&*people, &*countries);
            const Range &k = reach.deaths.killed;
            const double off = std::log(std::max(k.best, 1.0) / r.killed);
            sum += off, square += off * off, ++count, inside += r.killed >= k.low && r.killed <= k.high;
            if (table)
                std::printf("%-18s %8.0f model %8.0f (%.0f to %.0f), shaken %.1f million, strongest ring %s\n", r.name, r.killed, k.best, k.low, k.high, reach.deaths.shaken / 1e6, reach.rings.empty() ? "-" : reach.rings[0].zone.limit);
        }
        const double mean = sum / count, spread = std::sqrt(square / count - mean * mean);
        std::printf("deaths: model over real x%.2f, scatter x%.1f, %d of %d within the range\n", std::exp(mean), std::exp(spread), inside, count);
    }
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
