#include "ImpactCore/People.h"

#include "Parallel.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <numeric>
#include <thread>
#include <vector>

namespace impact
{
namespace
{
constexpr int kTileCells = 64, kBlockCells = 8, kTileBlocks = kTileCells / kBlockCells;
constexpr int kContexts = 8, kShareBits = 11; // as in Art/people.py
constexpr double kDegree = 3.14159265358979323846 / 180;
constexpr double kAntipodeM = 180 * kDegree * kEarthRadiusM;
// Closer than this, cells cut by a circle take its curve into account. Further out it is straight to about 10 m a cell.
constexpr double kCurvedM = 20e3;

// Little-endian numbers from a file.
struct Bytes
{
    const unsigned char *at = nullptr;
    std::size_t left = 0;

    template <class T> T take()
    {
        T value = 0;
        if (left < sizeof(T))
        {
            left = 0;
            return value;
        }
        for (std::size_t i = 0; i < sizeof(T); ++i)
            value = static_cast<T>(value | static_cast<T>(at[i]) << (8 * i));
        at += sizeof(T);
        left -= sizeof(T);
        return value;
    }
    double takeDouble()
    {
        const auto bits = take<std::uint64_t>();
        double value = 0;
        std::memcpy(&value, &bits, sizeof value);
        return value;
    }
};

// How each number between 0 and 2047 is read in one context: as which level (the lowest 8 bits), and what to do with
// the state (12 bits each). Packed, so that all the tables fit in the processor's fastest memory.
std::uint32_t packed(std::uint32_t share, std::uint32_t offset, std::uint32_t level)
{
    return share << 20 | offset << 8 | level;
}

// Area of the part of a circle around 0, 0 that lies between 0 and a in one direction and 0 and b in the other.
// Negative if just one of them is.
double corner(double a, double b, double radius)
{
    const double x = std::min(std::abs(a), radius), y = std::min(std::abs(b), radius);
    double area = x * y;
    if (x * x + y * y > radius * radius)
    {
        const auto across = [&](double from) { return std::sqrt((radius - from) * (radius + from)); };
        area = 0.5 * (x * across(x) + y * across(y) +
                      radius * radius * (std::asin(x / radius) + std::asin(y / radius) - 90 * kDegree));
    }
    return (a < 0) != (b < 0) ? -area : area;
}

// The share of a rectangle on the near side of a straight line that passes its middle at a distance t. Across the line
// its two sides measure a and b, so nothing lies further than half of a + b from the middle.
double cut(double a, double b, double t)
{
    const double lower = std::min(a, b), upper = std::max(a, b), edge = (a + b) / 2 - std::abs(t);
    if (edge <= 0)
        return t < 0 ? 0 : 1;
    const double beyond = edge < lower ? edge * edge / (2 * lower * upper) : (edge - lower / 2) / upper;
    return t < 0 ? beyond : 1 - beyond;
}
} // namespace

// A place on the globe as a direction from its centre.
struct People::Target
{
    double up, east0, east90;
    Target(double latitudeDeg, double longitudeDeg)
        : up(std::sin(latitudeDeg * kDegree)),
          east0(std::cos(latitudeDeg * kDegree) * std::cos(longitudeDeg * kDegree)),
          east90(std::cos(latitudeDeg * kDegree) * std::sin(longitudeDeg * kDegree))
    {
    }
};

// A cell, block or tile.
struct People::Node
{
    int cells;       // along its side
    int row, column; // of its middle, in half cells
    double people;
    double distanceM; // of its middle
    double reachM;    // from there to its furthest corner
};

std::optional<People> People::read(const void *data, std::size_t bytes)
{
    Bytes from{static_cast<const unsigned char *>(data), bytes};
    if (!data || bytes < 40 || bytes % 4 || std::memcmp(data, "PPL1", 4))
        return std::nullopt;
    std::uint64_t sum = 0, sums = 0;
    for (Bytes all{from.at, bytes - 8}; all.left;)
        sums += sum += all.take<std::uint32_t>();
    if (Bytes{from.at + bytes - 8, 8}.take<std::uint64_t>() != sums)
        return std::nullopt;

    People p;
    from.take<std::uint32_t>();
    const std::size_t rows = from.take<std::uint16_t>(), columns = from.take<std::uint16_t>();
    const std::size_t levels = from.take<std::uint16_t>(), contexts = from.take<std::uint16_t>();
    p.m_west = from.takeDouble();
    p.m_north = from.takeDouble();
    if (!rows || !columns || levels < 2 || levels > 256 || contexts != kContexts || !(std::abs(p.m_west) <= 360) ||
        !(std::abs(p.m_north) <= 90) || from.left < 4 * levels + 2 * levels * contexts + (rows * columns + 7) / 8)
        return std::nullopt;
    p.m_columns = static_cast<int>(columns);
    p.m_cellDeg = 360.0 / static_cast<double>(columns * kTileCells);
    for (std::size_t i = 0; i < levels; ++i)
        p.m_counts.push_back(from.take<std::uint32_t>());
    if (p.m_counts[0])
        return std::nullopt;

    std::vector<std::uint32_t> decoder; // kContexts tables of 2048
    for (std::size_t c = 0; c < contexts; ++c)
    {
        for (std::size_t level = 0; level < levels; ++level)
        {
            const auto share = from.take<std::uint16_t>();
            if (decoder.size() + share > (c + 1) << kShareBits)
                return std::nullopt;
            for (std::uint32_t i = 0; i < share; ++i)
                decoder.push_back(packed(share, i, static_cast<std::uint32_t>(level)));
        }
        if (decoder.size() != (c + 1) << kShareBits)
            return std::nullopt;
    }

    for (std::size_t i = 0; i < rows * columns; i += 8)
    {
        const auto present = from.take<std::uint8_t>();
        for (std::size_t k = i; k < std::min(i + 8, rows * columns); ++k)
        {
            if (k % columns == 0)
                p.m_rows.push_back(static_cast<std::uint32_t>(p.m_tiles.size()));
            if (present >> (k - i) & 1)
                p.m_tiles.emplace_back().column = static_cast<int>(k % columns);
        }
    }
    p.m_rows.push_back(static_cast<std::uint32_t>(p.m_tiles.size()));

    // Where each tile starts, in the file and in memory.
    struct Start
    {
        std::size_t word, words, cell, cells;
    };
    std::vector<Start> starts;
    Start next{};
    std::size_t blocks = 0;
    for (Tile &tile : p.m_tiles)
    {
        tile.blocks = from.take<std::uint64_t>();
        tile.first = static_cast<std::uint32_t>(blocks);
        next.cells = from.take<std::uint16_t>();
        next.words = from.take<std::uint16_t>();
        if (!tile.blocks || next.words < 2)
            return std::nullopt;
        starts.push_back(next);
        blocks += static_cast<std::size_t>(std::popcount(tile.blocks));
        next.cell += next.cells;
        next.word += next.words;
    }
    if (from.left < 8 + 2 * next.word || from.left > 8 + 2 * next.word + 3)
        return std::nullopt;
    p.m_blocks.resize(blocks);
    p.m_cells.resize(next.cell);

    // The opposite of squeeze() in Art/people.py.
    std::atomic<bool> good{true};
    const auto unpack = [&](int first, int last) {
        constexpr int side = kTileCells + 1; // with an empty edge in the north and west
        for (int t = first; t < last; ++t)
        {
            Tile &tile = p.m_tiles[static_cast<std::size_t>(t)];
            const Start &start = starts[static_cast<std::size_t>(t)];
            const unsigned char *words = from.at + 2 * start.word;
            const auto look = [&](std::size_t i) { // one too far is the checksum, so still in the file
                i = 2 * std::min(i, start.words);
                return static_cast<std::uint32_t>(words[i] | words[i + 1] << 8);
            };
            std::uint32_t state = look(0) << 16 | look(1);
            std::size_t word = 2, cell = start.cell;
            std::uint8_t level[side * side] = {};
            Block *block = &p.m_blocks[tile.first];
            for (std::uint64_t some = tile.blocks; some; some &= some - 1, ++block)
            {
                const int place = std::countr_zero(some);
                std::uint8_t *row =
                    level + (place / kTileBlocks * kBlockCells + 1) * side + place % kTileBlocks * kBlockCells + 1;
                std::uint8_t square[kBlockCells * kBlockCells];
                for (int y = 0; y < kBlockCells; ++y, row += side)
                {
                    // No branch in here depends on the data, because the processor could not guess it.
                    std::uint32_t west = row[-1];
                    for (int x = 0; x < kBlockCells; ++x)
                    {
                        const int around = std::bit_width(west + row[x - side]);
                        const std::size_t context = static_cast<std::size_t>(std::min(around, kContexts - 1));
                        const std::uint32_t found = decoder[context << kShareBits | (state & ((1u << kShareBits) - 1))];
                        state = (found >> 20) * (state >> kShareBits) + (found >> 8 & 0xfff);
                        const std::uint32_t longer = state << 16 | look(word);
                        const bool brief = state < 1u << 16;
                        state = brief ? longer : state;
                        word += brief;
                        west = found & 0xff;
                        row[x] = static_cast<std::uint8_t>(west);
                    }
                    std::copy_n(row, kBlockCells, square + y * kBlockCells);
                }
                for (int i = 0; i < kBlockCells * kBlockCells; ++i)
                    block->cells |= std::uint64_t{square[i] != 0} << i;
                if (cell + static_cast<std::size_t>(std::popcount(block->cells)) > start.cell + start.cells)
                    return good.store(false);
                block->first = static_cast<std::uint32_t>(cell);
                for (std::uint64_t each = block->cells; each; each &= each - 1)
                {
                    const std::uint8_t here = square[std::countr_zero(each)];
                    p.m_cells[cell++] = here;
                    block->people += p.m_counts[here];
                }
                tile.people += block->people;
            }
            if (state != 1u << 16 || word != start.words || cell != start.cell + start.cells)
                return good.store(false);
        }
    };
    parallel(static_cast<int>(std::clamp(std::thread::hardware_concurrency(), 1u, 8u)),
             static_cast<int>(p.m_tiles.size()), unpack);
    if (!good)
        return std::nullopt;
    p.survey();
    return p;
}

std::optional<People> People::load(const std::string &path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
        return std::nullopt;
    std::vector<char> bytes(static_cast<std::size_t>(std::max<std::streamoff>(file.tellg(), 0)));
    file.seekg(0);
    file.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return file ? read(bytes.data(), bytes.size()) : std::nullopt;
}

// Everything that can be worked out before knowing the target.
void People::survey()
{
    for (const Tile &tile : m_tiles)
        m_total += tile.people;
    const auto turns = [&](double from, double step, std::size_t cells) {
        std::vector<Turn> out;
        for (std::size_t i = 0; i <= 2 * cells; ++i)
        {
            const double angle = (from + step * static_cast<double>(i) / 2) * kDegree;
            out.push_back({std::sin(angle), std::cos(angle)});
        }
        return out;
    };
    const std::size_t rows = (m_rows.size() - 1) * kTileCells;
    m_latitudes = turns(m_north, -m_cellDeg, rows);
    m_longitudes = turns(m_west, m_cellDeg, static_cast<std::size_t>(m_columns) * kTileCells);
    std::size_t cells = 1;
    for (auto &reach : m_reach)
    {
        for (std::size_t row = 0; row < rows; row += cells)
        {
            // No further than a slanting line drawn at the latitude where a degree of longitude is widest. A metre more
            // covers rounding, and tiles across the equator.
            const double wide = std::max(m_latitudes[2 * row].cosine, m_latitudes[2 * (row + cells)].cosine);
            const double half = static_cast<double>(cells) / 2 * m_cellDeg * kDegree * kEarthRadiusM;
            reach.push_back(half * std::hypot(1.0, wide) + (cells > 1 ? 1.0 : 0.0));
        }
        cells *= kBlockCells;
    }
}

// Goes through the tiles that may have people within the radius. Looks into a tile or block only if "enter" says so.
template <class Enter> void People::search(const Target &target, double radiusM, const Enter &enter) const
{
    const auto look = [&](int cells, const std::vector<double> &reach, int row, int column, std::uint32_t people) {
        const Turn &down = m_latitudes[static_cast<std::size_t>(row)];
        const Turn &along = m_longitudes[static_cast<std::size_t>(column)];
        const double cosine =
            target.up * down.sine + down.cosine * (target.east0 * along.cosine + target.east90 * along.sine);
        // The angle from the length of the straight line. For short ones the first terms of the series are exact to
        // a few millimetres and quicker.
        const double square = std::max(2 - 2 * cosine, 0.0), line = std::sqrt(square);
        const double angle = square < 0.06
                                 ? line * (1 + square * (1.0 / 24 + square * (3.0 / 640 + square * (5.0 / 7168))))
                                 : 2 * std::asin(std::min(line / 2, 1.0));
        return enter(Node{cells, row, column, static_cast<double>(people), angle * kEarthRadiusM,
                          reach[static_cast<std::size_t>(row / (2 * cells))]});
    };
    const double latitude = std::asin(std::clamp(target.up, -1.0, 1.0));
    for (std::size_t j = 0; j + 1 < m_rows.size(); ++j)
    {
        const int top = static_cast<int>(j) * 2 * kTileCells; // in half cells
        const double middle = (m_north - (top + kTileCells) * m_cellDeg / 2) * kDegree;
        if (std::abs(middle - latitude) * kEarthRadiusM > radiusM + m_reach[2][j])
            continue;
        for (std::uint32_t t = m_rows[j]; t < m_rows[j + 1]; ++t)
        {
            const Tile &tile = m_tiles[t];
            const int left = tile.column * 2 * kTileCells;
            if (!look(kTileCells, m_reach[2], top + kTileCells, left + kTileCells, tile.people))
                continue;
            const Block *block = &m_blocks[tile.first];
            for (std::uint64_t some = tile.blocks; some; some &= some - 1, ++block)
            {
                const int place = std::countr_zero(some);
                const int blockTop = top + place / kTileBlocks * 2 * kBlockCells;
                const int blockLeft = left + place % kTileBlocks * 2 * kBlockCells;
                if (!look(kBlockCells, m_reach[1], blockTop + kBlockCells, blockLeft + kBlockCells, block->people))
                    continue;
                const std::uint8_t *cell = &m_cells[block->first];
                for (std::uint64_t each = block->cells; each; each &= each - 1, ++cell)
                {
                    const int spot = std::countr_zero(each);
                    look(1, m_reach[0], blockTop + spot / kBlockCells * 2 + 1, blockLeft + spot % kBlockCells * 2 + 1,
                         m_counts[*cell]);
                }
            }
        }
    }
}

// The share of a cell closer than the radius, on a flat map around the middle of the cell.
double People::inside(const Target &target, const Node &cell, double radiusM) const
{
    const Turn &down = m_latitudes[static_cast<std::size_t>(cell.row)];
    const Turn &along = m_longitudes[static_cast<std::size_t>(cell.column)];
    const double high = m_cellDeg * kDegree * kEarthRadiusM, wide = high * down.cosine;
    // The way from the cell to the target.
    const double east = target.east90 * along.cosine - target.east0 * along.sine;
    const double north =
        target.up * down.cosine - down.sine * (target.east0 * along.cosine + target.east90 * along.sine);
    if (cell.distanceM < kCurvedM)
    {
        const double x = east * kEarthRadiusM, y = north * kEarthRadiusM;
        const double right = x + wide / 2, left = x - wide / 2, above = y + high / 2, below = y - high / 2;
        const double area = corner(right, above, radiusM) - corner(left, above, radiusM) -
                            corner(right, below, radiusM) + corner(left, below, radiusM);
        return std::clamp(area / (wide * high), 0.0, 1.0);
    }
    const double length = std::max(std::hypot(east, north), 1e-12); // 0 only on the far side of the Earth
    return cut(std::abs(east) / length * wide, std::abs(north) / length * high, radiusM - cell.distanceM);
}

// How much of a node lies in each sector around the target.
void People::share(const Target &target, const Node &node, std::vector<double> &sectors) const
{
    std::fill(sectors.begin(), sectors.end(), 0.0);
    const double count = static_cast<double>(sectors.size());
    const Turn &down = m_latitudes[static_cast<std::size_t>(node.row)];
    const Turn &along = m_longitudes[static_cast<std::size_t>(node.column)];
    // On from the target, along the ground there.
    const double flat = std::hypot(target.east0, target.east90);
    const double cosine = flat > 0 ? target.east0 / flat : 1, sine = flat > 0 ? target.east90 / flat : 0;
    const double forward = down.cosine * (cosine * along.cosine + sine * along.sine);
    const double east = down.cosine * (cosine * along.sine - sine * along.cosine);
    const double north = flat * down.sine - target.up * forward;
    const auto add = [&](double x, double y, double part) { // shared between the two nearest
        const double turn = std::atan2(x, y) / (360 * kDegree) * count + count, whole = std::floor(turn);
        const auto first = static_cast<std::size_t>(whole) % sectors.size();
        sectors[first] += part * (1 - (turn - whole));
        sectors[(first + 1) % sectors.size()] += part * (turn - whole);
    };
    if (node.cells > 1 || node.distanceM > 15 * node.reachM)
        return add(east, north, 1);
    // Close by, a cell covers several sectors.
    constexpr int side = 6;
    const double high = m_cellDeg * kDegree, wide = high * down.cosine;
    for (int i = 0; i < side * side; ++i)
        add(east + wide * ((i % side + 0.5) / side - 0.5), north + high * ((i / side + 0.5) / side - 0.5), 1.0 / (side * side));
}

std::vector<double> People::within(double latitudeDeg, double longitudeDeg, const std::vector<double> &radiiM) const
{
    return within(latitudeDeg, longitudeDeg, radiiM, 1);
}

std::vector<double> People::within(double latitudeDeg, double longitudeDeg, const std::vector<double> &radiiM, int sectors) const
{
    const auto ways = static_cast<std::size_t>(std::max(sectors, 1)), n = radiiM.size();
    std::vector<double> out(n * ways, 0.0);
    if (!std::isfinite(latitudeDeg + longitudeDeg) || radiiM.empty())
        return out;
    std::vector<std::size_t> order(n);
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::vector<double> radii;
    for (const double r : radiiM)
        radii.push_back(r > 0 ? std::min(r, kAntipodeM) : 0.0);
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return radii[a] < radii[b]; });
    std::sort(radii.begin(), radii.end());

    const Target target(std::clamp(latitudeDeg, -90.0, 90.0), longitudeDeg);
    // A tile or block has to look narrow from the target to be counted in one go.
    const double narrow = ways == 1 ? 0 : static_cast<double>(ways) / 1.5;
    // Those wholly inside a radius and all larger ones, counted at the smallest such radius, and the rest.
    std::vector<double> whole(n * ways, 0.0), part(n * ways, 0.0), shares(ways, 1.0);
    search(target, radii.back(), [&](const Node &node) {
        std::size_t k = 0;
        while (k < n && radii[k] <= node.distanceM - node.reachM)
            ++k;
        if (k == n)
            return false;
        const double furthest = std::min(node.distanceM + node.reachM, kAntipodeM);
        if (node.cells > 1 && (radii[k] < furthest || node.distanceM < narrow * node.reachM))
            return true;
        if (ways > 1)
            share(target, node, shares);
        const auto count = [&](std::vector<double> &sums, double people) {
            for (std::size_t way = 0; way < ways; ++way)
                sums[way * n + k] += people * shares[way];
        };
        for (; k < n && radii[k] < furthest; ++k)
            count(part, node.people * inside(target, node, radii[k]));
        if (k < n)
            count(whole, node.people);
        return false;
    });
    for (std::size_t way = 0; way < ways; ++way)
    {
        double sum = 0;
        for (std::size_t k = 0; k < n; ++k)
        {
            sum += whole[way * n + k];
            out[way * n + order[k]] = sum + part[way * n + k];
        }
    }
    return out;
}

