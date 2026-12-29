// What a place hears. The rest of the model says how strong the blasts, the wind, the shaking and the falling stones are there.
// This adds them up as pressure at the ears, in pascals, and turns that into something a loudspeaker can play.
#pragma once

#include "ImpactCore/Simulation.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace impact
{
inline constexpr double kFaintestPa = 20e-6; // that people hear, where decibels start: 0 dB

IMPACTCORE_API double decibels(double pascals);

// A blast wave on its way past someone.
struct Bang
{
    double afterS = 0.0; // since the first, or since whatever the list counts from
    double peakPa = 0.0;
    double lengthS = 1.0; // until the pressure is back to normal, before it falls below that for a while
    double windMps = 0.0; // that comes with it, at most
};
// The pressure so many seconds after the middle of its front.
IMPACTCORE_API double bangPa(const Bang &bang, double seconds);

// The path of an asteroid through the air thunders too, as it breaks up on the way. Where the listener is counts from ground
// zero: along the way that it flew, and to the side. `main` is the blast as a whole, whose energy and height are given, and every
// `afterS` that comes back counts from that one: some may come before it.
IMPACTCORE_API std::vector<Bang> pathBangs(const std::vector<EntryPoint> &path, double alongM, double asideM, const Bang &main, double energyJ, double heightM);

// Everything that goes off and is heard at a place.
struct Arrival
{
    double seconds = 0.0; // after the start
    double fromDeg = 0.0; // the compass direction it comes from
    Bang bang;
};
class Comet;
class Strike;
IMPACTCORE_API std::vector<Arrival> arrivals(const Simulation &hit, double distanceM, double bearingRad, double fromDeg = 0.0);
IMPACTCORE_API std::vector<Arrival> arrivals(const Comet &comet, double latitudeDeg, double longitudeDeg);
IMPACTCORE_API std::vector<Arrival> arrivals(const Strike &strike, double latitudeDeg, double longitudeDeg);

// Turns all that into sound, piece by piece as it is played. Not for use by two threads at once.
class IMPACTCORE_API Hearing
{
  public:
    // What goes on and on, and changes only slowly.
    struct Steady
    {
        double windMps = 0.0;
        double groundMps = 0.0, groundHertz = 1.0; // how fast the ground goes to and fro at most, and how often
        double rattle = 0.0;                       // of a house and what is in it, 0 to 1
        double stonesKgM2S = 0.0, stoneM = 0.01;   // debris that rains down, and how large its pieces are
    };

    explicit Hearing(double samplesPerSecond, uint32_t dice = 1);
    ~Hearing();
    Hearing(const Hearing &) = delete;
    Hearing &operator=(const Hearing &) = delete;

    // Bangs from one direction, from -1 for the left to 1 for the right. They start now.
    void add(const std::vector<Bang> &bangs, double side);
    void set(const Steady &steady); // it gets there within a moment
    void hush();                    // ends all bangs

    // The next samples: for loudspeakers from -1 to 1, or the pressure itself in pascals.
    enum class As
    {
        Played,
        Pascals
    };
    void fill(float *left, float *right, int samples, As as = As::Played);
    bool quiet() const; // nothing is to be heard any more

  private:
    struct Inside;
    std::unique_ptr<Inside> m;
};

// How loud a pressure is played, 1 being all that a loudspeaker has. No loudspeaker can play a blast as loud as it is, and nobody would want
// that. So every 30 dB are played as 10.
IMPACTCORE_API double playedAs(double pascals);
} // namespace impact
