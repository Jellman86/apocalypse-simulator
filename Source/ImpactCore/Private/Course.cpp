#include "ImpactCore/Course.h"
#include "ImpactCore/Layers.h"

#include "Lay.h"
#include "Parallel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <map>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

namespace impact
{
namespace
{
int courseCrew() { return std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 2, 1, 6); }

struct Cause
{
    double chance, seconds;
};
// When half of those have been killed who are killed by any of these in the end.
template <std::size_t N> double halfDone(std::array<Cause, N> causes)
{
    std::sort(causes.begin(), causes.end(), [](const Cause &a, const Cause &b) { return a.seconds < b.seconds; });
    double all = 1;
    for (const Cause &c : causes)
        all *= 1 - c.chance;
    double lives = 1;
    for (const Cause &c : causes)
    {
        lives *= 1 - c.chance;
        if (all < 1 && 1 - lives >= (1 - all) / 2)
            return c.seconds;
    }
    return 0;
}

// Everything around one place, by distance on a logarithmic scale and by direction.
struct Rounds
{
    static constexpr double kFirstM = 50;
    int rows = 0, columns = 0;
    double latitudeDeg = 0, longitudeDeg = 0, headingDeg = 0;
    std::vector<Lot> lots;

    Rounds(double latitude, double longitude, double heading, int down, int around, const std::function<Lot(double distanceM, double bearing)> &of)
        : rows(down), columns(around), latitudeDeg(latitude), longitudeDeg(longitude), headingDeg(heading), lots(static_cast<std::size_t>(down) * static_cast<std::size_t>(around))
    {
        parallel(courseCrew(), rows, [&](int from, int to) {
            for (int row = from; row < to; ++row)
                for (int column = 0; column < columns; ++column)
                    lots[static_cast<std::size_t>(row) * static_cast<std::size_t>(columns) + static_cast<std::size_t>(column)] =
                        of(std::min(kFirstM * std::pow(kLayerFarM / kFirstM, static_cast<double>(row) / (rows - 1)), kLayerFarM * (1 - 1e-9)), 2 * kLayerPi * column / columns);
        }, 4);
    }
    Lot at(double latitude, double longitude) const
    {
        const Bearing way = bearingTo(latitudeDeg, longitudeDeg, latitude, longitude);
        const double down = std::clamp(std::log(std::max(way.distanceM, kFirstM) / kFirstM) / std::log(kLayerFarM / kFirstM) * (rows - 1), 0.0, rows - 1.001);
        const double turn = (way.degrees - headingDeg) / 360, along = (turn - std::floor(turn)) * columns;
        const int row = static_cast<int>(down), column = static_cast<int>(along);
        const float v = static_cast<float>(down - row), u = static_cast<float>(along - column);
        const auto of = [&](int r, int c) -> const Lot & { return lots[static_cast<std::size_t>(r) * static_cast<std::size_t>(columns) + static_cast<std::size_t>(c % columns)]; };
        const auto mix = [&](float Lot::*what) {
            const float a = std::lerp(of(row, column).*what, of(row, column + 1).*what, u), b = std::lerp(of(row + 1, column).*what, of(row + 1, column + 1).*what, u);
            return std::lerp(a, b, v);
        };
        return {mix(&Lot::killed), mix(&Lot::hurt), mix(&Lot::seconds)};
    }
};

Lot lotOf(const Simulation &impact, double distanceM, double bearing)
{
    const Risk r = riskAt(impact, distanceM, bearing);
    const Effects e = impact.effectsAt(distanceM, bearing);
    const double flash = killedByFlash(e.thermalExposureJm2.best, impact.summary().surfaceEnergyJ), glow = killedByGlow(e.skyFluxWm2, e.skyHeatJm2);
    const double when = halfDone(std::array<Cause, 6>{{{r.buried, 0},
                                                       {flash, impact.summary().fireballPeakSeconds},
                                                       {1 - (1 - r.pressure) * (1 - r.wind), e.blastArrivalSeconds},
                                                       {r.shaking, e.seismicArrivalSeconds},
                                                       {glow, e.skyFluxSeconds},
                                                       {r.debris, e.ejectaArrivalSeconds}}});
    const double all = r.all();
    return {static_cast<float>(all), 0, static_cast<float>(all > 0 ? when : e.blastArrivalSeconds)};
}

std::shared_ptr<const Rounds> roundsOf(const Simulation &impact, double latitudeDeg, double longitudeDeg, double headingDeg)
{
    return std::make_shared<const Rounds>(latitudeDeg, longitudeDeg, headingDeg, 420, 48, [&](double distanceM, double bearing) { return lotOf(impact, distanceM, bearing); });
}

// Which bursts can matter at a place: a list for every square degree.
struct Reaching
{
    std::vector<std::vector<std::uint32_t>> lists = std::vector<std::vector<std::uint32_t>>(360 * 180);
    static std::size_t cell(double latitudeDeg, double longitudeDeg)
    {
        const double east = longitudeDeg - 360 * std::floor((longitudeDeg + 180) / 360);
        return static_cast<std::size_t>(std::clamp(static_cast<int>(latitudeDeg + 90), 0, 179)) * 360 + static_cast<std::size_t>(std::clamp(static_cast<int>(east + 180), 0, 359));
    }
    void add(std::uint32_t burst, const Burst &b, double reachM)
    {
        const double tall = reachM / kEarthRadiusM / kLayerRad;
        const double furthest = std::max(std::abs(b.latitudeDeg - tall), std::abs(b.latitudeDeg + tall));
        // The widest part of a circle on a globe, in degrees of longitude, or all the way round over a pole.
        const double part = furthest >= 89.9 ? 1 : std::sin(std::min(reachM / kEarthRadiusM, kLayerPi / 2)) / std::cos(b.latitudeDeg * kLayerRad);
        const double wide = part >= 1 ? 180 : std::asin(part) / kLayerRad;
        const int south = std::clamp(static_cast<int>(std::floor(b.latitudeDeg - tall)) + 90, 0, 179), north = std::clamp(static_cast<int>(std::floor(b.latitudeDeg + tall)) + 90, 0, 179);
        const int west = static_cast<int>(std::floor(b.longitudeDeg - wide)) + 180, east = std::min(static_cast<int>(std::floor(b.longitudeDeg + wide)) + 180, west + 359);
        for (int row = south; row <= north; ++row)
            for (int column = west; column <= east; ++column)
                lists[static_cast<std::size_t>(row) * 360 + static_cast<std::size_t>(((column % 360) + 360) % 360)].push_back(burst);
    }
};

struct Weapons
{
    struct One
    {
        ByDistance blast, arrives, dose, burn;
        double reachM;
    };
    std::map<const Nuclear *, std::unique_ptr<One>> known;
    std::vector<const One *> of;

