// Asteroid impact model. Standard C++ only, so it builds inside Unreal and on its own with CMake.
//
// Equation numbers refer to Collins, Melosh & Marcus (2005), "Earth Impact Effects Program",
// Meteoritics & Planetary Science 40(6), 817-840. See Docs/PHYSICS.md for assumptions and limits.
// All quantities are SI unless the name says otherwise.
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

// Unreal's build tool defines this as an export macro that needs its own header. CMake leaves it empty.
#ifdef IMPACTCORE_API
#include "CoreTypes.h"
#else
#define IMPACTCORE_API
#endif

namespace impact
{
class BlastMap;
class Reentry;
class Splash;

struct Scenario
{
    double diameterM = 50.0;
    double densityKgM3 = 3000.0;
    double speedMps = 17000.0;      // at the top of the atmosphere
    double angleDeg = 45.0;         // above the horizontal
    double targetDensityKgM3 = 2500.0;
    double waterDepthM = 0.0;       // 0 = land
    double strengthPa = 0.0;        // 0 = estimate from density (Eq. 9)

    bool operator==(const Scenario &) const = default;
};

// Empty when the scenario is usable, otherwise a message for the user.
IMPACTCORE_API std::string validate(const Scenario &scenario);

struct Preset
{
    const char *id;
    const char *name;
    Scenario scenario;
    double latitudeDeg;
    double longitudeDeg;
    double headingDeg = 90; // where it flies, clockwise from north. East if nobody knows
};
IMPACTCORE_API const std::vector<Preset> &presets();

// What asteroids and comets are made of, with typical speeds.
struct Material
{
    const char *id;
    const char *name;
    const char *about;
    double densityKgM3;
    double speedMps;
};
IMPACTCORE_API const std::vector<Material> &materials();
IMPACTCORE_API const Material &madeOf(double densityKgM3); // the closest of them

// Best estimate with the spread quoted in the paper for the least certain constant.
struct Range
{
    double low = 0.0;
    double best = 0.0;
    double high = 0.0;
};

enum class Outcome
{
    Airburst,
    Crater,
};
IMPACTCORE_API const char *toString(Outcome outcome);

struct Summary
{
    Outcome outcome = Outcome::Crater;
    double massKg = 0.0;
    double entryEnergyJ = 0.0;
    double entryEnergyMt = 0.0;
    double recurrenceYears = 0.0; // for an impact of this energy anywhere on Earth

    // Atmospheric entry
    double strengthPa = 0.0;
    bool breaksUp = false;
    double breakupAltitudeM = 0.0;
    double burstAltitudeM = 0.0;  // airbursts only
    double finalSpeedMps = 0.0;   // at the burst point, or at the surface
    double blastAltitudeM = 0.0;  // where the air blast seems to come from; 0 if that is the ground
    double blastShortM = 0.0;     // airbursts only: how far short of where the path would meet the ground it is worst
    double surfaceEnergyJ = 0.0;  // kinetic energy at the ground or water surface; 0 for airbursts
    double groundEnergyJ = 0.0;   // kinetic energy reaching rock (after any water layer)

    // Crater in rock; all zero for airbursts
    Range transientDiameterM;
    Range craterDiameterM; // rim to rim
    double transientDepthM = 0.0;
    double craterDepthM = 0.0; // rim to floor
    double rimHeightM = 0.0;
    double meltVolumeM3 = 0.0;
    bool complexCrater = false;
    bool craterField = false; // fragments are spread wider than the crater they would dig
    double waterCraterDiameterM = 0.0;
    double mostAirWarmingK = 0.0; // of the whole atmosphere on average, if it took up all of the energy
    double excavationSeconds = 0.0; // order-of-magnitude timescale, used for animation
    double settledSeconds = 0.0;

    // Fireball; radius is zero when the surface impact is too slow to vaporise rock
    double fireballRadiusM = 0.0;
    double fireballPeakSeconds = 0.0;
    double irradiationSeconds = 0.0;

