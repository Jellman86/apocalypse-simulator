#include "ImpactCore/Blast.h"
#include "ImpactCore/Reentry.h"
#include "ImpactCore/Simulation.h"
#include "ImpactCore/Splash.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace impact
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kScaleHeightM = 8000.0;    // Eq. 5
constexpr double kAirDensity = 1.0;         // kg/m3 at the surface, Eq. 5
constexpr double kDrag = 2.0;               // Eq. 6
constexpr double kPancake = 7.0;            // burst when the debris is this many diameters wide, Eq. 18
constexpr double kEntryDiameterLimitM = 1000.0; // larger bodies cross the atmosphere unchanged
constexpr double kSoundSpeed = 330.0;
constexpr double kAmbientPa = 1.0e5;
constexpr double kBlastFade = 1.56; // Glazachev et al. (2021): between a long explosion, 1, and one at a point, 2
constexpr double kSeismicSpeed = 5000.0;
constexpr double kFireballMinSpeed = 15000.0;
constexpr double kEjectaBreakoutJ = 200.0 * kJoulesPerMt;
constexpr double kEjectaMaxSeconds = 3600.0;
constexpr double kRockUnderWater = 2700.0;
constexpr double kWater = 1000.0;
// The largest drop that falls through air in one piece: Villermaux & Bossa (2009), Nature Physics 5, 697-702.
constexpr double kDropM = 0.006;
constexpr double kStefan = 5.67e-8;
constexpr double kGrowth = 0.36;  // gravity-regime crater growth, radius ~ time^0.36
constexpr int kWaves = 96;
constexpr double kMaxGroundM = kPi * kEarthRadiusM;

double airDensity(double altitudeM) { return kAirDensity * std::exp(-altitudeM / kScaleHeightM); }

double terminalSpeed(double diameterM, double densityKgM3)
{
    return std::sqrt(4 * densityKgM3 * diameterM * kGravity / (3 * kAirDensity * kDrag));
}

double smooth(double x)
{
    x = std::clamp(x, 0.0, 1.0);
    return x * x * (3 - 2 * x);
}

// Eq. 21. The coefficient is 1.161 for rock and 1.365 for water.
double transientDiameter(double coefficient, const Scenario &s, double targetDensity, double speed, double sine)
{
    return coefficient * std::cbrt(s.densityKgM3 / targetDensity) * std::pow(s.diameterM, 0.78) * std::pow(speed, 0.44) *
           std::pow(kGravity, -0.22) * std::cbrt(sine);
}

bool isComplex(double transientM) { return transientM > 2560.0; }

// Eqs. 22 and 27
double finalDiameter(double transientM)
{
    if (!isComplex(transientM))
        return 1.25 * transientM;
    return 1000.0 * 1.17 * std::pow(transientM / 1000.0, 1.13) / std::pow(3.2, 0.13);
}

// Glazachev et al. (2021) have one number for comets of 1000 kg/m3 and another for stones of 3320.
double byDensity(const Scenario &s, double comet, double stone)
{
    return comet + std::clamp((s.densityKgM3 - 1000) / 2320, 0.0, 1.0) * (stone - comet);
}

// The blast law of Glazachev et al. (2021). They simulated comets of 1000 kg/m3 and stones of 3320, and go between them
// in a straight line. Outside what they simulated the shape is held where it was; strength and height go on by the law.
BlastSource blastSource(const Scenario &s, double energyJ, double heightM)
{
    const double degrees = std::clamp(s.angleDeg, 15.0, 90.0), angle = degrees * kPi / 180;
    const double sine = std::sin(angle), cosine = std::cos(angle), diameter = std::clamp(s.diameterM, 20.0, 3000.0);
    const double kilotons = energyJ / (kJoulesPerMt / 1000), high = heightM / 1000;
    const auto between = [&s](double comet, double stone) { return byDensity(s, comet, stone); };

    // Bursts in the air, Eqs. 9 to 11. Eq. 9 is printed with a minus, but only a plus gives the ovals of their own
    // figures, which are longest to the sides. See Docs/PHYSICS.md.
    const double airSide = 1 + 0.002 * std::pow(high, 1.16) * std::pow(cosine, 2.7) * std::log(std::max(kilotons, 1.0));
    const double airBack = between(0.19 * std::pow(diameter, 0.4) * std::pow(sine, 0.32), 0.39 * std::pow(s.speedMps / 1000, 0.26) * std::pow(sine, 0.26));
    const double airFront = between(0.5 * std::pow(diameter, 0.1), 0.23 + 0.25 * std::pow(high, 0.37) * std::pow(sine, 0.52));
    // Impacts, Eqs. 12 to 14.
    const double side = between(1.1 * std::pow(sine, -0.34), 0.56 * std::pow(sine, -0.27));
    const double back = between(1.7 * std::pow(sine, -0.54), 0.84 * std::pow(sine, -1.2));
    const double front = between(0.65 + 0.064 * std::pow(sine, -2.8), 0.44 + 0.0083 * std::pow(sine, -3.8));

    // They call heights up to 5 to 7 km neither one nor the other. The straight line between the two is ours.
    const double air = std::clamp(high / 6, 0.0, 1.0);
    BlastSource out;
    out.heightM = heightM;
    out.leastM = s.diameterM / 2;
    out.side = side + air * (airSide - side);
    out.back = back + air * (airBack - back);
    out.front = front + air * (airFront - front);

    // Averaged so that a circle covers as much ground as the oval.
    const auto average = [&out] {
        constexpr int steps = 90;
        double sum = 0;
        for (int i = 0; i < steps; ++i)
            sum += std::pow(out.share(kPi * (i + 0.5) / steps), 2 / kBlastFade);
        return std::pow(sum / steps, kBlastFade / 2);
    };
    // The fits are not round for something that falls straight down, as the authors say themselves. We ease them into a
    // circle over the last 15 degrees.
    if (const double steep = std::clamp((degrees - 75) / 15, 0.0, 1.0); steep > 0)
    {
        const double round = average();
        for (double *way : {&out.side, &out.back, &out.front})
            *way += steep * (round - *way);
    }
    const double mean = average();
    out.side /= mean, out.back /= mean, out.front /= mean;
    out.strengthPa = mean * 101325 * 1e5 * 0.14 * std::pow(kilotons, 0.43) * std::pow(1000.0, -kBlastFade); // Eq. 6
    return out;
}

// How often something with at least this much energy hits Earth, from counts of asteroids by size.
double yearsBetween(double energyJ)
{
    constexpr struct
    {
        double diameterM, years;
    } known[] = {
        {1, 0.023}, {10, 10}, // flashes seen by satellites: Brown et al. (2002, 2013), as quoted in arXiv:1502.03307 and the next
        {100, 1e6 / 72.7}, {140, 1e6 / 46.7}, {300, 1e6 / 16.1}, {1000, 1e6 / 1.51}, // Nesvorny et al. (2024), arXiv:2404.18805, Table 5
        {5000, 1e9 / 24}, {10000, 1e9 / 3}, // Nesvorny et al. (2021), arXiv:2107.03458: 16 to 32 and 2 to 4 in a billion years
    };
    // Straight lines between on log scales, and on beyond the ends. A typical one is taken to have 2600 kg/m3 and 20 km/s.
    const double diameter = std::cbrt(energyJ * 12 / (kPi * 2600 * 20000.0 * 20000.0));
    size_t i = 1;
    while (i + 1 < std::size(known) && diameter > known[i].diameterM)
        ++i;
    const auto &a = known[i - 1], &b = known[i];
    return a.years * std::pow(b.years / a.years, std::log(diameter / a.diameterM) / std::log(b.diameterM / a.diameterM));
}

double shockSpeed(double overpressurePa) // Eq. 63
{
    return kSoundSpeed * std::sqrt(1 + 6 * overpressurePa / (7 * kAmbientPa));
}

