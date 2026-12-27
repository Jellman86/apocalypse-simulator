// [G21] Glazachev, Podobnaya, Popova, Artemieva, Shuvalov & Svetsov (2021), Scaling relations for shock wave effects of
//       cosmic objects, Izvestiya Phys. Solid Earth 57, 698-709. They did 81 simulations of this kind.
// [B13] Brown et al. (2013), A 500-kiloton airburst over Chelyabinsk and an enhanced hazard from small impactors,
//       Nature 503, 238-241.
// [L45] Landau (1945), On shock waves at large distances from the place of their origin, J. Phys. USSR 9, 496-500.
#include "ImpactCore/Blast.h"

#include "ImpactCore/Shock.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numeric>

namespace impact
{
namespace
{
constexpr double kBlastPi = 3.14159265358979323846;
constexpr double kSeaLevelPa = 101325, kSeaLevelSound = 340.3;
constexpr double kLight = 0.17; // share of the energy that leaves as light, measured at Chelyabinsk [B13]
constexpr double kFurthestM = 2.1e7, kInnerM = 2000;

double windBehind(double pressurePa) // Collins et al. (2005) Eq. 59
{
    return 5 * pressurePa / (7 * kSeaLevelPa) * kSeaLevelSound / std::sqrt(1 + 6 * pressurePa / (7 * kSeaLevelPa));
}
} // namespace

// ---------------------------------------------------------------- the map

double BlastMap::ring(double distanceM)
{
    static const double step = std::log(1 + kFurthestM / kInnerM) / (kRings - 1);
    return std::log(1 + std::clamp(distanceM, 0.0, kFurthestM) / kInnerM) / step;
}

double BlastMap::distance(double ring)
{
    static const double step = std::log(1 + kFurthestM / kInnerM) / (kRings - 1);
    return kInnerM * (std::exp(ring * step) - 1);
}

BlastMap::BlastMap(const std::vector<Reading> &cells, int columns, int rows, double cellM, double firstM, double middleM, double reachM)
    : m_cellM(cellM), m_reachM(reachM)
{
    const auto cell = [&](int i, int j) -> const Reading & { return cells[static_cast<size_t>(j) * static_cast<size_t>(columns) + static_cast<size_t>(i)]; };
    // The middle is that of the ground which gets at least nine tenths of the strongest.
    const auto inside = [&](int i, int j) { return std::hypot(firstM + (i + 0.5) * cellM - middleM, (j + 0.5) * cellM) <= reachM; };
    float most = 0;
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < columns; ++i)
            if (inside(i, j))
                most = std::max(most, cell(i, j).overpressurePa);
    double sum = 0, count = 0;
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < columns; ++i)
            if (most > 0 && inside(i, j) && cell(i, j).overpressurePa >= 0.9F * most)
                sum += firstM + (i + 0.5) * cellM, ++count;
    const double middle = count > 0 ? sum / count : middleM;
    m_shortM = -middle;
    m_reachM = reachM - std::abs(middle - middleM);

    const auto read = [&](double x, double y) {
        const double column = (x - firstM) / cellM - 0.5, row = std::abs(y) / cellM - 0.5;
        const int i0 = static_cast<int>(std::floor(column)), j0 = static_cast<int>(std::floor(row));
        double weight = 0, pressure = 0, wind = 0, time = 0;
        for (int j = j0; j <= j0 + 1; ++j)
            for (int i = i0; i <= i0 + 1; ++i)
            {
                const Reading &r = cell(std::clamp(i, 0, columns - 1), std::clamp(j < 0 ? -1 - j : j, 0, rows - 1)); // mirrored
                const double w = (1 - std::abs(column - i)) * (1 - std::abs(row - j)) * (r.overpressurePa > 0);
                weight += w, pressure += w * r.overpressurePa, wind += w * r.windMps, time += w * r.arrivalSeconds;
            }
        return weight > 1e-6 ? Reading{static_cast<float>(pressure / weight), static_cast<float>(wind / weight), static_cast<float>(time / weight)} : Reading{};
    };

    m_table.resize(static_cast<size_t>(kBearings * kRings));
    struct Patch
    {
        float pressure;
        double area;
    };
    std::vector<Patch> patches;
    patches.reserve(m_table.size());
    m_first.assign(static_cast<size_t>(kRings), 0.F);
    for (int b = 0; b < kBearings; ++b)
    {
        const double bearing = kBlastPi * b / (kBearings - 1), share = (b == 0 || b == kBearings - 1 ? 0.5 : 1.0) / (kBearings - 1);
        const auto along = [&](double r) { return read(middle + r * std::cos(bearing), r * std::sin(bearing)); };
        // Further out than was simulated, a weak shock from a point falls off as 1 / (r sqrt(ln(r / r0))) [L45], where r0
        // follows from how it was falling off at the edge.
        const Reading edge = along(m_reachM), nearer = along(0.7 * m_reachM);
        const double fall = edge.overpressurePa > 0 && nearer.overpressurePa > 0 ? std::log(nearer.overpressurePa / edge.overpressurePa) / -std::log(0.7) : 0;
        const double length = 1 / (2 * std::clamp(fall - 1, 0.02, 1.0)); // ln(edge / r0)
        for (int k = 0; k < kRings; ++k)
        {
            const double r = distance(k), beyond = r / m_reachM;
            Reading &out = m_table[static_cast<size_t>(b * kRings + k)];
            if (beyond <= 1)
                out = along(r);
            else
            {
                const double left = std::sqrt(length / (length + std::log(beyond))) / beyond;
                out = {static_cast<float>(edge.overpressurePa * left), static_cast<float>(edge.windMps * left), static_cast<float>(edge.arrivalSeconds + (r - m_reachM) / kSeaLevelSound)};
            }
            const double inner = k > 0 ? distance(k - 0.5) : 0, outer = distance(std::min(k + 0.5, kRings - 1.0));
            patches.push_back({out.overpressurePa, share * kBlastPi * (outer * outer - inner * inner)});
            m_first[static_cast<size_t>(k)] += static_cast<float>(share * out.arrivalSeconds);
        }
    }
    for (size_t k = 1; k < m_first.size(); ++k)
        m_first[k] = std::max(m_first[k], m_first[k - 1]);

    // Sorted by strength, the ground up to any one strength covers a circle.
    std::sort(patches.begin(), patches.end(), [](const Patch &a, const Patch &b) { return a.pressure > b.pressure; });
    m_strongest.assign(static_cast<size_t>(kRings), patches.empty() ? 0.F : patches.back().pressure);
    double area = 0;
    size_t k = 0;
    for (const Patch &p : patches)
    {
        // Half of the patch, so that its strength stands in the middle of it.
        while (k < m_strongest.size() && kBlastPi * std::pow(distance(static_cast<double>(k)), 2) <= area + 0.5 * p.area)
            m_strongest[k++] = p.pressure;
        area += p.area;
    }
}