    bool hasSeismic = false;
    Range seismicMagnitude;

    std::vector<std::string> notes; // model limits that apply to this scenario
};

// Where an air blast comes from and how strong it is each way. From Glazachev, Podobnaya, Popova, Artemieva, Shuvalov &
// Svetsov (2021), Izvestiya Phys. Solid Earth 57, 698-709, a fit to 81 simulations of asteroids and comets of 20 m to
// 3 km. Equation numbers are theirs. Bearings are in radians from the way the asteroid travels.
struct IMPACTCORE_API BlastSource
{
    double heightM = 0.0;
    double leastM = 0.0;     // no closer than this, inside the asteroid itself
    double strengthPa = 0.0; // the average way, if the distance is 1 km
    // How strong it is to the side, back the way it came and ahead, compared with the average way.
    double side = 1.0, back = 1.0, front = 1.0;

    double share(double bearing) const; // Eq. 8
    double pressure(double distanceM, double share = 1) const; // Eq. 6
    double reach(double pressurePa, double share = 1) const; // the other way round; 0 if it is nowhere that strong
};

// What an observer sees at a given distance along the ground from the impact or burst point.
struct Effects
{
    double distanceM = 0.0;

    double overpressurePa = 0.0;
    double windMps = 0.0;
    double blastArrivalSeconds = 0.0;
    const char *blastDamage = "";

    Range thermalExposureJm2;
    const char *thermalDamage = "";

    double seismicArrivalSeconds = 0.0;
    double effectiveMagnitude = 0.0; // of an earthquake right here that would shake as hard
    double shakingIntensity = 0.0;   // Modified Mercalli, 1 to 12
    double groundAccelerationMps2 = 0.0;
    double groundSpeedMps = 0.0;
    const char *shaking = ""; // Modified Mercalli Intensity

    double ejectaThicknessM = 0.0;
    double ejectaFragmentM = 0.0;
    double ejectaArrivalSeconds = 0.0;

    // From the debris that falls back into the atmosphere, once that has been worked out. All zero without it.
    double airWarmingK = 0.0; // at most, averaged from the ground up
    double airWarmestSeconds = 0.0;
    double skyFluxWm2 = 0.0; // heat radiation on the ground, at most
    double skyFluxSeconds = 0.0;
    double skyHeatJm2 = 0.0; // the same, added up over the day