// Eqs. 49-52: flight time of ejecta launched at 45 degrees, rearranged so that short ranges do not
// lose precision as the ellipticity approaches -1.
double ejectaFlightSeconds(double distanceM)
{
    const double angle = distanceM / kEarthRadiusM;
    if (angle <= 0)
        return 0;
    if (angle >= kPi / 2)
        return 2 * kEjectaMaxSeconds;
    const double t = std::tan(angle / 2);
    const double x = 2 * t / (1 + t); // ve^2 / (g R)
    const double oneMinusE2 = 0.5 * x * (2 - x);
    const double e = -std::sqrt(1 - oneMinusE2);
    const double onePlusE = oneMinusE2 / (1 - e);
    const double a = x * kEarthRadiusM / (2 * oneMinusE2);
    const double quarter = std::sin(angle / 4);
    const double denominator = onePlusE - 2 * e * quarter * quarter; // 1 + e cos(angle / 2)
    return 2 * std::pow(a, 1.5) / (std::sqrt(kGravity) * kEarthRadiusM) *
           (2 * std::atan(std::sqrt((1 - e) / onePlusE) * std::tan(angle / 4)) -
            e * std::sqrt(oneMinusE2) * std::sin(angle / 2) / denominator);
}

// Below 200 Mt the atmosphere stops ejecta at the edge of the fireball. The paper also puts continuous
// ejecta out to about two crater radii, so that is used as a minimum.
double ejectaLimit(double energyJ, double widthM)
{
    if (energyJ >= kEjectaBreakoutJ)
        return kMaxGroundM / 2;
    return std::max(0.002 * std::cbrt(energyJ), widthM);
}
double ejectaLimit(const Summary &m) { return ejectaLimit(m.groundEnergyJ, m.craterDiameterM.best); }

// How far whatever has a flight this short lands.
double landedBy(double seconds, double limitM)
{
    const double longest = std::min(seconds, kEjectaMaxSeconds);
    if (ejectaFlightSeconds(limitM) <= longest)
        return limitM;
    double low = 0, high = limitM;
    for (int i = 0; i < 40; ++i)
    {
        const double middle = 0.5 * (low + high);
        (ejectaFlightSeconds(middle) <= longest ? low : high) = middle;
    }
    return low;
}

// Position of debris launched at 45 degrees that lands travelM away, seconds after launch: the same
// Keplerian orbit as Eqs. 49-52, solved for the position in between. Returns {ground distance, height}.
std::pair<double, double> ejectaPosition(double travelM, double seconds)
{
    const double angle = travelM / kEarthRadiusM;
    const double flight = ejectaFlightSeconds(travelM);
    if (seconds <= 0 || seconds >= flight)
        return {seconds <= 0 ? 0 : travelM, 0};
    const double t = std::tan(angle / 2);
    const double x = 2 * t / (1 + t);
    const double oneMinusE2 = 0.5 * x * (2 - x);
    const double e = std::sqrt(1 - oneMinusE2);
    const double a = x * kEarthRadiusM / (2 * oneMinusE2);
    // Debris is at the far end of its orbit halfway through the flight.
    const double mean = kPi + std::sqrt(kGravity / a) * kEarthRadiusM / a * (seconds - flight / 2);
    double eccentric = kPi;
    for (int i = 0; i < 30; ++i)
    {
        const double step = (eccentric - e * std::sin(eccentric) - mean) / (1 - e * std::cos(eccentric));
        eccentric -= step;
        if (std::abs(step) < 1e-13)
            break;
    }
    const double past = 2 * std::atan(std::sqrt((1 + e) * (1 + e) / oneMinusE2) * std::tan((eccentric - kPi) / 2 + kPi / 2));
    double turned = (past < 0 ? past + 2 * kPi : past) - kPi + angle / 2;
    turned = std::clamp(turned, 0.0, angle);
    return {turned * kEarthRadiusM, std::max(0.0, a * (1 - e * std::cos(eccentric)) - kEarthRadiusM)};
}

const char *thermalText(double exposure, double energyMt) // Table 1 with Eq. 39
{
    const double scaled = exposure / 1e6 / std::pow(energyMt, 1.0 / 6.0);
    if (scaled >= 1.0) return "Clothing catches fire, and widespread fires start";
    if (scaled >= 0.67) return "Third-degree burns, and plywood catches fire";
    if (scaled >= 0.42) return "Third-degree burns, and grass and paper catch fire";
    if (scaled >= 0.25) return "Second-degree burns, and dry leaves and plants catch fire";
    if (scaled >= 0.13) return "First-degree burns";
    return "No burns expected";
}
} // namespace

// The middle of each row of Table 3, with straight lines between.
double shakingIntensity(double magnitude)
{
    constexpr double from[] = {0.5, 1.5, 2.5, 3.5, 4.5, 5.5, 6.5, 7.5, 8.5, 9.5}, to[] = {1, 1, 1.5, 3.5, 4.5, 6.5, 7.5, 9.5, 10.5, 12};
    if (magnitude <= from[0])
        return to[0];
    for (int i = 1; i < 10; ++i)
        if (magnitude < from[i])
            return to[i - 1] + (to[i] - to[i - 1]) * (magnitude - from[i - 1]) / (from[i] - from[i - 1]);
    return to[9];
}

const char *shakingText(double intensity) // Table 2, by the nearest whole step of the scale
{
    if (intensity >= 11.5) return "Nearly everything is destroyed";
    if (intensity >= 9.5) return "Most brick, stone and framed buildings are destroyed";
    if (intensity >= 8.5) return "Well-built buildings are badly damaged";
    if (intensity >= 7.5) return "Ordinary buildings partly collapse, chimneys fall";
    if (intensity >= 6.5) return "Poorly built houses are badly damaged, others slightly";
    if (intensity >= 5.5) return "Everybody feels it, slight damage";
    if (intensity >= 4.5) return "Nearly everybody feels it, some windows break";
    if (intensity >= 3.5) return "Many people feel it indoors";
    if (intensity >= 2.5) return "Felt indoors, like a passing lorry";
    if (intensity >= 1.5) return "Barely felt";
    return "Not felt";
}

std::string validate(const Scenario &s)
{
    // Written as "not inside" so that NaN is rejected too.
    const auto outside = [](double v, double low, double high) { return !(v >= low && v <= high); };
    if (outside(s.diameterM, 1, 500000)) return "Size must be between 1 m and 500 km.";
    if (outside(s.densityKgM3, 500, 10000)) return "Density must be between 500 and 10,000 kg/m³.";
    if (outside(s.speedMps, 5000, 72000)) return "Speed must be between 5 and 72 km/s.";
    if (outside(s.angleDeg, 5, 90)) return "Angle must be between 5 and 90 degrees.";
    if (outside(s.targetDensityKgM3, 1000, 4000)) return "Density of the ground must be between 1,000 and 4,000 kg/m³.";
    if (outside(s.waterDepthM, 0, 11000)) return "Depth of water must be between 0 m and 11 km.";
    if (outside(s.strengthPa, 0, 1e9)) return "Strength must be between 0 and 1,000 MPa.";
    return {};
}

