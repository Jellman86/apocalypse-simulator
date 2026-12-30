// The cloud of an explosion near the ground: hot air that rises, rolls up into a ring, draws dust off the ground and
// spreads out where the air around it is as light as itself. Nobody draws the mushroom, it comes out of the flow. The
// air is worked out around a vertical axis, so every side of the cloud is the same. See Docs/NUCLEAR.md.
#pragma once

#include "ImpactCore/Shock.h"

#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace impact
{
class Nuclear;
class Simulation;

// How damp the air near the ground is, on average over the globe and over the year at a place: relative humidity from 0
// to 1. The first is what Manabe & Wetherald (1967) use, the second comes from NOAA (see Art/damp.py).
inline constexpr double kDampOnAverage = 0.77;
IMPACTCORE_API double dampAt(double latitudeDeg, double longitudeDeg);
// Dust that wind takes off dry open ground, kg/m2/s, by its density and friction speed: Kok et al. (2012), Rep. Prog. Phys. 75,
// 106901, Eq. 4.13, with a factor that gives 10 mg/m2/s at a friction speed of 1 m/s, which is where their Fig. 4.2 puts the
// field measurements. Those end near that speed, and the winds here are far stronger.
IMPACTCORE_API float dustLifted(float densityKgM3, float frictionMps);

// The flow itself: a compressible gas under gravity in a cylinder that doubles in size whenever the cloud needs it.
class IMPACTCORE_API CloudFlow
{
  public:
    static constexpr int kMostLayers = 256;

    // Cells outwards from the axis, a multiple of 32 and at most 192. There are a third more of them upwards.
    // `damp` is the relative humidity at the ground. Without any there is no water at all.
    CloudFlow(double cellM, int columns = 192, double damp = kDampOnAverage, int threads = 0);
    ~CloudFlow();
    CloudFlow(const CloudFlow &) = delete;
    CloudFlow &operator=(const CloudFlow &) = delete;

    // Heat, smoke and dust in a ball on the axis with a radius of about 1.2 times `spreadM`. It fades towards the edge: smoke and dust only go
    // where there is more than `least` of what is in its middle.
    void add(double heightM, double spreadM, double energyJ, double smokeKg, double dustKg, double least = 0);
    double step(double longestSeconds); // one stable step, whose length it returns
    // From now on the cloud is turbulent, and air so hot that sound in it is faster than this is made denser, because
    // it would cost very many steps. How much was added is remembered, so its temperature is still known. Call it once
    // the shock has left.
    void settle(double soundMps);
    void overWater() { m_dusty = false; }

    double seconds() const { return m_seconds; }
    double cellM() const { return m_cellM; }
    int columns() const { return m_columns; }
    int layers() const { return m_layers; }

    struct Cell
    {
        float kelvin = 0.0F, overpressurePa = 0.0F, densityKgM3 = 0.0F;
        float outwards = 0.0F, up = 0.0F;              // m/s
        float smoke = 0.0F, dust = 0.0F, drops = 0.0F; // kg/m3
        float eddies = 0.0F;                           // m2/s2, energy of the turbulence
    };
    Cell cell(int column, int layer) const;

    struct Totals
    {
        double energyJ = 0.0, massKg = 0.0; // above those of still air, without what settle() adds
        double smokeKg = 0.0, dustKg = 0.0, waterKg = 0.0, dropsKg = 0.0;
    };
    Totals totals() const;

  private:
    enum Quantity
    {
        kDensity,
        kAlong,
        kAcross,
        kEnergy,
        kSmoke,
        kDust,
        kWater, // vapour and drops
        kDrops,
        kFiller,   // what settle() has added
        kEddies,   // energy of the turbulence, and
        kEddyLoss, // how fast it dies away
        kQuantities
    };
    static constexpr int kMarks = kSmoke; // from here on they only go along with the flow
    static constexpr int kLanes = 16;
    static constexpr int kGhosts = 2;
    static constexpr int kLongest = kMostLayers + 2 * kGhosts;
    struct Work;
    void still();
    void sweep(bool up, float dt);
    float advance(Work &work, int block, bool up, float dt) const;
    void ground(float dt);
    void condenseRow(int k);
    void condense();
    void stir(float dt, bool withCondense);
    void widen();
    bool crowded() const;
    std::size_t index(int column, int layer) const { return static_cast<std::size_t>(layer) * static_cast<std::size_t>(m_columns) + static_cast<std::size_t>(column); }
    float &at(int quantity, int column, int layer) { return m_now[quantity][index(column, layer)]; }
    float at(int quantity, int column, int layer) const { return m_now[quantity][index(column, layer)]; }

    StillAir m_air;
    int m_columns, m_layers;
    double m_cellM, m_seconds = 0.0;
    double m_damp;
    bool m_dusty = true;
    long m_steps = 0;
    float m_gravity, m_fastest = 0.0F, m_hottest = 0.0F;
    std::vector<float> m_pressure, m_density, m_vapour, m_pressureBetween, m_densityBetween, m_exner, m_invExner;
    std::vector<float> m_now[kQuantities];
    mutable std::vector<float> m_next[kQuantities];
    std::vector<float> m_out, m_up, m_heat, m_push, m_real, m_share[kQuantities]; // for stir()
    int m_threads = 1;
};

// What makes a cloud.
struct IMPACTCORE_API CloudCause
{
    double energyJ = 0.0; // left in the air once the fireball has shone its light away
    struct Heat
    {
        double heightM = 0.0, energyJ = 0.0, wideM = 0.0;
        bool operator==(const Heat &) const = default;
    };
    std::vector<Heat> way; // besides that, what an asteroid left in the air on its way down
    double wideM = 0.0;    // the heat starts out in a ball that fades towards the edge, this far from its middle to 0.6 of what is there. 0: in as few cells as possible
    double heightM = 0.0; // of the explosion
    double dustKg = 0.0;  // thrown up from a crater
    double sprayKg = 0.0; // the same over water
    double craterM = 0.0; // its radius
    double debrisKg = 0.0; // of the bomb itself, which ends as a fine smoke
    double rockKg = 0.0;   // of the asteroid itself, which ends as dust
    double oxides = 0.0; // molecules of nitric oxide, which the heat made from air. Some of it turns into the brown dioxide
    double damp = kDampOnAverage;
    double lean = 0.0; // of an asteroid that bursts in the air: how far its path goes back for every metre up. The simulation is upright
    double leanAt(double firstTopM, double topM) const; // of the cloud, whose top was as high at first and is as high now
    bool water = false; // it stands over water, which gives spray instead of dust

    static CloudCause fromNuclear(const Nuclear &bomb);
    // Of an asteroid. Empty if it left its heat along too long a path in the air, or next to none, and above 2 million Mt at the ground, for whose
    // cloud the Earth is not flat enough.
    static std::optional<CloudCause> fromImpact(const Simulation &run);
    double allJ() const;    // of both
    double lengthM() const; // over which the energy fills the air around it
    bool leaves() const;    // the atmosphere, to fall back over hundreds of kilometres
    double untilS() const;  // when there is not much more to see
    bool operator==(const CloudCause &) const = default;
};

// Air so hot that its molecules break up and its atoms lose electrons, and how much light that stops. Where it is thin, both happen sooner.
struct IMPACTCORE_API HotAir
{
    double kelvin = 0;     // less than a perfect gas of the same energy would have
    double electrons = 0;  // set free, for every atom
    double stopsPerM = 0;  // of green light, by the free electrons and the excited atoms alone

    static HotAir of(double joulesPerKg, double kgM3);
    // How hot something solid would have to be to look as bright as so many metres of it.
    double looksK(double deepM) const;
};

// Nitric oxide cannot be seen, but two molecules of it and one of oxygen turn into nitrogen dioxide, which is brown. The more air has been mixed
// in, the slower that goes, so most of it never does.
struct IMPACTCORE_API BrownGas
{
    double oxides = 0; // molecules of both
    double share = 0;  // of them that has turned brown, on average over the cloud

    // 2 NO + O2 -> 2 NO2 by Atkinson et al. (2004), Atmos. Chem. Phys. 4, 1461, I.A3.53, in m6/s. Measured up to 600 K. In hotter gas it soon falls apart
    // again, so we let none form there.
    static double rate(double kelvin) { return kelvin > 600 ? 0 : 3.3e-51 * std::exp(530 / kelvin); }
    // As it goes in air of which a cubic metre holds so many molecules of oxygen and so many of the oxides.
    void wait(double seconds, double kelvin, double oxygenM3, double oxidesM3) { turn(2 * rate(kelvin) * oxygenM3 * oxidesM3 * seconds); }
    void wait(double seconds, const CloudFlow &flow);
    double kg() const { return oxides * share * 0.046006 / 6.02214e23; }

  private:
    void turn(double times) { share = 1 - 1 / (1 / (1 - share) + times); }
};

// What a cloud leaves of the daylight on the ground under it, as shares of a bright day: what comes through it, and what comes in from the
// open sky beyond its edge. Then how bright that sky still looks from there, as a share of its usual brightness.
struct UnderCloud
{
    double through = 1.0, aside = 0.0, horizon = 1.0;
    double all() const { return through + aside < 1 ? through + aside : 1; }
};

// The life of a cloud as a row of pictures, each with a size of its own that just holds the cloud at that moment.
struct IMPACTCORE_API CloudFilm
{
    static constexpr int kColumns = 96; // outwards, upwards, and in time
    static constexpr int kRows = 128;
    static constexpr int kFrames = 48;
    // Column i of a picture is at ((i + 1/2) / kColumns)^(1 / power) of its radius: with less than 1 they are closer together
    // near the axis.
    double power = 1.0;
    double columnAt(double i) const { return std::pow((i + 0.5) / kColumns, 1 / power); }
    // How much light a kilogram stops, 3 / (2 r density), for dust grains and drops with a radius of 10 micrometres.
    static constexpr double kDustM2Kg = 58;
    static constexpr double kDropsM2Kg = 150;
    // And for the bomb's own smoke: grains of iron oxide, 0.5 micrometres across. [GD] Sec. 9.48 only has 0.01 to 20.
    static constexpr double kDebrisM2Kg = 1150;
    // The same for nitrogen dioxide in red, green and blue light: the averages over 600 to 700, 500 to 600 and 400 to
    // 500 nm of what Burrows et al. (1998) measured at 293 K, https://doi.org/10.1016/S0022-4073(97)00197-0.
    static constexpr double kBrownM2Kg[] = {17, 140, 573};

    struct Frame
    {
        double seconds = 0.0;                         // since the explosion
        double radiusM = 0.0, baseM = 0.0, topM = 0.0; // of the picture
        // Of the cloud: the part that hides what is behind it.
        double cloudRadiusM = 0.0, cloudTopM = 0.0;
        double hottestK = 0.0;
        double thinK = 0.0; // the same where the air is too thin for a cloud, as it looks from outside
        double fogRadiusM = 0.0, fogTopM = 0.0; // of the white dome behind the shock, 0 if there is none
        double smokeRadiusM = 0.0, smokeTopM = 0.0; // how far the hot air of the explosion reaches
        double smokeMiddleM = 0.0;                  // its average height
        double cellM = 0.0;                         // of the simulation at the time
        double footM = 0.0;                         // of a stem that ends in the air, 0 if the cloud stands on the ground
        double skinK = 0.0;                         // of the hot inside where it shows between the billows, averaged like the heat that it gives off
    };
    // Four numbers a point, row by row from the bottom and frame by frame.
    using Point = std::array<float, 4>;
    std::vector<Frame> frames; // those worked out so far
    // Dust, drops and nitrogen dioxide in kg/m3, and the temperature in kelvin. The bomb's smoke counts as the weight of
    // dust that stops as much light.
    std::vector<Point> matter;
    std::vector<Point> motion; // outwards and up in m/s, speed of the eddies in m/s, and nothing

    // Between which frames a moment lies, as a number with a fraction, and the size of the picture there.
    double frameAt(double seconds) const;
    Frame between(double frame) const;
    // So far from its axis, with the Sun this high in the sky and that far round from the direction away from the axis.
    UnderCloud shadeAt(double seconds, double distanceM, double sunHighDeg, double sunAwayDeg) const;
};

struct CloudProgress
{
    double seconds = 0.0; // simulated so far
    double share = 0.0;   // of the work, about
    bool finished = false;
    double workSeconds = 0.0;
};

// Runs on a thread of its own: first a rough simulation, then a finer one.
class IMPACTCORE_API CloudRun
{
  public:
    static constexpr double kUntil = 600.0; // [GD] Sec. 2.16: clouds have reached their full height by then

    explicit CloudRun(const CloudCause &cause, int columns = 192, int threads = 0);
    ~CloudRun(); // stops the work and waits for the current step to end
    CloudRun(const CloudRun &) = delete;
    CloudRun &operator=(const CloudRun &) = delete;

    void cancel() { m_cancel = true; }
    void wait(); // until it has finished
    CloudProgress progress() const;
    std::shared_ptr<const CloudFilm> film() const; // the best so far; null until there is one

  private:
    void work();
    std::shared_ptr<const CloudFilm> simulate(int columns, double from, double to); // these shares of the work

    CloudCause m_cause;
    int m_columns, m_threads;
    mutable std::mutex m_lock; // guards the next two
    CloudProgress m_progress;
    std::shared_ptr<const CloudFilm> m_film;
    std::atomic<bool> m_cancel{false};
    std::thread m_thread;
};
} // namespace impact
