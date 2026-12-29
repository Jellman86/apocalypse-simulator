// Checks of the earthquake model against the papers it comes from and against real earthquakes. Docs/QUAKES.md explains
// them. Needs Content/Data, so run it from the project folder.
#include "ImpactCore/Quake.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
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
    const Shifts c = okada(1.2, 0.7, 4, 89.99 * kPi / 180, 3, 2), d = okada(1.2, 0.7, 4, 90 * kPi / 180, 3, 2);
    near("an upright fault, sideways", c.along.x, d.along.x, 1e-4);
    near("an upright fault, upwards", c.up.z, d.up.z, 1e-4);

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
    truth("whoever stands on one side sees the other move to the left", gap > 0);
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
    // USGS Open-File Report 96-266, page 3: the chance of one of 5 or more in the 30 days from a week after a 6 is 0.206.
    near("chance of an aftershock", 1 - std::exp(-aftershocks(6, 5, 7 * 86400.0, 37 * 86400.0)), 0.206, 0.001);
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
    // [W12] Table 2: intensity 9 goes with about 86 cm/s and 7.3 m/s2.
    const Swing nine = swing(9);
    near("fastest swing at intensity 9, m/s", nine.metres * 2 * kPi * nine.hertz, 0.86, 0.01);
    near("its acceleration, m/s2", nine.metres * std::pow(2 * kPi * nine.hertz, 2), 7.33, 0.05);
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

// The highest waves measured in the deep sea and found on coasts, from Tests/tsunamis.tsv, against those that the sea model
// makes of this fault. Where it starts and how far it broke are measured, and everything else is what the model expects of
// an earthquake of that magnitude there.
struct Wave
{
    const char *id;
    double latitude, longitude, magnitude, lengthKm, start;
};
static const Wave kWaves[] = {
    {"valdivia1960", -38.143, -73.407, 9.5, 920, 0.95}, {"alaska1964", 60.908, -147.339, 9.2, 800, 0.1}, {"sumatra2004", 3.295, 95.982, 9.1, 1300, 0.05},
    {"maule2010", -36.122, -72.898, 8.8, 500, 0.5}, {"tohoku2011", 38.297, 142.373, 9.1, 465, 0.5}, {"iquique2014", -19.61, -70.769, 8.2, 170, 0.5},
    {"illapel2015", -31.573, -71.674, 8.3, 250, 0.4}, {"kamchatka2025", 52.495, 160.240, 8.8, 520, 0.1},
};
static int columns = SeaSettings{}.columns;
static void waves(const Wave &w, const Faults &faults, std::shared_ptr<const Relief> relief)
{
    QuakeScenario s = typicalQuake(FaultKind::Subduction, w.magnitude);
    s.lengthM = 1000 * w.lengthKm, s.start = w.start;
    const Quake quake(s, w.latitude, w.longitude, &faults);
    std::printf("%s: known plate %d, %.0f x %.0f km, slip %.1f to %.1f m, %.0f s\n", w.id, quake.onKnownPlate(), quake.lengthM() / 1e3, quake.widthM() / 1e3, quake.slipM(), quake.mostSlipM(), quake.seconds());
    double top = 0, bottom = 0;
    for (double x = -900e3; x <= 900e3; x += 10e3)
        for (double y = -900e3; y <= 900e3; y += 10e3)
        {
            const Position p = positionAt(w.latitude, w.longitude, std::hypot(x, y), std::atan2(x, y) * 180 / kPi);
            const double up = quake.moved(p.latitudeDeg, p.longitudeDeg).upM;
            top = std::max(top, up), bottom = std::min(bottom, up);
        }
    std::printf("%s: the ground rises %.1f m and sinks %.1f m\n", w.id, top, -bottom);
    SeaSettings settings;
    settings.hours = 24, settings.columns = columns;
    const Sea sea(Scenario{}, w.latitude, w.longitude, relief, quake.sea(), settings);
    while (!sea.progress().finished)
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    std::printf("%s: %.3g J in the waves, %.0f s of work\n", w.id, sea.progress().greatestEnergyJ, sea.progress().workSeconds);
    std::ifstream file("Tests/tsunamis.tsv");
    std::string line;
    struct Tally
    {
        double sum = 0, square = 0;
        int count = 0, inside = 0, none = 0;
    } deep, near1000, far;
    while (std::getline(file, line))
    {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream cells(line);
        std::string id, where;
        double lat = 0, lon = 0, height = 0;
        cells >> id >> where >> lat >> lon >> height;
        if (id != w.id)
            continue;
        const SeaAt at = sea.at(lat, lon);
        const Range &model = where == "deep" ? at.peakM : at.shoreM;
        const double km = quake.at(lat, lon).faultM / 1e3;
        if (table)
            std::printf("  %s %s %.2f %.2f, %.0f km: %.2f m, model %.2f (%.2f to %.2f)%s\n", w.id, where.c_str(), lat, lon, km, height, model.best, model.low, model.high, at.arrivalSeconds < 0 ? " no wave" : "");
        Tally &t = where == "deep" ? deep : km < 1000 ? near1000 : far;
        // Islands right above the fault, which rise together with the sea around them.
        if (where != "deep" && (at.arrivalSeconds < 0 || model.best < 0.05))
        {
            ++t.none;
            continue;
        }
        const double off = std::log(model.best / height);
        t.sum += off, t.square += off * off, ++t.count, t.inside += height >= model.low && height <= model.high;
    }
    for (const auto &[name, t] : {std::pair{"deep sea", &deep}, {"coasts within 1000 km", &near1000}, {"coasts further away", &far}})
        if (t->count)
            std::printf("%s, %s: %d places, model over measured x%.2f, scatter x%.2f, %d within the range, %d more without a wave in the model\n", w.id, name, t->count, std::exp(t->sum / t->count), std::exp(std::sqrt(std::max(0.0, t->square / t->count - t->sum * t->sum / t->count / t->count))), t->inside, t->none);
}