const std::vector<Preset> &presets()
{
    static const std::vector<Preset> list = {
        // Popova et al. (2013), Science 342, 1069, Table 1.
        {"chelyabinsk", "Chelyabinsk 2013", {19.8, 3300, 19160, 18.3, 2500, 0, 0}, 54.8, 61.1, 283},
        // NASA/TM-220174 (2018), https://ntrs.nasa.gov/citations/20190002302: a stone 50 to 80 m wide, best fit 15 Mt.
        // 35 degrees: https://newsreleases.sandia.gov/?p=102284. Density and speed are ours. It came from between 95
        // degrees, by the burnt trees, and 114, by the fallen ones: https://arxiv.org/abs/2110.15193.
        {"tunguska", "Tunguska 1908", {60, 3000, 20000, 35, 2500, 0, 0}, 60.9, 101.9, 284},
        {"barringer", "Meteor Crater", {40, 8000, 20000, 45, 2500, 0, 0}, 35.0, -111.0},
        {"ries", "Ries", {1750, 2700, 20000, 45, 2750, 0, 0}, 48.9, 10.6},
        {"chicxulub", "Chicxulub", {18000, 2700, 20000, 45, 2750, 0, 0}, 21.4, -89.5},
        // 1 to 2 km across, in Shuvalov & Gersonde (2014). The place is from https://en.wikipedia.org/wiki/Eltanin_impact.
        {"eltanin", "Eltanin, in the sea", {1500, 3300, 20000, 45, 2750, 4500, 0}, -57.783, -90.783},
        // It will miss. Size: 53 to 67 m, https://science.nasa.gov/solar-system/asteroids/2024-yr4-facts. Speed: NASA's
        // Sentry, by way of https://en.wikipedia.org/wiki/2024_YR4, which also has Nigeria on its possible path.
        {"2024yr4", "2024 YR4, had it hit", {60, 2600, 17200, 45, 2500, 0, 0}, 6.45, 3.4},
        {"giant", "500 km giant", {500000, 2700, 20000, 45, 2750, 0, 0}, 25.0, 20.0},
    };
    return list;
}

const std::vector<Material> &materials()
{
    // Densities and speeds suggested by the Earth Impact Effects Program, https://impact.ese.ic.ac.uk/ImpactEarth.
    static const std::vector<Material> list = {
        {"stone", "Stone", "Solid rock, like most asteroids that cross the Earth's path", 3000, 17000},
        {"rubble", "Loose rock", "Loose rubble and dust, full of gaps. Breaks up easily", 1500, 17000},
        {"iron", "Iron", "Rare, dense and tough. Small ones still reach the ground", 8000, 17000},
        {"ice", "Ice", "A comet. Lighter than rock, and much faster than an asteroid", 1000, 51000},
    };
    return list;
}

const Material &madeOf(double densityKgM3)
{
    // The middles between them, as ratios.
    const Material *closest = &materials().front();
    for (const Material &m : materials())
        if (std::abs(std::log(m.densityKgM3 / densityKgM3)) < std::abs(std::log(closest->densityKgM3 / densityKgM3)))
            closest = &m;
    return *closest;
}

Colour glowColour(double temperatureK)
{
    if (temperatureK <= 800)
        return {};
    // Planck's law seen through the CIE 1931 eye response, in linear sRGB relative to red. Fitted between 1200 and
    // 4000 K, where it is within 0.02 of the full calculation.
    const double level = std::min(1.0, (temperatureK - 800) / 2200);
    return {level, level * std::min(1.0, std::exp(0.4844 - 3618.4 / temperatureK)), level * std::min(1.0, std::exp(2.1179 - 12187 / temperatureK))};
}

double cloudSkinTemperature(double insideK, double seconds)
{
    // Radiation works its way out through droplets 0.25 mm across, the size used for the falling debris. If the
    // layer that has cooled is d opacities thick, the surface sends out sigma T^4 / (1 + 3/4 d), and that pays for
    // the heat the layer has lost. Solving for d gives the line below. On average the layer has lost 0.3 of what
    // it held, which matches a full solution (see the tests).
    constexpr double kOpacity = 1.5 / (2700 * 250e-6); // m2/kg, the droplets' shadow
    constexpr double kHeat = 1200;                     // J/kg/K
    const double seenK = std::min(insideK, kRockVapourK);
    const double lost = kHeat * (0.3 * seenK + (insideK - seenK)); // J/kg
    return seenK * std::pow(1 + 1.5 * kOpacity * kStefan * std::pow(seenK, 4) * std::max(0.0, seconds) / lost, -0.125);
}

double blastWind(double pa) // Eq. 59
{
    return 5 * pa / (7 * kAmbientPa) * kSoundSpeed / std::sqrt(1 + 6 * pa / (7 * kAmbientPa));
}

const char *blastDamage(double pa) // Table 4, with the two lowest levels from Gi et al. (2018), arXiv:1802.07299
{
    if (pa >= 426000) return "Vehicles thrown and crushed, with almost nothing left standing";
    if (pa >= 273000) return "Steel-framed office buildings close to collapse, and vehicles overturned";
    if (pa >= 121000) return "Steel road bridges collapse";
    if (pa >= 42600) return "Multi-storey brick buildings collapse";
    if (pa >= 26800) return "Wood-framed buildings collapse, and up to 90% of trees are blown down";
    if (pa >= 22900) return "Roofs and inside walls of wood-framed buildings give way";
    if (pa >= 6900) return "Most windows shatter";
    if (pa >= 3000) return "Many windows break";
    if (pa >= kWindowBreakPa) return "Some windows break";
    return "No damage to buildings expected";
}

std::optional<double> secondsToBurn(double fluxWm2)
{
    // Second-degree burns to bare skin: FEMA, US DOT & US EPA (1988), Handbook of Chemical Hazard Analysis Procedures,
    // as given by NOAA, https://response.restoration.noaa.gov/node/370. Straight lines between on log scales.
    // It leaves out that the body gets rid of a little heat as fast as it comes: its first rows would have sunshine blister skin in
    // 11 minutes. So towards what can be stood for a long time it takes longer. How that sets in is ours: with the sixth power, which
    // adds half at 3 kW/m2, 6% at 4 and next to nothing above.
    constexpr double flux[] = {2e3, 3e3, 4e3, 5e3, 6e3, 8e3, 10e3, 12e3}, seconds[] = {187, 92, 57, 40, 30, 20, 14, 11};
    if (fluxWm2 <= kBearableWm2)
        return std::nullopt;
    for (int i = 1; i < 8; ++i)
        if (fluxWm2 < flux[i])
            return seconds[i - 1] / (1 - std::pow(kBearableWm2 / fluxWm2, 6)) * std::pow(seconds[i] / seconds[i - 1], std::log(fluxWm2 / flux[i - 1]) / std::log(flux[i] / flux[i - 1]));
    // The table ends here. Less heat has time to drain away inwards in a shorter time, so it takes no more heat than in
    // the last row, and this is the longest that it can take.
    return seconds[7] * flux[7] / fluxWm2;
}

const char *toString(Outcome outcome) { return outcome == Outcome::Airburst ? "airburst" : "crater"; }

Simulation::Simulation(const Scenario &scenario) : m_scenario(scenario)
{
    m_sinAngle = std::sin(m_scenario.angleDeg * kPi / 180);
    m_summary.massKg = m_scenario.densityKgM3 * kPi / 6 * std::pow(m_scenario.diameterM, 3);
    m_summary.entryEnergyJ = 0.5 * m_summary.massKg * m_scenario.speedMps * m_scenario.speedMps;
    m_summary.entryEnergyMt = m_summary.entryEnergyJ / kJoulesPerMt;
    // 5.148e18 kg of air (Trenberth & Smith 2005, J. Climate 18, 864) at 1005 J/kg/K.
    m_summary.mostAirWarmingK = m_summary.entryEnergyJ / (5.148e18 * 1005);
    m_summary.recurrenceYears = yearsBetween(m_summary.entryEnergyJ);

    solveEntry();
    solveBlast();
    if (m_summary.outcome == Outcome::Crater)
    {
        solveCrater();
        solveFireballAndShaking();
        buildCollapseWaves();
        buildDebris();
    }
    buildEntryTable();
    aim();
    buildBlastTable();
    addNotes();
}