BlastMap::Reading BlastMap::at(double distanceM, double bearing) const
{
    const double turn = std::abs(std::remainder(bearing, 2 * kBlastPi)) / kBlastPi * (kBearings - 1), out = ring(distanceM);
    const int b = std::min(static_cast<int>(turn), kBearings - 2), k = std::min(static_cast<int>(out), kRings - 2);
    const float u = static_cast<float>(turn - b), v = static_cast<float>(out - k);
    const Reading *a = &m_table[static_cast<size_t>(b * kRings + k)], *c = a + kRings;
    const auto mix = [&](float Reading::*what) { return (1 - u) * ((1 - v) * a[0].*what + v * a[1].*what) + u * ((1 - v) * c[0].*what + v * c[1].*what); };
    return {mix(&Reading::overpressurePa), mix(&Reading::windMps), mix(&Reading::arrivalSeconds)};
}

double BlastMap::reach(double pressurePa, double bearing) const
{
    float outer = 0;
    for (int k = kRings - 1; k >= 0; --k)
    {
        const float here = at(distance(k), bearing).overpressurePa;
        if (here >= pressurePa)
            return k == kRings - 1 ? kFurthestM : distance(k + (here - pressurePa) / std::max(here - outer, 1e-9F));
        outer = here;
    }
    return 0;
}

