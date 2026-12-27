// Checks of the population grid against published counts, and of the sums against simpler ways to get them.
// Docs/PEOPLE.md lists the results. Needs Content/Data/People.bin, so run it from the project folder.
#include "ImpactCore/People.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

using namespace impact;

static int failures = 0;
static int checks = 0;

static void near(const char *what, double got, double want, double relative)
{
    ++checks;
    if (!(std::abs(got - want) <= std::abs(want) * relative))
    {
        ++failures;
        std::printf("FAIL %s: got %.9g, want %.9g (+/- %.3g%%)\n", what, got, want, relative * 100);
    }
}

static void truth(const char *what, bool ok)
{
    ++checks;
    if (!ok)
    {
        ++failures;
        std::printf("FAIL %s\n", what);
    }
}

static const char *const kFile = "Content/Data/People.bin";
static const double kPi = std::acos(-1.0);
static const double kRad = kPi / 180;
static const double kHalfRound = kPi * kEarthRadiusM; // from anywhere to the far side of the Earth
static const People *people = nullptr;

static double apart(double latA, double lonA, double latB, double lonB) // metres
{
    const double a = std::pow(std::sin((latB - latA) * kRad / 2), 2) +
                     std::cos(latA * kRad) * std::cos(latB * kRad) * std::pow(std::sin((lonB - lonA) * kRad / 2), 2);
    return 2 * kEarthRadiusM * std::asin(std::sqrt(std::min(a, 1.0)));
}

static double seconds()
{
    return static_cast<double>(std::clock()) / CLOCKS_PER_SEC;
} // of CPU time

// Published counts that do not come from this data set, though the UN's figures share some of its censuses.
static void published()
{
    // UN, World Population Prospects 2024, medium variant, 1 July 2025 (population.un.org/wpp).
    near("the world", people->total(), 8231.613e6, 0.01);
    const struct
    {
        const char *name;
        double south, north, west, east, count, tolerance;
    } countries[] = {
        {"Iceland", 63, 67, -25, -13, 398266, 0.05},          {"New Zealand", -48, -34, 166, 179, 5251899, 0.03},
        {"Australia", -44, -10.6, 112, 154, 26974026, 0.03},  {"Madagascar", -26, -11.9, 43, 51, 32740678, 0.05},
        {"Jamaica", 17.6, 18.6, -78.5, -76.1, 2837077, 0.03}, {"Mauritius", -20.6, -19.6, 57.2, 63.6, 1268280, 0.03}};
    for (const auto &c : countries)
    {
        const double latitude = (c.south + c.north) / 2, longitude = (c.west + c.east) / 2;
        double sum = 0;
        people->visit(latitude, longitude, 3000e3, [&](double lat, double lon, double, double count) {
            sum += lat > c.south && lat < c.north && lon > c.west && lon < c.east ? count : 0;
        });
        near(c.name, sum, c.count, c.tolerance);
    }
    // The US census of 2010 around nuclear power stations, "Nuclear neighbors: Population rises near US reactors",
    // msnbc.com, 14 April 2011 (www.nbcnews.com/id/wbna42555888), with the growth of the whole country since then from
    // the UN's figures. Places near each other need not have grown alike, least of all within 10 miles.
    const double growth = 347275.808 / 311062.790;
    const struct
    {
        const char *name;
        double latitude, longitude, miles, count, tolerance;
    } stations[] = {{"Indian Point, 50 miles", 41.2697, -73.9522, 50, 17220895, 0.1},
                    {"Indian Point, 10 miles", 41.2697, -73.9522, 10, 272539, 0.2},
                    {"Limerick, 50 miles", 40.2267, -75.5872, 50, 8027924, 0.1},
                    {"Limerick, 10 miles", 40.2267, -75.5872, 10, 252197, 0.2},
                    {"San Onofre, 50 miles", 33.3689, -117.5550, 50, 8460508, 0.1}};
    for (const auto &s : stations)
        near(s.name, people->within(s.latitude, s.longitude, s.miles * 1609.344), s.count * growth, s.tolerance);
}

static void empty()
{
    truth("Point Nemo in the Pacific", people->within(-48.88, -123.39, 1000e3) == 0);
    truth("South Atlantic", people->within(-35, -15, 200e3) == 0);
    truth("no distance, no people",
          people->within(48.857, 2.342, 0.0) == 0 && people->within(48.857, 2.342, -5.0) == 0);
    const double nothing = std::nan("");
    truth("nonsense", people->within(nothing, 0, 1e6) == 0 && people->within(0, nothing, 1e6) == 0 &&
                          people->within(0, 0, nothing) == 0 && people->within(0, 0, std::vector<double>{}).empty());
    near("everybody", people->within(12, 34, 1e9), people->total(), 0);
}