    explicit Weapons(const Strike &strike)
    {
        for (std::size_t i = 0; i < strike.bursts().size(); ++i)
        {
            const Nuclear &n = strike.weapon(i);
            std::unique_ptr<One> &one = known[&n];
            if (!one)
            {
                const double burnt = n.heatOfBurn(NuclearBurn::Second);
                one = std::make_unique<One>(One{ByDistance(kWindowBreakPa, [&](double d) { const auto e = n.effectsAt(d); return e.blast ? e.blast->overpressurePa : 0; }),
                                                ByDistance(0, [&](double d) { const auto e = n.effectsAt(d); return e.blast ? e.blast->arrivalSeconds : 0; }),
                                                ByDistance(0.1, [&](double d) { const auto e = n.effectsAt(d); return e.dose ? e.dose->totalGy.best : 0; }),
                                                ByDistance(1, [&](double d) { return n.effectsAt(d).heat.exposureJm2 / burnt; }), 0});
                one->reachM = std::max({one->blast.reachM(), one->dose.reachM(), one->burn.reachM()});
            }
            of.push_back(one.get());
        }
    }
};

// People in pieces small enough for something that changes with the distance from a place: single cells near it, and blocks of 64 of
// them where those look small from there.
template <typename Keep> void gather(const People &people, const std::function<double(double latitudeDeg, double longitudeDeg)> &distance, double reachM, double blocksBeyondM, const Keep &keep)
{
    std::mutex door;
    parallel(courseCrew(), people.tileRows(), [&](int from, int to) {
        std::vector<std::pair<Position, double>> mine;
        people.walkRows(from, to, [&](const People::Region &r) {
            const double latitude = r.level ? std::asin(std::clamp(r.sinLat, -1.0, 1.0)) / kLayerRad : r.latitudeDeg;
            const double longitude = r.level ? std::atan2(r.sinLon, r.cosLon) / kLayerRad : r.longitudeDeg;
            const double away = distance(latitude, longitude);
            if (away - r.reachM > reachM)
                return false;
            if (r.level == 2 || (r.level == 1 && away < blocksBeyondM))
                return true;
            mine.push_back({{latitude, longitude}, r.people});
            return false;
        });
        const std::lock_guard lock(door);
        keep(mine);
    }, 1);
}
} // namespace

