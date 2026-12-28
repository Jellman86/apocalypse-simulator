// Storms from the Sun. Formulas of others carry their source, and assumptions of our own are marked as such.
//
// [B75]  Burton, McPherron & Russell (1975), Journal of Geophysical Research 80, 4204: how a storm grows and dies.
// [C90]  Cliver, Feynman & Garrett (1990), Journal of Geophysical Research 95, 17103: speed of the wind behind a shock. As
//        quoted by Watari & Detman (1998), Annales Geophysicae 16, 370.
// [C22]  Cliver et al. (2022), Living Reviews in Solar Physics 19, 2: extreme solar events. Eq. 11 is a fit to Yokoyama et al.
//        (1998), Annales Geophysicae 16, 566.
// [DRAP] NOAA Space Weather Prediction Center: Global D-Region Absorption Prediction, documentation.
// [G05]  Gopalswamy et al. (2005), Journal of Geophysical Research 110, A09S15: how long clouds take to get here. As given by
//        Gopalswamy et al. (2013), Space Weather 11, 661.
// [H24]  Hayakawa et al. (2024), Astrophysical Journal: the storm of May 2024.
// [IGRF] International Geomagnetic Reference Field, 14th generation, IAGA.
// [KB]   Klein & Burlaga (1982), Journal of Geophysical Research 87, 613: how thick the clouds are.
// [L14]  Liu et al. (2014), Nature Communications 5, 3481: the cloud of July 2012, which missed.
// [L15]  Love et al. (2015), Geophysical Research Letters 42, 6544: how often storms come.
// [NERC] North American Electric Reliability Corporation: Benchmark Geomagnetic Disturbance Event Description, 2014.
// [OM]   O'Brien & McPherron (2000), Journal of Geophysical Research 105, 7707: the same as [B75], fitted to more storms.
// [SC]   Siscoe & Chen (1975), Journal of Geophysical Research 80, 4675: the lights when the Earth's field was weaker. As given
//        by Glassmeier et al. (2004), Annales Geophysicae 22, 3669.
// [T14]  Thomson et al. (2014), British Geological Survey OR/14/004, Sect. 4: the pull on power lines in simulated storms.
#include "ImpactCore/SolarStorm.h"

#include <algorithm>
#include <cmath>

