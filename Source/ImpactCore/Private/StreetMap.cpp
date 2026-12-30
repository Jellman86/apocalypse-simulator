#include "ImpactCore/StreetMap.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace impact
{
namespace
{
constexpr double kMapPi = 3.14159265358979323846, kMapRad = kMapPi / 180, kMapEarthM = 6371000;

// ---- The file: https://github.com/mapbox/vector-tile-spec/tree/master/2.1 ---------------------------------

// Reads the packed numbers of a protocol buffer. It comes from the internet, so nothing in it is believed.
class Reader
{
  public:
    Reader(const std::uint8_t *from, std::size_t size) : m_at(from), m_end(from + size) {}
    bool more() const { return m_ok && m_at < m_end; }
    bool ok() const { return m_ok; }
    std::uint64_t number()
    {
        std::uint64_t out = 0;
        for (int shift = 0; shift < 64; shift += 7)
        {
            if (m_at >= m_end)
                break;
            const std::uint8_t byte = *m_at++;
            out |= static_cast<std::uint64_t>(byte & 127) << shift;
            if (byte < 128)
                return out;
        }
        m_ok = false;
        return 0;
    }
    // The next field: its number, and what it holds. Fields of fixed size are copied into `value` as bits.
    int field(Reader &inside, std::uint64_t &value)
    {
        const std::uint64_t key = number();
        value = 0;
        inside = Reader(m_end, 0);
        std::size_t size = 0;
        switch (key & 7)
        {
        case 0:
            value = number();
            break;
        case 1:
        case 5:
            size = (key & 7) == 1 ? 8 : 4;
            if (left() < size)
                m_ok = false;
            else
                std::memcpy(&value, m_at, size), m_at += size;
            break;
        case 2:
        {
            const std::uint64_t length = number();
            if (!m_ok || length > left())
                m_ok = false;
            else
                inside = Reader(m_at, static_cast<std::size_t>(length)), m_at += length;
            break;
        }
        default:
            m_ok = false;
        }
        return m_ok ? static_cast<int>(std::min<std::uint64_t>(key >> 3, 1000)) : -1;
    }
    std::string_view text() const { return {reinterpret_cast<const char *>(m_at), left()}; }

  private:
    std::size_t left() const { return static_cast<std::size_t>(m_end - m_at); }
    const std::uint8_t *m_at, *m_end;
    bool m_ok = true;
};

struct Value
{
    std::string_view text;
    double number = 0;
};

Value valueOf(Reader from)
{
    Value out;
    while (from.more())
    {
        Reader inside(nullptr, 0);
        std::uint64_t bits = 0;
        switch (from.field(inside, bits))
        {
        case 1:
            out.text = inside.text();
            break;
        case 2:
        {
            float small = 0;
            const auto half = static_cast<std::uint32_t>(bits);
            std::memcpy(&small, &half, sizeof small);
            out.number = static_cast<double>(small);
            break;
        }
        case 3:
            std::memcpy(&out.number, &bits, sizeof out.number);
            break;
        case 4:
            out.number = static_cast<double>(static_cast<std::int64_t>(bits));
            break;
        case 5:
        case 7:
            out.number = static_cast<double>(bits);
            break;
        case 6:
            out.number = static_cast<double>(static_cast<std::int64_t>(bits >> 1) ^ -static_cast<std::int64_t>(bits & 1));
            break;
        default:
            break;
        }
    }
    if (!std::isfinite(out.number))
        out.number = 0;
    return out;
}

struct Cell
{
    std::int64_t x = 0, y = 0;
};
using Cells = std::vector<Cell>;

constexpr double kLeastExtent = 64; // units across a square. Everybody writes 4096, and 256 and 512 were in use once
constexpr double kFurthest = 3;     // squares from the middle of the one that something is on

// Lines, or the rings of areas without the repeated last point.
std::vector<Cells> shapeOf(Reader from)
{
    std::vector<Cells> out;
    Cell pen;
    constexpr std::size_t kMost = 200000;
    std::size_t points = 0;
    while (from.more() && points < kMost)
    {
        const std::uint64_t command = from.number(), kind = command & 7;
        if (kind == 7)
            continue;
        if (kind != 1 && kind != 2)
            break;
        for (std::uint64_t i = 0; i < command >> 3 && from.more() && points < kMost; ++i, ++points)
        {
            const std::uint64_t dx = from.number(), dy = from.number();
            const auto step = [](std::uint64_t packed) {
                const std::int64_t plain = static_cast<std::int64_t>(packed >> 1) ^ -static_cast<std::int64_t>(packed & 1);
                return std::clamp<std::int64_t>(plain, -(1 << 24), 1 << 24);
            };
            pen.x += step(dx), pen.y += step(dy);
            if (kind == 1)
                out.emplace_back();
            if (out.empty())
                return out;
            out.back().push_back(pen);
        }
    }
    return out;
}

// Twice the area. Positive for outlines and negative for the holes in them, as y points down.
double doubled(const Cells &ring)
{
    double sum = 0;
    for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++)
        sum += static_cast<double>(ring[j].x - ring[0].x) * static_cast<double>(ring[i].y - ring[0].y) -
               static_cast<double>(ring[i].x - ring[0].x) * static_cast<double>(ring[j].y - ring[0].y);
    return sum;
}

std::optional<AreaKind> areaOf(std::string_view layer, std::string_view what)
{
    if (layer == "water")
        return what == "ocean" ? AreaKind::Sea : AreaKind::Water;
    if (layer != "landcover")
        return std::nullopt;
    constexpr std::pair<std::string_view, AreaKind> kinds[] = {{"wood", AreaKind::Wood}, {"grass", AreaKind::Grass}, {"wetland", AreaKind::Grass},
        {"farmland", AreaKind::Farmland}, {"sand", AreaKind::Sand}, {"rock", AreaKind::Rock}, {"ice", AreaKind::Ice}};
    for (const auto &[name, kind] : kinds)
        if (what == name)
            return kind;
    return std::nullopt;
}

std::optional<RoadKind> roadOf(std::string_view what)
{
    constexpr std::pair<std::string_view, RoadKind> kinds[] = {{"motorway", RoadKind::Motorway}, {"trunk", RoadKind::Main}, {"primary", RoadKind::Main},
        {"secondary", RoadKind::Street}, {"tertiary", RoadKind::Street}, {"minor", RoadKind::Street}, {"service", RoadKind::Lane}, {"track", RoadKind::Lane},
        {"path", RoadKind::Path}, {"rail", RoadKind::Rail}, {"transit", RoadKind::Rail}};
    for (const auto &[name, kind] : kinds)
        if (what == name)
            return kind;
    return std::nullopt;
}

struct Feature
{
    std::vector<std::pair<std::uint64_t, std::uint64_t>> tags;
    std::uint64_t type = 0;
    std::vector<Cells> shape;
};

struct Layer
{
    std::string_view name;
    std::vector<std::string_view> keys;
    std::vector<Value> values;
    std::vector<Reader> features;
    double extent = 4096;
};
} // namespace

