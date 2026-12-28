// Checks the column above a volcano, the pictures of its cloud, and the lines on the map.
//   column_tests [table]
#include "ImpactCore/Aftermath.h"
#include "ImpactCore/AshColumn.h"
#include "ImpactCore/Climate.h"
#include "ImpactCore/Layers.h"
#include "ImpactCore/Relief.h"
#include "ImpactCore/Report.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace impact;

static int failures = 0, checks = 0;
static void truth(const std::string &what, bool holds)
{
    ++checks;
    if (!holds)
        ++failures, std::printf("FAIL %s\n", what.c_str());
}
static void inside(const std::string &what, double got, double low, double high)
{
    ++checks;
    if (!(got >= low && got <= high))
        ++failures, std::printf("FAIL %s: %g, not between %g and %g\n", what.c_str(), got, low, high);
}

int main(int argc, char **argv)
{
    const bool table = argc > 1 && std::string(argv[1]) == "table";
    // The height, which nothing here was fitted to, against the law through many eruptions that Eruption::columnM uses.
    double before = 0;
    for (const double rate : {1e6, 3e6, 1e7, 3e7, 1e8, 3e8, 1e9, 2e9})
    {
        const AshColumn c(rate, 10e3);
        const double law = 345 * std::pow(rate, 0.226), share = c.topM / law;
        const std::string name = std::to_string(static_cast<int>(std::log10(rate) * 10)) + " tenths of a power of ten: ";
        inside(name + "as high as real ones", share, rate < 1e7 ? 1 : 0.93, rate < 1e7 ? 1.25 : 1.12);
        truth(name + "more ash goes higher", c.topM > before && !c.falls);
        truth(name + "the flat cloud is below the top", c.levelM > 0.5 * c.topM && c.levelM < 0.85 * c.topM);
        // What comes out of the ground arrives at the top.
        for (const double z : {0.1, 0.5, 0.9})
        {
            const AshColumn::Slice s = c.at(z * c.topM);
            inside(name + "no ash is lost", 3.14159265 * s.radiusM * s.radiusM * s.upMps * s.kgM3 * s.ash / rate, 0.98, 1.02);
            truth(name + "it cools and thins out", s.kelvin < AshColumn::kMagmaK && s.ash < 0.96);
        }
        if (table)
            std::printf("%.0e kg/s: %.1f km by the equations, %.1f km by the law, level at %.1f km, %.0f minutes to the top\n", rate, c.topM / 1000, law / 1000, c.levelM / 1000, c.secondsTo(c.topM) / 60);
        before = c.topM;
    }
    // Great ones cannot rise from the vent as a jet. What rises off their flows is as high as the cloud of Toba was.
    const AshColumn great(1.75e11, 66e3);
    truth("the greatest fall back", great.falls);
    inside("and rise from the flows", great.topM, 38e3, 50e3); // 42 km fits the ash of Toba best

    const auto weather = Weather::load("Content/Data/Weather.bin");
    const auto relief = Relief::load("Content/Data/Relief.bin");
    truth("the winds and the ground load", weather && relief);
    if (!weather || !relief)
        return 1;
    const std::vector<float> land = Climate::landOf(*relief);
    for (const FamousEruption &f : famousEruptions())
    {
        const Volcano v(f.scenario, f.latitudeDeg, f.longitudeDeg, *weather, land);
        const std::string name = std::string(f.name) + ": ";
        // All ash that has come out and is not down yet hides the ground.
        const double hour = 0.3 * f.scenario.hours * 3600;
        std::vector<float> veil, side;
        v.ash.veil(hour, veil), v.ash.side(hour, side);
        double shade = 0, aside = 0;
        const double levelM = v.eruption.columnM() / AshFall::kLevels;
        for (int ring = 0; ring < AshFall::kRings; ++ring)
        {
            const double inner = ring ? (AshFall::ringM(ring - 1) + AshFall::ringM(ring)) / 2 : 0, outer = ring + 1 < AshFall::kRings ? (AshFall::ringM(ring) + AshFall::ringM(ring + 1)) / 2 : 3.14159265 * kEarthRadiusM;
            const double m2 = 2 * 3.14159265 * kEarthRadiusM * kEarthRadiusM * (std::cos(inner / kEarthRadiusM) - std::cos(outer / kEarthRadiusM));
            for (int way = 0; way < AshFall::kWays; ++way)
                shade += static_cast<double>(veil[static_cast<std::size_t>(ring * AshFall::kWays + way)]) * m2 / AshFall::kWays;
            for (int level = 0; level < AshFall::kLevels; ++level)
                aside += static_cast<double>(side[static_cast<std::size_t>(ring * AshFall::kLevels + level)]) * levelM * m2;
        }
        const double out = v.eruption.ashKg() * 0.3 * v.ash.shadeM2Kg();
        inside(name + "what is in the air is part of what came out", shade / out, 0.2, 1.05);
        inside(name + "seen from the side there is as much", aside / shade, 0.99, 1.01);
        v.ash.veil(20 * 86400.0, veil);
        float left = 0;
        for (const float d : veil)
            left = std::max(left, d);
        truth(name + "in the end the sky is clear", left < 0.05F);

        const CloudFilm film = filmOf(v.eruption, v.ash, f.latitudeDeg);
        truth(name + "a whole film", film.frames.size() == CloudFilm::kFrames && film.matter.size() == static_cast<std::size_t>(CloudFilm::kFrames) * CloudFilm::kRows * CloudFilm::kColumns && film.motion.size() == film.matter.size());
        bool ordered = true, sound = true, wider = true;
        for (std::size_t i = 0; i < film.frames.size(); ++i)
        {
            const CloudFilm::Frame &a = film.frames[i];
            ordered &= i == 0 || a.seconds > film.frames[i - 1].seconds;
            wider &= a.radiusM > 0 && a.topM > a.baseM && a.smokeRadiusM > 0;
        }
        for (const CloudFilm::Point &p : film.matter)
            sound &= p[0] >= 0 && p[1] >= 0 && p[2] == 0 && p[3] > 150 && p[3] <= 1100.5F;
        truth(name + "its pictures follow each other", ordered), truth(name + "and have a size", wider), truth(name + "and hold nothing impossible", sound);
        // Halfway between two pictures every number is between theirs.
        const CloudFilm::Frame a = film.between(20), b = film.between(21), m = film.between(20.5);
        truth(name + "between two pictures", std::abs(m.cellM - (a.cellM + b.cellM) / 2) < 1e-6 * a.cellM && std::abs(m.smokeMiddleM - (a.smokeMiddleM + b.smokeMiddleM) / 2) < 1e-6 * a.smokeMiddleM && a.cellM > 0);

        const std::vector<StrikeRing> rings = volcanoRings(v);
        truth(name + "flows and ash on the map", rings.size() >= 4 && rings.front().zone.kind == ZoneKind::Ground);
        for (std::size_t i = 1; i < rings.size(); ++i)
        {
            const StrikeRing &r = rings[i];
            double most = 0;
            for (const Position &p : r.edge.front())
                most = std::max(most, v.distanceM(p.latitudeDeg, p.longitudeDeg));
            truth(name + r.zone.name + ": less ash gets further", i == 1 || r.zone.radiusM > rings[i - 1].zone.radiusM);
            inside(name + r.zone.name + ": the line goes as far as the ash", most / r.zone.radiusM, 0.9, 6);
            if (table)
                std::printf("%s%s: like a circle of %.0f km, %.0f km at most, after %.0f hours\n", name.c_str(), r.zone.name, r.zone.radiusM / 1000, most / 1000, r.zone.seconds / 3600);
        }
        const auto ash = read(Layer::Ash, v, f.latitudeDeg, f.longitudeDeg + 1), now = read(Layer::Ash, v, f.latitudeDeg, f.longitudeDeg + 1, 3600.0), cold = read(Layer::Cooling, v, 50, 10), dead = read(Layer::Death, v, f.latitudeDeg, f.longitudeDeg);
        truth(name + "layers", ash && now && cold && dead && ash->value >= now->value && cold->value > 0 && dead->value == 1 && !read(Layer::Wind, v, 0, 0));
        const std::string json = toJson(v, *weather, nullptr, 50, 10), csv = monthsCsv(v, *weather, 50, 10);
        truth(name + "saved numbers", json.find("nan") == std::string::npos && json.find("\"height_of_the_cloud_m\"") != std::string::npos && std::count(csv.begin(), csv.end(), '\n') == 181);
        inside(name + "the cold ends", v.harmlessSeconds() / (365.25 * 86400), v.eruption.coldestWorld().best > Volcano::kOrdinaryK ? 1 : 0, 15);
        // Almost two years, says https://science.nasa.gov/earth/earth-observer/global-effects-of-mount-pinatubo-1510/. The sea of [G13], a
        // single layer 100 m deep, takes too long to warm up again. The app says so.
        if (std::string(f.id) == "pinatubo")
            inside("the cold after Pinatubo, years", v.harmlessSeconds() / (365.25 * 86400), 2, 6);
    }
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