void Simulation::solveEntry()
{
    const Scenario &s = m_scenario;
    m_summary.strengthPa = s.strengthPa > 0 ? s.strengthPa : std::pow(10, 2.107 + 0.0624 * std::sqrt(s.densityKgM3)); // Eq. 9
    m_modelEntry = s.diameterM < kEntryDiameterLimitM;

    if (m_modelEntry)
    {
        // Eqs. 11 and 12
        const double ram = kAirDensity * s.speedMps * s.speedMps;
        const double survival = 4.07 * kDrag * kScaleHeightM * m_summary.strengthPa /
                                (s.densityKgM3 * s.diameterM * s.speedMps * s.speedMps * m_sinAngle);
        if (survival < 1)
        {
            const double altitude = -kScaleHeightM * (std::log(m_summary.strengthPa / ram) + 1.308 - 0.314 * survival -
                                                      1.303 * std::sqrt(1 - survival));
            if (altitude > 0)
            {
                m_summary.breaksUp = true;
                m_summary.breakupAltitudeM = altitude;
                m_dispersionM = s.diameterM * m_sinAngle * std::sqrt(s.densityKgM3 / (kDrag * airDensity(altitude))); // Eq. 16
                const double burst = altitude - 2 * kScaleHeightM *
                                                    std::log(1 + m_dispersionM / (2 * kScaleHeightM) *
                                                                     std::sqrt(kPancake * kPancake - 1)); // Eq. 18
                if (burst > 0)
                {
                    m_summary.outcome = Outcome::Airburst;
                    m_summary.burstAltitudeM = burst;
                }
            }
        }
    }

    m_summary.finalSpeedMps = speedAt(m_summary.burstAltitudeM);
    if (m_summary.outcome == Outcome::Airburst)
        return;
    m_summary.surfaceEnergyJ = 0.5 * m_summary.massKg * m_summary.finalSpeedMps * m_summary.finalSpeedMps;
}

double Simulation::widthAt(double altitudeM) const
{
    const double d = m_scenario.diameterM;
    if (!m_summary.breaksUp || altitudeM >= m_summary.breakupAltitudeM)
        return d;
    const double z = std::max(altitudeM, m_summary.burstAltitudeM);
    const double spread = 2 * kScaleHeightM / m_dispersionM *
                          (std::exp((m_summary.breakupAltitudeM - z) / (2 * kScaleHeightM)) - 1);
    return d * std::sqrt(1 + spread * spread); // Eq. 15
}

double Simulation::speedAt(double altitudeM) const
{
    const Scenario &s = m_scenario;
    if (!m_modelEntry)
        return s.speedMps;

    const auto intact = [&](double z) { // Eq. 8
        return s.speedMps *
               std::exp(-3 * airDensity(z) * kDrag * kScaleHeightM / (4 * s.densityKgM3 * s.diameterM * m_sinAngle));
    };
    if (!m_summary.breaksUp)
        return std::max(intact(altitudeM), std::min(s.speedMps, terminalSpeed(s.diameterM, s.densityKgM3)));

    const double top = m_summary.breakupAltitudeM;
    if (altitudeM >= top)
        return intact(altitudeM);

    // Eq. 17. The integral is evaluated exactly at any altitude with q = exp((top - z) / 2H). At the
    // ground this equals Eq. 20 once its misprint is corrected; see Docs/PHYSICS.md.
    const double z = std::max(altitudeM, m_summary.burstAltitudeM);
    const double q = std::exp((top - z) / (2 * kScaleHeightM));
    const double k = 2 * kScaleHeightM / m_dispersionM;
    double integral = 2 * kScaleHeightM * s.diameterM * s.diameterM *
                      ((q * q - 1) / 2 + k * k * (std::pow(q, 4) / 4 - 2 * std::pow(q, 3) / 3 + q * q / 2 - 1.0 / 12));
    if (altitudeM < z) // after the burst the debris keeps its final width
    {
        const double w = widthAt(z);
        integral += w * w * kScaleHeightM * (std::exp((top - altitudeM) / kScaleHeightM) - q * q);
    }
    return intact(top) *
           std::exp(-0.75 * kDrag * airDensity(top) * integral / (s.densityKgM3 * std::pow(s.diameterM, 3) * m_sinAngle));
}

void Simulation::solveCrater()
{
    const Scenario &s = m_scenario;
    Summary &m = m_summary;

    double speed = m.finalSpeedMps;
    double target = s.targetDensityKgM3;
    if (s.waterDepthM > 0)
    {
        m.waterCraterDiameterM = transientDiameter(1.365, s, kWater, speed, m_sinAngle);
        // A crater is dug out of the uppermost third of its depth, and that third is a tenth of its width: Melosh (1989),
        // Impact Cratering.
        if (s.waterDepthM >= 0.1 * m.waterCraterDiameterM)
            m_splash = std::make_shared<const Splash>(m.waterCraterDiameterM, s.waterDepthM);
        speed *= std::exp(-3 * 1000 * 0.877 * s.waterDepthM / (2 * s.densityKgM3 * s.diameterM * m_sinAngle)); // Eq. 65
        target = kRockUnderWater;
    }
    m.groundEnergyJ = 0.5 * m.massKg * speed * speed;

    // The paper gives 0.8 to 1.5 as the plausible range of the 1.161 coefficient.
    m.transientDiameterM = {transientDiameter(0.8, s, target, speed, m_sinAngle),
                            transientDiameter(1.161, s, target, speed, m_sinAngle),
                            transientDiameter(1.5, s, target, speed, m_sinAngle)};
    m.craterDiameterM = {finalDiameter(m.transientDiameterM.low), finalDiameter(m.transientDiameterM.best),
                         finalDiameter(m.transientDiameterM.high)};
    const double dtc = m.transientDiameterM.best;
    const double dfr = m.craterDiameterM.best;
    if (!(dtc > 0))
        return;

    m.complexCrater = isComplex(dtc);
    m.transientDepthM = dtc / (2 * std::sqrt(2.0));             // Eq. 25
    m.rimHeightM = 0.07 * std::pow(dtc, 4) / std::pow(dfr, 3);  // Eq. 48
    if (m.complexCrater)
        m.craterDepthM = 1000 * 0.4 * std::pow(dfr / 1000, 0.3); // Eq. 28
    else
    {
        const double breccia = 0.032 * std::pow(dfr, 3);                                                         // Eq. 23
        const double lens = 2.8 * breccia * (m.transientDepthM + m.rimHeightM) / (m.transientDepthM * dfr * dfr); // Eq. 24
        m.craterDepthM = m.transientDepthM + m.rimHeightM - lens;                                                // Eq. 26
    }
    if (speed >= 12000)
        m.meltVolumeM3 = 8.9e-12 * m.groundEnergyJ * m_sinAngle; // Eq. 30
    m.craterField = m.breaksUp && widthAt(0) / m_sinAngle >= dtc;

    // Free-fall time over the depth of the transient cavity: the natural timescale of gravity-driven
    // excavation and collapse. Not from the paper.
    m.excavationSeconds = std::sqrt(2 * m.transientDepthM / kGravity);
    m.settledSeconds = 5 * m.excavationSeconds;
}

void Simulation::solveFireballAndShaking()
{
    Summary &m = m_summary;
    if (m.finalSpeedMps >= kFireballMinSpeed)
    {
        m.fireballRadiusM = 0.002 * std::cbrt(m.surfaceEnergyJ);     // Eq. 32
        m.fireballPeakSeconds = m.fireballRadiusM / m.finalSpeedMps; // Eq. 33
        m.irradiationSeconds = 3e-3 * m.surfaceEnergyJ /
                               (2 * kPi * m.fireballRadiusM * m.fireballRadiusM * kStefan * std::pow(3000.0, 4)); // Eq. 35
    }

    // Eq. 40 assumes 1e-4 of the energy becomes seismic waves; the paper's range is 1e-5 to 1e-3.
    const double magnitude = m.groundEnergyJ > 0 ? 0.67 * std::log10(m.groundEnergyJ) - 5.87 : 0;
    m.hasSeismic = magnitude > 0;
    if (m.hasSeismic)
        m.seismicMagnitude = {std::max(0.0, magnitude - 0.67), magnitude, magnitude + 0.67};
}