double MapRoad::widthM() const
{
    constexpr std::array<double, 6> wide = {20, 13, 8.5, 4.5, 2, 3.2}; // our own, as the map does not say
    return wide[static_cast<std::size_t>(kind)];
}

double ringAreaM2(const MapRing &ring)
{
    double sum = 0;
    for (std::size_t i = 0, j = ring.empty() ? 0 : ring.size() - 1; i < ring.size(); j = i++)
        sum += (ring[j].eastM - ring[0].eastM) * (ring[i].northM - ring[0].northM) - (ring[i].eastM - ring[0].eastM) * (ring[j].northM - ring[0].northM);
    return sum / 2;
}

std::vector<MapSquare> StreetMap::around(double latitudeDeg, double longitudeDeg, double radiusM)
{
    std::vector<MapSquare> out;
    if (!std::isfinite(latitudeDeg + longitudeDeg) || !(radiusM > 0) || std::abs(latitudeDeg) > 84)
        return out; // the map ends there
    constexpr int kAcross = 1 << kZoom;
    const auto column = [](double east) { return static_cast<int>(std::floor((east + 180) / 360 * kAcross)); };
    const auto row = [](double north) {
        return std::clamp(static_cast<int>(std::floor((1 - std::asinh(std::tan(north * kMapRad)) / kMapPi) / 2 * kAcross)), 0, kAcross - 1);
    };
    const double up = radiusM / kMapEarthM / kMapRad, side = up / std::cos(latitudeDeg * kMapRad);
    if (side > 1)
        return out;
    for (int y = row(latitudeDeg + up); y <= row(latitudeDeg - up); ++y)
        for (int x = column(longitudeDeg - side); x <= column(longitudeDeg + side); ++x)
            out.push_back({((x % kAcross) + kAcross) % kAcross, y});
    return out;
}

