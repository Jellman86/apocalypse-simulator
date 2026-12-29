// The numbers behind the coloured maps: the same as everywhere else in the model, for one explosion and for many.
#include "ImpactCore/Blast.h"
#include "ImpactCore/Layers.h"
#include "ImpactCore/Reentry.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>

using namespace impact;

static int failures = 0;
static int checks = 0;

static void truth(const std::string &what, bool ok)
{
    ++checks;
    if (!ok)
        ++failures, std::printf("FAIL %s\n", what.c_str());
}

static void near(const std::string &what, double got, double want, double relative)
{
    ++checks;
    if (!(std::abs(got - want) <= std::abs(want) * relative))
        ++failures, std::printf("FAIL %s: got %.6g, want %.6g (+/- %.1f%%)\n", what.c_str(), got, want, relative * 100);
}

static void rocks()
{
    // Whatever the density, it has the name of the closest material.
    for (const Material &m : materials())
        truth(std::string("the density of ") + m.id, &madeOf(m.densityKgM3) == &m);
    truth("light rock is stone", madeOf(2600).id == std::string("stone") && madeOf(3700).id == std::string("stone"));
    truth("snow is ice", madeOf(500).id == std::string("ice"));
    truth("a loose pile", madeOf(1900).id == std::string("rubble"));
    truth("pure metal", madeOf(10000).id == std::string("iron"));
}

static void scales()
{
    for (int l = 0; l < 2 * kLayers; ++l)
    {
        const LayerScale &usual = scale(static_cast<Layer>(l / 2)), &s = scale(static_cast<Layer>(l / 2), l % 2 == 1);
        const std::string name = std::string(l % 2 ? "scale for giants of " : "scale of ") + s.id;
        truth(name + ": as many colours", s.stops.size() == usual.stops.size() && s.id == std::string(usual.id));
        const double n = static_cast<double>(s.stops.size());
        for (std::size_t i = 0; i < s.stops.size(); ++i)
        {
            truth(name + ": rises", i == 0 || s.stops[i] > s.stops[i - 1]);
            truth(name + ": stops are evenly spaced", std::abs(s.place(s.stops[i]) - static_cast<double>(i) / n) < 1e-9);
        }
        for (double place = s.whole ? 0 : -0.4; place < 1; place += 0.05)
            truth(name + ": there and back", std::abs(s.place(s.value(place)) - place) < 1e-9);
        truth(name + ": nothing", (s.even || s.place(0) == -1) && s.place(std::nan("")) == -1 && s.value(-1) == 0);
        truth(name + ": ends", s.place(1e30) == 1);
    }
}

static void asteroid()
{
    Simulation rock({18000, 2700, 20000, 45, 2500, 0, 0});
    truth("no sky until it has been worked out", !read(Layer::Warming, rock, 1e6, 0) && !read(Layer::SkyHeat, rock, 1e6, 0));
    rock.use(std::make_shared<const Reentry>(rock));
    const Effects e = rock.effectsAt(3e6, 1.0);
    near("pressure", read(Layer::Pressure, rock, 3e6, 1.0)->value, e.overpressurePa, 1e-12);
    near("wind", read(Layer::Wind, rock, 3e6, 1.0)->value, e.windMps, 1e-12);
    near("warming", read(Layer::Warming, rock, 3e6, 1.0)->value, e.airWarmingK, 1e-12);
    near("shaking", read(Layer::Shaking, rock, 3e6, 1.0)->value, e.shakingIntensity, 1e-12);
    near("death", read(Layer::Death, rock, 3e6, 1.0)->value, riskAt(rock, 3e6, 1.0).all(), 1e-12);
    truth("no fallout", !read(Layer::Fallout, rock, 3e6, 1.0) && !happens(Layer::Fallout, rock));
    truth("words", *read(Layer::Wind, rock, 3e6, 1.0)->meaning && *read(Layer::SkyHeat, rock, 3e6, 1.0)->meaning);
    // The worst of the day is the most of all its moments.
    const Air &air = *rock.sky()->air();
    double most = 0;
    for (double t = 0; t < air.until(); t += 60)
        most = std::max(most, readNow(Layer::Warming, air, 3e6, 1.0, t)->value);
    near("warmest moment", most, e.airWarmingK, 0.02);
    truth("not warmer before the impact", readNow(Layer::Warming, air, 3e6, 1.0, -5)->value < 0.01);
    const Simulation small({60, 3000, 20000, 35, 2500, 0, 0});
    truth("a burst in the air leaves no debris", !happens(Layer::Debris, small) && !happens(Layer::Flash, small) && happens(Layer::Pressure, small));
}