    bool insideCrater = false;
};

// What an air blast does to buildings.
IMPACTCORE_API const char *blastDamage(double overpressurePa);
IMPACTCORE_API double blastWind(double overpressurePa); // that comes with it
IMPACTCORE_API const char *shakingText(double intensity); // Modified Mercalli
IMPACTCORE_API double shakingIntensity(double magnitude); // right above an earthquake of this strength
// Heat radiation that bare skin can stand for a long time, because blood and sweat carry it away. Strong sunshine is 1 kW/m2.
// In tests on bare skin the time until it hurts badly grows without end towards 2.5 kW/m2: Engineers Australia, Society of Fire
// Safety (2014), Practice Note for Tenability Criteria in Building Fires, Figure 3 and section 5.1.
inline constexpr double kSunshineWm2 = 1000, kBearableWm2 = 2500;
// How long bare skin takes to blister under steady heat radiation. Longer and longer towards kBearableWm2, and nothing from there
// down. Above 12 kW/m2 the time is an upper limit.
IMPACTCORE_API std::optional<double> secondsToBurn(double fluxWm2);

struct EntryPoint
{
    double timeSeconds = 0.0; // relative to impact or burst, so always <= 0
    double altitudeM = 0.0;
    double downrangeM = 0.0; // horizontal distance still to travel to ground zero, negative beyond it
    double speedMps = 0.0;
    double widthM = 0.0; // spreads after breakup
    double energyJ = 0.0;
    double depositionJPerM = 0.0; // kinetic energy lost per metre of altitude
};

// Everything needed to draw one instant. Time zero is the impact or burst.
struct Frame
{
    double timeSeconds = 0.0;
    EntryPoint impactor;
    double blastRadiusM = 0.0; // along the ground
    double blastBallM = 0.0;   // around the source of the blast, which may be high up
    double seismicRadiusM = 0.0;
    double sprayRadiusM = 0.0; // the water thrown out of the hole in a deep sea has landed out to here
    double ejectaRadiusM = 0.0;
    double fireballRadiusM = 0.0;
    double fireballHeat = 0.0;        // share of the radiated heat still to come, 0..1
    double shockCompression = 1.0;    // air density behind the blast front relative to in front of it
    double meltTemperatureK = 0.0;    // surface of the melt on the crater floor; 0 if there is none
    double ignitionRadiusM = 0.0;     // dry foliage has caught fire out to here
};

// One ring of the debris sheet thrown out of the crater, with everything needed to draw it.
struct Debris
{
    double distanceM = 0.0; // along the ground from the centre
    double heightM = 0.0;
    double massKgM2 = 0.0; // rock or water per square metre of sheet
    double opacity = 0.0;  // 0..1, from the mass and fragment size
    double temperatureK = 0.0;
    double launchM = 0.0; // where it lay before, which tells the rings apart while they come and go
};

struct Colour
{
    double r = 0.0, g = 0.0, b = 0.0;
};
// Colour of a glowing body from Planck's law. Real brightness spans a factor of billions, so it is
// compressed to 0..1 between the first visible glow (800 K) and the fireball (3000 K).
IMPACTCORE_API Colour glowColour(double temperatureK);
// How hot a thick cloud of glowing rock droplets looks once its surface has been cooling for a while. Heat has to
// work its way out through the droplets, so the outside dims within seconds while the inside stays hot. Rock vapour
// cannot look hotter than it is while it condenses, 2300 K, and stays there until its extra heat is gone. An inside
// temperature above that stands for all of that heat, at 1200 J/kg/K.
constexpr double kRockVapourK = 2300.0; // Sleep, Zahnle & Neuhoff (2001), PNAS 98(7), 3666-3672
IMPACTCORE_API double cloudSkinTemperature(double insideK, double seconds);

class IMPACTCORE_API Simulation
{
  public:
    // The scenario must pass validate().
    explicit Simulation(const Scenario &scenario);

    const Scenario &scenario() const { return m_scenario; }
    const Summary &summary() const { return m_summary; }

    // The air blast is stronger in some directions than in others. Without a bearing, in radians from the way the
    // asteroid travels, it is the average: a circle then has as much of the ground inside as the true oval.
    using Bearing = std::optional<double>;
    Effects effectsAt(double distanceM, Bearing bearing = {}) const;
    Frame frameAt(double timeSeconds) const;

    // The debris sheet, from the innermost ring outwards. Empty when nothing is in flight.
    std::vector<Debris> debrisAt(double timeSeconds) const;

    double speedAt(double altitudeM) const;
    double widthAt(double altitudeM) const;
    const std::vector<EntryPoint> &entry() const { return m_entry; }
    // The light that it gives off while it falls apart in the air, and what hangs there afterwards. See Docs/PHYSICS.md.
    struct Shine
    {
        double watts = 0.0, altitudeM = 0.0, downrangeM = 0.0;
        // On a surface that faces it. The Sun gives some 1000.
        IMPACTCORE_API double wattsPerM2(double metresAway) const;
    };
    Shine shineAt(double timeSeconds) const;
    struct Wake // the trail of hot air and dust at one place on its path
    {
        double timeSeconds = 0.0, altitudeM = 0.0, downrangeM = 0.0;
        double joulesPerM = 0.0, heatJPerM = 0.0, radiusM = 0.0, dustKgPerM = 0.0, bodyM = 0.0; // heat is what does not shine away, and the last is how wide the asteroid is there
    };
    std::vector<Wake> wake() const; // empty where the model does not work out what happens in the air