Lots lotsOf(const Simulation &impact, double latitudeDeg, double longitudeDeg, double headingDeg)
{
    return [table = roundsOf(impact, latitudeDeg, longitudeDeg, headingDeg)](double latitude, double longitude) { return table->at(latitude, longitude); };
}

Lots lotsOf(const Simulation &impact, const Air &air, const std::vector<RiskRing> &risks, double latitudeDeg, double longitudeDeg)
{
    // Each place takes the simulated air a millisecond, and the chance is already an average over all directions.
    constexpr int kRows = 96;
    const auto when = std::make_shared<const Rounds>(latitudeDeg, longitudeDeg, 0, kRows, 1, [&](double distanceM, double) {
        const Outlook o = air.outlookAt(distanceM, kLayerPi / 2);
        const double shakes = impact.summary().hasSeismic ? impact.effectsAt(distanceM).seismicArrivalSeconds : 0;
        const double shaking = impact.summary().hasSeismic ? killedByShaking(impact.effectsAt(distanceM).effectiveMagnitude) : 0;
        const std::optional<Reading> dies = read(Layer::Death, impact, air, risks, distanceM, 0);
        Lot out{static_cast<float>(dies ? dies->value : 0), 0, 0};
        if (o.buriedSeconds > 0 || o.airK.value == 0)
            out.seconds = static_cast<float>(o.buriedSeconds);
        else
            out.seconds = static_cast<float>(halfDone(std::array<Cause, 3>{{{shaking, shakes},
                                                                              {1 - (1 - killedByPressure(o.overpressurePa.value)) * (1 - killedByWind(o.windMps.value)), o.blastSeconds},
                                                                              {killedByGlow(o.groundFluxWm2.value, o.groundHeatJm2), o.groundFluxWm2.seconds}}}));
        return out;
    });
    return [when](double latitude, double longitude) { return when->at(latitude, longitude); };
}

Lots lotsOf(const Volcano &volcano)
{
    // The ash flows run out within minutes, and nothing here says when in the eruption they start, so they are there from the start.
    const auto table = std::make_shared<const Rounds>(volcano.latitudeDeg, volcano.longitudeDeg, 0, 300, 144, [&](double distanceM, double bearing) {
        const Position p = positionAt(volcano.latitudeDeg, volcano.longitudeDeg, distanceM, bearing / kLayerRad);
        const double kg = volcano.ash.kgPerM2(p.latitudeDeg, p.longitudeDeg).best, killed = killedByRoofs(kg);
        if (killed < 1e-6)
            return Lot{};
        double few = 0, many = 1; // the share of the ash under which half of the roofs that fall in have done so
        for (int i = 0; i < 20; ++i)
            (killedByRoofs((few + many) / 2 * kg) < killed / 2 ? few : many) = (few + many) / 2;
        return Lot{static_cast<float>(killed), 0, static_cast<float>(volcano.ash.secondsAt(p.latitudeDeg, p.longitudeDeg, many))};
    });
    return [table, flowsM = volcano.flowsM(), latitudeDeg = volcano.latitudeDeg, longitudeDeg = volcano.longitudeDeg](double latitude, double longitude) {
        return bearingTo(latitudeDeg, longitudeDeg, latitude, longitude).distanceM < flowsM ? Lot{1, 0, 0} : table->at(latitude, longitude);
    };
}