void Simulation::buildEntryTable()
{
    const double bottom = m_summary.burstAltitudeM;
    const double top = std::max(100000.0, m_summary.breakupAltitudeM + 20000.0);
    constexpr int steps = 600;
    m_entry.resize(steps + 1);

    double time = 0;
    double lastSlowness = 0;
    for (int i = steps; i >= 0; --i)
    {
        EntryPoint &p = m_entry[static_cast<size_t>(i)];
        p.altitudeM = bottom + (top - bottom) * (steps - i) / steps;
        p.speedMps = speedAt(p.altitudeM);
        p.widthM = widthAt(p.altitudeM);
        p.energyJ = 0.5 * m_summary.massKg * p.speedMps * p.speedMps;
        if (m_modelEntry)
            p.depositionJPerM = 2 * p.energyJ * 3 * airDensity(p.altitudeM) * kDrag * p.widthM * p.widthM /
                                (4 * m_scenario.densityKgM3 * std::pow(m_scenario.diameterM, 3) * m_sinAngle);
        const double slowness = 1 / (p.speedMps * m_sinAngle);
        if (i < steps)
            time -= (top - bottom) / steps * 0.5 * (slowness + lastSlowness);
        p.timeSeconds = time;
        lastSlowness = slowness;
    }
}

// Lines the path up with ground zero.
void Simulation::aim()
{
    const double tangent = std::tan(m_scenario.angleDeg * kPi / 180);
    for (EntryPoint &p : m_entry)
        p.downrangeM = p.altitudeM / tangent - m_summary.blastShortM;
}

void Simulation::use(std::shared_ptr<const BlastMap> blast)
{
    m_map = std::move(blast);
    if (m_map)
        m_summary.blastShortM = m_map->shortM();
    aim();
}

double BlastSource::share(double bearing) const
{
    const double along = std::cos(bearing), across = std::sin(bearing), way = along > 0 ? front : back;
    return side * way / std::hypot(side * along, way * across);
}

double BlastSource::pressure(double distanceM, double share) const
{
    return share * strengthPa * std::pow(std::max(std::hypot(distanceM, heightM), leastM) / 1000, -kBlastFade);
}

double BlastSource::reach(double pressurePa, double share) const
{
    const double away = 1000 * std::pow(share * strengthPa / pressurePa, 1 / kBlastFade);
    return away <= std::max(heightM, leastM) ? 0 : std::min(std::sqrt(away * away - heightM * heightM), kMaxGroundM);
}

void Simulation::solveBlast()
{
    const Scenario &s = m_scenario;
    // Eq. 1, the height from which the blast of the whole flight seems to come. It is printed with an air density of
    // 1290 kg/m3 where 1.29 is meant. See Docs/PHYSICS.md.
    constexpr double scale = 7500;
    m_summary.blastAltitudeM = std::max(0.0, scale - 1.3 * scale * std::log(s.diameterM * m_sinAngle / scale * std::pow(s.densityKgM3 / 1.29, 2.0 / 3.0)));
    m_blast = blastSource(s, m_summary.entryEnergyJ, m_summary.blastAltitudeM);
    if (m_summary.outcome == Outcome::Airburst) // Eq. 7
        m_summary.blastShortM = 1000 * byDensity(s, 0.57, 0.69) * std::pow(m_summary.blastAltitudeM / 1000, 1.3) * std::pow(1 / std::tan(s.angleDeg * kPi / 180), 0.71);
    // They had neither iron nor anything else that gets through although most of its energy stays in the air. What does
    // reach the ground makes a blast of its own there, and at every place we take the stronger of the two.
    if (m_summary.surfaceEnergyJ > 0)
        m_groundBlast = blastSource(s, m_summary.surfaceEnergyJ, 0);
}

double Simulation::overpressureAt(double distanceM, Bearing bearing) const
{
    if (m_map)
        return bearing ? m_map->at(distanceM, *bearing).overpressurePa : m_map->overpressure(distanceM);
    return std::max(m_blast.pressure(distanceM, bearing ? m_blast.share(*bearing) : 1),
                    m_groundBlast.pressure(distanceM, bearing ? m_groundBlast.share(*bearing) : 1));
}

bool Simulation::heardAt(double distanceM, Bearing bearing) const
{
    return std::max(m_blast.pressure(distanceM, bearing ? m_blast.share(*bearing) : 1),
                    m_groundBlast.pressure(distanceM, bearing ? m_groundBlast.share(*bearing) : 1)) >= kHeardPa;
}

double Simulation::windAt(double distanceM, Bearing bearing) const
{
    if (m_map && bearing)
        return m_map->at(distanceM, *bearing).windMps;
    return blastWind(overpressureAt(distanceM, bearing));
}

double Simulation::radiusOfOverpressure(double pressurePa, Bearing bearing) const
{
    if (m_map)
        return bearing ? m_map->reach(pressurePa, *bearing) : m_map->reach(pressurePa);
    return std::max(m_blast.reach(pressurePa, bearing ? m_blast.share(*bearing) : 1),
                    m_groundBlast.reach(pressurePa, bearing ? m_groundBlast.share(*bearing) : 1));
}

// How long the shock takes from its source. Collins et al. (2005) Eqs. 62 and 63, integrated instead of assuming the
// speed of sound, because strong shocks outrun it. After an impact it runs along the ground.
void Simulation::buildBlastTable()
{
    constexpr int steps = 600;
    m_blastRadius.reserve(steps + 1);
    m_blastTime.reserve(steps + 1);
    m_blastRadius.push_back(0);
    m_blastTime.push_back(0);
    const bool burst = m_summary.outcome == Outcome::Airburst;
    const double ratio = std::pow(kMaxGroundM + m_blast.heightM, 1.0 / (steps - 1));
    double r = 1;
    for (int i = 0; i < steps; ++i, r *= ratio)
    {
        const double last = m_blastRadius.back(), middle = 0.5 * (r + last);
        const double pressure = burst ? m_blast.strengthPa * std::pow(std::max(middle, m_blast.leastM) / 1000, -kBlastFade) : overpressureAt(middle);
        m_blastTime.push_back(m_blastTime.back() + (r - last) / shockSpeed(pressure));
        m_blastRadius.push_back(r);
    }
}

double Simulation::blastArrival(double distanceM, Bearing bearing) const
{
    if (m_map)
        return bearing ? m_map->at(distanceM, *bearing).arrivalSeconds : m_map->arrival(distanceM);
    const double away = m_summary.outcome == Outcome::Airburst ? std::hypot(distanceM, m_blast.heightM) : distanceM;
    const auto it = std::upper_bound(m_blastRadius.begin(), m_blastRadius.end(), away);
    if (it == m_blastRadius.end())
        return m_blastTime.back();
    const size_t i = static_cast<size_t>(it - m_blastRadius.begin());
    const double f = (away - m_blastRadius[i - 1]) / (m_blastRadius[i] - m_blastRadius[i - 1]);
    return m_blastTime[i - 1] + f * (m_blastTime[i] - m_blastTime[i - 1]);
}

