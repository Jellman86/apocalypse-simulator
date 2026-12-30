// The Sun gets darker or brighter, or goes out: how warm the Earth gets, everywhere and for years. Docs/OLDSUN.md has the sources,
// the checks and the limits.
#pragma once

#include "ImpactCore/WarmYears.h"

#include <atomic>
#include <string>

namespace impact
{
struct SunChange
{
    double share = 0; // of today's sunlight that is left in the end. 0 = it goes out
    double years = 0; // that this takes. 0 = at once
    double day = 1;   // of the year on which it begins
};
IMPACTCORE_API std::string validate(const SunChange &change); // empty when it is valid

struct ImaginedSun
{
    const char *id, *name, *about;
    SunChange change;
};
IMPACTCORE_API const std::vector<ImaginedSun> &imaginedSuns();

class IMPACTCORE_API SunYears : public WarmYears
{
  public:
    // More sunlight than this and the sea boils away, step by step and for good: Leconte et al. (2013), Nature 504, 268, put it at an
    // average of 375 W/m2 over the whole Earth. The temperatures here do not follow that.
    static constexpr double kBoils = 1.10;
    static double yearsShown(const SunChange &change); // until next to nothing changes any more

    // `progress` goes from 0 to 1, and it gives up early when `stop` is set.
    SunYears(const SunChange &change, const Relief &relief, const Weather &weather, std::atomic<float> *progress = nullptr, const std::atomic<bool> *stop = nullptr);

    const SunChange &change() const { return m_change; }
    static double shareAt(const SunChange &change, double days); // of today's sunlight
    double share(double days) const { return shareAt(m_change, days); }

    // Years from now, or before now if less than zero, when the Sun shines like that of itself: Gough (1981), Solar Physics 74, 21. NaN when
    // it was never so faint, or when it will no longer be a star like today's.
    static double yearsFromNow(double share);

  private:
    friend struct BakeCodec;
    explicit SunYears(const Weather &weather) : WarmYears(weather) {}
    SunChange m_change;
};

// How long a planet that far from the Sun can still be seen after the Sun has gone out for us: its light goes there first and then here.
// At least when it is opposite to the Sun in the sky, at most behind it. Seconds
struct LastGlow
{
    double least, most;
};
IMPACTCORE_API LastGlow lastGlow(double au);
constexpr double kSunlightS = 499.005; // from the Sun to the Earth
constexpr double kDryIceC = -141.4;    // carbon dioxide turns to snow at the 43 Pa that it has in the air: Span and Wagner (1996), eq. 3.12
constexpr double kStarlight = 2e-9;    // what all stars together give, against the Sun: some 2e-4 of 1.3e5 lux
} // namespace impact