// The waves on their way have to be where the times of arrival say.
static void fronts(const Faults &faults)
{
    const Quake quake(typicalQuake(FaultKind::Subduction, 9), 38.297, 142.373, &faults);
    constexpr double corner = 2; // seconds: front() takes the pieces to be a little larger than they are at their corners
    for (const double t : {20.0, 90.0, 600.0})
    {
        const std::vector<double> first = quake.front(false, t, 8), strong = quake.front(true, t, 8);
        for (std::size_t k = 0; k < first.size(); ++k)
        {
            const Position p = positionAt(38.297, 142.373, first[k], 45.0 * static_cast<double>(k)), q = positionAt(38.297, 142.373, strong[k], 45.0 * static_cast<double>(k));
            near("the first waves are where their time says", quake.shaking(p.latitudeDeg, p.longitudeDeg).firstSeconds, t, corner);
            truth("no strong wave comes sooner", strong[k] <= 0 || quake.shaking(q.latitudeDeg, q.longitudeDeg).strongSeconds >= t - corner);
            truth("the strong waves are slower", strong[k] < first[k]);
        }
    }
    truth("nothing before it starts", quake.front(false, 0, 4) == std::vector<double>(4, 0.0));
}

int main(int argc, char **argv)
{
    std::string only;
    for (int i = 1; i < argc; ++i)
        if (!std::strcmp(argv[i], "--table"))
            table = true;
        else if (!std::strcmp(argv[i], "--columns") && i + 1 < argc)
            columns = std::atoi(argv[++i]);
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
    if (only.empty() || only == "waves")
        fronts(*faults);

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
            {"Nepal 2015", 28.231, 84.731, 7.8, 10, K::Reverse, 293, 7, 108, 160, 0.95, 8957},
            {"Ecuador 2016", 0.382, -79.922, 7.8, 21, K::Subduction, 26, 23, 123, 0, 0.5, 663},
            {"Kumamoto 2016", 32.791, 130.754, 7.0, 10, K::StrikeSlip, 224, 66, -151, 0, 0.5, 273},
            {"Kaikoura 2016", -42.737, 173.054, 7.8, 15, K::Reverse, 219, 38, 128, 150, 0.9, 2},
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
    for (const Wave &w : kWaves)
        if (only == w.id)
        {
            const auto relief = Relief::load("Content/Data/Relief.bin");
            truth("the sea floor can be read", relief.has_value());
            if (relief)
                waves(w, *faults, std::make_shared<const Relief>(*relief));
        }
    // Those that broke mostly to one side: the end that they ran to, from the maps of the survey and of people who went there.
    const struct
    {
        const char *id;
        double latitude, longitude;
    } ends[] = {{"nepal2015", 27.6, 86.1}, {"sichuan2008", 32.6, 105.4}, {"sumatra2004", 14.0, 93.0}, {"valdivia1960", -45.5, -75.0}, {"alaska1964", 57.0, -154.0}, {"sanfrancisco1906", 40.3, -124.3}, {"haiti2010", 18.4, -72.9}, {"shakeout", 34.7, -118.5}};
    for (const auto &e : ends)
        for (const FamousQuake &f : famousQuakes())
            if (!std::strcmp(f.id, e.id))
            {
                const auto apart = [](double la, double lo, double la2, double lo2) {
                    constexpr double rad = 3.14159265358979 / 180;
                    return 6371 * std::acos(std::min(1.0, std::sin(la * rad) * std::sin(la2 * rad) + std::cos(la * rad) * std::cos(la2 * rad) * std::cos((lo - lo2) * rad)));
                };
                const Quake q(f.scenario, f.latitudeDeg, f.longitudeDeg, &*faults);
                double nearest = 1e9;
                for (const FaultPatch &p : q.patches())
                    nearest = std::min(nearest, apart(p.middle.latitudeDeg, p.middle.longitudeDeg, e.latitude, e.longitude));
                near(std::string(f.name) + " runs to the right side, km", nearest, 0, 0.35 * apart(f.latitudeDeg, f.longitudeDeg, e.latitude, e.longitude));
            }
    // Whoever has not said where they are watches from a city: every one has one, not far away.
    // Which way a fault runs, told by nothing but the nearest edge of two plates.
    const auto edges = PlateEdges::load("Content/Data/Edges.bin");
    const auto ground = Relief::load("Content/Data/Relief.bin");
    truth("the edges of the plates", edges.has_value() && ground.has_value());
    if (edges && ground)
    {
        truth("damaged edges", !PlateEdges::read("EDGE\1\0\0\0", 8) && !PlateEdges::read(nullptr, 0));
        const auto off = [](double a, double b) { return std::abs(std::remainder(a - b, 180.0)); };
        for (const FamousQuake &f : famousQuakes())
            if (f.scenario.kind != FaultKind::Subduction)
                if (const auto edge = edges->nearest(f.latitudeDeg, f.longitudeDeg, 350e3))
                    truth(std::string("the way the fault of ") + f.id + " runs", off(edge->strikeDeg, f.scenario.strikeDeg) < 30);
        const auto at = [&](double latitude, double longitude) { return usualQuake(edges->nearest(latitude, longitude, PlateEdges::kReachM).value(), &*ground, latitude, longitude, {}, 7.5); };
        const QuakeScenario istanbul = at(41.01, 28.95), nepal = at(28.231, 84.731), california = at(37.75, -122.55);
        truth("Istanbul: sideways, from east to west, to the right", istanbul.kind == FaultKind::StrikeSlip && off(istanbul.strikeDeg, 90) < 15 && istanbul.rakeDeg == 180);
        truth("Nepal: pushed up, and down towards the north", nepal.kind == FaultKind::Reverse && nepal.strikeDeg > 270 && nepal.strikeDeg < 310);
        truth("San Francisco: sideways, to the right", california.kind == FaultKind::StrikeSlip && california.rakeDeg == 180);
        truth("no edge near London or Moscow", !edges->nearest(51.5, -0.1, PlateEdges::kReachM) && !edges->nearest(55.75, 37.6, PlateEdges::kReachM));
    }
    for (const FamousQuake &f : famousQuakes())
    {
        constexpr double rad = 3.14159265358979 / 180;
        const double c = std::sin(f.latitudeDeg * rad) * std::sin(f.cityLatitudeDeg * rad) + std::cos(f.latitudeDeg * rad) * std::cos(f.cityLatitudeDeg * rad) * std::cos((f.longitudeDeg - f.cityLongitudeDeg) * rad);
        near(std::string("a city near ") + f.name, f.city[0] ? 6371 * std::acos(std::min(c, 1.0)) : 1e9, 200, 200);
    }

    // How often: 15 a year of magnitude 7 and one of 8 is what the USGS says in round numbers.
    near("magnitude 7 or stronger in a year", quakesPerYear(7), 13.9, 0.1);
    near("magnitude 8 or stronger in a year", quakesPerYear(8), 0.8, 0.01);
    for (double m = 4; m < 9.8; m += 0.1)
        truth("stronger ones are rarer", quakesPerYear(m + 0.1) < quakesPerYear(m) && quakesPerYear(m + 0.1) > 0.5 * quakesPerYear(m));

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
