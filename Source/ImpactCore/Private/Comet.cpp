#include "ImpactCore/Comet.h"
#include "ImpactCore/Danger.h"
#include "ImpactCore/Deaths.h"
#include "ImpactCore/Reentry.h"
#include "Parallel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <string_view>
#include <thread>
#include <utility>

namespace impact
{
namespace
{
constexpr double kCometPi = 3.14159265358979323846, kCometRad = kCometPi / 180;
constexpr double kEscapeMps = 11186;      // from the ground, without air
constexpr double kEarthMps = 29780;       // round the Sun
constexpr double kCometMps = 42120;       // of whatever falls in from very far away, where the Earth is
constexpr double kTurnS = 86164.1;        // of the Earth against the stars
constexpr double kLeastTan = 0.05;        // see awayFromString()
constexpr double kShallowestDeg = 5;      // below that it may fly on
constexpr int kMostPieces = 60;
constexpr double kWidestM = 9000;         // larger ones are simulated as a fluid, one at a time

// When the pieces of Shoemaker-Levy 9 hit, in hours after the first: A to W without J, M and P1, which had faded away, by the times
// accepted at NASA's archive, https://nssdc.gsfc.nasa.gov/planetary/impact.html
constexpr std::array<double, 20> kShoemakerLevyH = {0, 6.65, 11.017, 15.717, 19, 28.367, 35.35, 47.35, 62.167, 74.097, 86.333, 91.2, 95.55, 96.017, 105.367, 115.067, 117.983, 121.733, 128.183, 131.908};

double approachMps(double speedMps) { return std::sqrt(std::max(speedMps * speedMps - kEscapeMps * kEscapeMps, 1.0)); }

// The pieces follow each other along the way of the comet round the Sun. Seen from the Earth, which moves as well, they come from
// another direction, so the string lies askew to the way they come: by this angle. For every kilometre that the next one is behind, it
// passes tan(angle) kilometres further to the side. A comet that meets the Earth head-on or catches up with it has its string right
// behind it. Then only the way round the Sun of the Earth during the hours in between would matter, which is left out.
double awayFromString(double approach)
{
    const double turned = std::clamp((kCometMps * kCometMps + kEarthMps * kEarthMps - approach * approach) / (2 * kCometMps * kEarthMps), -1.0, 1.0);
    const double along = kCometMps - kEarthMps * turned, across = kEarthMps * std::sqrt(1 - turned * turned);
    return std::max(across / along, kLeastTan);
}

// The Earth bends the way of whatever comes from far away, so it hits further round than a straight line would. How far round from the
// place that has it overhead, for a line that would pass the centre at this distance: a hyperbola around the centre.
double aroundRad(double asideM, double approach)
{
    const double gm = 0.5 * kEscapeMps * kEscapeMps * kEarthRadiusM, spin = std::abs(asideM) * approach;
    if (spin <= 0)
        return 0;
    const double wide = spin * spin / gm, round = std::sqrt(1 + std::pow(spin * approach / gm, 2));
    return std::acos(-1 / round) - std::acos(std::clamp((wide / kEarthRadiusM - 1) / round, -1.0, 1.0));
}
} // namespace

std::string validate(const CometScenario &s)
{
    if (const std::string wrong = validate(s.piece); !wrong.empty()) return wrong;
    if (!(s.piece.diameterM <= kWidestM)) return "A piece of a comet can be up to 9 km wide.";
    if (!(s.pieces >= 2 && s.pieces <= kMostPieces)) return "There must be between 2 and 60 pieces.";
    if (!(std::abs(s.latitudeDeg) <= 90 && std::abs(s.longitudeDeg) <= 360 && std::abs(s.headingDeg) <= 360)) return "The place must be on Earth.";
    if (s.circling && !(s.seconds >= 60 && s.seconds <= 30 * 86400.0)) return "From the first to the last piece it must take between 1 minute and 30 days.";
    if (!s.circling && !(s.piece.speedMps >= 16600)) return "A comet that comes straight from its way around the Sun hits at 16.6 km/s or more.";
    return {};
}

const std::vector<ImaginedComet> &imaginedComets()
{
    // Pieces of loose ice and dust. How large those of Shoemaker-Levy 9 were is not known well: half a kilometre is in the middle of what
    // Docs/COMET.md quotes. They would come back to the Earth as fast as anything that goes round it on a very long orbit.
    static const std::vector<ImaginedComet> all = [] {
        CometScenario round;
        round.piece.diameterM = 500, round.piece.densityKgM3 = 500, round.piece.speedMps = 11100;
        round.latitudeDeg = 40.4168, round.longitudeDeg = -3.7038, round.headingDeg = 80;
        CometScenario straight;
        straight.piece.diameterM = 300, straight.piece.densityKgM3 = 500, straight.piece.speedMps = 51000, straight.piece.angleDeg = 25;
        straight.latitudeDeg = 47.5615, straight.longitudeDeg = -52.7126, straight.headingDeg = 250;
        straight.pieces = 13, straight.circling = false;
        return std::vector<ImaginedComet>{{"levy", "Shoemaker-Levy 9 hits the Earth", round}, {"swarm", "A comet breaks up on its way", straight}};
    }();
    return all;
}

std::vector<CometPiece> cometPieces(const CometScenario &s)
{
    const auto turned = [&](CometPiece p) {
        p.longitudeDeg = std::remainder(p.longitudeDeg - 360 * p.seconds / kTurnS, 360.0);
        return p;
    };
    std::vector<CometPiece> out;
    if (s.circling)
    {
        // Each comes back the same way, and finds another part of the Earth there. They are spaced as those of Shoemaker-Levy 9 were.
        for (int i = 0; i < s.pieces; ++i)
        {
            const double at = static_cast<double>(i) / (s.pieces - 1) * (kShoemakerLevyH.size() - 1);
            const std::size_t k = std::min(static_cast<std::size_t>(at), kShoemakerLevyH.size() - 2);
            const double hours = kShoemakerLevyH[k] + (at - static_cast<double>(k)) * (kShoemakerLevyH[k + 1] - kShoemakerLevyH[k]);
            out.push_back(turned({s.seconds * hours / kShoemakerLevyH.back(), s.latitudeDeg, s.longitudeDeg, s.headingDeg, s.piece.angleDeg}));
        }
        return out;
    }
    // On a line across the face that the Earth turns towards them, from the chosen place over the one that has them overhead to the far
    // edge. How far aside a line passes and how steeply it comes down go together because neither turns the other's spin into anything else.
    const double speed = s.piece.speedMps, approach = approachMps(speed), edge = kEarthRadiusM * speed / approach;
    const double first = edge * std::cos(s.piece.angleDeg * kCometRad), last = -edge * std::cos(std::min(kShallowestDeg, s.piece.angleDeg) * kCometRad);
    const Position overhead = positionAt(s.latitudeDeg, s.longitudeDeg, aroundRad(first, approach) * kEarthRadiusM, s.headingDeg + 180);
    const double ahead = first > 1 ? bearingTo(overhead.latitudeDeg, overhead.longitudeDeg, s.latitudeDeg, s.longitudeDeg).degrees : s.headingDeg;
    const auto deeper = [&](double aside) { return -kEarthRadiusM * std::cos(aroundRad(aside, approach)) / approach; }; // later, on the far side of the bulge
    for (int i = 0; i < s.pieces; ++i)
    {
        const double aside = first + (last - first) * i / (s.pieces - 1), away = aroundRad(aside, approach) * kEarthRadiusM;
        const Position place = i ? positionAt(overhead.latitudeDeg, overhead.longitudeDeg, away, aside >= 0 ? ahead : ahead + 180) : Position{s.latitudeDeg, s.longitudeDeg};
        CometPiece p;
        p.seconds = (first - aside) / (approach * awayFromString(approach)) + deeper(aside) - deeper(first);
        p.latitudeDeg = place.latitudeDeg, p.longitudeDeg = place.longitudeDeg;
        p.headingDeg = i == 0 ? s.headingDeg : std::fmod((away > 1 ? bearingTo(p.latitudeDeg, p.longitudeDeg, overhead.latitudeDeg, overhead.longitudeDeg).degrees + 180 : ahead) + 360, 360);
        p.angleDeg = i == 0 ? s.piece.angleDeg : std::acos(std::min(1.0, std::abs(aside) / edge)) / kCometRad;
        out.push_back(turned(p));
    }
    std::stable_sort(out.begin() + 1, out.end(), [](const CometPiece &a, const CometPiece &b) { return a.seconds < b.seconds; });
    return out;
}

double Breakup::halfWayM() const { return std::cbrt(planetM3S2 * roundSeconds * roundSeconds / (4 * kCometPi * kCometPi)); }
double Breakup::stringSeconds() const { return roundSeconds * 6 * halfWayM() * cometM / 2 / (closestM * closestM); }

Breakup Breakup::toLast(double seconds, double cometM, double closestM)
{
    Breakup b;
    b.closestM = closestM, b.cometM = cometM;
    b.roundSeconds = std::pow(seconds * closestM * closestM / (3 * cometM * std::cbrt(b.planetM3S2 / (4 * kCometPi * kCometPi))), 0.6);
    return b;
}

double wholeCometM(const CometScenario &s) { return s.piece.diameterM * std::cbrt(static_cast<double>(s.pieces)); }

Comet::Comet(const CometScenario &scenario, const Depth &depth) : m_scenario(scenario), m_pieces(cometPieces(scenario))
{
    // Those that come down alike share their simulation.
    std::map<std::pair<double, double>, std::shared_ptr<Simulation>> known;
    for (const CometPiece &p : m_pieces)
    {
        Scenario one = scenario.piece;
        one.angleDeg = std::clamp(p.angleDeg, kShallowestDeg, 90.0);
        one.waterDepthM = &p == &m_pieces.front() || !depth ? one.waterDepthM : std::clamp(depth(p.latitudeDeg, p.longitudeDeg), 0.0, 11000.0);
        std::shared_ptr<Simulation> &hit = known[{one.angleDeg, one.waterDepthM}];
        if (!hit)
            hit = std::make_shared<Simulation>(one);
        m_hits.push_back(hit);
    }
}

double Comet::energyJ() const { return m_hits.front()->summary().entryEnergyJ * static_cast<double>(m_hits.size()); }

Comet::Here Comet::at(double latitudeDeg, double longitudeDeg) const
{
    Here out;
    out.closestM = 1e12;
    double inside = 1, danger = -1; // the chance of living through it all, and how bad the worst piece is
    // The time is that of the first piece which kills more than a few, or of the worst one if none does.
    struct Sum
    {
        double lives = 1, most = 0, seconds = 0, first = std::numeric_limits<double>::infinity();
    } buried, blast, flash, sky, shook; // the light and the glow, for those who are in it
    for (std::size_t i = 0; i < m_pieces.size(); ++i)
    {
        const CometPiece &p = m_pieces[i];
        const Bearing way = bearingTo(p.latitudeDeg, p.longitudeDeg, latitudeDeg, longitudeDeg);
        const double turn = (way.degrees - p.headingDeg) * kCometRad;
        const Effects e = m_hits[i]->effectsAt(way.distanceM, turn);
        const auto more = [&](Blow &blow, double much, double after) {
            if (much > blow.much)
                blow = {static_cast<int>(i), much, p.seconds + after};
        };
        more(out.pressure, e.overpressurePa, e.blastArrivalSeconds);
        more(out.wind, e.windMps, e.blastArrivalSeconds);
        more(out.heat, e.thermalExposureJm2.best + e.skyHeatJm2, e.skyHeatJm2 > e.thermalExposureJm2.best ? e.skyFluxSeconds : 0);
        more(out.shaking, e.shakingIntensity, e.seismicArrivalSeconds);
        // What lands stays, so here everything adds up.
        const double lying = out.debris.much + e.ejectaThicknessM;
        if (e.ejectaThicknessM > 0.5 * lying)
            out.debris.piece = static_cast<int>(i), out.debris.seconds = p.seconds + e.ejectaArrivalSeconds;
        out.debris.much = lying;
        out.closestM = std::min(out.closestM, way.distanceM);
        out.heard += m_hits[i]->heardAt(way.distanceM, turn);
        const Risk each = riskAt(*m_hits[i], way.distanceM, turn);
        const double risk = each.all();
        const auto count = [&p](Sum &sum, double chance, double after) {
            sum.lives *= 1 - chance;
            if (chance > sum.most)
                sum.most = chance, sum.seconds = p.seconds + after;
            if (chance >= Danger::kFew)
                sum.first = std::min(sum.first, p.seconds + after);
        };
        count(buried, each.buried, 0);
        count(blast, 1 - (1 - each.pressure) * (1 - each.wind), e.blastArrivalSeconds);
        count(flash, killedByFlash(e.thermalExposureJm2.best, m_hits[i]->summary().surfaceEnergyJ) / kInTheLight, m_hits[i]->summary().fireballPeakSeconds);
        count(sky, killedInTheOpen(e.skyFluxWm2, e.skyHeatJm2), e.skyFluxSeconds);
        count(shook, each.shaking, e.seismicArrivalSeconds);
        if (const double bad = risk > 1e-7 ? 1 + risk : e.overpressurePa / 1e9; bad > danger)
            danger = bad, out.worst = static_cast<int>(i);
    }
    // What lies on the roofs, by its whole weight.
    out.roofs = {killedByRoofs(out.debris.much * kLooseDebris), out.debris.seconds};
    inside = buried.lives * blast.lives * shook.lives * (1 - out.roofs.chance);
    out.indoors = 1 - inside, out.outdoors = 1 - inside * flash.lives * sky.lives;
    out.killed = (1 - kInTheLight) * out.indoors + kInTheLight * out.outdoors; // the same people are in the light each time
    for (const auto &[to, from] : {std::pair{&out.buried, &buried}, std::pair{&out.blast, &blast}, std::pair{&out.flash, &flash}, std::pair{&out.sky, &sky}, std::pair{&out.shook, &shook}})
        *to = {(from == &flash || from == &sky ? kInTheLight : 1) * (1 - from->lives), std::isfinite(from->first) ? from->first : from->seconds};
    return out;
}

void Comet::workOutSky(Work *work)
{
    std::set<Simulation *> large;
    for (const auto &hit : m_hits)
        if (!hit->sky() && Reentry::suits(*hit))
            large.insert(hit.get());
    int done = 0;
    for (Simulation *hit : large)
    {
        if (work && work->stop)
            return;
        hit->use(std::make_shared<const Reentry>(*hit));
        if (work)
            work->done = static_cast<float>(++done) / static_cast<float>(large.size());
    }
}

// How far every ring goes around each of the pieces, in the order of the first that has them.
std::vector<Comet::Ring> Comet::rings(std::vector<std::vector<double>> &radii) const
{
    std::vector<Position> middles;
    for (const CometPiece &p : m_pieces)
        middles.push_back({p.latitudeDeg, p.longitudeDeg});
    std::vector<Ring> out;
    std::map<const Simulation *, std::vector<Zone>> known;
    for (std::size_t i = 0; i < m_hits.size(); ++i)
    {
        const auto [found, isNew] = known.try_emplace(m_hits[i].get());
        if (isNew)
            found->second = zones(*m_hits[i]);
        for (const Zone &zone : found->second)
        {
            auto ring = std::find_if(out.begin(), out.end(), [&](const Ring &r) { return r.zone.kind == zone.kind && std::string_view(r.zone.name) == zone.name; });
            if (ring == out.end())
            {
                out.emplace_back().zone = zone, radii.emplace_back(m_hits.size(), 0.0);
                ring = out.end() - 1;
            }
            if (zone.radiusM > ring->zone.radiusM)
                ring->zone.radiusM = zone.radiusM, ring->zone.seconds = zone.seconds;
            radii[static_cast<std::size_t>(ring - out.begin())][i] = zone.radiusM;
        }
    }
    for (std::size_t k = 0; k < out.size(); ++k)
        if (out[k].zone.radiusM < 0.99 * kCometPi * kEarthRadiusM) // otherwise it happens everywhere and has no edge
            out[k].edge = outline(middles, radii[k]);
    for (std::size_t k = 0; k < out.size(); ++k)
        out[k].radiiM = radii[k];
    return out;
}

bool Comet::reaches(const std::vector<double> &radiiM, double latitudeDeg, double longitudeDeg) const
{
    for (std::size_t i = 0; i < radiiM.size() && i < m_pieces.size(); ++i)
        if (radiiM[i] > 0 && bearingTo(m_pieces[i].latitudeDeg, m_pieces[i].longitudeDeg, latitudeDeg, longitudeDeg).distanceM <= radiiM[i])
            return true;
    return false;
}

Comet::Reach Comet::reach(const People *people, Work *work) const
{
    Reach found;
    std::vector<std::vector<double>> radii;
    found.rings = rings(radii);
    Toll &out = found.toll;
    out.alone.assign(m_pieces.size(), 0);
    if (!people)
        return found;
    // The grid of people has cells of some 900 m, and most of them are far from any piece. Those are taken together eight by eight, as they
    // are stored, wherever they lie so far away that it makes no difference.
    constexpr double kBlocks = 15;                             // of eight cells, to a degree
    constexpr double kFar = 40 * kCometRad * kEarthRadiusM / kBlocks; // from here on one is seen under less than 1.5 degrees
    constexpr std::size_t kLoad = 500000;
    struct Cell
    {
        double latitudeDeg, longitudeDeg, people;
    };
    struct Block
    {
        std::size_t first, end;
        Cell all;
    };
    const std::size_t count = m_pieces.size(), kinds = radii.size();
    std::vector<Cell> cells;
    std::vector<Block> blocks;
    const int crew = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 2, 1, 6);
    // Of living through the heat of a piece for those in the light, and through all else it does. Those in the light are the same people
    // for every piece, so the two are only put together at the end.
    struct Lives
    {
        double lit = 1, rest = 1;
        void also(const Lives &other) { lit *= other.lit, rest *= other.rest; }
        double killed() const { return 1 - rest * (1 - kInTheLight + kInTheLight * lit); }
    };
    const auto after = [&](std::size_t piece, const Bearing &way) {
        Risk risk = riskAt(*m_hits[piece], way.distanceM, (way.degrees - m_pieces[piece].headingDeg) * kCometRad);
        const double lit = 1 - std::min(risk.heat / kInTheLight, 1.0);
        risk.heat = 0;
        return Lives{lit, 1 - risk.all()};
    };
    const auto settle = [&] {
        std::vector<std::vector<double>> killed(blocks.size());
        parallel(crew, static_cast<int>(blocks.size()), [&](int from, int to) {
            std::vector<Lives> lives;
            std::vector<std::vector<char>> in(kinds); // which of the cells are inside each ring
            for (std::size_t b = static_cast<std::size_t>(from); b < static_cast<std::size_t>(to); ++b)
            {
                const Block &block = blocks[b];
                std::vector<double> &mine = killed[b];
                mine.assign(count + 1 + 2 * kinds, 0); // killed by each piece alone and by all, and the people inside each ring and killed there
                Lives together;
                lives.assign(block.end - block.first, {});
                for (std::vector<char> &cellsIn : in)
                    cellsIn.assign(block.end - block.first, 0);
                for (std::size_t i = 0; i < count; ++i)
                {
                    const auto way = [&](const Cell &c) { return bearingTo(m_pieces[i].latitudeDeg, m_pieces[i].longitudeDeg, c.latitudeDeg, c.longitudeDeg); };
                    const Bearing middle = way(block.all);
                    if (middle.distanceM > kFar)
                    {
                        const Lives one = after(i, middle);
                        mine[i] = one.killed() * block.all.people, together.also(one);
                        for (std::size_t k = 0; k < kinds; ++k)
                            if (middle.distanceM <= radii[k][i])
                                std::fill(in[k].begin(), in[k].end(), char{1});
                        continue;
                    }
                    for (std::size_t c = block.first; c < block.end; ++c)
                    {
                        const Bearing there = way(cells[c]);
                        const Lives one = after(i, there);
                        for (std::size_t k = 0; k < kinds; ++k)
                            if (there.distanceM <= radii[k][i])
                                in[k][c - block.first] = 1;
                        mine[i] += one.killed() * cells[c].people, lives[c - block.first].also(one);
                    }
                }
                for (std::size_t c = block.first; c < block.end; ++c)
                {
                    lives[c - block.first].also(together);
                    const double killedHere = lives[c - block.first].killed() * cells[c].people;
                    mine[count] += killedHere;
                    for (std::size_t k = 0; k < kinds; ++k)
                        if (in[k][c - block.first])
                            mine[count + 1 + 2 * k] += cells[c].people, mine[count + 2 + 2 * k] += killedHere;
                }
            }
        }, 16);
        for (const std::vector<double> &some : killed)
        {
            for (std::size_t i = 0; i < count; ++i)
                out.alone[i] += some[i];
            out.killed += some[count];
            for (std::size_t k = 0; k < kinds; ++k)
                found.rings[k].people += some[count + 1 + 2 * k], found.rings[k].killed += some[count + 2 + 2 * k];
        }
        cells.clear(), blocks.clear();
    };
    double seen = 0;
    people->visit(0, 0, 4 * kEarthRadiusM, [&](double latitude, double longitude, double, double number) {
        if (work && work->stop)
            return;
        // Wherever its cells begin, no block gets wider than two of those in the file.
        if (blocks.empty() || std::abs(latitude - cells[blocks.back().first].latitudeDeg) * kBlocks >= 1 || std::abs(longitude - cells[blocks.back().first].longitudeDeg) * kBlocks >= 1)
        {
            if (cells.size() >= kLoad)
            {
                settle();
                if (work)
                    work->done = static_cast<float>(seen / people->total());
            }
            blocks.push_back({cells.size(), cells.size(), {}});
        }
        cells.push_back({latitude, longitude, number});
        seen += number;
        Block &block = blocks.back();
        block.end = cells.size();
        // The middle of the people in it. A block never lies across the line where the longitudes jump.
        const double before = block.all.people;
        block.all.people += number;
        block.all.latitudeDeg = (block.all.latitudeDeg * before + latitude * number) / block.all.people;
        block.all.longitudeDeg = (block.all.longitudeDeg * before + longitude * number) / block.all.people;
    });
    settle();
    if (work)
        work->done = 1;
    return found;
}
} // namespace impact