// Cell by cell against Strike::at().
static void compare(const std::string &name, const Strike &strike, double lat, double lon, double half, double most)
{
    constexpr int size = 200;
    for (const Layer layer : {Layer::Pressure, Layer::Wind, Layer::Flash, Layer::Radiation, Layer::Fallout, Layer::Death, Layer::Arrival})
    {
        const auto begin = std::chrono::steady_clock::now();
        const std::vector<float> map = strikeMap(strike, layer, lat, lon, half, size);
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
        const LayerScale &s = scale(layer);
        int shown = 0, off = 0;
        double worst = 0;
        for (int j = 3; j < size; j += 7)
            for (int i = 3; i < size; i += 7)
            {
                // The chance of dying goes in jumps, so a cell has the average over it, along the scale of colours.
                const int points = layer == Layer::Death ? 4 : 1;
                double want = 0;
                bool known = false;
                for (int k = 0; k < points * points; ++k)
                {
                    const double x = half * (2 * (i + (k % points + 0.5) / points) / size - 1), y = half * (2 * (j + (k / points + 0.5) / points) / size - 1);
                    const Position at = positionAt(lat, lon, std::hypot(x, y), std::atan2(x, y) * 180 / 3.14159265358979323846);
                    const std::optional<Reading> there = read(layer, strike.at(at.latitudeDeg, at.longitudeDeg));
                    want += std::max(s.place(there.value_or(Reading{}).value), -1.0 / static_cast<double>(s.stops.size())) / (points * points), known = known || there;
                }
                const double a = std::max(0.0, s.place(map[static_cast<std::size_t>(j * size + i)])), b = std::max(0.0, known ? want : -1);
                shown += b > 0;
                worst = std::max(worst, std::abs(a - b));
                off += std::abs(a - b) > 0.02; // a sixth of the way from one stop to the next
            }
        const std::string what = name + ", " + s.id;
        truth(what + ": as at one place (" + std::to_string(off) + " of " + std::to_string(shown) + " off, by up to " + std::to_string(worst) + ")", off <= most * shown);
        truth(what + ": something to see", shown > 0 || !happens(layer, strike) || (layer == Layer::Radiation && half > 1e5));
        if (took > 1)
            std::printf("%s took %.2f s\n", what.c_str(), took);
    }
}

static void attacks()
{
    Burst one;
    one.latitudeDeg = 51.5, one.longitudeDeg = -0.1;
    one.weapon.yieldKt = 800;
    compare("one on the ground", Strike({one}), 51.5, -0.1, 40e3, 0.02);
    compare("one on the ground, close", Strike({one}), 51.5, -0.1, 6e3, 0.02); // where radiation fills the map
    compare("one on the ground, from afar", Strike({one}), 51.0, 3.0, 400e3, 0.02);
    Burst high = one;
    high.weapon.burstHeightM = 2000;
    high.weapon.windToDeg = 200;
    compare("one in the air", Strike({high}), 51.5, -0.1, 30e3, 0.02);
    std::vector<Burst> many = spread(one, 60, 30e3);
    for (std::size_t i = 0; i < many.size(); ++i)
        many[i].seconds = 60.0 * static_cast<double>(i % 7), many[i].weapon.yieldKt = i % 3 ? 100 : 500;
    compare("sixty", Strike(many), 51.5, -0.1, 200e3, 0.03);
    // The chance of dying goes in jumps, and a cell on the edge of a zone gets the part of it that lies inside. Without that it was a staircase.
    {
        constexpr int size = 300;
        const std::vector<float> map = strikeMap(Strike({high}), Layer::Death, 51.5, -0.1, 30e3, size);
        const auto cell = [&](int i, int j) { return static_cast<double>(map[static_cast<std::size_t>(j * size + i)]); };
        int edges = 0, between = 0;
        const LayerScale &s = scale(Layer::Death);
        for (int j = 1; j < size - 1; ++j)
            for (int i = 1; i < size - 1; ++i)
            {
                const double low = std::min({cell(i - 1, j), cell(i + 1, j), cell(i, j - 1), cell(i, j + 1)}), top = std::max({cell(i - 1, j), cell(i + 1, j), cell(i, j - 1), cell(i, j + 1)});
                const double under = std::max(s.place(low), -0.125), over = std::max(s.place(top), -0.125), here = std::max(s.place(cell(i, j)), -0.125);
                edges += over - under > 0.06;
                between += over - under > 0.06 && here > under + 0.1 * (over - under) && here < over - 0.1 * (over - under);
            }
        const Strike alone({high});
        truth("edges of the zones: " + std::to_string(between) + " of " + std::to_string(edges) + " cells lie between their sides", edges > 500 && between > 0.25 * edges);
        // Each colour reaches as far out as the chance itself is that high, to less than a cell.
        for (const double stop : s.stops)
        {
            double reach = 0, sum = 0;
            for (double r = 5; r < 29.8e3; r += 5)
                if (read(Layer::Death, alone.at(51.5 + r / 111194.93, -0.1)).value_or(Reading{}).value >= stop)
                    reach = r;
            for (int j = 0; j < size; ++j)
                for (int i = 0; i < size; ++i)
                    sum += cell(i, j) >= 0.999 * stop;
            const double drawn = std::sqrt(sum / 3.14159265) * 60e3 / size;
            if (reach > 0)
                truth("a chance of " + std::to_string(stop) + " reaches " + std::to_string(drawn) + " m, and should " + std::to_string(reach), std::abs(drawn - reach) < 0.7 * 60e3 / size);
        }
    }
    truth("another side of the world", [&] {
        for (const float v : strikeMap(Strike({one}), Layer::Pressure, -51.5, 179.9, 100e3, 32))
            if (v != 0)
                return false;
        return true;
    }());
}

int main()
{
    rocks();
    scales();
    asteroid();
    attacks();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