Effects Simulation::effectsAt(double distanceM, Bearing bearing) const
{
    const Summary &m = m_summary;
    Effects e;
    const double r = std::clamp(distanceM, 0.0, kMaxGroundM);
    const double angle = r / kEarthRadiusM;
    e.distanceM = r;
    e.insideCrater = r < m.craterDiameterM.best / 2;

    e.overpressurePa = overpressureAt(r, bearing);
    e.windMps = windAt(r, bearing);
    e.blastArrivalSeconds = blastArrival(r, bearing);
    e.blastDamage = blastDamage(e.overpressurePa);

    e.thermalDamage = "No fireball modelled";
    if (m.fireballRadiusM > 0)
    {
        const double hidden = (1 - std::cos(angle)) * kEarthRadiusM / m.fireballRadiusM; // Eq. 37
        double visible = 0;
        if (hidden < 1) // Eq. 36
        {
            const double half = std::acos(hidden);
            visible = 2 / kPi * (half - hidden * std::sin(half));
        }
        const double reach = std::max(r, m.fireballRadiusM);
        const double perEfficiency = visible * m.surfaceEnergyJ / (2 * kPi * reach * reach); // Eq. 34
        e.thermalExposureJm2 = {1e-4 * perEfficiency, 3e-3 * perEfficiency, 1e-2 * perEfficiency};
        e.thermalDamage = r <= m.fireballRadiusM
                              ? "Inside the fireball: everything incinerated"
                              : thermalText(e.thermalExposureJm2.best, m.surfaceEnergyJ / kJoulesPerMt);
    }

    e.shaking = "No ground shaking modelled";
    if (m.hasSeismic)
    {
        const double km = r / 1000;
        double magnitude = m.seismicMagnitude.best; // Eq. 41
        if (km < 60)
            magnitude -= 0.0238 * km;
        else if (km < 700)
            magnitude -= 0.0048 * km + 1.1644;
        else
            magnitude -= 1.66 * std::log10(angle) + 6.399;
        e.effectiveMagnitude = std::max(0.0, magnitude);
        e.seismicArrivalSeconds = r / kSeismicSpeed; // Eq. 42
        // Worden et al. (2012), Bull. Seismol. Soc. Am. 102(1), 204-221, turned round. They had little data above
        // intensity 9, so stronger shaking is an extrapolation.
        const double i = e.shakingIntensity = shakingIntensity(e.effectiveMagnitude);
        e.shaking = shakingText(i);
        e.groundAccelerationMps2 = 0.01 * std::pow(10, i < 4.22 ? (i - 1.78) / 1.55 : (i + 1.60) / 3.70);
        e.groundSpeedMps = 0.01 * std::pow(10, i < 4.56 ? (i - 3.78) / 1.47 : (i - 2.89) / 3.16);
    }

    const double rim = m.craterDiameterM.best / 2;
    if (rim > 0 && r >= rim)
    {
        const double flight = ejectaFlightSeconds(r);
        if (r <= ejectaLimit(m) && flight <= kEjectaMaxSeconds)
        {
            // Eq. 47, which is meant for a flat Earth. On the globe the same rock lands on less ground, the more so the further it flies.
            e.ejectaThicknessM = std::pow(m.transientDiameterM.best, 4) / (112 * std::pow(r, 3)) * angle / std::sin(angle);
            e.ejectaArrivalSeconds = flight;
            if (r >= 2 * rim) // Eq. 53
                e.ejectaFragmentM = 2400 * std::pow(rim / 1000, -1.62) * std::pow(rim / r, 2.65);
        }
        if (m_sky)
        {
            const Outlook o = m_sky->at(r);
            e.airWarmingK = std::max(0.0, o.airK.value - kCalmAirK), e.airWarmestSeconds = o.airK.seconds;
            e.skyFluxWm2 = o.groundFluxWm2.value, e.skyFluxSeconds = o.groundFluxWm2.seconds, e.skyHeatJm2 = o.groundHeatJm2;
            if (e.ejectaThicknessM == 0 && o.rockKgM2 > 0) // the paper stops at an hour of flight
                e.ejectaThicknessM = o.rockKgM2 / (m_scenario.waterDepthM > 0 ? kRockUnderWater : m_scenario.targetDensityKgM3), e.ejectaArrivalSeconds = m_sky->flightSeconds(r);
        }
    }
    return e;
}

// Brown et al. (2002), Nature 420, 294: E = 8.2508 E0^0.885, both in kilotons, for the energy E of a fireball of which E0 leaves as light.
// It comes from fireballs up to some kilotons. Larger ones are given no more than the third that a nuclear explosion sends out as heat.
static double lightShare(double joules)
{
    const double kt = joules / (kJoulesPerMt / 1000);
    return kt <= 0 ? 0 : std::min(std::pow(kt / 8.2508, 1 / 0.885) / kt, 1.0 / 3);
}

double Simulation::Shine::wattsPerM2(double metresAway) const { return watts / (4 * kPi * metresAway * metresAway); }

Simulation::Shine Simulation::shineAt(double timeSeconds) const
{
    const EntryPoint p = frameAt(std::min(timeSeconds, 0.0)).impactor;
    Shine s{0, p.altitudeM, p.downrangeM};
    const double all = m_entry.front().energyJ, perM = p.depositionJPerM * m_sinAngle;
    if (!m_modelEntry || perM <= 0)
        return s;
    double watts = perM * p.speedMps;
    if (timeSeconds > 0)
    {
        if (m_summary.outcome != Outcome::Airburst)
            return s;
        // What is left after the burst goes over the same stretch as at that moment, so its speed falls by the root of that.
        const double stretch = p.energyJ / perM, way = 2 * stretch * std::log(1 + p.speedMps * timeSeconds / (2 * stretch));
        watts *= std::exp(-1.5 * way / stretch);
        s.altitudeM -= way * m_sinAngle;
        s.downrangeM -= way * std::cos(m_scenario.angleDeg * kPi / 180);
        if (s.altitudeM <= 0)
            return {};
    }
    s.watts = watts * lightShare(all);
    return s;
}

std::vector<Simulation::Wake> Simulation::wake() const
{
    std::vector<Wake> out;
    const double all = m_entry.front().energyJ, mass = 2 * all / (m_entry.front().speedMps * m_entry.front().speedMps), warms = 1 - lightShare(all);
    const auto add = [&](double t, double altitude, double downrange, double perM, double wide) {
        // Air that takes up this much heat at the same pressure grows by (gamma - 1) / gamma E / p.
        const double pressure = 101325 * std::exp(-altitude / kScaleHeightM), square = 0.4 / 1.4 * warms * perM / pressure;
        out.push_back({t, altitude, downrange, perM, warms * perM, std::sqrt(square / kPi), mass * perM / all, wide});
    };
    if (!m_modelEntry)
        return out;
    for (const EntryPoint &p : m_entry)
        if (p.depositionJPerM > 0 && p.altitudeM < 70e3)
            add(p.timeSeconds, p.altitudeM, p.downrangeM, p.depositionJPerM * m_sinAngle, p.widthM);
    if (out.empty() || m_summary.outcome != Outcome::Airburst)
        return out;
    const EntryPoint &last = m_entry.back();
    const double perM = last.depositionJPerM * m_sinAngle, stretch = last.energyJ / perM;
    for (int i = 1; i <= 44; ++i) // until there is hardly any left
    {
        const double way = stretch * 0.125 * i, altitude = last.altitudeM - way * m_sinAngle;
        if (altitude <= 0)
            break;
        add((std::exp(way / (2 * stretch)) - 1) * 2 * stretch / last.speedMps, altitude, last.downrangeM - way * std::cos(m_scenario.angleDeg * kPi / 180), perM * std::exp(-way / stretch), last.widthM);
    }
    return out;
}

