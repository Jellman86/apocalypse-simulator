// The real height of the ground and depth of the sea all over the world, from Content/Data/Relief.bin.
// Art/relief.py makes that file and credits its sources.
#pragma once

#include "ImpactCore/Simulation.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace impact
{
struct Place
{
    double heightM = 0.0; // above sea level, so negative on the sea floor
    // Joined to the oceans by water. False for lakes and for low land such as the shores of the Dead Sea.
    bool ocean = false;
};

class IMPACTCORE_API Relief
{
  public:
    // Nothing if the data is not a complete relief file.
    static std::optional<Relief> read(const void *data, std::size_t bytes);
    static std::optional<Relief> load(const std::string &path);

    // Any longitude will do: they wrap around.
    Place at(double latitudeDeg, double longitudeDeg) const;

    // Cells of equal steps in latitude and longitude, from the south pole and 180 degrees west. Each is sea or land,
    // whichever fills more of it, with the average height of that part.
    int columns() const
    {
        return m_columns;
    }
    int rows() const
    {
        return m_rows;
    }
    Place cell(int column, int row) const;

  private:
    Relief() = default;
    int m_columns = 0, m_rows = 0;
    std::vector<std::uint16_t> m_cells; // height in metres plus 12000, plus 32768 if ocean
};
} // namespace impact
