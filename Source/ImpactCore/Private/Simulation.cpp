#include "ImpactCore/Simulation.h"

#include <algorithm>
#include <cmath>
#include <iterator>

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
constexpr double kSeismicSpeed = 5000.0;
constexpr double kFireballMinSpeed = 15000.0;
constexpr double kEjectaBreakoutJ = 200.0 * kJoulesPerMt;
constexpr double kEjectaMaxSeconds = 3600.0;
constexpr double kRockUnderWater = 2700.0;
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

// Eqs. 54-58 for a 1 kt burst. Distances and heights are already yield-scaled. The second term of the
// airburst peak is the authors' later correction for high bursts (Collins et al. 2016, as given by
// Rumpf et al. 2017, arXiv:1702.05798, Eq. 7). Without it Chelyabinsk would break no windows.
double scaledOverpressure(double r1, double z1)
{
    if (z1 > 0)
    {
        const double machStart = z1 < 550 ? 550 * z1 / (1.2 * (550 - z1)) : kMaxGroundM;
        if (r1 < machStart)
        {
            const double peak = 3.14e11 * std::pow(z1, -2.6) + 1.8e7 * std::pow(z1, -1.13);
            // The fit covers bursts up to 550 m. Above that its decay is too slow, so never let the blast
            // fade more slowly than spherical spreading. Inside the fitted range this changes at most ~6%.
            return peak * std::min(std::exp(-34.87 * std::pow(z1, -1.73) * r1), z1 / std::hypot(z1, r1));
        }
    }
    const double crossover = z1 > 0 ? 289 + 0.65 * z1 : 290;
    return 75000.0 * crossover / (4 * r1) * (1 + 3 * std::pow(crossover / r1, 1.3));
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

const char *blastText(double pa) // Table 4, with the two lowest levels from Gi et al. (2018), arXiv:1802.07299
{
    if (pa >= 426000) return "Vehicles thrown and crushed; almost nothing left standing";
    if (pa >= 273000) return "Steel-framed office buildings close to collapse; vehicles overturned";
    if (pa >= 121000) return "Highway truss bridges collapse";
    if (pa >= 42600) return "Multistorey brick buildings collapse";
    if (pa >= 26800) return "Wood-framed buildings collapse; up to 90% of trees blown down";
    if (pa >= 22900) return "Roofs and interior walls of wood-framed buildings fail";
    if (pa >= 6900) return "Most windows shatter";
    if (pa >= 3000) return "Many windows break";
    if (pa >= kWindowBreakPa) return "Some windows break";
    return "No structural damage expected";
}

const char *thermalText(double exposure, double energyMt) // Table 1 with Eq. 39
{
    const double scaled = exposure / 1e6 / std::pow(energyMt, 1.0 / 6.0);
    if (scaled >= 1.0) return "Clothing ignites; widespread fires";
    if (scaled >= 0.67) return "Plywood ignites; third-degree burns";
    if (scaled >= 0.42) return "Third-degree burns; grass and paper ignite";
    if (scaled >= 0.25) return "Second-degree burns; dry foliage ignites";
    if (scaled >= 0.13) return "First-degree burns";
    return "No burns expected";
}

const char *shakingText(double magnitude) // Tables 2 and 3
{
    if (magnitude >= 9) return "XII: near-total damage";
    if (magnitude >= 8) return "X-XI: most masonry and framed buildings destroyed";
    if (magnitude >= 7) return "IX-X: well-built structures badly damaged";
    if (magnitude >= 6) return "VII-VIII: ordinary buildings damaged, chimneys fall";
    if (magnitude >= 5) return "VI-VII: felt by everyone, slight damage";
    if (magnitude >= 4) return "IV-V: felt widely, windows broken";
    if (magnitude >= 3) return "III-IV: felt indoors";
    if (magnitude >= 2) return "I-II: barely felt";
    return "Not felt";
}
} // namespace