Frame Simulation::frameAt(double timeSeconds) const
{
    const Summary &m = m_summary;
    Frame f;
    f.timeSeconds = timeSeconds;

    const EntryPoint &first = m_entry.front();
    if (timeSeconds >= 0)
        f.impactor = m_entry.back();
    else if (timeSeconds <= first.timeSeconds)
    {
        f.impactor = first;
        const double back = (first.timeSeconds - timeSeconds) * first.speedMps;
        f.impactor.altitudeM += back * m_sinAngle;
        f.impactor.downrangeM += back * std::cos(m_scenario.angleDeg * kPi / 180);
        f.impactor.depositionJPerM = 0;
    }
    else
    {
        const auto it = std::upper_bound(m_entry.begin(), m_entry.end(), timeSeconds,
                                         [](double t, const EntryPoint &p) { return t < p.timeSeconds; });
        const EntryPoint &b = *it;
        const EntryPoint &a = *std::prev(it);
        const double u = (timeSeconds - a.timeSeconds) / (b.timeSeconds - a.timeSeconds);
        const auto mix = [u](double x, double y) { return x + u * (y - x); };
        f.impactor = {timeSeconds,
                      mix(a.altitudeM, b.altitudeM),
                      mix(a.downrangeM, b.downrangeM),
                      mix(a.speedMps, b.speedMps),
                      mix(a.widthM, b.widthM),
                      mix(a.energyJ, b.energyJ),
                      mix(a.depositionJPerM, b.depositionJPerM)};
    }
    f.impactor.timeSeconds = timeSeconds;
    if (timeSeconds <= 0)
        return f;

    f.blastBallM = m_blastRadius.back();
    if (const auto it = std::upper_bound(m_blastTime.begin(), m_blastTime.end(), timeSeconds); it != m_blastTime.end())
    {
        const size_t i = static_cast<size_t>(it - m_blastTime.begin());
        const double u = (timeSeconds - m_blastTime[i - 1]) / (m_blastTime[i] - m_blastTime[i - 1]);
        f.blastBallM = m_blastRadius[i - 1] + u * (m_blastRadius[i] - m_blastRadius[i - 1]);
    }
    const double sourceM = m.outcome == Outcome::Airburst ? m_blast.heightM : 0;
    if (f.blastBallM > sourceM)
        f.blastRadiusM = std::min(std::sqrt(f.blastBallM * f.blastBallM - sourceM * sourceM), kMaxGroundM);
    if (m_map)
    {
        // On the ground the front is where the simulation says. Until it gets there, and overhead, it is drawn as a ball.
        const double touches = m_map->arrival(0);
        double low = 0, high = kMaxGroundM;
        for (int i = 0; i < 50; ++i)
            (m_map->arrival(0.5 * (low + high)) <= timeSeconds ? low : high) = 0.5 * (low + high);
        f.blastRadiusM = low;
        f.blastBallM = timeSeconds < touches ? sourceM * timeSeconds / touches : std::hypot(low, sourceM);
    }

    if (m.hasSeismic)
        f.seismicRadiusM = std::min(kSeismicSpeed * timeSeconds, kMaxGroundM);

    // Density jump across the shock (Rankine-Hugoniot for air).
    const double strength = overpressureAt(f.blastRadiusM) / kAmbientPa;
    f.shockCompression = (7 + 6 * strength) / (7 + strength);

    if (m.fireballRadiusM > 0)
    {
        const double end = m.fireballPeakSeconds + m.irradiationSeconds;
        f.fireballRadiusM = m.fireballRadiusM * std::min(1.0, timeSeconds / m.fireballPeakSeconds);
        f.fireballHeat = timeSeconds <= m.fireballPeakSeconds
                             ? 1.0
                             : std::max(0.0, 1 - (timeSeconds - m.fireballPeakSeconds) / (end - m.fireballPeakSeconds));
    }

    if (f.fireballRadiusM > 0)
    {
        // Eq. 34 against the threshold for dry foliage (Table 1), for the heat delivered so far.
        const double needed = 0.25e6 * std::pow(m.surfaceEnergyJ / kJoulesPerMt, 1.0 / 6.0);
        double low = f.fireballRadiusM, high = kMaxGroundM;
        if (effectsAt(low).thermalExposureJm2.best * (1 - f.fireballHeat) >= needed)
            for (int i = 0; i < 40; ++i)
            {
                const double middle = 0.5 * (low + high);
                (effectsAt(middle).thermalExposureJm2.best * (1 - f.fireballHeat) >= needed ? low : high) = middle;
            }
        f.ignitionRadiusM = low;
    }

    if (m.meltVolumeM3 > 0)
    {
        // Melt skin: heat conducted up from below equals heat radiated away, sigma T^4 = k (T0 - T) / sqrt(pi kappa t).
        const double conduct = 2.0 / std::sqrt(kPi * 1e-6 * timeSeconds);
        double low = 280, high = kMeltK;
        for (int i = 0; i < 40; ++i)
        {
            const double middle = 0.5 * (low + high);
            (kStefan * std::pow(middle, 4) < conduct * (kMeltK - middle) ? low : high) = middle;
        }
        f.meltTemperatureK = low;
    }

    if (m.craterDiameterM.best > 0)
        f.ejectaRadiusM = landedBy(timeSeconds, ejectaLimit(m));
    if (m_splash && timeSeconds > 0)
        f.sprayRadiusM = landedBy(timeSeconds, ejectaLimit(m.surfaceEnergyJ, m.waterCraterDiameterM));
    return f;
}

// Opening cavity: a paraboloid (as Eq. 25 assumes) surrounded by its ejecta apron (Eq. 47).
double Simulation::openingHeight(double r, double growth) const
{
    const double diameter = m_summary.transientDiameterM.best * growth;
    if (r >= diameter / 2)
        return std::pow(diameter, 4) / (112 * std::pow(r, 3));
    const double depth = m_summary.transientDepthM * growth;
    const double x = 2 * r / diameter;
    return -depth + (diameter / 14 + depth) * x * x;
}

double Simulation::settledHeight(double r) const
{
    const Summary &m = m_summary;
    const double rim = m.craterDiameterM.best / 2;
    const double floor = m.rimHeightM - m.craterDepthM;
    if (r >= rim)
        return m.rimHeightM * std::pow(rim / r, 3); // Eq. 47, matched to Eq. 48 at the rim
    const double x = r / rim;
    if (!m.complexCrater)
        return floor + m.craterDepthM * x * x;
    return floor + m.craterDepthM * smooth((x - 0.6) / 0.4) + 0.35 * m.craterDepthM * (1 - smooth(x / 0.2));
}

// Splits the transient cavity into circular waves (a Hankel transform) so that its collapse can be
// evaluated at any moment without stepping through time.
void Simulation::buildCollapseWaves()
{
    if (!m_summary.complexCrater)
        return;
    const double radius = m_summary.transientDiameterM.best / 2;
    m_waveStep = 30 / radius / kWaves;
    m_waveAmplitude.assign(kWaves, 0.0);
    constexpr int samples = 320;
    const double dr = 8 * radius / samples;
    for (int j = 0; j < samples; ++j)
    {
        const double r = (j + 0.5) * dr;
        const double weight = openingHeight(r, 1) * r * dr;
        for (int i = 0; i < kWaves; ++i)
            m_waveAmplitude[static_cast<size_t>(i)] += weight * bessel0((i + 0.5) * m_waveStep * r);
    }
}

// Debris landing at each distance needs a known launch speed (Eq. 52). It is assumed to leave from the edge
// of the growing cavity at the moment the edge moves outwards at the matching speed.
void Simulation::buildDebris()
{
    const Summary &m = m_summary;
    const double cavity = m_splash ? m_splash->radiusM() : m.transientDiameterM.best / 2;
    const double digging = m_splash ? m_splash->openingSeconds() : m.excavationSeconds;
    if (!(cavity > 0) || !(digging > 0))
        return;
    const double cavityVolume = kPi * std::pow(2 * cavity, 3) / (16 * std::sqrt(2.0)); // Eq. 46
    // Out to where the deposit is a millimetre thick (Eq. 47), or where the atmosphere stops it.
    const double thin = std::cbrt(std::pow(2 * cavity, 4) / (112 * 0.001));
    const double inner = cavity * 1.05;
    const double limit = m_splash ? ejectaLimit(m.surfaceEnergyJ, m.waterCraterDiameterM) : ejectaLimit(m);
    const double outer = std::min({thin, limit, kMaxGroundM / 2 * 0.95});
    if (outer <= inner)
        return;

    constexpr int count = 72;
    double previous = inner;
    for (int i = 0; i < count; ++i)
    {
        Parcel p{};
        p.landingM = inner * std::pow(outer / inner, (i + 0.5) / count);
        const double edge = inner * std::pow(outer / inner, (i + 1.0) / count);
        p.volumeM3 = 2 * kPi / 112 * std::pow(2 * cavity, 4) * (1 / previous - 1 / edge); // Eq. 47 over the ring
        previous = edge;
        const double endSpeed = kGrowth * cavity / digging;
        double share = 1; // of the excavation time
        for (int j = 0; j < 20; ++j)
        {
            const double t = std::tan(std::max(1.0, p.landingM - cavity * std::pow(share, kGrowth)) / kEarthRadiusM / 2);
            const double outward = std::sqrt(kGravity * kEarthRadiusM * 2 * t / (1 + t) / 2);
            share = std::min(1.0, std::pow(endSpeed / outward, 1 / (1 - kGrowth)));
        }
        p.launchM = cavity * std::pow(share, kGrowth);
        p.launchSeconds = share * digging;
        p.flightSeconds = ejectaFlightSeconds(p.landingM - p.launchM);
        // Eq. 53, limited to a metre because the law was fitted to large craters only.
        const double rim = m.craterDiameterM.best / 2;
        p.fragmentM = m_splash ? kDropM : std::min(1.0, 2400 * std::pow(rim / 1000, -1.62) * std::pow(rim / std::max(p.landingM, 2 * rim), 2.65));
        // Melt sits closest to the impact, so it leaves first. Heating fades over the next equal volume.
        const double dug = cavityVolume * std::pow(p.launchM / cavity, 3);
        const double heated = m.meltVolumeM3 > 0 && !m_splash ? std::clamp(2 - dug / m.meltVolumeM3, 0.0, 1.0) : 0;
        p.temperatureK = 300 + (kMeltK - 300) * heated;
        m_parcels.push_back(p);
    }
}