double People::within(double latitudeDeg, double longitudeDeg, double radiusM) const
{
    return within(latitudeDeg, longitudeDeg, std::vector<double>{radiusM}).front();
}

void People::visit(double latitudeDeg, double longitudeDeg, double radiusM, const Visitor &visitor) const
{
    if (!std::isfinite(latitudeDeg + longitudeDeg) || !(radiusM > 0))
        return;
    const Target target(std::clamp(latitudeDeg, -90.0, 90.0), longitudeDeg);
    search(target, radiusM, [&](const Node &node) {
        if (radiusM <= node.distanceM - node.reachM)
            return false;
        if (node.cells > 1)
            return true;
        const bool all = radiusM >= std::min(node.distanceM + node.reachM, kAntipodeM);
        const double people = all ? node.people : node.people * inside(target, node, radiusM);
        if (people > 0)
        {
            const double longitude = m_west + node.column * m_cellDeg / 2;
            visitor(m_north - node.row * m_cellDeg / 2, longitude < -180 ? longitude + 360 : longitude, node.distanceM,
                    people);
        }
        return false;
    });
}

double People::tileRowLatitudeRad(int tileRow) const
{
    const int top = tileRow * 2 * kTileCells;
    return (m_north - (top + kTileCells) * m_cellDeg / 2) * kDegree;
}