static void growth()
{
    const struct
    {
        const char *name;
        double latitude, longitude;
    } places[] = {
        {"Paris", 48.857, 2.342}, {"Dhaka", 23.76, 90.40}, {"Longyearbyen", 78.22, 15.63}, {"Suva", -18.14, 178.44}};
    for (const auto &p : places)
    {
        // Steps of about 10 m, through the change from a single cell to many.
        std::vector<double> radii;
        for (int i = 1; i <= 3000; ++i)
            radii.push_back(kPi * kPi * i);
        const std::vector<double> count = people->within(p.latitude, p.longitude, radii);
        double most = 0; // in any cell
        people->visit(p.latitude, p.longitude, 31e3,
                      [&](double, double, double, double n) { most = std::max(most, n); });
        const double cell = std::pow(kEarthRadiusM * kRad / 120, 2) * std::cos(p.latitude * kRad);
        bool grows = true, smooth = true;
        for (std::size_t i = 1; i < count.size(); ++i)
        {
            const double ring = kPi * (radii[i] * radii[i] - radii[i - 1] * radii[i - 1]);
            grows &= count[i] >= count[i - 1];
            smooth &= count[i] - count[i - 1] <= 1.1 * most * ring / cell + 1e-6; // no more than the fullest cells hold
        }
        truth((std::string(p.name) + " grows with the radius").c_str(), grows);
        truth((std::string(p.name) + " grows smoothly").c_str(), smooth);
    }
    // Inside a single cell the count goes with the area.
    double latitude = 0, longitude = 0, held = 0;
    people->visit(48.857, 2.342, 3e3, [&](double lat, double lon, double, double n) {
        if (n > held)
            latitude = lat, longitude = lon, held = n;
    });
    const double area = std::pow(kEarthRadiusM * kRad / 120, 2) * std::cos(latitude * kRad);
    near("100 m", people->within(latitude, longitude, 100.0), held * kPi * 1e4 / area, 1e-6);
    near("250 m", people->within(latitude, longitude, 250.0), held * kPi * 6.25e4 / area, 1e-6);
    std::vector<double> far;
    for (int i = 1; i <= 400; ++i)
        far.push_back(kHalfRound * i / 400);
    const std::vector<double> count = people->within(35.68, 139.69, far);
    truth("grows all the way round", std::is_sorted(count.begin(), count.end()) && count.back() == people->total());
}

static void globe()
{
    // Fiji lies on both sides of the 180th meridian.
    const double fiji = people->within(-17, 180, 400e3);
    truth("Fiji", fiji > 8e5 && fiji < 1.1e6);
    near("180 west", people->within(-17, -180, 400e3), fiji, 1e-12);
    near("once more round", people->within(-17, 540, 400e3), fiji, 1e-12);
    double west = 0, east = 0;
    people->visit(-17, 180, 400e3, [&](double, double lon, double, double n) { (lon < 0 ? west : east) += n; });
    truth("people on both sides", west > 1e4 && east > 1e5);
    near("both sides", west + east, fiji, 1e-9);

    // At a pole the longitude means nothing.
    truth("nobody near the poles", people->within(90, 0, 700e3) == 0 && people->within(-90, 0, 2000e3) == 0);
    near("North Pole", people->within(90, 0, 4000e3), people->within(90, 123, 4000e3), 1e-9);
    near("South Pole", people->within(-90, 0, 6000e3), people->within(-90, -77, 6000e3), 1e-9);
    // Whoever is not within a distance of one place is within the rest of the way round from the opposite place.
    for (const double latitude : {90.0, 51.5, 0.0, -33.0})
        for (const double radius : {900e3, 5000e3, 10007e3, 16000e3})
            near("both halves",
                 people->within(latitude, 20, radius) + people->within(-latitude, -160, kHalfRound - radius),
                 people->total(), 1e-7);
}