Lots lotsOf(const Comet &comet)
{
    struct Piece
    {
        std::shared_ptr<const Rounds> table;
        double seconds;
    };
    std::vector<Piece> pieces;
    for (std::size_t i = 0; i < comet.pieces().size(); ++i)
    {
        const CometPiece &p = comet.pieces()[i];
        pieces.push_back({roundsOf(comet.hit(i), p.latitudeDeg, p.longitudeDeg, p.headingDeg), p.seconds});
    }
    return [all = std::move(pieces)](double latitude, double longitude) {
        double lives = 1, most = 0, when = 0;
        for (const Piece &p : all)
        {
            const Lot one = p.table->at(latitude, longitude);
            lives *= 1 - static_cast<double>(one.killed);
            if (static_cast<double>(one.killed) > most)
                most = static_cast<double>(one.killed), when = p.seconds + static_cast<double>(one.seconds);
        }
        return Lot{static_cast<float>(1 - lives), 0, static_cast<float>(when)};
    };
}

constexpr int kGroundSize = 200, kGroundSteps = 200; // not inside the function, where Microsoft's compiler does not find them from the struct
Lots lotsOf(const Quake &quake, const Countries &countries)
{
    if (quake.patches().empty())
        return [](double, double) { return Lot{}; };
    // How far the fault is and when the strong waves come, on a map around the place where it starts.
    struct Ground
    {
        double latitudeDeg, longitudeDeg, half = 0;
        std::vector<float> metres = std::vector<float>(static_cast<std::size_t>(kGroundSize * kGroundSize)), seconds = metres;
        std::mutex door;
        std::map<const Countries::Country *, std::shared_ptr<const std::vector<float>>> chances;
    };
    const auto ground = std::make_shared<Ground>();
    ground->latitudeDeg = quake.latitudeDeg(), ground->longitudeDeg = quake.longitudeDeg();
    double far = 0;
    for (const FaultPatch &p : quake.patches())
        far = std::max(far, bearingTo(quake.latitudeDeg(), quake.longitudeDeg(), p.middle.latitudeDeg, p.middle.longitudeDeg).distanceM + std::hypot(p.lengthM, p.widthM));
    ground->half = std::min(far + 1.05 * quake.reachOf(4), 0.9 * kLayerFarM); // below that hardly anything falls down
    parallel(courseCrew(), kGroundSize, [&](int from, int to) {
        for (int row = from; row < to; ++row)
            for (int column = 0; column < kGroundSize; ++column)
            {
                const double x = (2.0 * column / (kGroundSize - 1) - 1) * ground->half, y = (2.0 * row / (kGroundSize - 1) - 1) * ground->half;
                const Position p = positionAt(quake.latitudeDeg(), quake.longitudeDeg(), std::min(std::hypot(x, y), kLayerFarM), std::atan2(x, y) / kLayerRad);
                const QuakeHere here = quake.shaking(p.latitudeDeg, p.longitudeDeg);
                const std::size_t cell = static_cast<std::size_t>(row) * kGroundSize + static_cast<std::size_t>(column);
                ground->metres[cell] = static_cast<float>(here.faultM), ground->seconds[cell] = static_cast<float>(here.strongSeconds);
            }
    }, 4);
    return [ground, &quake, &countries](double latitude, double longitude) {
        const Bearing way = bearingTo(ground->latitudeDeg, ground->longitudeDeg, latitude, longitude);
        const double x = way.distanceM * std::sin(way.degrees * kLayerRad) / ground->half, y = way.distanceM * std::cos(way.degrees * kLayerRad) / ground->half;
        const Countries::Country *country = std::abs(x) < 1 && std::abs(y) < 1 ? countries.at(latitude, longitude) : nullptr;
        if (!country)
            return Lot{};
        const double across = (x + 1) / 2 * (kGroundSize - 1), up = (y + 1) / 2 * (kGroundSize - 1);
        const int i = std::min(static_cast<int>(across), kGroundSize - 2), j = std::min(static_cast<int>(up), kGroundSize - 2);
        const auto of = [&](const std::vector<float> &map) {
            const auto v = [&](int a, int b) { return static_cast<double>(map[static_cast<std::size_t>(j + b) * kGroundSize + static_cast<std::size_t>(i + a)]); };
            return std::lerp(std::lerp(v(0, 0), v(1, 0), across - i), std::lerp(v(0, 1), v(1, 1), across - i), up - j);
        };
        double metres = of(ground->metres), seconds = of(ground->seconds);
        if (metres < 6 * 2 * ground->half / (kGroundSize - 1)) // the map is too coarse here
        {
            const QuakeHere here = quake.shaking(latitude, longitude);
            metres = here.faultM, seconds = here.strongSeconds;
        }
        std::shared_ptr<const std::vector<float>> chance;
        {
            const std::lock_guard lock(ground->door);
            std::shared_ptr<const std::vector<float>> &known = ground->chances[country];
            if (!known)
            {
                std::vector<float> made;
                for (int k = 0; k <= kGroundSteps; ++k)
                    made.push_back(static_cast<float>(quake.killed(*country, 1000 * std::expm1(k * 0.04))));
                known = std::make_shared<const std::vector<float>>(std::move(made));
            }
            chance = known;
        }
        const double place = std::min(std::log1p(metres / 1000) / 0.04, kGroundSteps - 1.0);
        const auto k = static_cast<std::size_t>(place);
        return Lot{std::lerp((*chance)[k], (*chance)[k + 1], static_cast<float>(place - static_cast<double>(k))), 0, static_cast<float>(seconds)};
    };
}