void People::walkRows(int firstRow, int lastRow, const std::function<bool(const Region &)> &enter) const
{
    const auto make = [&](int level, int cells, int row, int column, std::uint32_t people) {
        const Turn &down = m_latitudes[static_cast<std::size_t>(row)];
        const Turn &along = m_longitudes[static_cast<std::size_t>(column)];
        double lat = 0, lon = 0;
        if (level == 0)
        {
            lat = m_north - row * m_cellDeg / 2;
            lon = m_west + column * m_cellDeg / 2;
            if (lon < -180)
                lon += 360;
        }
        return Region{level, row, column, down.sine, down.cosine, along.sine, along.cosine, lat, lon,
                      static_cast<double>(people), m_reach[level][static_cast<std::size_t>(row / (2 * cells))]};
    };
    const int end = std::min(lastRow, tileRows());
    for (int j = std::max(firstRow, 0); j < end; ++j)
    {
        const int top = j * 2 * kTileCells;
        for (std::uint32_t t = m_rows[static_cast<std::size_t>(j)]; t < m_rows[static_cast<std::size_t>(j) + 1]; ++t)
        {
            const Tile &tile = m_tiles[t];
            const int left = tile.column * 2 * kTileCells;
            if (!enter(make(2, kTileCells, top + kTileCells, left + kTileCells, tile.people)))
                continue;
            const Block *block = &m_blocks[tile.first];
            for (std::uint64_t some = tile.blocks; some; some &= some - 1, ++block)
            {
                const int place = std::countr_zero(some);
                const int blockTop = top + place / kTileBlocks * 2 * kBlockCells;
                const int blockLeft = left + place % kTileBlocks * 2 * kBlockCells;
                if (!enter(make(1, kBlockCells, blockTop + kBlockCells, blockLeft + kBlockCells, block->people)))
                    continue;
                const std::uint8_t *cell = &m_cells[block->first];
                for (std::uint64_t each = block->cells; each; each &= each - 1, ++cell)
                {
                    const int spot = std::countr_zero(each);
                    enter(make(0, 1, blockTop + spot / kBlockCells * 2 + 1, blockLeft + spot % kBlockCells * 2 + 1,
                               m_counts[*cell]));
                }
            }
        }
    }
}

double People::cellShare(double latitudeDeg, double longitudeDeg, int row, int column, double distanceM,
                         double radiusM) const
{
    const Target target(std::clamp(latitudeDeg, -90.0, 90.0), longitudeDeg);
    const Node cell{1, row, column, 1.0, distanceM, m_reach[0][static_cast<std::size_t>(row / 2)]};
    return inside(target, cell, radiusM);
}
} // namespace impact
