// Earthquakes to begin with. Places, magnitudes and depths of the real ones are those of the US Geological Survey, whose
// moment tensors also give the slope of the fault and the way it slipped. How much of it broke is from the survey's fault
// models, and from what people found on the ground after 1906. Docs/QUAKES.md compares them with the model.
#include "ImpactCore/Quake.h"

#include <cstring>

namespace impact
{
const std::vector<FamousQuake> &famousQuakes()
{
    static const std::vector<FamousQuake> all = [] {
        std::vector<FamousQuake> out;
        const auto add = [&](const char *id, const char *name, int year, double latitude, double longitude, FaultKind kind, double magnitude, double depthKm, double lengthKm, double start) -> QuakeScenario & {
            FamousQuake f{id, name, year, latitude, longitude, typicalQuake(kind, magnitude)};
            f.scenario.depthM = 1000 * depthKm, f.scenario.start = start;
            if (lengthKm > 0)
                f.scenario.lengthM = 1000 * lengthKm;
            return out.emplace_back(f).scenario;
        };
        const auto fault = [](QuakeScenario &s, double strike, double dip, double rake) { s.strikeDeg = strike, s.dipDeg = dip, s.rakeDeg = rake; };
        using K = FaultKind;
        add("tohoku2011", "Japan, 2011", 2011, 38.297, 142.373, K::Subduction, 9.1, 29, 465, 0.5);
        add("sumatra2004", "Indian Ocean, 2004", 2004, 3.295, 95.982, K::Subduction, 9.1, 30, 1300, 0.05);
        add("valdivia1960", "Chile, 1960", 1960, -38.143, -73.407, K::Subduction, 9.5, 25, 920, 0.95);
        add("alaska1964", "Alaska, 1964", 1964, 60.908, -147.339, K::Subduction, 9.2, 25, 800, 0.1);
        fault(add("sanfrancisco1906", "San Francisco, 1906", 1906, 37.75, -122.55, K::StrikeSlip, 7.9, 11.7, 470, 0.29), 327, 89, 180);
        fault(add("turkey2023", "Turkey and Syria, 2023", 2023, 37.226, 37.014, K::StrikeSlip, 7.8, 10, 300, 0.5), 228, 89, -1);
        fault(add("haiti2010", "Haiti, 2010", 2010, 18.443, -72.571, K::StrikeSlip, 7.0, 13, 0, 0.2), 249, 72, 8);
        fault(add("nepal2015", "Nepal, 2015", 2015, 28.231, 84.731, K::Reverse, 7.8, 10, 160, 0.95), 293, 7, 108); // it runs to the west, and broke to the east
        fault(add("sichuan2008", "Sichuan, 2008", 2008, 31.002, 103.322, K::Reverse, 7.9, 14, 300, 0.9), 223, 33, 110);
        fault(add("kobe1995", "Kobe, 1995", 1995, 34.583, 135.018, K::StrikeSlip, 6.9, 17, 0, 0.5), 230, 89, 180);
        // Not yet. The survey expects the first to happen about every 500 years, and planned its ShakeOut drills around the
        // second (Open-File Report 2008-1150). The third is the worst case of the Japanese government.
        add("cascadia", "The Pacific Northwest", 0, 45.0, -124.6, K::Subduction, 9.0, 15, 1000, 0.5);
        fault(add("shakeout", "Southern California", 0, 33.35, -115.71, K::StrikeSlip, 7.8, 8, 300, 0), 301, 89, 180);
        add("nankai", "Southern Japan", 0, 33.0, 136.0, K::Subduction, 9.0, 15, 0, 0.5);
        // Where somebody stands who has not said where they are.
        const struct { const char *id, *name; double latitude, longitude; } cities[] = {
            {"tohoku2011", "Sendai", 38.268, 140.872}, {"sumatra2004", "Banda Aceh", 5.548, 95.324}, {"valdivia1960", "Valdivia", -39.814, -73.246}, {"alaska1964", "Anchorage", 61.218, -149.900},
            {"sanfrancisco1906", "San Francisco", 37.775, -122.419}, {"turkey2023", "Gaziantep", 37.066, 37.383}, {"haiti2010", "Port-au-Prince", 18.543, -72.339}, {"nepal2015", "Kathmandu", 27.717, 85.324},
            {"sichuan2008", "Chengdu", 30.572, 104.066}, {"kobe1995", "Kobe", 34.690, 135.196}, {"cascadia", "Seattle", 47.606, -122.332}, {"shakeout", "Los Angeles", 34.052, -118.244}, {"nankai", "Osaka", 34.694, 135.502}};
        for (FamousQuake &f : out)
            for (const auto &c : cities)
                if (!std::strcmp(f.id, c.id))
                    f.city = c.name, f.cityLatitudeDeg = c.latitude, f.cityLongitudeDeg = c.longitude;
        return out;
    }();
    return all;
}
} // namespace impact
