// Asteroid impact model. Standard C++ only, so it builds inside Unreal and on its own with CMake.
//
// Equation numbers refer to Collins, Melosh & Marcus (2005), "Earth Impact Effects Program",
// Meteoritics & Planetary Science 40(6), 817-840. See Docs/PHYSICS.md for assumptions and limits.
// All quantities are SI unless the name says otherwise.
#pragma once

#include <string>
#include <vector>

#ifndef IMPACTCORE_API
#define IMPACTCORE_API
#endif

namespace impact
{
struct Scenario
{
    double diameterM = 50.0;
    double densityKgM3 = 3000.0;
    double speedMps = 17000.0;      // at the top of the atmosphere
    double angleDeg = 45.0;         // above the horizontal
    double targetDensityKgM3 = 2500.0;
    double waterDepthM = 0.0;       // 0 = land
    double strengthPa = 0.0;        // 0 = estimate from density (Eq. 9)
};

// Empty when the scenario is usable, otherwise a message for the user.
IMPACTCORE_API std::string validate(const Scenario &scenario);

struct Preset
{
    const char *id;
    const char *name;
    Scenario scenario;
};
IMPACTCORE_API const std::vector<Preset> &presets();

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
    double blastEnergyJ = 0.0;    // energy driving the air blast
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
    double effectiveMagnitude = 0.0;
    const char *shaking = ""; // Modified Mercalli Intensity

    double ejectaThicknessM = 0.0;
    double ejectaFragmentM = 0.0;
    double ejectaArrivalSeconds = 0.0;

    bool insideCrater = false;
};

struct EntryPoint
{
    double timeSeconds = 0.0; // relative to impact or burst, so always <= 0
    double altitudeM = 0.0;
    double downrangeM = 0.0; // horizontal distance still to travel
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
    double seismicRadiusM = 0.0;
    double ejectaRadiusM = 0.0;
    double fireballRadiusM = 0.0;
    double fireballHeat = 0.0; // 0..1, for display
};

class IMPACTCORE_API Simulation
{
  public:
    // The scenario must pass validate().
    explicit Simulation(const Scenario &scenario);

    const Scenario &scenario() const { return m_scenario; }
    const Summary &summary() const { return m_summary; }

    Effects effectsAt(double distanceM) const;
    Frame frameAt(double timeSeconds) const;

    double speedAt(double altitudeM) const;
    double widthAt(double altitudeM) const;
    const std::vector<EntryPoint> &entry() const { return m_entry; }

    double overpressureAt(double distanceM) const;
    double blastArrival(double distanceM) const;
    // Largest distance at which the overpressure is reached; 0 if it never is.
    double radiusOfOverpressure(double pressurePa) const;

    // Ground height relative to the original surface. Heights and widths come from the model; the
    // shape between them and its growth over time are illustrative.
    double groundHeight(double distanceM, double timeSeconds) const;

  private:
    void solveEntry();
    void solveCrater();
    void solveFireballAndShaking();
    void buildEntryTable();
    void buildBlastTable();
    void addNotes();

    Scenario m_scenario;
    Summary m_summary;
    double m_sinAngle = 1.0;
    double m_dispersionM = 0.0; // Eq. 16
    bool m_modelEntry = true;
    std::vector<EntryPoint> m_entry;
    std::vector<double> m_blastRadius;
    std::vector<double> m_blastTime;
};

inline constexpr double kEarthRadiusM = 6.371e6;
inline constexpr double kGravity = 9.81;
inline constexpr double kJoulesPerMt = 4.184e15;
inline constexpr double kWindowBreakPa = 700.0; // small windows start to fail
} // namespace impact