std::vector<Lot> lotsAt(const Strike &strike, const std::vector<Position> &places)
{
    std::vector<Lot> out(places.size());
    if (strike.bursts().empty())
        return out;
    const Weapons weapons(strike);
    Reaching near;
    std::vector<Direction> middles;
    for (std::size_t i = 0; i < strike.bursts().size(); ++i)
    {
        const Burst &b = strike.bursts()[i];
        middles.push_back(outward(b.latitudeDeg, b.longitudeDeg));
        near.add(static_cast<std::uint32_t>(i), b, weapons.of[i]->reachM);
    }
    // What one burst does to a place at one moment.
    struct Blow
    {
        float seconds, pressure, dose, burn;
    };
    const auto riskOf = [](float pressure, float dose, float burn) {
        Risk risk;
        risk.pressure = killedByBlast(static_cast<double>(pressure));
        risk.heat = burn >= 1 ? BombRisk::kNight : 0;
        risk.radiation = killedByDose(static_cast<double>(dose));
        return risk;
    };
    parallel(courseCrew(), static_cast<int>(places.size()), [&](int from, int to) {
        std::vector<Blow> blows;
        for (int p = from; p < to; ++p)
        {
            const Position &place = places[static_cast<std::size_t>(p)];
            const std::vector<std::uint32_t> &some = near.lists[Reaching::cell(place.latitudeDeg, place.longitudeDeg)];
            if (some.empty())
                continue;
            const Direction here = outward(place.latitudeDeg, place.longitudeDeg);
            // As in Strike::toll(): the worst blast and the worst heat count, and the radiation adds up.
            float pressure = 0, blastSeconds = 0, dose = 0, burn = 0;
            blows.clear();
            for (const std::uint32_t i : some)
            {
                const Weapons::One &one = *weapons.of[i];
                const double dx = here.x - middles[i].x, dy = here.y - middles[i].y, dz = here.z - middles[i].z;
                const double chord2 = (dx * dx + dy * dy + dz * dz) * kEarthRadiusM * kEarthRadiusM, chord = 2 * kEarthRadiusM * std::sin(std::min(one.reachM / kEarthRadiusM, kLayerPi) / 2);
                if (chord2 > chord * chord)
                    continue;
                const float square = static_cast<float>(chord2), after = static_cast<float>(strike.bursts()[i].seconds);
                if (const float pa = one.blast.at(square); pa > 0)
                {
                    const float arrives = after + one.arrives.at(square);
                    blows.push_back({arrives, pa, 0, 0});
                    if (pa > pressure)
                        pressure = pa, blastSeconds = arrives;
                }
                const float gray = one.dose.at(square), burnt = one.burn.at(square);
                dose += gray, burn = std::max(burn, burnt);
                if (gray > 0.1F || burnt >= 1)
                    blows.push_back({after + 1, 0, gray, burnt}); // most of the light and of the first radiation has come by then
            }
            const Risk risk = riskOf(pressure, dose, burn);
            Lot &lot = out[static_cast<std::size_t>(p)];
            lot.killed = static_cast<float>(risk.all());
            lot.hurt = static_cast<float>(hurtByBlast(static_cast<double>(pressure)) * (1 - risk.heat) * (1 - risk.radiation));
            // The moment by which half of those have been killed who are in the end.
            lot.seconds = blastSeconds;
            if (lot.killed > 0 && !blows.empty())
            {
                std::sort(blows.begin(), blows.end(), [](const Blow &a, const Blow &b) { return a.seconds < b.seconds; });
                Blow sofar{0, 0, 0, 0};
                for (const Blow &b : blows)
                {
                    sofar = {b.seconds, std::max(sofar.pressure, b.pressure), sofar.dose + b.dose, std::max(sofar.burn, b.burn)};
                    if (2 * riskOf(sofar.pressure, sofar.dose, sofar.burn).all() >= static_cast<double>(lot.killed))
                        break;
                }
                lot.seconds = sofar.seconds;
            }
        }
    }, 256);
    return out;
}

