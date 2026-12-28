#include "ImpactCore/Comet.h"
#include "ImpactCore/Deaths.h"
#include "ImpactCore/Strike.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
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
    if (!(s.pieces >= 2 && s.pieces <= kMostPieces)) return "There must be between 2 and 60 pieces.";
    if (!(std::abs(s.latitudeDeg) <= 90 && std::abs(s.longitudeDeg) <= 360 && std::abs(s.headingDeg) <= 360)) return "The place must be on Earth.";
    if (s.circling && !(s.seconds >= 60 && s.seconds <= 30 * 86400.0)) return "From the first to the last piece it must take between 1 minute and 30 days.";
    if (!s.circling && !(s.piece.speedMps >= 16600)) return "A comet that comes straight from its way around the Sun hits at 16.6 km/s or more.";
    return {};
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
    std::map<std::pair<double, double>, std::shared_ptr<const Simulation>> known;
    for (const CometPiece &p : m_pieces)
    {
        Scenario one = scenario.piece;
        one.angleDeg = std::clamp(p.angleDeg, kShallowestDeg, 90.0);
        one.waterDepthM = &p == &m_pieces.front() || !depth ? one.waterDepthM : std::clamp(depth(p.latitudeDeg, p.longitudeDeg), 0.0, 11000.0);
        std::shared_ptr<const Simulation> &hit = known[{one.angleDeg, one.waterDepthM}];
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
    double lives = 1;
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
        lives *= 1 - riskAt(*m_hits[i], way.distanceM, turn).all();
    }
    out.killed = 1 - lives;
    return out;
}
} // namespace impact
