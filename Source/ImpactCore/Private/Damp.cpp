#include "ImpactCore/Cloud.h"

#include <algorithm>
#include <cmath>

namespace impact
{
double dampAt(double latitudeDeg, double longitudeDeg)
{
    constexpr int rows = 73, columns = 144;
    static const char table[] =
#include "Damp.inc"
        ;
    static_assert(sizeof table == rows * columns + 1);
    const double y = std::clamp((90 - latitudeDeg) / 2.5, 0.0, rows - 1.0), turn = longitudeDeg / 360, x = (turn - std::floor(turn)) * columns;
    const int row = std::min(static_cast<int>(y), rows - 2), column = static_cast<int>(x);
    const auto at = [&](int r, int c) {
        const char letter = table[r * columns + c % columns];
        return 0.02 * (letter >= 'a' ? letter - 'a' : letter - 'A' + 26);
    };
    const double right = x - column, down = y - row;
    return (1 - down) * ((1 - right) * at(row, column) + right * at(row, column + 1)) + down * ((1 - right) * at(row + 1, column) + right * at(row + 1, column + 1));
}
} // namespace impact