    // Something that bursts in the air never gets to the ground, so there ground zero is where the blast is worst. By
    // default the blast is that of a formula. This puts a simulated one in its place, and moves the path to match it.
    void use(std::shared_ptr<const BlastMap> blast);
    const BlastMap *simulatedBlast() const { return m_map.get(); }
    // The sky after it: see Reentry.h. Without it, effectsAt() has no heat from the sky and no debris that flies for
    // more than an hour.
    void use(std::shared_ptr<const Reentry> sky) { m_sky = std::move(sky); }
    const std::shared_ptr<const Reentry> &sky() const { return m_sky; }

    double overpressureAt(double distanceM, Bearing bearing = {}) const;
    // Whether people hear it there. How far that is is known by the equations' own pressures (kHeardPa). The simulation in 3D finds
    // more far away, in waves that last for minutes and are too deep for ears.
    bool heardAt(double distanceM, Bearing bearing = {}) const;
    double windAt(double distanceM, Bearing bearing = {}) const; // the strongest behind the blast wave
    double blastArrival(double distanceM, Bearing bearing = {}) const;
    // Largest distance at which the overpressure is reached; 0 if it never is.
    double radiusOfOverpressure(double pressurePa, Bearing bearing = {}) const;
    const BlastSource &blast() const { return m_blast; }

    // Ground height relative to the original surface. Heights and widths of the settled crater come from
    // the scaling laws. While a complex crater collapses, the crust is treated as a fluid: the cavity
    // rebounds as gravity waves that die out as the rock regains strength. See Docs/PHYSICS.md.
    std::vector<double> groundProfile(const std::vector<double> &distancesM, double timeSeconds) const;
    double groundHeight(double distanceM, double timeSeconds) const;
    // What happens to the surface of the sea, if that is deep enough for only water to be thrown out. Otherwise null.
    const Splash *splash() const { return m_splash.get(); }

  private:
    void solveEntry();
    void solveBlast();
    void solveCrater();
    void solveFireballAndShaking();
    void buildEntryTable();
    void buildBlastTable();
    void aim();
    void buildCollapseWaves();
    void buildDebris();
    double openingHeight(double distanceM, double growth) const;
    double settledHeight(double distanceM) const;
    void addNotes();

    Scenario m_scenario;
    Summary m_summary;
    double m_sinAngle = 1.0;
    double m_dispersionM = 0.0; // Eq. 16
    bool m_modelEntry = true;
    std::vector<EntryPoint> m_entry;
    BlastSource m_blast;       // of all the energy
    BlastSource m_groundBlast; // of the part that reaches the ground
    std::shared_ptr<const BlastMap> m_map; // instead of both, once there is one
    std::shared_ptr<const Reentry> m_sky;
    std::shared_ptr<const Splash> m_splash;
    std::vector<double> m_blastRadius; // of the ball of shocked air around its source
    std::vector<double> m_blastTime;
    std::vector<double> m_waveAmplitude; // of each wavenumber in the collapsing cavity
    double m_waveStep = 0.0;
    struct Parcel // debris that lands at one distance
    {
        double landingM, launchM, launchSeconds, flightSeconds, volumeM3, fragmentM, temperatureK;
    };
    std::vector<Parcel> m_parcels;
};

inline constexpr double kEarthRadiusM = 6.371e6;
inline constexpr double kGravity = 9.81;
inline constexpr double kJoulesPerMt = 4.184e15;
inline constexpr double kMeltK = 2000.0; // assumed starting temperature of impact melt
inline constexpr double kWindowBreakPa = 700.0; // small windows start to fail
// What Simulation has for Tunguska 1908 at 1,200 km, which is about how far away people still heard it (Krinov 1949, as quoted in
// https://arxiv.org/abs/2206.13930; 1000 km says https://www.rmg.co.uk/stories/space-astronomy/tunguska-event). What gets further is too deep and too weak for ears.
inline constexpr double kHeardPa = 20.0;
} // namespace impact