std::string validate(const Scenario &s)
{
    // Written as "not inside" so that NaN is rejected too.
    const auto outside = [](double v, double low, double high) { return !(v >= low && v <= high); };
    if (outside(s.diameterM, 1, 100000)) return "Diameter must be between 1 m and 100 km.";
    if (outside(s.densityKgM3, 500, 10000)) return "Impactor density must be between 500 and 10,000 kg/m3.";
    if (outside(s.speedMps, 5000, 72000)) return "Speed must be between 5 and 72 km/s.";
    if (outside(s.angleDeg, 5, 90)) return "Angle must be between 5 and 90 degrees.";
    if (outside(s.targetDensityKgM3, 1000, 4000)) return "Target density must be between 1,000 and 4,000 kg/m3.";
    if (outside(s.waterDepthM, 0, 11000)) return "Water depth must be between 0 and 11,000 m.";
    if (outside(s.strengthPa, 0, 1e9)) return "Strength must be between 0 and 1,000 MPa.";
    return {};
}

const std::vector<Preset> &presets()
{
    static const std::vector<Preset> list = {
        {"chelyabinsk", "Chelyabinsk 2013", {19.8, 3300, 19160, 18.3, 2500, 0, 0}},
        {"tunguska", "Tunguska 1908", {60, 3000, 15000, 35, 2500, 0, 0}},
        {"barringer", "Meteor Crater", {40, 8000, 20000, 45, 2500, 0, 0}},
        {"ries", "Ries", {1750, 2700, 20000, 45, 2750, 0, 0}},
        {"chicxulub", "Chicxulub", {18000, 2700, 20000, 45, 2750, 0, 0}},
    };
    return list;
}

const char *toString(Outcome outcome) { return outcome == Outcome::Airburst ? "airburst" : "crater"; }

