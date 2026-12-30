// The chance that somebody who lives at a place is killed on the first day, and what share of the people inside a circle
// that makes. Docs/DEATHS.md has the sources, the checks and what is left out.
#pragma once

#include "ImpactCore/Air.h"
#include "ImpactCore/Nuclear.h"
#include "ImpactCore/People.h"
#include "ImpactCore/Simulation.h"

#include <array>
#include <functional>
#include <vector>

namespace impact
{
// The chance of being killed by each effect if it were the only one, 0 to 1.
struct Risk
{
    double buried = 0.0; // in the crater or under the rock thrown out of it
    double pressure = 0.0;
    double wind = 0.0;
    double heat = 0.0;
    double shaking = 0.0;
    double debris = 0.0; // roofs that fall in under it
    double radiation = 0.0;

    // Of dying at all: one less the chance of living through every one of them. Rumpf et al. (2017) Eq. 4.
    double all() const
    {
        return 1 - (1 - buried) * (1 - pressure) * (1 - wind) * (1 - heat) * (1 - shaking) * (1 - debris) * (1 - radiation);
    }
};

// Rumpf et al. (2017), from the scaling laws. The bearing is that of Simulation::effectsAt().
IMPACTCORE_API Risk riskAt(const Simulation &impact, double distanceM, Simulation::Bearing bearing = {});
// The same one by one. Each starts where its source says that the harm does, and is zero below.
IMPACTCORE_API double killedByPressure(double pa);         // on the body
IMPACTCORE_API double killedByWind(double mps);            // with falling houses and flying things
IMPACTCORE_API double killedByShaking(double magnitude);   // of an earthquake right there that shakes as hard
inline constexpr double kLooseDebris = 1600;                // kg/m3, of debris as Eq. 47 of Collins et al. has it, by Rumpf et al. Eq. 33
inline constexpr double kInTheLight = 0.47;                // of the people are outdoors, or where the light comes in through a window
IMPACTCORE_API double killedByFlash(double jm2, double energyJ); // of everybody, so never more than that
// Of those outdoors, by heat that goes on for minutes or hours. At its strongest, and added up.
IMPACTCORE_API double killedInTheOpen(double fluxWm2, double jm2);
IMPACTCORE_API double killedByGlow(double fluxWm2, double jm2); // of everybody
// The share of the people who are killed by their roofs under rock or ash of this weight, kg/m2. From past eruptions.
IMPACTCORE_API double killedByRoofs(double kgPerM2);
// The same for the simulated rock and air, averaged over four directions, at distances of its own.
struct RiskRing
{
    double distanceM = 0.0;
    double dies = 0.0; // the share of the people there
};
IMPACTCORE_API std::vector<RiskRing> risks(const Simulation &impact, const Air &air, double craterM);
IMPACTCORE_API Risk riskAt(const Simulation &impact, const Air &air, double craterM, double distanceM, double bearingRad); // at one place

// The share of the people who die where a tsunami stands this deep on land. Warned: residents of Ishinomaki in 2011, of whom
// many had left. Unwarned: Banda Aceh in 2004.
struct Drowned
{
    double warned = 0.0, unwarned = 0.0;
};
IMPACTCORE_API Drowned drowned(double depthM);

// People killed by a nuclear explosion, by the shares in the US Congress study of 1979 (OTA): blast by pressure,
// radiation of the first minute by dose, and burns for those with nothing between them and the fireball.
struct BombRisk
{
    static constexpr double kNight = 0.01;    // of the people have nothing in between on a winter night,
    static constexpr double kOutdoors = 0.25; // and this many on a sunny summer afternoon

    struct Band // between this circle and the next one in
    {
        double radiusM = 0.0, killed = 0.0, injured = 0.0;
    };
    std::array<Band, 4> blast; // strongest first
    double burnM = 0.0;        // second-degree burns, which kill without care
    // An eighth more of the people die inside each of these.
    std::array<double, 8> doseM{};

    IMPACTCORE_API Risk at(double distanceM, double exposed = kNight) const;
};
IMPACTCORE_API BombRisk bombRisk(const Nuclear &bomb);
// Of people indoors, by the pressure of a nuclear explosion.
IMPACTCORE_API double killedByBlast(double overpressurePa);
IMPACTCORE_API double hurtByBlast(double overpressurePa); // and live
// Of those who get this dose within days, without medical care.
IMPACTCORE_API double killedByDose(double gray);

// How many live within any distance of one place, counted once so that everything after that is quick.
class IMPACTCORE_API Crowd
{
  public:
    Crowd() = default; // the same number everywhere
    Crowd(const People &people, double latitudeDeg, double longitudeDeg);
    double within(double radiusM) const;

    struct Loss
    {
        double people = 0.0, killed = 0.0;
        double share = 0.0; // of the people inside. By area where nobody lives.
    };
    // Inside circles around the place, for a chance of dying that depends on the distance alone. Radii in any order.
    std::vector<Loss> losses(const std::function<double(double distanceM)> &chance, const std::vector<double> &radiiM) const;

    // Inside any shapes around it, for a chance that also depends on the bearing, in radians clockwise from north.
    using Edge = std::function<double(double bearingRad)>; // how far the shape goes that way
    std::vector<Loss> losses(const std::function<double(double distanceM, double bearingRad)> &chance, const std::vector<Edge> &edges) const;

  private:
    static constexpr int kWays = 24;
    std::vector<double> m_inside; // at the radii of the steps
    std::vector<double> m_sector; // the same for each way
};
} // namespace impact