namespace
{
Position placeOn(double latitudeDeg, double longitudeDeg, double halfWidthM, int size, double column, double row)
{
    const double x = (2 * (column + 0.5) / size - 1) * halfWidthM, y = (2 * (row + 0.5) / size - 1) * halfWidthM;
    return positionAt(latitudeDeg, longitudeDeg, std::min(std::hypot(x, y), kLayerFarM), std::atan2(x, y) / kLayerRad);
}
} // namespace

std::vector<Lot> lotMap(const Lots &lots, double latitudeDeg, double longitudeDeg, double halfWidthM, int size)
{
    std::vector<Lot> out(static_cast<std::size_t>(size) * static_cast<std::size_t>(size));
    parallel(courseCrew(), size, [&](int from, int to) {
        for (int row = from; row < to; ++row)
            for (int column = 0; column < size; ++column)
            {
                const Position p = placeOn(latitudeDeg, longitudeDeg, halfWidthM, size, column, row);
                out[static_cast<std::size_t>(row) * static_cast<std::size_t>(size) + static_cast<std::size_t>(column)] = lots(p.latitudeDeg, p.longitudeDeg);
            }
    }, 8);
    return out;
}

std::vector<Lot> lotMap(const Strike &strike, double latitudeDeg, double longitudeDeg, double halfWidthM, int size)
{
    std::vector<Position> places(static_cast<std::size_t>(size) * static_cast<std::size_t>(size));
    parallel(courseCrew(), size, [&](int from, int to) {
        for (int row = from; row < to; ++row)
            for (int column = 0; column < size; ++column)
                places[static_cast<std::size_t>(row) * static_cast<std::size_t>(size) + static_cast<std::size_t>(column)] = placeOn(latitudeDeg, longitudeDeg, halfWidthM, size, column, row);
    }, 8);
    return lotsAt(strike, places);
}

double cellAreaM2(double halfWidthM, int size, int column, int row)
{
    const double wide = 2 * halfWidthM / size, x = (column + 0.5) * wide - halfWidthM, y = (row + 0.5) * wide - halfWidthM, angle = std::hypot(x, y) / kEarthRadiusM;
    return angle >= kLayerPi ? 0 : wide * wide * (angle > 1e-9 ? std::sin(angle) / angle : 1);
}

