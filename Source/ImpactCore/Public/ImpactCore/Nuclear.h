// What a nuclear explosion does to people and places: blast, heat, prompt radiation, crater, cloud and fallout.
//
// Closed-form fits and tables from open civil-defence literature. [GD] is Glasstone & Dolan (1977), "The Effects of
// Nuclear Weapons", [B87] is Brode (1987), "Airblast from Nuclear Bursts", [H80] is Hanifen (1980) on the WSEG-10
// fallout model. Docs/NUCLEAR.md has links, checks against published numbers, and limits.
// All quantities are SI unless the name says otherwise. What the model does not cover is empty, never zero.
#pragma once

#include "ImpactCore/Simulation.h"

#include <optional>
#include <string>
#include <vector>

namespace impact
{
constexpr double kJoulesPerKt = kJoulesPerMt / 1000;
constexpr double kPascalPerPsi = 6894.757;
constexpr double kJm2PerCalCm2 = 41840.0;
constexpr double kNuclearMostKt = 1e7;         // 10,000 Mt, what Edward Teller proposed in 1954. The largest ever exploded had 50 Mt
constexpr double kNuclearMaxBurstM = 12000.0;  // the blast fit needs no correction for thin air up to 40,000 ft
constexpr double kNuclearGiantKt = 1e5;        // above this nothing was ever built, and the blast is from a simulation
constexpr double kNuclearGiantBurstM = 45000.0; // for those. [GD] Table 3.68, of how much goes into the blast, ends at 150,000 ft
constexpr double highestBurstM(double yieldKt) { return yieldKt > kNuclearGiantKt ? kNuclearGiantBurstM : kNuclearMaxBurstM; }

struct NuclearScenario
{
    double yieldKt = 100.0;
    double burstHeightM = 0.0;          // 0 = on the ground
    std::optional<double> fissionShare; // of the yield, 0 to 1. Empty = typicalFissionShare(yieldKt)
    double visibilityM = 19312.0;       // 12 miles, the clear day of [GD] Fig. 7.98
    double windMps = 6.7;               // average between the ground and the cloud; 15 mph as in [GD] Table 9.93
    double windToDeg = 90.0;            // compass bearing the wind blows towards
    double windShearMpsPerKm = 0.34;    // change of the crosswind with height; 0.2 knots per 1000 ft
};

// Empty when the scenario is usable, otherwise a message for the user.
IMPACTCORE_API std::string validate(const NuclearScenario &scenario);

// How far behind the front of a blast along the ground the pressure is back to normal: how long that takes at this distance, times the speed
// of sound. For an explosion on the ground. Used to draw the wave.
IMPACTCORE_API double blastLengthM(double yieldKt, double groundDistanceM);

// All fission for small yields and half for large ones, as [GD] assumes. The change-over in between is our choice.
IMPACTCORE_API double typicalFissionShare(double yieldKt);

// The burst height at which the given overpressure reaches furthest over the ground. Never above highestBurstM().
IMPACTCORE_API double furthestReachBurstHeight(double yieldKt, double overpressurePa = 5 * kPascalPerPsi);
// The same for third-degree burns.
IMPACTCORE_API double furthestBurnsBurstHeight(double yieldKt);

struct NuclearPreset
{
    const char *id;
    const char *name;
    NuclearScenario scenario;
    std::optional<double> latitudeDeg; // empty for a typical yield, which has no place
    std::optional<double> longitudeDeg;
};
IMPACTCORE_API const std::vector<NuclearPreset> &nuclearPresets();

// Likely outcome of a whole-body dose received within about a day, without medical care. [GD] Table 12.108.
IMPACTCORE_API const char *radiationEffect(double doseGy);

enum class NuclearBurn
{
    None,
    First,
    Second,
    Third
};
IMPACTCORE_API const char *toString(NuclearBurn burn);

struct NuclearSummary
{
    double energyJ = 0;
    double fissionShare = 0;

    double fireballRadiusM = 0; // at its largest
    bool fireballTouchesGround = false;
    double brightestSeconds = 0; // time of the main flash's peak
    double heatSeconds = 0;      // by then 80% of the heat has been sent out
    double fadedSeconds = 0;     // surface below 800 K, too cool to glow
    double heatEnergyJ = 0;      // sent out as light and heat

    Range craterRadiusM; // dry hard rock, dry soil, wet soil. All zero for an air burst
    Range craterDepthM;
    double craterSeconds = 0.0; // that it takes to open

    double cloudTopM = 0; // above the ground, once it has stopped rising
    double cloudBaseM = 0;
    double cloudRadiusM = 0;
    double cloudStableSeconds = 0;
    double cloudHighestRadiusM = 0; // when it is highest, which is earlier if it leaves the atmosphere
    bool cloudLeaves = false; // the atmosphere, and falls back into it. Then the top is the highest it gets
    bool cloudThin = false;    // so high up that there is neither dust nor water for a cloud, only hot air

