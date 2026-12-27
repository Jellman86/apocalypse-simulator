#include "ImpactCore/Relief.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>

namespace impact
{
std::optional<Relief> Relief::read(const void *data, std::size_t bytes)
{
    const auto *from = static_cast<const unsigned char *>(data);
    const auto number = [&](std::size_t i) { return static_cast<std::uint16_t>(from[i] | from[i + 1] << 8); };
    if (!data || bytes < 8 || std::memcmp(from, "RLF1", 4))
        return std::nullopt;
    Relief r;
    r.m_columns = number(4);
    r.m_rows = number(6);
    const std::size_t cells = static_cast<std::size_t>(r.m_columns) * static_cast<std::size_t>(r.m_rows);
    if (r.m_columns < 4 || r.m_rows < 2 || bytes != 8 + 2 * cells)
        return std::nullopt;
    r.m_cells.resize(cells);
    for (std::size_t i = 0; i < cells; ++i)
        r.m_cells[i] = number(8 + 2 * i);
    return r;
}

std::optional<Relief> Relief::load(const std::string &path)
{
    std::ifstream file(path, std::ios::binary);
    const std::vector<char> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    return read(bytes.data(), bytes.size());
}

Place Relief::cell(int column, int row) const
{
    column = (column % m_columns + m_columns) % m_columns;
    row = std::clamp(row, 0, m_rows - 1);
    const std::uint16_t v =
        m_cells[static_cast<std::size_t>(row) * static_cast<std::size_t>(m_columns) + static_cast<std::size_t>(column)];
    return {(v & 0x7fff) - 12000.0, (v & 0x8000) != 0};
}

Place Relief::at(double latitudeDeg, double longitudeDeg) const
{
    if (!std::isfinite(latitudeDeg + longitudeDeg))
        return {};
    const double turns = longitudeDeg / 360 + 0.5;
    const double x = (turns - std::floor(turns)) * m_columns;
    const double y = (std::clamp(latitudeDeg, -90.0, 90.0) / 180 + 0.5) * m_rows;
    const bool ocean = cell(static_cast<int>(x), std::min(static_cast<int>(y), m_rows - 1)).ocean;
    // Smooth between the middles of cells of the same kind, so that a coast stays sharp.
    const int left = static_cast<int>(std::floor(x - 0.5)), below = static_cast<int>(std::floor(y - 0.5));
    const double right = x - 0.5 - left, above = y - 0.5 - below;
    double sum = 0, weight = 0;
    for (int i = 0; i < 4; ++i)
    {
        const Place p = cell(left + i % 2, below + i / 2);
        const double share = (i % 2 ? right : 1 - right) * (i / 2 ? above : 1 - above);
        if (p.ocean == ocean)
            sum += share * p.heightM, weight += share;
    }
    return {sum / weight, ocean};
}
} // namespace impact
