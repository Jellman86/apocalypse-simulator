// Earthquakes: how large a fault breaks, how hard the ground shakes at any distance, how far the land moves for good, and
// what that does to the sea and to people. Docs/QUAKES.md has the sources, the checks and the limits.
#pragma once

#include "ImpactCore/People.h"
#include "ImpactCore/Relief.h"
#include "ImpactCore/Sea.h"
#include "ImpactCore/Strike.h"
#include "ImpactCore/Work.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace impact
{
// Where one plate slides under another and how deep it is there, from Content/Data/Faults.bin.
class IMPACTCORE_API Faults
{
  public:
    static std::optional<Faults> read(const void *data, std::size_t bytes); // nothing if the data is damaged
    static std::optional<Faults> load(const std::string &path);

    struct Point
    {
        double depthM = 0.0; // below the ground
        double strikeDeg = 0.0, dipDeg = 0.0;
    };
    // The shallowest plate under a place, if there is one less than 70 km down.
    std::optional<Point> at(double latitudeDeg, double longitudeDeg) const;
    // The nearest place where an earthquake between plates can start, within a distance.
    std::optional<Position> nearest(double latitudeDeg, double longitudeDeg, double withinM) const;
    static constexpr double kStuckM = 50e3; // deeper down the plates slide past each other without earthquakes

  private:
    struct Plate
    {
        double west = 0, south = 0;
        int columns = 0, rows = 0;
        std::vector<std::uint16_t> depth; // tens of metres, plus one. 0 = none
        double at(double x, double y) const; // in steps from the corner. Negative if there is none
    };
    double m_step = 0; // degrees
    std::vector<Plate> m_plates;
};

// Which country a place is in, and how often shaking has killed people there, from Content/Data/Countries.bin.
class IMPACTCORE_API Countries
{
  public:
    static std::optional<Countries> read(const void *data, std::size_t bytes);
    static std::optional<Countries> load(const std::string &path);

    struct Country
    {
        std::string code; // of two letters
        double middle = 0.0, width = 0.0; // of the curve
        double scatter = 0.0;             // of past earthquakes around it, in natural logarithms
        // The share of people killed where shaking has exactly this intensity.
        IMPACTCORE_API double killed(double intensity) const;
    };
    const Country *at(double latitudeDeg, double longitudeDeg) const; // null at sea

  private:
    std::vector<Country> m_countries;
    int m_columns = 0, m_rows = 0;
    std::vector<std::uint8_t> m_cells; // rows from the north
};

enum class FaultKind
{
    Subduction, // where one plate slides under another
    Reverse,    // one side is pushed up over the other
    Normal,     // one side drops
    StrikeSlip, // the sides slide past each other
};
IMPACTCORE_API const char *toString(FaultKind kind);

struct QuakeScenario
{
    double magnitude = 7.5; // moment magnitude
    FaultKind kind = FaultKind::StrikeSlip;
    double depthM = 10e3;   // where it starts
    // The fault slopes down to the right of the way it runs. Not used where Faults knows the shape of the plate.
    double strikeDeg = 0.0, dipDeg = 90.0;
    double rakeDeg = 0.0; // which way the upper side moves: 0 along the fault, 90 up its slope, -90 down, 180 back along it
    std::optional<double> lengthM; // of the part that breaks, if known
    double start = 0.5;            // how far along that part it starts, from 0 to 1
};
// Where two plates meet and how they move there, from Content/Data/Edges.bin: P. Bird (2003), Geochem. Geophys. Geosyst. 4, 1027.
class IMPACTCORE_API PlateEdges
{
  public:
    static std::optional<PlateEdges> read(const void *data, std::size_t bytes);
    static std::optional<PlateEdges> load(const std::string &path);

    enum class Kind
    {
        Rift, Slide, Collision, Ridge, SlideAtSea, CollisionAtSea, Subduction, // the first three on land
    };
    struct Near
    {
        double distanceM = 0.0;
        double strikeDeg = 0.0;             // the way the edge runs, or just as well the opposite way
        double apartMm = 0.0, rightMm = 0.0; // a year: away from each other, and to the right as seen from across it
        Kind kind = Kind::Slide;
        // Hardly any earthquake on such edges is stronger: the corner magnitudes of Bird and Kagan (2004), Bull. Seismol. Soc. Am.
        // 94, 2380. 0 where theirs depends on how fast the plates move.
        IMPACTCORE_API double greatest() const;
    };
    std::optional<Near> nearest(double latitudeDeg, double longitudeDeg, double withinM) const;
    static constexpr double kReachM = 250e3; // further away nothing is said about which way a fault runs. Our own choice

  private:
    struct Step
    {
        std::array<double, 3> from, to; // directions from the middle of the Earth
        double apart = 0.0, right = 0.0;
        Kind kind = Kind::Slide;
    };
    std::vector<Step> m_steps;
};

// Usual slope, slip and depth of its kind.
IMPACTCORE_API QuakeScenario typicalQuake(FaultKind kind, double magnitude);
// The same along the edge of two plates. Without a kind it moves the way the plates mostly do. Where one side is pushed up over the
// other, it slopes down towards the higher land, which is what such faults pile up.
IMPACTCORE_API QuakeScenario usualQuake(const PlateEdges::Near &edge, const Relief *relief, double latitudeDeg, double longitudeDeg, std::optional<FaultKind> kind, double magnitude);
IMPACTCORE_API double greatestMagnitude(FaultKind kind); // that validate() accepts
IMPACTCORE_API double quakesPerYear(double magnitude);    // this strong or stronger, on the whole Earth
// Empty if fine, otherwise what is wrong.
IMPACTCORE_API std::string validate(const QuakeScenario &scenario);

// Hours after the main shock, on average: how many more of at least this magnitude. [RJ]
IMPACTCORE_API double aftershocks(double mainMagnitude, double leastMagnitude, double fromSeconds, double toSeconds);

struct Moved
{
    double eastM = 0.0, northM = 0.0, upM = 0.0;
};

struct QuakeHere
{
    double faultM = 0.0;       // to the nearest part that broke, through the rock
    double alongGroundM = 0.0; // to where it started
    Range intensity;           // Modified Mercalli, 1 to 10
    double firstSeconds = 0.0; // the first, weak waves arrive
    double strongSeconds = 0.0, endSeconds = 0.0; // the strong ones arrive, from the nearest part and from the last
    Moved moved;
};

// To and fro where the shaking has this intensity: as fast and with as much acceleration as the intensity goes with, for the
// one steady swing that has both.
struct Swing
{
    double metres = 0.0, hertz = 0.0;
};
IMPACTCORE_API Swing swing(double intensity);

// The part of the fault that breaks, in pieces.
struct FaultPatch
{
    Position middle;
    double depthM = 0.0;
    double strikeDeg = 0.0, dipDeg = 0.0;
    double lengthM = 0.0, widthM = 0.0; // along it and down its slope
    double slipM = 0.0;
    double seconds = 0.0; // when it breaks
};

// How the surface moves where a rectangle of fault slips by a metre: along itself, and up its slope. x runs along the fault
// from one end, y away from its lower edge towards the upper, z up, and `deep` is the depth of the lower edge. [O85]
struct Shift
{
    double x = 0.0, y = 0.0, z = 0.0;
};
struct Shifts
{
    Shift along, up;
};
IMPACTCORE_API Shifts okada(double x, double y, double deep, double dipRad, double length, double width);

class IMPACTCORE_API Quake
{
  public:
    Quake() = default;
    // The scenario must pass validate(). Faults are only used for earthquakes between plates.
    Quake(const QuakeScenario &scenario, double latitudeDeg, double longitudeDeg, const Faults *faults = nullptr);

    const QuakeScenario &scenario() const { return m_scenario; }
    double latitudeDeg() const { return m_place.latitudeDeg; }
    double longitudeDeg() const { return m_place.longitudeDeg; }
    const std::vector<FaultPatch> &patches() const { return m_patches; }
    bool onKnownPlate() const { return m_known; } // its shape comes from Faults
    double depthM() const { return m_depthM; }    // where it starts
    double momentNm() const;
    double energyJ() const; // of the waves
    double lengthM() const { return m_lengthM; }
    double widthM() const { return m_widthM; }
    double slipM() const { return m_slipM; }     // on average
    double mostSlipM() const;
    double seconds() const;                      // until the last piece has broken

    QuakeHere at(double latitudeDeg, double longitudeDeg) const;
    QuakeHere shaking(double latitudeDeg, double longitudeDeg) const; // the same without how far the ground moves, which takes longer
    // Of the shaking at a distance from the fault through the rock, and the other way round (0 if nowhere).
    Range intensity(double faultM) const;
    double reachOf(double intensity) const;
    // The share of people killed at a distance from the fault. Some places there are shaken harder than others, and most of
    // the dead are in those, so this is the average over all of them.
    double killed(const Countries::Country &country, double faultM) const;
    Moved moved(double latitudeDeg, double longitudeDeg, double seconds = 1e9) const;
    // How far from where it started the first or the strong waves have got, in evenly spread directions clockwise from
    // north. 0 before they come out of the ground. Good to two seconds.
    std::vector<double> front(bool strong, double seconds, int directions) const;
    Line outline() const; // of what breaks, on the ground above it: a closed line
    double seaFloorM(const Relief &relief) const; // the most that the bed of the sea rises or sinks
    SeaSource sea() const;

    struct Deaths
    {
        Range killed;
        double shaken = 0.0; // people with an intensity of at least 6
    };
    // How far each strength of shaking reaches. The radius of a zone is the distance from the fault along the ground.
    struct Reach
    {
        std::vector<StrikeRing> rings;
        Deaths deaths;
    };
    // Up to some seconds, so keep it off the thread that draws.
    Reach reach(const People *people, const Countries *countries, Work *work = nullptr) const;

  private:
    void slab(const Faults &faults);
    void plane();
    void share(bool open); // the slip between the pieces
    double toFault(double latitudeDeg, double longitudeDeg, double &strongSeconds, double &endSeconds) const;

    QuakeScenario m_scenario;
    Position m_place;
    double m_depthM = 0.0, m_lengthM = 0.0, m_widthM = 0.0, m_slipM = 0.0;
    bool m_known = false;
    int m_columns = 0, m_rows = 0; // of pieces
    std::vector<FaultPatch> m_patches;
};

// Real earthquakes, and some that are expected.
struct FamousQuake
{
    const char *id, *name;
    int year = 0; // 0 = has not happened
    double latitudeDeg = 0.0, longitudeDeg = 0.0;
    QuakeScenario scenario;
    const char *city = ""; // a large one that felt it, or would
    double cityLatitudeDeg = 0.0, cityLongitudeDeg = 0.0;
};
IMPACTCORE_API const std::vector<FamousQuake> &famousQuakes();
} // namespace impact