Simulation::Simulation(const Scenario &scenario) : m_scenario(scenario)
{
    m_sinAngle = std::sin(m_scenario.angleDeg * kPi / 180);
    m_summary.massKg = m_scenario.densityKgM3 * kPi / 6 * std::pow(m_scenario.diameterM, 3);
    m_summary.entryEnergyJ = 0.5 * m_summary.massKg * m_scenario.speedMps * m_scenario.speedMps;
    m_summary.entryEnergyMt = m_summary.entryEnergyJ / kJoulesPerMt;
    m_summary.recurrenceYears = 109 * std::pow(m_summary.entryEnergyMt, 0.78); // Eq. 3

    solveEntry();
    if (m_summary.outcome == Outcome::Crater)
    {
        solveCrater();
        solveFireballAndShaking();
    }
    buildEntryTable();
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
    {
        m_summary.blastEnergyJ = m_summary.entryEnergyJ;
        return;
    }
    m_summary.surfaceEnergyJ = 0.5 * m_summary.massKg * m_summary.finalSpeedMps * m_summary.finalSpeedMps;
    m_summary.blastEnergyJ = m_summary.surfaceEnergyJ;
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
        m.waterCraterDiameterM = transientDiameter(1.365, s, 1000, speed, m_sinAngle);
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
                               (2 * kPi * m.fireballRadiusM * m.fireballRadiusM * 5.67e-8 * std::pow(3000.0, 4)); // Eq. 35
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
    const double tangent = std::tan(m_scenario.angleDeg * kPi / 180);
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
        p.downrangeM = p.altitudeM / tangent;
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

double Simulation::overpressureAt(double distanceM) const
{
    // The blast fits have no meaning inside the impactor's own footprint.
    const double r = std::max(distanceM, 0.5 * m_scenario.diameterM);
    const double yield = std::cbrt(m_summary.blastEnergyJ / (kJoulesPerMt / 1000)); // Eq. 57
    return scaledOverpressure(r / yield, m_summary.burstAltitudeM / yield);
}

void Simulation::buildBlastTable()
{
    if (m_summary.outcome == Outcome::Airburst)
        return;
    // Eq. 62, integrated instead of assuming ambient sound speed, because large blasts outrun sound.
    constexpr int steps = 600;
    m_blastRadius.reserve(steps + 1);
    m_blastTime.reserve(steps + 1);
    m_blastRadius.push_back(0);
    m_blastTime.push_back(0);
    const double ratio = std::pow(kMaxGroundM, 1.0 / (steps - 1));
    double r = 1;
    for (int i = 0; i < steps; ++i, r *= ratio)
    {
        const double last = m_blastRadius.back();
        m_blastTime.push_back(m_blastTime.back() + (r - last) / shockSpeed(overpressureAt(0.5 * (r + last))));
        m_blastRadius.push_back(r);
    }
}

double Simulation::blastArrival(double distanceM) const
{
    if (m_summary.outcome == Outcome::Airburst)
        return std::hypot(distanceM, m_summary.burstAltitudeM) / kSoundSpeed;
    const auto it = std::upper_bound(m_blastRadius.begin(), m_blastRadius.end(), distanceM);
    if (it == m_blastRadius.end())
        return m_blastTime.back();
    const size_t i = static_cast<size_t>(it - m_blastRadius.begin());
    const double f = (distanceM - m_blastRadius[i - 1]) / (m_blastRadius[i] - m_blastRadius[i - 1]);
    return m_blastTime[i - 1] + f * (m_blastTime[i] - m_blastTime[i - 1]);
}

double Simulation::radiusOfOverpressure(double pressurePa) const
{
    // Search inwards for the outermost crossing, then refine it.
    constexpr int steps = 400;
    const double ratio = std::pow(kMaxGroundM, 1.0 / steps);
    double outer = kMaxGroundM;
    if (overpressureAt(outer) >= pressurePa)
        return outer;
    double inner = outer;
    do
    {
        outer = inner;
        inner = outer / ratio;
        if (inner < 1)
            return 0;
    } while (overpressureAt(inner) < pressurePa);
    for (int i = 0; i < 50; ++i)
    {
        const double middle = 0.5 * (inner + outer);
        (overpressureAt(middle) >= pressurePa ? inner : outer) = middle;
    }
    return inner;
}

Effects Simulation::effectsAt(double distanceM) const
{
    const Summary &m = m_summary;
    Effects e;
    const double r = std::clamp(distanceM, 0.0, kMaxGroundM);
    const double angle = r / kEarthRadiusM;
    e.distanceM = r;
    e.insideCrater = r < m.craterDiameterM.best / 2;

    e.overpressurePa = overpressureAt(r);
    e.windMps = 5 * e.overpressurePa / (7 * kAmbientPa) * kSoundSpeed /
                std::sqrt(1 + 6 * e.overpressurePa / (7 * kAmbientPa)); // Eq. 59
    e.blastArrivalSeconds = blastArrival(r);
    e.blastDamage = blastText(e.overpressurePa);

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
        e.shaking = shakingText(e.effectiveMagnitude);
    }

    const double rim = m.craterDiameterM.best / 2;
    if (rim > 0 && r >= rim)
    {
        const double flight = ejectaFlightSeconds(r);
        const bool blocked = m.groundEnergyJ < kEjectaBreakoutJ && r > 0.002 * std::cbrt(m.groundEnergyJ);
        if (!blocked && flight <= kEjectaMaxSeconds)
        {
            e.ejectaThicknessM = std::pow(m.transientDiameterM.best, 4) / (112 * std::pow(r, 3)); // Eq. 47
            e.ejectaArrivalSeconds = flight;
            if (r >= 2 * rim) // Eq. 53
                e.ejectaFragmentM = 2400 * std::pow(rim / 1000, -1.62) * std::pow(rim / r, 2.65);
        }
    }
    return e;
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

    if (m.outcome == Outcome::Airburst)
    {
        const double reach = kSoundSpeed * timeSeconds;
        if (reach > m.burstAltitudeM)
            f.blastRadiusM = std::sqrt(reach * reach - m.burstAltitudeM * m.burstAltitudeM);
    }
    else
    {
        const auto it = std::upper_bound(m_blastTime.begin(), m_blastTime.end(), timeSeconds);
        if (it == m_blastTime.end())
            f.blastRadiusM = m_blastRadius.back();
        else
        {
            const size_t i = static_cast<size_t>(it - m_blastTime.begin());
            const double u = (timeSeconds - m_blastTime[i - 1]) / (m_blastTime[i] - m_blastTime[i - 1]);
            f.blastRadiusM = m_blastRadius[i - 1] + u * (m_blastRadius[i] - m_blastRadius[i - 1]);
        }
    }
    f.blastRadiusM = std::min(f.blastRadiusM, kMaxGroundM);

    if (m.hasSeismic)
        f.seismicRadiusM = std::min(kSeismicSpeed * timeSeconds, kMaxGroundM);

    if (m.fireballRadiusM > 0)
    {
        const double end = m.fireballPeakSeconds + m.irradiationSeconds;
        f.fireballRadiusM = m.fireballRadiusM * std::min(1.0, timeSeconds / m.fireballPeakSeconds);
        f.fireballHeat = timeSeconds <= m.fireballPeakSeconds
                             ? 1.0
                             : std::max(0.0, 1 - (timeSeconds - m.fireballPeakSeconds) / (end - m.fireballPeakSeconds));
    }

    if (m.craterDiameterM.best > 0)
    {
        double low = 0;
        double high = m.groundEnergyJ < kEjectaBreakoutJ ? 0.002 * std::cbrt(m.groundEnergyJ) : kMaxGroundM / 2;
        const double limit = std::min(timeSeconds, kEjectaMaxSeconds);
        if (ejectaFlightSeconds(high) > limit)
            for (int i = 0; i < 40; ++i)
            {
                const double middle = 0.5 * (low + high);
                (ejectaFlightSeconds(middle) <= limit ? low : high) = middle;
            }
        else
            low = high;
        f.ejectaRadiusM = low;
    }
    return f;
}

