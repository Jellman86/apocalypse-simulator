// The shape of the ground against hills whose height and slope are known everywhere.
#include "ImpactCore/Terrain.h"

#include <cmath>
#include <cstdio>
#include <functional>
#include <numbers>
#include <string>

using namespace impact;

static int failures = 0;
static int checks = 0;

static void near(const std::string &what, double got, double want, double within)
{
    ++checks;
    if (!(std::abs(got - want) <= within))
        ++failures, std::printf("FAIL %s: got %.6g, want %.6g (+/- %.2g)\n", what.c_str(), got, want, within);
}

static Terrain::Square square(double halfM, const std::function<double(double, double)> &height)
{
    Terrain::Square out;
    out.halfM = halfM;
    for (int row = 0; row < Terrain::kSize; ++row)
        for (int column = 0; column < Terrain::kSize; ++column)
            out.heights.push_back(static_cast<float>(height((2 * (column + 0.5) / Terrain::kSize - 1) * halfM, (1 - 2 * (row + 0.5) / Terrain::kSize) * halfM)));
    return out;
}

int main()
{
    // A plain that rises 1 in 10 to the east and 1 in 20 to the north, 300 m up at the place.
    const auto plain = [](double e, double n) { return 300 + 0.1 * e + 0.05 * n; };
    const Terrain ground({square(12e3, plain), square(768e3, plain), square(96e3, plain)});
    near("three squares", static_cast<double>(ground.squares()), 3, 0);
    near("the largest first", ground.halfM(0), 768e3, 0);
    near("the place itself", ground.placeM(), 300, 0.01);
    near("which is where the scene has its zero", ground.groundM(0, 0), 0, 0.01);
    near("or anywhere else", ground.groundM(0, 0, 120), 180, 0.01);
    for (const double away : {500.0, 5e3, 11e3, 11.9e3, 13e3, 50e3, 95e3, 100e3, 500e3})
    {
        near("east of it", ground.heightM(away, 0), plain(away, 0), 0.02 + 2e-6 * away);
        near("and north", ground.heightM(0, away), plain(0, away), 0.02 + 2e-6 * away);
        near("and south-west", ground.heightM(-away, -away), plain(-away, -away), 0.02 + 2e-6 * away);
    }
    near("nothing beyond the last", ground.heightM(770e3, 0), 0, 0);
    near("where the ground is as high as the sea", ground.groundM(0, 770e3), 0, 0);
    const std::vector<std::uint8_t> light = ground.shading(2);
    const std::size_t middle = (static_cast<std::size_t>(Terrain::kSize) * Terrain::kSize / 2 + Terrain::kSize / 2) * 4;
    near("its slope to the east", Terrain::unsqueezed(light[middle] / 255.0), 0.1, 0.005);
    near("and to the north", Terrain::unsqueezed(light[middle + 1] / 255.0), 0.05, 0.005);

    // A round valley 1000 m deep, with sides that rise 1 in 1 from 2 km on.
    const Terrain valley({square(12e3, [](double e, double n) { return std::min(std::max(std::hypot(e, n) - 2000, 0.0), 1000.0); })});
    const std::vector<std::uint8_t> deep = valley.shading(0);
    const std::size_t foot = (static_cast<std::size_t>(Terrain::kSize) * Terrain::kSize / 2 + Terrain::kSize / 2 + static_cast<std::size_t>(1900 / 12e3 * Terrain::kSize / 2)) * 4;
    const std::size_t rim = (static_cast<std::size_t>(Terrain::kSize) * Terrain::kSize / 2 + Terrain::kSize / 2 + static_cast<std::size_t>(5000 / 12e3 * Terrain::kSize / 2)) * 4;
    near("the whole sky on the rim", deep[rim + 2] / 255.0, 1, 0.01);
    near("less at the foot of its side", deep[foot + 2] / 255.0, 0.8, 0.1);
    for (const double slope : {-2.0, -0.5, -0.01, 0.0, 0.01, 0.3, 2.0})
        near("a slope there and back", Terrain::unsqueezed(Terrain::squeezed(slope)), slope, 1e-9);
    near("steeper than any", Terrain::unsqueezed(Terrain::squeezed(9)), 2, 1e-9);

    // A ridge 500 m high that runs north, 3 km to the east. With the Sun 10 degrees up in the east its shadow is 500 / tan(10) = 2836 m long.
    const Terrain ridge({square(12e3, [](double e, double) { return std::max(0.0, 500 - std::abs(e - 3000)); })});
    const std::vector<std::uint8_t> morning = ridge.sunlit(0, std::cos(10 * std::numbers::pi / 180), 0, std::sin(10 * std::numbers::pi / 180));
    const auto lit = [&](const std::vector<std::uint8_t> &from, double east) { return from[static_cast<std::size_t>(Terrain::kSize) * Terrain::kSize / 2 + static_cast<std::size_t>((east / 12e3 + 1) * Terrain::kSize / 2)] / 255.0; };
    near("in its shadow", lit(morning, 3000 - 2600), 0, 0.05);
    near("beyond its shadow", lit(morning, 3000 - 3300), 1, 0.05);
    near("on the bright side", lit(morning, 5000), 1, 0);
    near("at noon", lit(ridge.sunlit(0, 0, 0, 1), 1500), 1, 0);

    // The same ridge far away, where only every eighth point looks for it: 60 km to the east and 3000 m high, seen from two smaller squares. With the
    // Sun 2 degrees up the line to its middle rises by d tan(2) + d^2 / (2 * 6371 km), as the Earth is round. That is 3000 m at 73.6 km, from where half
    // of the Sun is seen.
    const auto range = [](double e, double) { return std::max(0.0, 3000 - 0.3 * std::abs(e - 60e3)); };
    const Terrain wide({square(12e3, range), square(96e3, range), square(768e3, range)});
    const auto low = [&](double degrees) { return wide.sunlit(1, std::cos(degrees * std::numbers::pi / 180), 0, std::sin(degrees * std::numbers::pi / 180)); };
    const auto seen = [](const std::vector<std::uint8_t> &from, double east) { return from[static_cast<std::size_t>(Terrain::kSize) * Terrain::kSize / 2 + static_cast<std::size_t>((east / 96e3 + 1) * Terrain::kSize / 2)] / 255.0; };
    near("in the shadow of a far range", seen(low(2), 60e3 - 60e3), 0, 0.02);
    near("almost up to its end", seen(low(2), 60e3 - 66e3), 0, 0.02);
    near("at its end", seen(low(2), 60e3 - 73.6e3), 0.56, 0.06); // the crest is blurred, 40 m lower, which is 0.06 of the width of the Sun
    near("and out of it", seen(low(2), 60e3 - 82e3), 1, 0.02);
    near("a plain below the sea, with the Sun on the horizon", Terrain({square(12e3, [](double, double) { return -50; })}).sunlit(0, 1, 0, 0.01)[static_cast<std::size_t>(Terrain::kSize) * Terrain::kSize / 2 + 400] / 255.0, 1, 0);
    const std::atomic<bool> stop{true};
    near("nobody waits for it any more", static_cast<double>(wide.sunlit(0, 1, 0, 0.1, &stop).size()), Terrain::kSize * static_cast<double>(Terrain::kSize), 0);

    // What is not a number, or not a square, does no harm.
    near("a hole in the map", Terrain({square(12e3, [](double e, double) { return e > 0 ? NAN : 100; })}).heightM(-5000, 0), 100, 1e-3);
    near("no map at all", Terrain({}).groundM(100, 100), 0, 0);
    near("half a square", static_cast<double>(Terrain({{12e3, std::vector<float>(5)}}).squares()), 0, 0);
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