bool StreetMap::add(const std::uint8_t *bytes, std::size_t size, MapSquare square, double latitudeDeg, double longitudeDeg)
{
    StreetMap found;
    Reader file(bytes, size);
    while (file.more())
    {
        Reader inside(nullptr, 0);
        std::uint64_t bits = 0;
        if (file.field(inside, bits) != 3)
            continue;
        Layer layer;
        while (inside.more())
        {
            Reader part(nullptr, 0);
            switch (inside.field(part, bits))
            {
            case 1:
                layer.name = part.text();
                break;
            case 2:
                layer.features.push_back(part);
                break;
            case 3:
                layer.keys.push_back(part.text());
                break;
            case 4:
                layer.values.push_back(valueOf(part));
                break;
            case 5:
                layer.extent = std::clamp(static_cast<double>(bits), 1.0, 1e6);
                break;
            default:
                break;
            }
        }
        if (!inside.ok())
            return false;
        if (layer.extent < kLeastExtent)
            return false; // no map that anybody makes
        const bool buildingsHere = layer.name == "building", roadsHere = layer.name == "transportation";
        if (!buildingsHere && !roadsHere && layer.name != "water" && layer.name != "landcover")
            continue;

        // From the units of the square to metres. Over a few kilometres the Earth is flat enough for this.
        const double across = std::ldexp(1.0, -kZoom);
        const auto place = [&](const Cell &cell) {
            const double x = (square.column + static_cast<double>(cell.x) / layer.extent) * across, y = (square.row + static_cast<double>(cell.y) / layer.extent) * across;
            const double north = std::atan(std::sinh(kMapPi * (1 - 2 * y))) / kMapRad, east = std::remainder(x * 360 - 180 - longitudeDeg, 360.0);
            return MapPoint{east * kMapRad * std::cos(latitudeDeg * kMapRad) * kMapEarthM, (north - latitudeDeg) * kMapRad * kMapEarthM};
        };
        const auto ringOf = [&](const Cells &cells) {
            MapRing ring;
            for (const Cell &cell : cells)
                ring.push_back(place(cell));
            return ring;
        };
        for (Reader from : layer.features)
        {
            Feature feature;
            while (from.more())
            {
                Reader part(nullptr, 0);
                switch (from.field(part, bits))
                {
                case 2:
                    while (part.more())
                    {
                        const std::uint64_t key = part.number(), value = part.number();
                        if (part.ok())
                            feature.tags.emplace_back(key, value);
                    }
                    break;
                case 3:
                    feature.type = bits;
                    break;
                case 4:
                    feature.shape = shapeOf(part);
                    break;
                default:
                    break;
                }
            }
            if (!from.ok())
                return false;
            // Things go on a little beyond the edge of a square. One that goes on for hundreds of kilometres is an error or worse.
            const auto strays = [&](const Cell &cell) { return std::abs(static_cast<double>(cell.x) / layer.extent - 0.5) > kFurthest || std::abs(static_cast<double>(cell.y) / layer.extent - 0.5) > kFurthest; };
            if (std::any_of(feature.shape.begin(), feature.shape.end(), [&](const Cells &cells) { return std::any_of(cells.begin(), cells.end(), strays); }))
                continue;
            const auto tag = [&](std::string_view name) {
                for (const auto &[key, value] : feature.tags)
                    if (key < layer.keys.size() && value < layer.values.size() && layer.keys[key] == name)
                        return layer.values[value];
                return Value();
            };
            if (roadsHere)
            {
                const std::optional<RoadKind> kind = roadOf(tag("class").text);
                if (feature.type != 2 || !kind || tag("brunnel").text == "tunnel")
                    continue;
                for (const Cells &line : feature.shape)
                    if (line.size() > 1)
                        found.roads.push_back({ringOf(line), *kind});
                continue;
            }
            if (feature.type != 3)
                continue;
            const std::optional<AreaKind> kind = areaOf(layer.name, tag("class").text);
            if (!buildingsHere && (!kind || tag("brunnel").text == "tunnel"))
                continue;
            const double top = tag("render_height").number, foot = tag("render_min_height").number;
            std::vector<MapRing> *rings = nullptr;
            for (const Cells &cells : feature.shape)
            {
                const double twice = cells.size() < 3 ? 0 : doubled(cells);
                if (twice > 0)
                {
                    rings = nullptr;
                    if (buildingsHere)
                    {
                        // Squares overlap a little. A building belongs to the one that its middle is on.
                        double x = 0, y = 0;
                        for (const Cell &cell : cells)
                            x += static_cast<double>(cell.x), y += static_cast<double>(cell.y);
                        x /= static_cast<double>(cells.size()), y /= static_cast<double>(cells.size());
                        if (x < 0 || y < 0 || x >= layer.extent || y >= layer.extent)
                            continue;
                        MapBuilding building;
                        building.heightM = std::clamp(top > 0 ? top : 5.0, 2.5, 900.0);
                        building.fromM = std::clamp(foot, 0.0, building.heightM - 0.5);
                        building.middle = {0, 0};
                        found.buildings.push_back(std::move(building));
                        rings = &found.buildings.back().rings;
                    }
                    else
                        found.areas.push_back({{}, *kind}), rings = &found.areas.back().rings;
                }
                if (rings && twice != 0)
                {
                    rings->push_back(ringOf(cells));
                    std::reverse(rings->back().begin(), rings->back().end()); // north is up, but y points down
                }
            }
        }
    }
    if (!file.ok())
        return false;
    for (MapBuilding &building : found.buildings)
    {
        for (const MapRing &ring : building.rings)
            building.areaM2 += ringAreaM2(ring);
        for (const MapPoint &p : building.rings[0])
            building.middle.eastM += p.eastM / static_cast<double>(building.rings[0].size()), building.middle.northM += p.northM / static_cast<double>(building.rings[0].size());
    }
    const auto append = [](auto &to, auto &from) { to.insert(to.end(), std::make_move_iterator(from.begin()), std::make_move_iterator(from.end())); };
    append(buildings, found.buildings), append(roads, found.roads), append(areas, found.areas);
    return true;
}