static void sums()
{
    // Radii in any order, some of them twice, give the same as one at a time.
    const std::vector<double> radii = {30e3, 700, 5e3, 2500e3, 5e3, 100e3, 12e6, 0, 1500e3, 60};
    for (const double longitude : {-74.0, 77.2, 179.9})
    {
        const std::vector<double> together = people->within(28.6, longitude, radii);
        for (std::size_t i = 0; i < radii.size(); ++i)
            near("many radii at once", together[i], people->within(28.6, longitude, radii[i]), 1e-9);
    }
    // Going through the cells gives the same as asking for the sum.
    for (const double radius : {400.0, 5e3, 80e3, 1000e3})
    {
        double sum = 0;
        people->visit(31.23, 121.47, radius, [&](double, double, double, double n) { sum += n; });
        near("cell by cell", sum, people->within(31.23, 121.47, radius), 1e-9);
    }

    // Every cell on Earth, counted in full if its middle is close enough. Cells on the edge even out in large circles.
    struct Circle
    {
        double latitude, longitude, radius, up, east0, east90, least, sum;
    };
    std::vector<Circle> circles;
    for (const auto &[latitude, longitude] : {std::pair{52.5, 13.4}, std::pair{-6.2, 106.8}, std::pair{71.0, 178.0}})
        for (const double radius : {300e3, 1400e3, 1700e3, 6000e3, 15000e3})
            circles.push_back({latitude, longitude, radius, std::sin(latitude * kRad),
                               std::cos(latitude * kRad) * std::cos(longitude * kRad),
                               std::cos(latitude * kRad) * std::sin(longitude * kRad), std::cos(radius / kEarthRadiusM),
                               0});
    double sum = 0, worst = 0;
    std::size_t cells = 0;
    people->visit(0, 0, 1e9, [&](double latitude, double longitude, double distance, double n) {
        const double up = std::sin(latitude * kRad), out = std::cos(latitude * kRad);
        const double east0 = out * std::cos(longitude * kRad), east90 = out * std::sin(longitude * kRad);
        for (Circle &c : circles)
            c.sum += c.up * up + c.east0 * east0 + c.east90 * east90 >= c.least ? n : 0;
        sum += n;
        if (++cells % 1000 == 0)
            worst = std::max(worst, std::abs(distance - apart(0, 0, latitude, longitude)));
    });
    near("all cells", sum, people->total(), 1e-12);
    truth("distances", worst < 1);
    for (const Circle &c : circles)
        near("one cell after another", people->within(c.latitude, c.longitude, c.radius), c.sum, 1e-3);
}

static void damaged()
{
    std::ifstream file(kFile, std::ios::binary);
    std::vector<char> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    truth("no file", !People::load("no such file") && !People::read(nullptr, 0) && !People::read("PPL1", 4));
    truth("cut short", !People::read(bytes.data(), bytes.size() / 2) && !People::read(bytes.data(), bytes.size() - 4));
    for (const std::size_t at : {std::size_t{0}, std::size_t{17}, std::size_t{300}, bytes.size() / 2, bytes.size() - 1})
    {
        bytes[at] ^= 4;
        truth("one bit wrong", !People::read(bytes.data(), bytes.size()));
        bytes[at] ^= 4;
    }
    // Damage with a checksum to match must still not get past the reader.
    for (const std::size_t at : {std::size_t{1000}, std::size_t{100000}, bytes.size() * 2 / 3})
    {
        std::vector<char> copy = bytes;
        copy[at] ^= 4;
        std::uint64_t sum = 0, total = 0;
        for (std::size_t i = 0; i + 8 < copy.size(); i += 4)
        {
            std::uint32_t word = 0;
            std::memcpy(&word, &copy[i], 4);
            total += sum += word;
        }
        std::memcpy(&copy[copy.size() - 8], &total, 8);
        truth("damaged with care", !People::read(copy.data(), copy.size()));
    }
}

// The aims are 2 ms for 15 radii up to 100 km, 30 ms up to the whole world and half a second to load. These limits are
// far wider, because a busy computer can hand out slow cores.
static void speed()
{
    double start = seconds();
    const bool loaded = People::load(kFile).has_value();
    const double load = seconds() - start;
    truth("loads in time", loaded && load < 4);

    std::vector<double> close, far;
    for (int i = 1; i <= 15; ++i)
    {
        close.push_back(100e3 * i / 15);
        far.push_back(kHalfRound * i / 15);
    }
    double slowClose = 0, slowFar = 0;
    for (const auto &[latitude, longitude] :
         {std::pair{48.857, 2.342}, std::pair{23.76, 90.40}, std::pair{60.17, 24.94}})
    {
        start = seconds();
        for (int i = 0; i < 40; ++i)
            people->within(latitude, longitude, close);
        slowClose = std::max(slowClose, (seconds() - start) / 40);
        start = seconds();
        for (int i = 0; i < 8; ++i)
            people->within(latitude, longitude, far);
        slowFar = std::max(slowFar, (seconds() - start) / 8);
    }
    truth("15 radii up to 100 km in time", slowClose < 10e-3);
    truth("15 radii round the world in time", slowFar < 100e-3);
    std::printf("CPU time: %.0f ms to load, %.2f ms up to 100 km, %.1f ms round the world\n", load * 1e3,
                slowClose * 1e3, slowFar * 1e3);
}

// Runs everything, or only the group named on the command line.
int main(int argc, char **argv)
{
    const auto loaded = People::load(kFile);
    if (!loaded)
    {
        std::printf("FAIL %s is missing or broken\n", kFile);
        return 1;
    }
    people = &*loaded;
    const struct
    {
        const char *name;
        void (*run)();
    } groups[] = {{"published", published}, {"empty", empty},     {"growth", growth}, {"globe", globe},
                  {"sums", sums},           {"damaged", damaged}, {"speed", speed}};
    for (const auto &g : groups)
        if (argc < 2 || std::string(argv[1]) == g.name)
        {
            const double start = seconds();
            g.run();
            std::printf("[%s: %.1f s of CPU time]\n", g.name, seconds() - start);
        }
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures || !checks ? 1 : 0;
}