std::vector<float> peopleMap(const People &people, double latitudeDeg, double longitudeDeg, double halfWidthM, int size)
{
    const std::size_t cells = static_cast<std::size_t>(size) * static_cast<std::size_t>(size);
    std::vector<float> out(cells, 0.F);
    const double wide = 2 * halfWidthM / size;
    std::mutex door;
    const Direction up = outward(latitudeDeg, longitudeDeg);
    parallel(courseCrew(), people.tileRows(), [&](int from, int to) {
        // Neighbouring rows of the data fall on neighbouring rows of the map, but not only there, so each keeps a list of its own.
        std::vector<std::pair<std::uint32_t, float>> mine;
        people.walkRows(from, to, [&](const People::Region &r) {
            const Direction here{r.cosLat * r.cosLon, r.cosLat * r.sinLon, r.sinLat};
            const double away = std::acos(std::clamp(dot(here, up), -1.0, 1.0)) * kEarthRadiusM;
            if (away - r.reachM > 1.415 * halfWidthM)
                return false;
            if (r.level == 2 || (r.level == 1 && r.reachM > 0.3 * wide))
                return true;
            // Its middle on the map, and how much of the map it covers there: a square, stretched sideways far from the middle. Its
            // sides are taken to run along those of the map, which only matters where it covers several cells of it, close in.
            const double latitude = std::asin(std::clamp(r.sinLat, -1.0, 1.0)) / kLayerRad, longitude = std::atan2(r.sinLon, r.cosLon) / kLayerRad;
            const Bearing way = bearingTo(latitudeDeg, longitudeDeg, latitude, longitude);
            const double x = (way.distanceM * std::sin(way.degrees * kLayerRad) / halfWidthM + 1) / 2 * size, y = (way.distanceM * std::cos(way.degrees * kLayerRad) / halfWidthM + 1) / 2 * size;
            constexpr double kCellM = 30.0 / 3600 * kLayerRad * kEarthRadiusM;
            const double tall = kCellM * (r.level ? 8 : 1) / wide, broad = tall * r.cosLat;
            const int west = static_cast<int>(std::floor(x - broad / 2)), east = static_cast<int>(std::floor(x + broad / 2)), south = static_cast<int>(std::floor(y - tall / 2)), north = static_cast<int>(std::floor(y + tall / 2));
            for (int row = std::max(south, 0); row <= std::min(north, size - 1); ++row)
                for (int column = std::max(west, 0); column <= std::min(east, size - 1); ++column)
                {
                    const double part = (std::min(x + broad / 2, column + 1.0) - std::max(x - broad / 2, static_cast<double>(column))) / broad *
                                        (std::min(y + tall / 2, row + 1.0) - std::max(y - tall / 2, static_cast<double>(row))) / tall;
                    if (part > 0)
                        mine.push_back({static_cast<std::uint32_t>(row) * static_cast<std::uint32_t>(size) + static_cast<std::uint32_t>(column), static_cast<float>(part * r.people)});
                }
            return false;
        });
        const std::lock_guard lock(door);
        for (const auto &[cell, some] : mine)
            out[cell] += some;
    }, 1);
    return out;
}

namespace
{
// Steps of time, each a thirtieth longer than the last, from the first second to more than a month.
constexpr int kTimes = 460;
constexpr double kTimeGrows = 1.0 / 30;
double timeOf(int step) { return std::exp(step * kTimeGrows); }
int stepOf(double seconds) { return seconds <= 1 ? 0 : std::min(static_cast<int>(std::ceil(std::log(seconds) / kTimeGrows)), kTimes - 1); }
} // namespace

double Course::by(const std::vector<double> &sums, double seconds) const
{
    if (sums.empty() || seconds < 0)
        return 0;
    if (seconds <= 1)
        return sums.front() * seconds;
    const int after = stepOf(seconds);
    const double from = timeOf(after - 1), to = timeOf(after), share = std::clamp((seconds - from) / (to - from), 0.0, 1.0);
    return std::lerp(sums[static_cast<std::size_t>(after) - 1], sums[static_cast<std::size_t>(after)], share);
}

double Course::endsSeconds() const
{
    for (int step = 0; step < static_cast<int>(m_killed.size()); ++step)
        if (m_killed[static_cast<std::size_t>(step)] >= 0.999 * killed() && m_hurt[static_cast<std::size_t>(step)] >= 0.999 * hurt())
            return timeOf(step);
    return 0;
}

void Course::add(const std::vector<Folk> &folk, const std::vector<Lot> &lots, const Countries *countries)
{
    m_killed.assign(kTimes, 0), m_hurt.assign(kTimes, 0);
    std::map<const Countries::Country *, Land> lands;
    for (std::size_t i = 0; i < folk.size(); ++i)
    {
        const double killed = folk[i].people * static_cast<double>(lots[i].killed), hurt = folk[i].people * static_cast<double>(lots[i].hurt);
        if (killed + hurt <= 0)
            continue;
        const auto step = static_cast<std::size_t>(stepOf(static_cast<double>(lots[i].seconds)));
        m_killed[step] += killed, m_hurt[step] += hurt;
        const Countries::Country *country = countries ? countries->at(folk[i].place.latitudeDeg, folk[i].place.longitudeDeg) : nullptr;
        Land &land = lands[country];
        land.country = country, land.people += folk[i].people, land.killed += killed, land.hurt += hurt;
        if (killed > land.there)
            land.there = killed, land.middle = folk[i].place;
    }
    for (std::size_t i = 1; i < m_killed.size(); ++i)
        m_killed[i] += m_killed[i - 1], m_hurt[i] += m_hurt[i - 1];
    for (auto &[country, land] : lands)
        m_lands.push_back(land);
    std::sort(m_lands.begin(), m_lands.end(), [](const Land &a, const Land &b) { return a.killed != b.killed ? a.killed > b.killed : a.hurt > b.hurt; });
}