double BlastMap::reach(double pressurePa) const
{
    const auto after = std::partition_point(m_strongest.begin(), m_strongest.end(), [&](float p) { return p >= pressurePa; });
    if (after == m_strongest.begin())
        return 0;
    if (after == m_strongest.end())
        return kFurthestM;
    const float inner = *(after - 1);
    return distance(static_cast<double>(after - m_strongest.begin()) - 1 + (inner - pressurePa) / (inner - *after));
}

double BlastMap::overpressure(double distanceM) const
{
    const double out = ring(distanceM);
    const size_t k = std::min(static_cast<size_t>(out), m_strongest.size() - 2);
    return m_strongest[k] + (out - static_cast<double>(k)) * (m_strongest[k + 1] - m_strongest[k]);
}

double BlastMap::arrival(double distanceM) const
{
    const double out = ring(distanceM);
    const size_t k = std::min(static_cast<size_t>(out), m_first.size() - 2);
    return m_first[k] + (out - static_cast<double>(k)) * (m_first[k + 1] - m_first[k]);
}

double BlastMap::windArea(double windMps) const
{
    // Finer than the table, so that the edge does not jump from ring to ring.
    constexpr int turns = 360, steps = 2000;
    double sum = 0;
    const double furthest = 5 * m_reachM;
    for (int b = 0; b < turns; ++b)
        for (int k = 0; k < steps; ++k)
        {
            const double r = furthest * (k + 0.5) / steps;
            if (at(r, kBlastPi * (b + 0.5) / turns).windMps >= windMps)
                sum += r;
        }
    return 2 * sum * (kBlastPi / turns) * (furthest / steps);
}

// ---------------------------------------------------------------- the simulation

// The way in, cut into short pieces, with what each leaves in the air. X is 0 where the path meets the ground.
struct BlastRun::Path
{
    struct Piece
    {
        double heightM, xM, lengthM, energyJ, pushX, pushZ, seconds;
    };
    std::vector<Piece> pieces;
    double energyJ = 0.0, middleM = 0.0; // height of the middle of all the energy
    double topM = 0.0;                   // only a twentieth of it is above this
    double burstSeconds = 0.0;           // when it passes the height it bursts at
    double shortM = 0.0;                 // by the formula of [G21]
};

bool BlastRun::suits(const Simulation &impact)
{
    return impact.summary().outcome == Outcome::Airburst;
}

BlastRun::BlastRun(const Scenario &scenario, const BlastSettings &settings) : m_scenario(scenario), m_settings(settings)
{
    m_thread = std::thread([this] { work(); });
}

BlastRun::~BlastRun()
{
    m_cancel = true;
    wait();
}

void BlastRun::wait()
{
    if (m_thread.joinable())
        m_thread.join();
}

BlastProgress BlastRun::progress() const
{
    const std::lock_guard<std::mutex> hold(m_lock);
    return m_progress;
}

std::shared_ptr<const BlastMap> BlastRun::map() const
{
    const std::lock_guard<std::mutex> hold(m_lock);
    return m_map;
}