double Simulation::groundHeight(double distanceM, double timeSeconds) const
{
    const Summary &m = m_summary;
    if (timeSeconds <= 0 || m.outcome == Outcome::Airburst || !(m.craterDiameterM.best > 0))
        return 0;
    const double r = std::max(0.0, distanceM);

    // Opening cavity: a paraboloid (as Eq. 25 assumes) with gravity-regime growth, radius ~ t^0.36.
    const double growth = std::pow(std::min(1.0, timeSeconds / m.excavationSeconds), 0.36);
    const double diameter = m.transientDiameterM.best * growth;
    const auto apron = [r](double d) { return std::pow(d, 4) / (112 * std::pow(r, 3)); }; // Eq. 47
    double opening = 0;
    if (r < diameter / 2)
    {
        const double x = 2 * r / diameter;
        opening = -m.transientDepthM * growth + (diameter / 14 + m.transientDepthM * growth) * x * x;
    }
    else
        opening = apron(diameter);
    if (timeSeconds <= m.excavationSeconds)
        return opening;

    const double rim = m.craterDiameterM.best / 2;
    const double floor = m.rimHeightM - m.craterDepthM;
    double settled = 0;
    if (r >= rim)
        settled = m.rimHeightM * std::pow(rim / r, 3); // Eq. 47, matched to Eq. 48 at the rim
    else if (m.complexCrater)
    {
        const double x = r / rim;
        settled = floor + m.craterDepthM * smooth((x - 0.6) / 0.4) + 0.35 * m.craterDepthM * (1 - smooth(x / 0.2));
    }
    else
        settled = floor + m.craterDepthM * (r / rim) * (r / rim);

    const double blend = smooth((timeSeconds - m.excavationSeconds) / (m.settledSeconds - m.excavationSeconds));
    return opening + (settled - opening) * blend;
}

void Simulation::addNotes()
{
    Summary &m = m_summary;
    const auto add = [&m](const char *text) { m.notes.emplace_back(text); };
    if (!m_modelEntry)
        add("Bodies of 1 km or more are assumed to cross the atmosphere without slowing.");
    if (m.outcome == Outcome::Airburst)
    {
        add("Airburst heat and ground shaking are not modelled yet, so they are left blank rather than reported as zero.");
        if (speedAt(0) > 0.2 * m_scenario.speedMps)
            add("Borderline case: enough debris may reach the ground at speed to dig craters as well.");
    }
    if (m_scenario.waterDepthM > 0)
        add("Tsunamis are not modelled: published estimates of impact-generated waves disagree widely.");
    if (m.craterField)
        add("The fragments are spread wider than the crater they would dig, so expect a field of smaller craters.");
    if (m.outcome == Outcome::Crater && m.transientDiameterM.best < 200)
        add("Below a few hundred metres the crater size depends on rock strength, which this scaling ignores.");
    if (m.blastEnergyJ > 1e4 * kJoulesPerMt)
        add("Above 10,000 Mt the blast is probably overestimated by a factor of 2 to 5.");
    if (m_scenario.diameterM < 10)
        add("Ablation is ignored, which matters for bodies this small.");
    if (m_scenario.angleDeg < 15)
        add("Shallow entry is less reliable: the path is treated as a straight line and Earth's curvature is ignored.");
}
} // namespace impact
