// The reader of map squares, and the cutting of shapes into triangles.
#include "ImpactCore/StreetMap.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <numeric>
#include <random>
#include <string>
#include <utility>
#include <vector>

using namespace impact;

namespace
{
int checks = 0, failures = 0;
void between(const char *what, double value, double low, double high)
{
    ++checks;
    if (!(value >= low && value <= high))
        ++failures, std::printf("FAIL %s: %.6g, expected %.6g to %.6g\n", what, value, low, high);
}
void near(const char *what, double value, double expected, double share) { between(what, value, expected - std::abs(expected) * share, expected + std::abs(expected) * share); }
void yes(const char *what, bool good) { between(what, good, 1, 1); }

// ---- A small writer of map squares ------------------------------------------------------------------------

using Bytes = std::string;
Bytes number(std::uint64_t value)
{
    Bytes out;
    for (; value > 127; value >>= 7)
        out += static_cast<char>((value & 127) | 128);
    return out + static_cast<char>(value);
}
Bytes field(int id, std::uint64_t value) { return number(static_cast<std::uint64_t>(id) << 3) + number(value); }
Bytes field(int id, const Bytes &inside) { return number(static_cast<std::uint64_t>(id) << 3 | 2) + number(inside.size()) + inside; }

using Points = std::vector<std::pair<int, int>>;
Bytes shape(const std::vector<Points> &parts, bool closed)
{
    Bytes out;
    int x = 0, y = 0;
    const auto to = [&](const std::pair<int, int> &p) {
        for (const int step : {p.first - x, p.second - y})
            out += number(static_cast<std::uint64_t>(step < 0 ? -2 * step - 1 : 2 * step));
        x = p.first, y = p.second;
    };
    for (const Points &part : parts)
    {
        out += number(1 | 1 << 3), to(part[0]);
        out += number(2 | (part.size() - 1) << 3);
        for (std::size_t i = 1; i < part.size(); ++i)
            to(part[i]);
        if (closed)
            out += number(7 | 1 << 3);
    }
    return out;
}
Bytes feature(int type, const std::vector<Points> &parts, const Bytes &tags) { return field(2, field(2, tags) + field(3, static_cast<std::uint64_t>(type)) + field(4, shape(parts, type == 3))); }
Bytes text(const char *value) { return field(4, field(1, Bytes(value))); }
Bytes key(const char *name) { return field(3, Bytes(name)); }
Bytes layer(const char *name, const Bytes &inside) { return field(3, field(15, std::uint64_t{2}) + field(1, Bytes(name)) + inside + field(5, std::uint64_t{4096})); }

const std::uint8_t *data(const Bytes &bytes) { return reinterpret_cast<const std::uint8_t *>(bytes.data()); }

double cut(const std::vector<MapRing> &rings, double *least = nullptr)
{
    std::vector<MapPoint> all;
    for (const MapRing &ring : rings)
        all.insert(all.end(), ring.begin(), ring.end());
    const std::vector<int> found = triangles(rings);
    double sum = 0, smallest = 0;
    for (std::size_t i = 0; i + 2 < found.size(); i += 3)
    {
        const double area = ringAreaM2({all[static_cast<std::size_t>(found[i])], all[static_cast<std::size_t>(found[i + 1])], all[static_cast<std::size_t>(found[i + 2])]});
        sum += area, smallest = std::min(smallest, area);
    }
    if (least)
        *least = smallest;
    return sum;
}

void shapes()
{
    const MapRing square = {{0, 0}, {10, 0}, {10, 10}, {0, 10}};
    near("a square", cut({square}), 100, 1e-12);
    between("in two triangles", static_cast<double>(triangles({square}).size()), 6, 6);
    near("the wrong way round", cut({{{0, 10}, {10, 10}, {10, 0}, {0, 0}}}), 100, 1e-12);
    near("an L", cut({{{0, 0}, {10, 0}, {10, 4}, {4, 4}, {4, 10}, {0, 10}}}), 64, 1e-12);
    near("a repeated point", cut({{{0, 0}, {10, 0}, {10, 0}, {10, 10}, {0, 10}, {0, 0}}}), 100, 1e-12);
    const MapRing yard = {{2, 2}, {2, 4}, {4, 4}, {4, 2}}, other = {{6, 5}, {6, 8}, {8, 8}, {8, 5}};
    near("a yard", cut({square, yard}), 96, 1e-12);
    near("two yards", cut({square, yard, other}), 90, 1e-12);
    near("two yards side by side", cut({square, yard, {{6, 2}, {6, 4}, {8, 4}, {8, 2}}}), 92, 1e-12);
    between("nothing", static_cast<double>(triangles({}).size()), 0, 0);
    between("a line", static_cast<double>(triangles({{{0, 0}, {1, 1}}}).size()), 0, 0);

    // Stars with star-shaped holes, of all sizes.
    std::mt19937 dice(7);
    std::uniform_real_distribution<double> any(0, 1);
    for (int round = 0; round < 200; ++round)
    {
        const auto star = [&](double low, double high, double east) {
            MapRing ring;
            const int corners = 3 + static_cast<int>(any(dice) * 40);
            for (int i = 0; i < corners; ++i)
            {
                const double way = 2 * 3.14159265358979 * (i + 0.8 * any(dice)) / corners, far = low + (high - low) * any(dice);
                ring.push_back({east + far * std::cos(way), far * std::sin(way)});
            }
            return ring;
        };
        const MapRing out = star(20, 60, 0), in = star(2, 5, 0), beside = star(1, 4, 12);
        double least = 0;
        const double whole = ringAreaM2(out), holes = std::abs(ringAreaM2(in)) + std::abs(ringAreaM2(beside));
        if (whole < 100)
            continue; // a corner missing on one side
        bool inside = true;
        for (std::size_t i = 0; i < out.size(); ++i)
        {
            // The sides of a star can still cut across the middle when it has few corners.
            const MapPoint &a = out[i], &b = out[(i + 1) % out.size()];
            const double length = std::hypot(b.eastM - a.eastM, b.northM - a.northM);
            for (const double east : {0.0, 12.0})
                inside &= ((b.eastM - a.eastM) * (0 - a.northM) - (east - a.eastM) * (b.northM - a.northM)) / length > 5.5;
        }
        near("a star", cut({out}, &least), whole, 1e-9);
        between("no triangle upside down", least, 0, 0);
        if (inside)
            near("a star with holes", cut({out, in, beside}), whole - holes, 1e-9);
    }
    // A figure of eight has no right answer, but it must end.
    yes("crossing itself", triangles({{{0, 0}, {10, 10}, {10, 0}, {0, 10}}}).size() < 10);
}

void squares()
{
    // Greenwich is on the edge between two columns.
    yes("one square", StreetMap::around(51.5, 0.011, 100).size() == 1);
    yes("two squares", StreetMap::around(51.5, 0.0001, 100).size() == 2);
    between("column", StreetMap::around(51.5, 0.011, 1).front().column, 8192, 8192);
    between("row", StreetMap::around(51.5, 0.011, 1).front().row, 5448, 5448); // https://wiki.openstreetmap.org/wiki/Slippy_map_tilenames
    const std::vector<MapSquare> line = StreetMap::around(-17, 179.9999, 100); // Fiji, over the date line
    yes("around the world", line.size() == 2 && line[0].column == 16383 && line[1].column == 0);
    yes("no map at the pole", StreetMap::around(89, 0, 100).empty());
    yes("no place", StreetMap::around(NAN, 0, 100).empty());
}

Bytes village()
{
    const Bytes heights = key("render_height") + key("render_min_height") + field(4, field(5, std::uint64_t{9})) + field(4, field(3, std::uint64_t{0}).substr(0, 0) + field(6, std::uint64_t{8}));
    // Two houses of 9 m in one feature, the first with a yard, and one that belongs to the square to the west.
    const Bytes houses = feature(3, {{{100, 100}, {140, 100}, {140, 130}, {100, 130}}, {{110, 110}, {110, 120}, {120, 120}, {120, 110}}, {{200, 100}, {220, 100}, {220, 120}, {200, 120}}},
                             number(0) + number(0) + number(1) + number(1)) +
        feature(3, {{{-60, 10}, {-20, 10}, {-20, 40}, {-60, 40}}}, number(0) + number(0));
    const Bytes roads = feature(2, {{{0, 0}, {4096, 4096}}}, number(0) + number(0)) + feature(2, {{{0, 50}, {100, 50}}}, number(0) + number(0) + number(1) + number(1)) + key("class") + key("brunnel") + text("minor") + text("tunnel");
    const Bytes woods = feature(3, {{{0, 0}, {50, 0}, {50, 50}}}, number(0) + number(0)) + key("class") + text("wood");
    const Bytes lake = feature(3, {{{0, 0}, {50, 0}, {50, 50}}}, number(0) + number(0)) + key("class") + text("lake");
    return layer("building", houses + heights) + layer("transportation", roads) + layer("landcover", woods) + layer("water", lake) + layer("poi", feature(1, {{{5, 5}, {6, 6}}}, ""));
}

void reading()
{
    const Bytes file = village();
    const MapSquare square = {8192, 5448};
    StreetMap map;
    yes("it can be read", map.add(data(file), file.size(), square, 51.5, 0.011));
    between("houses", static_cast<double>(map.buildings.size()), 2, 2);
    between("roads that are not in tunnels", static_cast<double>(map.roads.size()), 1, 1);
    between("a wood and a lake", static_cast<double>(map.areas.size()), 2, 2);
    if (map.buildings.size() != 2 || map.areas.size() != 2)
        return;
    // One unit is 40,030 km x cos(51.5) / 16384 / 4096 = 0.3713 m.
    const double unit = 2 * 3.14159265358979 * 6371000 * std::cos(51.5 * 3.14159265358979 / 180) / 16384 / 4096;
    const MapBuilding &first = map.buildings[0];
    near("height", first.heightM, 9, 1e-9);
    near("above the ground", first.fromM, 4, 1e-9);
    yes("with a yard", first.rings.size() == 2 && ringAreaM2(first.rings[0]) > 0 && ringAreaM2(first.rings[1]) < 0);
    near("its size", first.areaM2, (40 * 30 - 100) * unit * unit, 0.002);
    near("cut up", cut(first.rings), first.areaM2, 1e-9);
    near("how far apart", map.buildings[1].middle.eastM - first.middle.eastM, 90 * unit, 0.002);
    yes("north is up", map.buildings[1].middle.northM > first.middle.northM);
    yes("kinds", map.areas[0].kind == AreaKind::Wood && map.areas[1].kind == AreaKind::Water && map.roads[0].kind == RoadKind::Street && map.roads[0].widthM() > 5);
    // The corner of the square: 0 east, and the north of row 5448.
    const double north = std::atan(std::sinh(3.14159265358979 * (1 - 2 * 5448.0 / 16384))) * 180 / 3.14159265358979;
    near("the corner lies north", map.roads[0].line[0].northM, (north - 51.5) * 3.14159265358979 / 180 * 6371000, 1e-6);
    near("and west", map.roads[0].line[0].eastM, -0.011 * 3.14159265358979 / 180 * 6371000 * std::cos(51.5 * 3.14159265358979 / 180), 1e-6);

    // Anything can come out of the internet. Cut short, it is refused or read as far as it goes, but it never crashes.
    for (std::size_t size = 0; size < file.size(); ++size)
    {
        StreetMap part;
        const std::vector<std::uint8_t> copy(data(file), data(file) + size); // so that a sanitizer sees reads beyond the end
        if (!part.add(copy.data(), copy.size(), square, 51.5, 0.011))
            yes("nothing is added", part.buildings.empty() && part.roads.empty() && part.areas.empty());
    }
    std::mt19937 dice(11);
    for (int round = 0; round < 20000; ++round)
    {
        std::vector<std::uint8_t> copy(data(file), data(file) + file.size());
        for (int i = 0; i < 1 + round % 5; ++i)
            copy[dice() % copy.size()] = static_cast<std::uint8_t>(dice());
        StreetMap part;
        part.add(copy.data(), copy.size(), square, 51.5, 0.011);
        for (const MapBuilding &b : part.buildings)
            if (!(std::isfinite(b.areaM2) && b.heightM > b.fromM && triangles(b.rings).size() < 100000))
                yes("sensible", false);
    }
    yes("it ends", true);
}
} // namespace