void BlastRun::work()
{
    const Simulation impact(m_scenario);
    const double lean = m_scenario.angleDeg * kBlastPi / 180, sine = std::sin(lean), cosine = std::cos(lean);
    Path path;
    path.shortM = impact.summary().blastShortM;
    constexpr double thick = 100, highest = 100e3;
    const double mass = impact.summary().massKg;
    double seconds = 0;
    // Dust that has all but stopped takes minutes to come down, and brings nothing with it.
    const double stopped = 0.02 * m_scenario.speedMps;
    for (double top = highest; top > 0 && impact.speedAt(top) > stopped; top -= thick)
    {
        const double before = impact.speedAt(top), after = impact.speedAt(top - thick), speed = std::max(0.5 * (before + after), 1.0);
        // What is left when it gets to the ground ends there.
        const double lost = 0.5 * mass * (before * before - (top - thick < 1 ? 0 : after * after)), energy = (1 - kLight) * lost;
        const double height = top - 0.5 * thick, momentum = lost / speed;
        path.pieces.push_back({height, -height * cosine / sine, thick / sine, energy, momentum * cosine, -momentum * sine, seconds});
        if (height > impact.summary().burstAltitudeM)
            path.burstSeconds = seconds;
        seconds += thick / sine / speed;
        path.energyJ += energy;
        path.middleM += energy * height;
        if (path.topM <= 0 && path.energyJ > 0.05 * 0.5 * mass * m_scenario.speedMps * m_scenario.speedMps)
            path.topM = height;
    }
    path.middleM /= path.energyJ;

    // The distance over which an explosion of this energy at that height becomes weak.
    const double blast = std::cbrt(path.energyJ / StillAir::standard().pressure(path.middleM));
    const double reach = 2.5 * blast + 1.2 * path.middleM;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        m_progress.energyMt = path.energyJ / kJoulesPerMt;
    }
    // Cells per blast length, and the share of the work in the rough one. A shock is spread over a width that grows with
    // (cell)^(2/3) (way)^(1/3) here, so the further a wave has to travel for its length, the finer it has to be:
    // for the same loss, with the root of the way.
    constexpr double rough = 12, first = 0.05;
    const double fine = 28 * std::sqrt(std::clamp(path.middleM / blast, 1.0, 3.0));
    std::shared_ptr<const BlastMap> map = simulate(path, blast / (rough * m_settings.detail), reach, 0, first);
    if (map && !m_cancel)
    {
        {
            const std::lock_guard<std::mutex> hold(m_lock);
            m_map = map;
        }
        map = simulate(path, blast / (fine * m_settings.detail), reach, first, 1);
    }
    const std::lock_guard<std::mutex> hold(m_lock);
    if (map && !m_cancel)
        m_map = map, m_progress.finished = true, m_progress.share = 1;
}

