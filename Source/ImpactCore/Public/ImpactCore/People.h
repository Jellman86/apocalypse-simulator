// How many people live where, all over the world, from Content/Data/People.bin.
// Art/people.py makes that file. Docs/PEOPLE.md has the source, the accuracy and the limits.
#pragma once

#include "ImpactCore/Simulation.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace impact
{
// Takes about 60 MB. Once read it never changes, so any number of threads can ask it things at once.
class IMPACTCORE_API People
{
  public:
    // Nothing if the data is not a complete and undamaged file. Takes up to a second of processor time, shared between
    // threads, so do not wait for it while drawing.
    static std::optional<People> read(const void *data, std::size_t bytes);
    static std::optional<People> load(const std::string &path);

    double total() const
    {
        return m_total;
    }

    // People living closer than this along the ground. Any longitude will do: they wrap around. People are taken to be
    // spread evenly over their cell of 30 arc seconds, about 900 m, so the count grows smoothly with the radius.
    double within(double latitudeDeg, double longitudeDeg, double radiusM) const;
    // The same for many radii in any order, in one go.
    std::vector<double> within(double latitudeDeg, double longitudeDeg, const std::vector<double> &radiiM) const;

    // The same by the way they lie, in sectors as wide as each other. The middle of the first is due north and the rest
    // follow clockwise. All radii of the first sector, then all of the second and so on.
    std::vector<double> within(double latitudeDeg, double longitudeDeg, const std::vector<double> &radiiM, int sectors) const;

    // Every cell with people closer than the radius: its middle, how far that is, and how many live there. A cell on
    // the edge counts only the part inside, so its middle can lie just outside.
    using Visitor = std::function<void(double latitudeDeg, double longitudeDeg, double distanceM, double people)>;
    void visit(double latitudeDeg, double longitudeDeg, double radiusM, const Visitor &visitor) const;

    // A tile (64x64 cells), block (8x8) or single cell, for callers that prune whole subtrees against many circles.
    struct Region
    {
        int level = 0;           // 2 = tile, 1 = block, 0 = cell
        int row = 0, column = 0; // middle in half cells
        double sinLat = 0, cosLat = 0, sinLon = 0, cosLon = 0;
        double latitudeDeg = 0, longitudeDeg = 0;
        double people = 0;
        double reachM = 0;
    };
    int tileRows() const { return m_rows.empty() ? 0 : static_cast<int>(m_rows.size()) - 1; }
    double tileRowLatitudeRad(int tileRow) const;
    double tileRowReachM(int tileRow) const { return m_reach[2][static_cast<std::size_t>(tileRow)]; }
    void walkRows(int firstRow, int lastRow, const std::function<bool(const Region &)> &enter) const;
    double cellShare(double latitudeDeg, double longitudeDeg, int row, int column, double distanceM, double radiusM) const;

  private:
    struct Tile // 64 x 64 cells
    {
        std::uint64_t blocks = 0; // which of its blocks have people, row by row from the north-west
        std::uint32_t first = 0;  // the first of them in m_blocks
        std::uint32_t people = 0;
        int column = 0;
    };
    struct Block // 8 x 8 cells
    {
        std::uint64_t cells = 0; // the same for its cells
        std::uint32_t first = 0; // in m_cells
        std::uint32_t people = 0;
    };
    struct Target;
    struct Node;

    People() = default;
    void survey();
    template <class Enter> void search(const Target &target, double radiusM, const Enter &enter) const;
    double inside(const Target &target, const Node &cell, double radiusM) const;
    void share(const Target &target, const Node &node, std::vector<double> &sectors) const;

    double m_west = 0, m_north = 0, m_cellDeg = 0, m_total = 0;
    int m_columns = 0;                 // of tiles
    std::vector<std::uint32_t> m_rows; // the first tile of each row of tiles, and the end of the last row
    std::vector<Tile> m_tiles;         // only those with people, row by row from the north
    std::vector<Block> m_blocks;
    std::vector<std::uint8_t> m_cells; // number of people, as a place in m_counts
    std::vector<std::uint32_t> m_counts;

    // At steps of half a cell from the north-west corner, so that the middles of cells, blocks and tiles are all there.
    struct Turn
    {
        double sine, cosine;
    };
    std::vector<Turn> m_latitudes, m_longitudes;
    // From the middle of a cell, block or tile to its furthest corner, for each row of them.
    std::vector<double> m_reach[3];
};
} // namespace impact