namespace impact
{
namespace
{
constexpr double kSunPi = 3.14159265358979323846, kSunRad = kSunPi / 180;
constexpr double kAuKm = 1.495979e8, kStormStepS = 300;
constexpr double kClassX = 1e-4;       // W/m2 for X1
constexpr double kEarthKm = 6371.2, kLightsTopKm = 400; // height of the tops, the red part. [H24] Sect. 6 takes the same
constexpr double kCloudAu = 0.25;      // thickness of the cloud. [KB]

double sunDeclination(double day) { return 23.44 * kSunRad * std::sin(2 * kSunPi * (day - 80) / 365.25); }

// Minutes that are left until the radio is back, from the X-rays of this moment. [DRAP], for flares of class M1 and more.
double minutesLeft(double logFlux) { return logFlux > -3.3 ? 100 * logFlux + 450 : std::max(0.0, 32.19 * logFlux * logFlux + 323.45 * logFlux + 837.2); }
constexpr double kFaintest = -5; // class M1, as a logarithm
// Their curve has its foot a little above M1 and leaves 24.7 minutes at M1, as they say. The rest is below what we follow.
double logFluxWith(double minutes)
{
    double low = kFaintest, high = 2;
    for (int i = 0; i < 60; ++i)
    {
        const double middle = (low + high) / 2;
        (minutesLeft(middle) < minutes ? low : high) = middle;
    }
    return low;
}

// The strength of the storm through time, for one of the two sets of numbers. vBs is in mV/m, and falls and rises like half a
// wave while the cloud passes. That is our simplification: inside most clouds the field turns slowly.
template <class Each> double follow(double most, double passing, bool faster, Each &&each)
{
    double dst = 0, worst = 0;
    for (double t = 0; t < passing + 4 * 86400 + 2 * kStormStepS; t += kStormStepS)
    {
        each(dst);
        const double e = t < passing ? most * std::sin(kSunPi * t / passing) : 0;
        // Both per hour. [OM] lets a storm die faster the harder it is driven, [B75] does not.
        const double fed = faster ? -4.4 * std::max(0.0, e - 0.49) : -5.4 * std::max(0.0, e - 0.5);
        const double hours = faster ? 2.40 * std::exp(9.74 / (4.69 + std::max(0.0, e))) : 7.7;
        dst = (dst + fed * kStormStepS / 3600) / (1 + kStormStepS / 3600 / hours);
        worst = std::min(worst, dst);
    }
    return worst;
}
} // namespace

std::string validate(const SolarScenario &s)
{
    // Written as "not inside" so that NaN is rejected too.
    if (!(s.flareX >= 0.1 && s.flareX <= 10000))
        return "The flare must be between class M1 and X10000.";
    if (!(s.cloudKmS >= 450 && s.cloudKmS <= 7000))
        return "The cloud must leave the Sun at 450 to 7000 km/s.";
    if (!(s.southNt >= -200 && s.southNt <= 200))
        return "The magnetic field of the cloud must be between -200 and 200 nanotesla.";
    if (!(s.shield >= 0.05 && s.shield <= 2))
        return "The Earth's magnetic field must be between 0.05 and 2 times today's.";
    if (!(s.day >= 1 && s.day <= 366))
        return "The day must be between 1 and 366.";
    if (!(s.hour >= 0 && s.hour <= 24))
        return "The hour must be between 0 and 24.";
    return "";
}

double magneticLatitude(double latitudeDeg, double longitudeDeg)
{
    // [IGRF] for 2025.0: g10, g11 and h11 in nanotesla. The pole of the bar magnet is where they point.
    static constexpr double g10 = -29350.0, g11 = -1410.3, h11 = 4545.5;
    const double all = std::sqrt(g10 * g10 + g11 * g11 + h11 * h11);
    const double c = std::cos(latitudeDeg * kSunRad);
    const double along = -(g11 * c * std::cos(longitudeDeg * kSunRad) + h11 * c * std::sin(longitudeDeg * kSunRad) + g10 * std::sin(latitudeDeg * kSunRad)) / all;
    return std::asin(std::clamp(along, -1.0, 1.0)) / kSunRad;
}

double sunHeight(double latitudeDeg, double longitudeDeg, double day)
{
    // The equation of time, up to a quarter of an hour, is left out.
    const double lean = sunDeclination(day), hour = (day - std::floor(day)) * 2 * kSunPi - kSunPi + longitudeDeg * kSunRad;
    return std::sin(latitudeDeg * kSunRad) * std::sin(lean) + std::cos(latitudeDeg * kSunRad) * std::cos(lean) * std::cos(hour);
}

SolarStorm::SolarStorm(const SolarScenario &scenario) : m_scenario(scenario)
{
    m_arrival = (151.002 * std::pow(0.998625, scenario.cloudKmS) + 11.5981) * 3600; // [G05]
    // From the average speed on the way to the fastest wind behind the shock. [C90]
    m_speed = std::max(350.0, 0.775 * kAuKm / m_arrival - 40);
    m_passing = kCloudAu * kAuKm / m_speed;
    const double most = m_speed * std::max(0.0, scenario.southNt) * 1e-3; // mV/m
    m_worst.best = follow(most, m_passing, true, [this](double dst) { m_dst.push_back(dst); });
    const double other = follow(most, m_passing, false, [](double) {});
    // The two can be far apart in the largest storms, for which there is next to nothing to fit them to. [L14] gives both too.
    m_worst.low = std::max(m_worst.best / 1.3, std::min(0.0, m_worst.best + 30)), m_worst.high = std::min(other, m_worst.best * 1.3);
    m_worstAt = m_arrival + kStormStepS * static_cast<double>(std::min_element(m_dst.begin(), m_dst.end()) - m_dst.begin());
}

double SolarStorm::radioSeconds() const { return 60 * (minutesLeft(std::log10(m_scenario.flareX * kClassX)) - minutesLeft(kFaintest)); }

double SolarStorm::fluxWm2(double seconds) const
{
    const double peak = std::log10(m_scenario.flareX * kClassX);
    if (seconds < 0) // the rise, over ten minutes: a drawing
        return seconds < -600 ? 0 : std::pow(10, kFaintest + (peak - kFaintest) * (1 + seconds / 600));
    const double left = minutesLeft(peak) - seconds / 60;
    return left < minutesLeft(kFaintest) - 1e-6 ? 0 : std::pow(10, logFluxWith(left));
}

double SolarStorm::radioMHz(double latitudeDeg, double longitudeDeg, double seconds) const
{
    const double flux = fluxWm2(seconds), height = sunHeight(latitudeDeg, longitudeDeg, dayOf(seconds));
    return flux <= 0 || height <= 0 ? 0 : std::max(0.0, 10 * std::log10(flux) + 65) * std::pow(height, 0.75); // [DRAP]
}

double SolarStorm::strengthNt(double seconds) const
{
    const double at = (seconds - m_arrival) / kStormStepS;
    if (at <= 0 || m_dst.size() < 2)
        return 0;
    const std::size_t i = std::min(static_cast<std::size_t>(at), m_dst.size() - 2);
    const double share = std::min(1.0, at - static_cast<double>(i));
    return m_dst[i] + (m_dst[i + 1] - m_dst[i]) * share;
}

double SolarStorm::lightsEdge(double strengthNt) const
{
    // [C22] Eq. 11: Dst = 12 - 2200 cos^6. A weaker field of the Earth lets the solar wind closer by the cube root of its
    // strength [SC], and the square of this cosine goes with one over that distance, so its sixth power goes with one over the
    // strength itself.
    const double sixth = (12 - std::min(0.0, strengthNt)) / 2200 / m_scenario.shield;
    return std::acos(std::min(1.0, std::pow(sixth, 1.0 / 6))) / kSunRad;
}

double SolarStorm::lightsDeg(double latitudeDeg, double longitudeDeg, double strengthNt) const
{
    // The lights follow the lines of the magnetic field, which lean towards the equator as they rise. So their tops stand over
    // a place that is nearer to the equator than their feet.
    const double feet = lightsEdge(strengthNt), c = std::cos(feet * kSunRad), r = 1 + kLightsTopKm / kEarthKm;
    const double top = std::acos(std::min(1.0, c * std::sqrt(r))) / kSunRad;
    const double here = std::abs(magneticLatitude(latitudeDeg, longitudeDeg));
    if (here >= top)
        return 90;
    const double away = (top - here) * kSunRad;
    return std::atan2(std::cos(away) - 1 / r, std::sin(away)) / kSunRad;
}

double SolarStorm::yearsBetween() const
{
    // Six storms reached 406 nT in the 67 years to May 2024 [H24], and [L15] expect 1.13 storms of 850 nT in a century. In
    // between, and a little beyond, we let the logarithm of the rate fall evenly. For the 589 nT of 1989 that gives 26 years.
    // There were five such storms between 1859 and 2024: 1859, 1872, 1909, 1921 and 1989, one in 33 years.
    static constexpr double kMild = 406, kSevere = 850, kMildRate = 6.0 / 67, kSevereRate = 0.0113;
    const double strength = -m_worst.best;
    return strength < 250 ? 0 : std::exp(std::log(kMildRate / kSevereRate) * (strength - kMild) / (kSevere - kMild)) / kMildRate;
}

bool SolarStorm::darkEnough(double latitudeDeg, double longitudeDeg, double seconds) const { return sunHeight(latitudeDeg, longitudeDeg, dayOf(seconds)) < -0.1045; } // six degrees below the horizon

Range SolarStorm::voltsPerKm(double latitudeDeg, double longitudeDeg) const
{
    // [NERC]: 8 V/km at 60 degrees in a storm that comes once in a century, over ground of average resistance, and less nearer
    // to the equator. We take the storm of 1989 for that, move the pattern along with the edge of the lights, and let it grow
    // with the strength of the storm. In the simulations of [T14] the pattern moves 10 to 15 degrees from 1989 to 1859, where
    // the lights move 10, and the field grows 2.3 times, where the storm grows 1.9 times.
    static constexpr double kStormOf1989 = -589;
    const double usual = std::acos(std::pow((12 - kStormOf1989) / 2200, 1.0 / 6)) / kSunRad;
    const double moved = std::min(90.0, std::abs(magneticLatitude(latitudeDeg, longitudeDeg)) + usual - lightsEdge(m_worst.best));
    const double best = 8 * m_worst.best / kStormOf1989 * std::clamp(0.001 * std::exp(0.115 * moved), 0.1, 1.0);
    return {best / 3, best, best * 3}; // the ground makes that much of a difference
}

SolarHere SolarStorm::at(double latitudeDeg, double longitudeDeg) const
{
    SolarHere out;
    out.magneticDeg = magneticLatitude(latitudeDeg, longitudeDeg);
    out.radioMHz = radioMHz(latitudeDeg, longitudeDeg, 0);
    out.radioSeconds = out.radioMHz > 0 ? radioSeconds() : 0;
    out.lightsDeg = lightsDeg(latitudeDeg, longitudeDeg, m_worst.best);
    for (double t = m_arrival; t < endSeconds(); t += kStormStepS)
    {
        const double high = darkEnough(latitudeDeg, longitudeDeg, t) ? lightsDeg(latitudeDeg, longitudeDeg, strengthNt(t)) : 0;
        if (high <= 0)
            continue;
        out.lightsSeconds += kStormStepS;
        if (out.seenFrom <= 0)
            out.seenFrom = t;
        out.seenUntil = t + kStormStepS;
        // Where they are overhead for hours, the best moment is the one when the storm is at its strongest.
        if (high > out.seenDeg || (high >= out.seenDeg && strengthNt(t) < strengthNt(out.seenBest)))
            out.seenBest = t, out.seenDeg = high;
    }
    out.voltsPerKm = voltsPerKm(latitudeDeg, longitudeDeg);
    return out;
}

const std::vector<FamousSolarStorm> &famousSolarStorms()
{
    // Where the field of the cloud was not measured, it is what a storm of the measured strength needs in this model.
    static const std::vector<FamousSolarStorm> all = {
        // [C22] Tables 5 and 10: a flare of class X45, seen at 11:18 UTC, and a cloud that took 17.1 to 17.6 hours. The strength
        // is that of Hayakawa et al. (2022).
        {"carrington", "The Carrington storm", 1859, {45, 2356, 69, 1, 244, 11.3}, -949},
        // Two clouds came, 31.5 and 54.5 hours after their flares (Boteler 2019, Space Weather 17, 1427). This is the faster one,
        // of a flare of class M7.3.
        {"quebec1989", "The Quebec blackout", 1989, {0.73, 1473, 61, 1, 71, 0.3}, -589},
        // [L14]: 3050 km/s near the Sun and 52 nanotesla pointing south.
        {"miss2012", "The one that missed us", 2012, {2.5, 3050, 52, 1, 205, 2.3}, 0},
        // [H24]: 1226 km/s, and 50 nanotesla pointing south. Several clouds had caught up with each other.
        {"may2024", "The lights of May 2024", 2024, {1, 1226, 50, 1, 129, 21.7}, -412},
    };
    return all;
}
} // namespace impact