std::vector<Debris> Simulation::debrisAt(double timeSeconds) const
{
    std::vector<Debris> out;
    if (timeSeconds <= 0 || m_parcels.empty())
        return out;
    const double density = m_splash ? kWater : m_scenario.waterDepthM > 0 ? kRockUnderWater : m_scenario.targetDensityKgM3;
    std::vector<const Parcel *> flying;
    for (const Parcel &p : m_parcels)
    {
        const double since = timeSeconds - p.launchSeconds;
        if (since < 0 || since > p.flightSeconds)
            continue;
        const auto [travelled, height] = ejectaPosition(p.landingM - p.launchM, since);
        Debris d;
        d.distanceM = p.launchM + travelled;
        d.heightM = height;
        d.launchM = p.launchM;
        out.push_back(d);
        flying.push_back(&p);
    }
    if (out.size() < 2)
        return {};
    for (size_t i = 0; i < out.size(); ++i)
    {
        // Spread each ring's rock over the sheet between its neighbours.
        const Debris &a = out[i > 0 ? i - 1 : 0];
        const Debris &b = out[std::min(i + 1, out.size() - 1)];
        const double width = std::hypot(b.distanceM - a.distanceM, b.heightM - a.heightM) / (i > 0 && i + 1 < out.size() ? 2 : 1);
        const double around = 2 * kPi * kEarthRadiusM * std::sin(out[i].distanceM / kEarthRadiusM);
        const Parcel &p = *flying[i];
        Debris &d = out[i];
        d.massKgM2 = density * p.volumeM3 / std::max(1.0, width * around);
        d.opacity = 1 - std::exp(-1.5 * d.massKgM2 / (density * p.fragmentM)); // spheres of the mean size
        // Radiative cooling: T^-3 grows linearly with time. A thick sheet cools from its two faces, a thin
        // one from every fragment.
        const double capacity = 1000 * std::max(d.massKgM2, density * p.fragmentM / 3);
        const double since = timeSeconds - p.launchSeconds;
        d.temperatureK = std::pow(std::pow(p.temperatureK, -3) + 6 * kStefan * since / capacity, -1.0 / 3);
    }
    return out;
}

std::vector<double> Simulation::groundProfile(const std::vector<double> &distancesM, double timeSeconds) const
{
    const Summary &m = m_summary;
    std::vector<double> out(distancesM.size(), 0.0);
    if (timeSeconds <= 0 || m.outcome == Outcome::Airburst || !(m.craterDiameterM.best > 0))
        return out;

    const double since = timeSeconds - m.excavationSeconds;
    const double growth = std::pow(std::min(1.0, timeSeconds / m.excavationSeconds), kGrowth);
    const double freeze = smooth(since / (m.settledSeconds - m.excavationSeconds));
    const bool flowing = since > 0 && freeze < 1 && !m_waveAmplitude.empty();

    // Deep-water waves: frequency = sqrt(g k). Damping grows with k squared, as viscosity's does, and is
    // set so that the main wave loses about half its height in one period.
    const double radius = m.transientDiameterM.best / 2;
    const double mainWave = 2.405 / radius;
    std::vector<double> wave;
    double takeover = 0;
    if (flowing)
    {
        const double rate = 0.11 * std::sqrt(kGravity * mainWave) / (mainWave * mainWave);
        wave.resize(m_waveAmplitude.size());
        for (size_t i = 0; i < wave.size(); ++i)
        {
            const double k = (static_cast<double>(i) + 0.5) * m_waveStep;
            wave[i] = m_waveAmplitude[i] * std::cos(std::sqrt(kGravity * k) * since) * std::exp(-rate * k * k * since) * k *
                      m_waveStep;
        }
        takeover = smooth(since * std::sqrt(kGravity * mainWave) / 1.5);
    }

    for (size_t n = 0; n < out.size(); ++n)
    {
        const double r = std::max(0.0, distancesM[n]);
        double moving = openingHeight(r, growth);
        const double reach = 1 - smooth((r / radius - 5) / 2); // the transform repeats itself further out
        if (flowing && reach > 0)
        {
            double fluid = 0;
            for (size_t i = 0; i < wave.size(); ++i)
                fluid += wave[i] * bessel0((static_cast<double>(i) + 0.5) * m_waveStep * r);
            moving += (fluid - moving) * takeover * reach;
        }
        out[n] = since <= 0 ? moving : moving + (settledHeight(r) - moving) * freeze;
    }
    return out;
}

double Simulation::groundHeight(double distanceM, double timeSeconds) const
{
    return groundProfile({distanceM}, timeSeconds)[0];
}

void Simulation::addNotes()
{
    Summary &m = m_summary;
    const auto add = [&m](const char *text) { m.notes.emplace_back(text); };
    if (!m_modelEntry)
        add("Asteroids of 1 km or more are assumed to pass through the atmosphere without slowing down.");
    if (m_scenario.diameterM > 50000)
        add("Far beyond the data: the formulas assume a flat Earth and were never tested at this size. The numbers are "
            "very rough estimates only.");
    if (m.fireballRadiusM > 0.25 * kEarthRadiusM)
        add("The fireball formula gives a size close to the Earth itself, where it breaks down, so it is not drawn.");
    if (m.transientDiameterM.best > 1500000)
        add("More rock melts than the crater can hold, so a vast layer of molten rock forms instead of a lasting crater.");
    if (m.outcome == Outcome::Airburst)
    {
        add("Heat and ground shaking from an airburst are not simulated yet, so they are left out.");
        if (speedAt(0) > 0.2 * m_scenario.speedMps)
            add("Borderline case: enough debris may hit the ground fast enough to dig craters too.");
    }
    if (m_scenario.waterDepthM > 0)
        add("Tsunamis are worked out separately, by a model of the oceans. Published estimates of how high they get disagree widely.");
    if (m.craterField)
        add("The fragments are spread wider than the crater they would dig, so expect a field of smaller craters.");
    if (m.outcome == Outcome::Crater && m.transientDiameterM.best < 200)
        add("Below a few hundred metres, the size of the crater depends on how strong the rock is, which these formulas leave out.");
    if (m_scenario.diameterM > 3000)
        add("Blast simulations only cover asteroids up to 3 km wide, so larger sizes are estimates.");
    if (m_scenario.diameterM < 10)
        add("Burning up in the air is not included, which matters for asteroids this small.");
    if (m_scenario.angleDeg < 15)
        add("Very shallow angles are less reliable because the path is treated as a straight line without the Earth's curve.");
}
} // namespace impact