    bool makesFallout = false;      // low enough for heavy local fallout
    double falloutBelowM = 0;       // burst height below which that happens
    bool spreadsFallout = false;    // so large that most of it goes around the world, and nobody can say how much comes down nearby
    bool nearFalloutLimit = false;  // within 30% of that height, as sharp as its source says it is. Little may fall
    std::vector<std::string> notes; // where this scenario leaves the range of a source, for the user to read
};

struct NuclearBlast
{
    double overpressurePa = 0;
    double dynamicPressurePa = 0;
    double windMps = 0;
    double arrivalSeconds = 0;
    double seconds = 0; // how long the pressure stays above normal
    const char *damage = "";
};

struct NuclearHeat
{
    double exposureJm2 = 0; // on a surface facing the fireball
    double seconds = 0;     // 80% of it arrives within this time
    double peakWm2 = 0;     // strong sunlight is about 1000
    double visibleShare = 1; // of the fireball above the horizon. 0 = hidden by the curve of the Earth
    double fireballDeg = 0;  // width of the fireball in the sky. The Sun is 0.53
    NuclearBurn burn = NuclearBurn::None; // bare skin, even chance or better
    const char *ignition = "";
    double exposureCalCm2() const { return exposureJm2 / kJm2PerCalCm2; }
};

struct NuclearDose // to someone in the open, over the first minute
{
    Range neutronGy; // spread as quoted by the source
    Range gammaGy;
    Range totalGy;
    const char *effect = "";
};

struct NuclearEffects
{
    double groundDistanceM = 0;
    double slantRangeM = 0;
    bool insideFireball = false;
    std::optional<NuclearBlast> blast; // empty where the pressure is below the fit's limit, 0.01 psi
    NuclearHeat heat;
    std::optional<NuclearDose> dose; // empty above 20 Mt, where the source's figures end
};

struct FalloutPoint
{
    double rateAtOneHourGyH = 0; // as if all the fallout had landed by one hour
    double arrivalSeconds = 0;
    IMPACTCORE_API double rateGyH(double seconds) const; // zero until it arrives, then falling as time^-1.2
    // Dose between two times after the burst. A protection factor of 1 is the open; the basement of a wooden house gives 10 to 20 ([GD] Table 9.120).
    IMPACTCORE_API double doseGy(double fromSeconds, double toSeconds, double protectionFactor = 1) const;
};

// Everything needed to draw one moment. The fields marked "drawing" are for looks, see Docs/NUCLEAR.md.
struct NuclearFrame
{
    double fireballRadiusM = 0;
    double fireballHeightM = 0; // centre above the ground (drawing)
    double fireballK = 0;       // surface temperature; feed to glowColour()
    double lightShare = 0;      // heat and light sent out now, over its peak in the main flash
    double heatSent = 0;        // share of all the heat sent so far
    std::optional<double> blastRadiusM; // on the ground. Empty until the blast has come down to it
    double cloudTopM = 0;
    double cloudBaseM = 0;
    double cloudRadiusM = 0; // before it is stable: drawing
    double stemRadiusM = 0;  // drawing
};

class IMPACTCORE_API Nuclear
{
public:
    explicit Nuclear(const NuclearScenario &scenario); // the scenario must pass validate()

    const NuclearScenario &scenario() const { return s; }
    const NuclearSummary &summary() const { return m; }
    NuclearEffects effectsAt(double groundDistanceM) const;
    NuclearFrame frameAt(double seconds) const;
    // Of the ground after the explosion. The crater's size is the model's, its shape is for drawing: a bowl with a rim.
    double groundHeight(double distanceM, double seconds = 1e9) const; // after the explosion

    // Ground distance out to which a value is reached. 0 when it is reached nowhere.
    double radiusOfOverpressure(double pa) const;
    double radiusOfHeat(double jm2) const;
    double radiusOfBurn(NuclearBurn burn) const;
    double heatOfBurn(NuclearBurn burn) const; // J/m2 that it takes
    std::optional<double> radiusOfDose(double gray) const; // best estimate; empty above 20 Mt

    // Fallout on flat open land. Empty when the burst is too high to make any, or below 1 kt.
    std::optional<FalloutPoint> falloutAt(double downwindM, double crosswindM) const;
    std::optional<FalloutPoint> falloutToward(double distanceM, double bearingDeg) const;
    // Furthest downwind distance with at least this dose rate at one hour. 0 when it is reached nowhere.
    std::optional<double> falloutReach(double rateAtOneHourGyH) const;

private:
    struct Shock // peak pressures where the blast is too weak for the main fit
    {
        double x = 0, r = 0, over = 1, dynamic = 1;
    };
    struct Wseg // constants of the fallout model, in its own units
    {
        double cloudKft = 0, hours = 0, sigma0 = 0, sigmaX2 = 0, l0 = 0, l = 0, n = 0, scale = 0, alpha = 0, windMph = 0, shear = 0;
    };

    double scaled(double metres) const { return metres / blastUnitM; }
    double overpressurePsi(double x) const; // x in thousands of feet at 1 kt
    double evenPsi(double x) const; // by the fits, for even air
    double dynamicPsi(double x, double overPsi) const;
    double evenDynamicPsi(double x, double overPsi) const;
    double visibleShare(double angle) const;
    double exposure(double groundDistanceM) const;
    double exposureInHaze(double groundDistanceM) const;
    void prepareGiant();
    double slantRange(double groundDistanceM) const;
    Range neutrons(double slantM) const;
    Range gammas(double slantM) const;
    double fireballRadius(double seconds) const;

    NuclearScenario s;
    NuclearSummary m;
    double blastUnitM = 1; // one thousand feet at 1 kt, at this yield
    double y = 0;          // scaled burst height
    Shock faint;
    double contact = 0;    // 1 for a burst on the ground, 0 for one in free air
    double pathShare = 1;  // haze along a slanted path compared with one at ground level
    double giant = 0;      // 0 up to 10 Mt, where the fits hold, and 1 from 100 Mt
    double burnKt = 0;     // the yield whose flash lasts as long when it is not in thin air
    // Above 10 Mt, at distances that grow by the same share from one to the next: psi on the ground, how many times longer the push lasts
    // than in the fits, and J/m2.
    std::vector<double> farPsi, farLonger, farJm2;
    double doseDensity = 1;
    Wseg w;
};
} // namespace impact