Course Course::of(const Lots &lots, const People &people, const Countries *countries, double latitudeDeg, double longitudeDeg, double reachM)
{
    std::vector<Folk> folk;
    gather(people, [&](double latitude, double longitude) { return bearingTo(latitudeDeg, longitudeDeg, latitude, longitude).distanceM; }, reachM, 300e3,
           [&](const std::vector<std::pair<Position, double>> &some) {
               for (const auto &[place, number] : some)
                   folk.push_back({place, number});
           });
    std::vector<Lot> each(folk.size());
    parallel(courseCrew(), static_cast<int>(folk.size()), [&](int from, int to) {
        for (int i = from; i < to; ++i)
            each[static_cast<std::size_t>(i)] = lots(folk[static_cast<std::size_t>(i)].place.latitudeDeg, folk[static_cast<std::size_t>(i)].place.longitudeDeg);
    }, 256);
    Course out;
    out.add(folk, each, countries);
    return out;
}

Course Course::of(const Strike &strike, const People &people, const Countries *countries)
{
    Course out;
    if (strike.bursts().empty())
        return out;
    const Weapons weapons(strike);
    Reaching near;
    std::vector<Direction> middles;
    for (std::size_t i = 0; i < strike.bursts().size(); ++i)
    {
        middles.push_back(outward(strike.bursts()[i].latitudeDeg, strike.bursts()[i].longitudeDeg));
        near.add(static_cast<std::uint32_t>(i), strike.bursts()[i], weapons.of[i]->reachM + 60e3); // half of a tile more, for its middle
    }
    // How far the nearest circle of any burst is.
    const auto distance = [&](double latitude, double longitude) {
        double least = 1e12;
        const Direction here = outward(latitude, longitude);
        for (const std::uint32_t i : near.lists[Reaching::cell(latitude, longitude)])
            least = std::min(least, std::acos(std::clamp(dot(here, middles[i]), -1.0, 1.0)) * kEarthRadiusM - weapons.of[i]->reachM);
        return least;
    };
    const auto beside = [&](const Position &place) {
        const Direction here = outward(place.latitudeDeg, place.longitudeDeg);
        const std::vector<std::uint32_t> &some = near.lists[Reaching::cell(place.latitudeDeg, place.longitudeDeg)];
        return std::any_of(some.begin(), some.end(), [&](std::uint32_t i) { return std::acos(std::clamp(dot(here, middles[i]), -1.0, 1.0)) * kEarthRadiusM < (strike.bursts()[i].weapon.yieldKt < 50 ? 6000 : 3000); });
    };
    std::vector<Folk> folk;
    std::vector<Position> places;
    gather(people, distance, 0, 1e12, [&](const std::vector<std::pair<Position, double>> &some) {
        for (const auto &[place, number] : some)
        {
            // Right at a burst, and all over what a small one reaches, much changes within the 900 m of a cell. As in Strike::toll() it counts as nine.
            const int parts = beside(place) ? 3 : 1;
            for (int k = 0; k < parts * parts; ++k)
            {
                constexpr double kCellDeg = 1.0 / 120;
                const Position part{place.latitudeDeg + (k / parts - (parts - 1) / 2) * kCellDeg / 3, place.longitudeDeg + (k % parts - (parts - 1) / 2) * kCellDeg / 3};
                folk.push_back({part, number / (parts * parts)}), places.push_back(part);
            }
        }
    });
    out.add(folk, lotsAt(strike, places), countries);
    return out;
}
} // namespace impact