// ---- Triangles ----------------------------------------------------------------------------------------------------

namespace
{
double turn(const MapPoint &a, const MapPoint &b, const MapPoint &c)
{
    return (b.eastM - a.eastM) * (c.northM - a.northM) - (c.eastM - a.eastM) * (b.northM - a.northM);
}

bool within(const MapPoint &a, const MapPoint &b, const MapPoint &c, const MapPoint &p) { return turn(a, b, p) >= 0 && turn(b, c, p) >= 0 && turn(c, a, p) >= 0; }

bool same(const MapPoint &a, const MapPoint &b) { return a.eastM == b.eastM && a.northM == b.northM; }
} // namespace

// By cutting off ears. A hole is first joined to the outline by a cut that is walked both ways: Eberly (2002), Triangulation by Ear
// Clipping, https://www.geometrictools.com/Documentation/TriangulationByEarClipping.pdf
std::vector<int> triangles(const std::vector<MapRing> &rings)
{
    std::vector<int> out;
    std::vector<MapPoint> points;
    std::vector<std::vector<int>> loops;
    for (const MapRing &ring : rings)
    {
        std::vector<int> loop;
        for (const MapPoint &p : ring)
        {
            points.push_back(p);
            if (loop.empty() || !same(points[static_cast<std::size_t>(loop.back())], p))
                loop.push_back(static_cast<int>(points.size()) - 1);
        }
        while (loop.size() > 1 && same(points[static_cast<std::size_t>(loop.front())], points[static_cast<std::size_t>(loop.back())]))
            loop.pop_back();
        // The outline has to run anticlockwise, and holes the other way.
        if ((ringAreaM2(ring) > 0) != loops.empty())
            std::reverse(loop.begin(), loop.end());
        if (loops.empty() && loop.size() < 3)
            return out;
        if (loop.size() >= 3)
            loops.push_back(std::move(loop));
    }
    if (loops.empty() || points.size() > 6000)
        return out;
    const auto at = [&points](int i) -> const MapPoint & { return points[static_cast<std::size_t>(i)]; };
    std::vector<int> &loop = loops.front();
    const auto east = [&](const std::vector<int> &hole) { return std::max_element(hole.begin(), hole.end(), [&](int a, int b) { return at(a).eastM < at(b).eastM; }); };
    std::sort(loops.begin() + 1, loops.end(), [&](const auto &a, const auto &b) { return at(*east(a)).eastM > at(*east(b)).eastM; });
    for (std::size_t h = 1; h < loops.size(); ++h)
    {
        std::vector<int> &hole = loops[h];
        const auto from = std::max_element(hole.begin(), hole.end(), [&](int a, int b) { return at(a).eastM < at(b).eastM; });
        const MapPoint eye = at(*from);
        // Straight on to the east, to the nearest side of the outline.
        double nearest = std::numeric_limits<double>::infinity();
        std::size_t bridge = loop.size();
        for (std::size_t i = 0; i < loop.size(); ++i)
        {
            const MapPoint &a = at(loop[i]), &b = at(loop[(i + 1) % loop.size()]);
            if (a.northM > eye.northM || b.northM < eye.northM || a.northM == b.northM)
                continue; // the inside is to the left of a side, so only sides that go north count
            const double hit = a.eastM + (eye.northM - a.northM) / (b.northM - a.northM) * (b.eastM - a.eastM);
            if (hit >= eye.eastM && hit < nearest)
                nearest = hit, bridge = a.eastM > b.eastM ? i : (i + 1) % loop.size();
        }
        if (bridge == loop.size())
            continue; // it lies outside
        // Whatever corner sticks into the triangle between them is in the way, so the cut goes to the one nearest to straight on.
        const MapPoint wall{nearest, eye.northM}, corner = at(loop[bridge]);
        double best = std::numeric_limits<double>::infinity();
        for (std::size_t i = 0; i < loop.size(); ++i)
        {
            const MapPoint &p = at(loop[i]);
            if (i == bridge || p.eastM <= eye.eastM || same(p, corner))
                continue;
            if (corner.northM > eye.northM ? !within(eye, wall, corner, p) : !within(eye, corner, wall, p))
                continue;
            const double slope = std::abs(p.northM - eye.northM) / (p.eastM - eye.eastM);
            if (turn(at(loop[(i + loop.size() - 1) % loop.size()]), p, at(loop[(i + 1) % loop.size()])) <= 0 && slope < best)
                best = slope, bridge = i;
        }
        std::vector<int> cut(from, hole.end());
        cut.insert(cut.end(), hole.begin(), from + 1);
        cut.push_back(loop[bridge]);
        loop.insert(loop.begin() + static_cast<std::ptrdiff_t>(bridge) + 1, cut.begin(), cut.end());
    }

    const std::size_t corners = loop.size();
    std::vector<std::size_t> next(corners), back(corners);
    for (std::size_t i = 0; i < corners; ++i)
        next[i] = (i + 1) % corners, back[i] = (i + corners - 1) % corners;
    std::size_t left = corners, now = 0, tries = 0;
    const auto point = [&](std::size_t i) -> const MapPoint & { return at(loop[i]); };
    while (left > 2)
    {
        const std::size_t a = back[now], b = next[now];
        const double bend = turn(point(a), point(now), point(b));
        bool ear = bend > 0;
        for (std::size_t i = next[b]; ear && i != a; i = next[i])
            if (turn(point(back[i]), point(i), point(next[i])) <= 0 && !same(point(i), point(a)) && !same(point(i), point(now)) && !same(point(i), point(b)) &&
                within(point(a), point(now), point(b), point(i)))
                ear = false;
        // Outlines that cross themselves have no ears left at some point. Then any corner will do.
        if (ear || bend == 0 || tries > left)
        {
            if (bend > 0)
                out.insert(out.end(), {loop[a], loop[now], loop[b]});
            next[a] = b, back[b] = a, --left, tries = 0;
            now = next[b]; // not the next one, which would make a fan of slivers
            if (left > 2 && next[now] == now)
                break;
        }
        else
            now = b, ++tries;
    }
    return out;
}
} // namespace impact