// With the name of a file and its column and row: what is in a real square.
// What nobody's map has, but anybody on the way here could send.
void hostile()
{
    const auto read = [](int extent, const Bytes &inside) {
        const Bytes file = field(3, field(1, Bytes("transportation")) + key("class") + text("minor") + inside + field(5, static_cast<std::uint64_t>(extent)));
        StreetMap map;
        const bool good = map.add(data(file), file.size(), {8414, 5852}, 45.707, 4.85);
        return std::pair{good, map.roads.size()};
    };
    const Bytes tags = number(0) + number(0);
    yes("a road that leaves its square a little", read(4096, feature(2, {{{0, 0}, {5000, 300}}}, tags)) == std::pair{true, std::size_t{1}});
    yes("but not one around half the world, and the others stay", read(4096, feature(2, {{{0, 0}, {10000000, 0}}}, tags) + feature(2, {{{0, 0}, {900, 300}}}, tags)) == std::pair{true, std::size_t{1}});
    yes("nor a square one unit wide", !read(1, feature(2, {{{0, 0}, {1000, 0}}}, tags)).first);
}

int main(int count, char **words)
{
    if (count == 4)
    {
        std::ifstream in(words[1], std::ios::binary);
        const std::vector<char> bytes((std::istreambuf_iterator<char>(in)), {});
        StreetMap map;
        const bool good = map.add(reinterpret_cast<const std::uint8_t *>(bytes.data()), bytes.size(), {std::atoi(words[2]), std::atoi(words[3])}, 45.707, 4.85);
        double area = 0, pieces = 0, worst = 0;
        std::size_t corners = 0, most = 0;
        for (const MapBuilding &b : map.buildings)
        {
            const double found = cut(b.rings);
            area += b.areaM2, pieces += found, worst = std::max(worst, std::abs(found / b.areaM2 - 1));
            for (const MapRing &ring : b.rings)
                corners += ring.size(), most = std::max(most, ring.size());
        }
        double wide = 0, cutUp = 0;
        for (const MapArea &a : map.areas)
        {
            for (const MapRing &ring : a.rings)
                wide += ringAreaM2(ring);
            cutUp += cut(a.rings);
        }
        std::printf("%s: %zu buildings, %zu corners, at most %zu, %.0f m2, in triangles %.0f (one is %.3f off); %zu roads; %zu areas, %.0f m2, in triangles %.0f\n", good ? "read" : "not readable", map.buildings.size(), corners, most, area,
            pieces, worst, map.roads.size(), map.areas.size(), wide, cutUp);
        return !good;
    }
    shapes();
    squares();
    reading();
    hostile();
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures > 0;
}