std::shared_ptr<const BlastMap> BlastRun::simulate(const Path &path, double cellM, double reachM, double from, double to)
{
    const auto begin = std::chrono::steady_clock::now();
    const StillAir air = StillAir::standard();
    const double tile = Shock::kTile * cellM, highest = std::min(1.25 * path.topM + 4 * cellM, 60e3);
    const auto tiles = [tile](double metres) { return static_cast<int>(std::ceil(metres / tile)); };
    Shock sim(tiles(2 * reachM), tiles(reachM), tiles(highest), cellM, air, m_settings.threads);
    const double firstM = -path.shortM - 0.5 * sim.columns() * cellM; // X of the box's edge
    const int columns = sim.columns(), rows = sim.rows();
    struct Gauge
    {
        PressureGauge pressure;
        float wind = 0; // as simulated
    };
    std::vector<Gauge> gauges(static_cast<size_t>(columns) * static_cast<size_t>(rows));
    const auto inside = [&](int i, int j) { return std::hypot(firstM + (i + 0.5) * cellM + path.shortM, (j + 0.5) * cellM) <= reachM; };

    const double previous = progress().workSeconds;
    const double crossing = reachM / kSeaLevelSound, blast = std::cbrt(path.energyJ / air.pressure(path.middleM));
    const double furthest = std::hypot(reachM, path.middleM) / 300, start = [&] {
        for (const Path::Piece &p : path.pieces)
            if (p.heightM < sim.layers() * cellM)
                return p.seconds;
        return 0.0;
    }();
    // Where the most energy comes from a little way of the path. Its wave can follow that of an earlier piece.
    const Path::Piece loudest = *std::max_element(path.pieces.begin(), path.pieces.end(), [](const Path::Piece &p, const Path::Piece &q) { return p.energyJ < q.energyJ; });
    const auto latest = [&](int i, int j) { return loudest.seconds - start + std::hypot(firstM + (i + 0.5) * cellM - loudest.xM, (j + 0.5) * cellM, loudest.heightM) / 300; };
    sim.thicken(2000);
    size_t next = 0;
    int steps = 0;
    for (bool done = false; !done && sim.seconds() < furthest + 0.5 * crossing;)
    {
        if (m_cancel)
            return nullptr;
        for (; next < path.pieces.size() && path.pieces[next].seconds - start <= sim.seconds(); ++next)
        {
            const Path::Piece &p = path.pieces[next];
            const double x = p.xM - firstM;
            if (p.heightM >= sim.layers() * cellM || x < 0 || x >= columns * cellM || p.energyJ <= 0)
                continue;
            // Wide enough that the air there starts at about 40 times its normal pressure. From there on it does not
            // matter how the energy was spread, only how much there is.
            const double spread = std::max(2.5 * cellM, std::sqrt(p.energyJ / p.lengthM * (StillAir::kHeatRatio - 1) / (2 * kBlastPi * 40 * air.pressure(p.heightM))));
            sim.add(x, p.heightM, spread, p.energyJ, p.pushX, p.pushZ);
        }
        const bool flying = next < path.pieces.size();
        if (!flying && sim.seconds() > path.pieces.back().seconds - start + 0.4 * blast / kSeaLevelSound)
            sim.thicken(450);
        const double dt = sim.step(flying ? 0.1 : 5.0);
        done = !flying && ++steps % 16 == 0;
        for (int b = 0; b < rows; b += Shock::kTile)
            for (int a = 0; a < columns; a += Shock::kTile)
            {
                const bool still = sim.still(a, b, 0);
                for (int j = b; j < b + Shock::kTile; ++j)
                    for (int i = a; i < a + Shock::kTile; ++i)
                    {
                        Gauge &g = gauges[static_cast<size_t>(j) * static_cast<size_t>(columns) + static_cast<size_t>(i)];
                        if (!still)
                        {
                            const Shock::Cell c = sim.cell(i, j, 0);
                            g.pressure.record(sim.seconds(), dt, c.overpressurePa);
                            g.wind = std::max(g.wind, std::hypot(c.x, c.y));
                        }
                        done = done && (!inside(i, j) || (g.pressure.quiet() && sim.seconds() > latest(i, j)));
                    }
            }
        if (steps % 16 == 0)
        {
            const double share = std::min(1.0, std::pow(sim.seconds() / (furthest + 0.1 * crossing), 1.5));
            const std::lock_guard<std::mutex> hold(m_lock);
            m_progress.share = from + (to - from) * share;
            m_progress.cellM = cellM;
            m_progress.bytes = sim.bytes();
            m_progress.cells = static_cast<size_t>(columns) * static_cast<size_t>(rows) * static_cast<size_t>(sim.layers());
            m_progress.workSeconds = previous + std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
        }
    }

    std::vector<BlastMap::Reading> readings;
    readings.reserve(gauges.size());
    for (const Gauge &g : gauges)
    {
        // The wind was cut off along with the pressure.
        const PressureGauge &p = g.pressure;
        const double wind = p.simulatedPa() > 0 ? g.wind * windBehind(p.peakPa()) / windBehind(p.simulatedPa()) : 0;
        readings.push_back({p.peakPa(), static_cast<float>(wind), static_cast<float>(p.arrivalSeconds() - (path.burstSeconds - start))});
    }
    return std::make_shared<const BlastMap>(readings, columns, rows, cellM, firstM, -path.shortM, reachM);
}
} // namespace impact
