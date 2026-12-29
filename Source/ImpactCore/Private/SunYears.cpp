#include "ImpactCore/SunYears.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace impact
{
namespace
{
constexpr double kSunYear = 365.25;
} // namespace

std::string validate(const SunChange &c)
{
    // Written as "not inside" so that NaN is rejected too.
    if (!(c.share >= 0 && c.share <= SunYears::kBoils))
        return "The Sun can keep between nothing and 110% of its light.";
    if (!(c.years >= 0 && c.years <= 200))
        return "It can take up to 200 years.";
    if (!(c.day >= 1 && c.day <= 367))
        return "Enter a valid day of the year.";
    return "";
}

double SunYears::shareAt(const SunChange &c, double days)
{
    if (days < 0)
        return 1;
    const double part = c.years <= 0 ? 1 : std::min(days / (c.years * kSunYear), 1.0);
    return 1 + (c.share - 1) * part;
}

double SunYears::yearsShown(const SunChange &c) { return c.years + (c.share < 0.5 ? 60 : c.share < 0.85 ? 150 : 400); }

SunYears::SunYears(const SunChange &change, const Relief &relief, const Weather &weather, std::atomic<float> *progress, const std::atomic<bool> *stop) : WarmYears(weather), m_change(change)
{
    const double last = yearsShown(change) * kSunYear;
    const auto dayOfYear = [&](double days) { return std::fmod(change.day - 1 + days, kSunYear) + 1; };
    Frost frost(relief, weather, change.day);
    begin(frost, change.day);
    // The first days one by one, because the land cools fastest then, and a map of every month later on.
    double mapped = -1e9;
    for (double days = 0;;)
    {
        const double step = days < 10 ? 1 : kStepDays;
        const bool map = days - mapped > (days < 60 ? 0.0 : 6 * kStepDays - 0.5);
        note(frost, days, map);
        if (map)
            mapped = days;
        if (progress)
            progress->store(static_cast<float>(days / last));
        if (days >= last || (stop && *stop))
            break;
        Lamp sun = Frost::todaysSun(dayOfYear(days + 0.5 * step));
        sun.share *= shareAt(change, days + 0.5 * step);
        frost.step(step, sun);
        days += step;
    }
}

double SunYears::yearsFromNow(double share)
{
    constexpr double kAge = 4.57e9;
    const double age = (1 - (1 / share - 1) / 0.4) * kAge; // so far, light = 1 / (1 + 0.4 (1 - age / today's age))
    return age >= 0 && age <= 10e9 ? age - kAge : std::numeric_limits<double>::quiet_NaN();
}

LastGlow lastGlow(double au) { return {std::max(2 * au - 2, 0.0) * kSunlightS, 2 * au * kSunlightS}; }

const std::vector<ImaginedSun> &imaginedSuns()
{
    static const std::vector<ImaginedSun> all = {
        {"sunout", "The Sun goes out", "From one moment to the next, in the middle of June.", {0, 0, 167}},
        {"dimmer", "A tenth less sunlight", "It does not sound like much. The ice comes down from the poles and does not stop.", {0.9, 0, 1}},
        {"brighter", "A brighter Sun", "Here the Sun grows a tenth brighter within a century, as it really will in a billion years. Any brighter and the sea would begin to boil.", {1.1, 100, 1}},
    };
    return all;
}
} // namespace impact
