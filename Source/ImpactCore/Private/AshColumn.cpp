// Eruption columns. Formulas of others carry their source, and assumptions of our own are marked as such.
//
// [W88] Woods (1988), Bulletin of Volcanology 50, 169: the fluid dynamics and thermodynamics of eruption columns.
// [BW]  Bhamidipati & Woods (2017), Journal of Fluid Mechanics 833: on the dynamics of starting plumes.
#include "ImpactCore/AshColumn.h"

#include "ImpactCore/Shock.h"

#include <algorithm>
#include <cmath>

namespace impact
{
namespace
{
constexpr double kPlumePi = 3.14159265358979323846;
constexpr double kAirGas = 287.05, kSteamGas = 461.5; // J/kg/K
constexpr double kAirHeat = 1005, kSteamHeat = 1850, kRockHeat = 1100;
constexpr double kRockDensity = 2500;
// How fast air comes in from the side, as a share of the speed of the column. It is slower into the jet, times the root of the
// densities. [W88]
constexpr double kDraws = 0.09, kJetDraws = 1.0 / 16;
constexpr double kStep = 20;                          // metres

// A mixture of ash, steam and air, by shares of the weight.
struct Mixture
{
    double ash, water;
    double air() const { return 1 - ash - water; }
    double gas() const { return air() * kAirGas + water * kSteamGas; }
    double heat() const { return air() * kAirHeat + water * kSteamHeat + ash * kRockHeat; }
    double density(double kelvin, double pascal) const { return 1 / (ash / kRockDensity + gas() * kelvin / pascal); }
};
const StillAir &still()
{
    static const StillAir air = StillAir::standard();
    return air;
}
double kelvinOf(double heightM) { return still().pressure(heightM) / (still().density(heightM) * kAirGas); }
} // namespace

// The equations of [W88] for a column that stands still as a whole: air comes in from the side, the weight that is lifted or
// that pulls back changes the speed, and heat is shared with the new air and spent on climbing.
bool AshColumn::rise(Slice foot)
{
    slices.assign(1, foot);
    levelM = topM = 0;
    const double g = still().gravity();
    double z = foot.heightM, mass = foot.kgM3 * foot.upMps * foot.radiusM * foot.radiusM; // over pi, per second
    double push = mass * foot.upMps, heat = mass * Mixture{foot.ash, foot.water}.heat() * foot.kelvin;
    const double ash = mass * foot.ash, water = mass * foot.water;
    bool rose = false;
    for (Slice now = foot; z < 80000;)
    {
        const double outside = still().density(z), draws = rose || now.kgM3 < outside ? kDraws : kJetDraws * std::sqrt(now.kgM3 / outside);
        const double more = 2 * draws * outside * now.upMps * now.radiusM * kStep;
        if (now.kgM3 < outside)
            rose = true;
        else if (rose && levelM <= 0)
            levelM = z;
        push += still().gravity() * (outside - now.kgM3) * now.radiusM * now.radiusM * kStep;
        heat += more * (kAirHeat * kelvinOf(z) + now.upMps * now.upMps / 2) - outside * now.upMps * now.radiusM * now.radiusM * g * kStep;
        mass += more;
        z += kStep;
        if (push <= 0)
            break;
        const Mixture mix{ash / mass, water / mass};
        now.heightM = z, now.ash = mix.ash, now.water = mix.water;
        now.upMps = push / mass, now.kelvin = heat / (mass * mix.heat());
        now.kgM3 = mix.density(now.kelvin, still().pressure(z));
        now.radiusM = std::sqrt(mass / (now.kgM3 * now.upMps));
        if (now.upMps < 1)
            break;
        slices.push_back(now);
    }
    topM = z;
    return rose;
}

AshColumn::AshColumn(double ashKgPerSecond, double flowsM)
{
    if (!(ashKgPerSecond > 0))
        return;
    // Steam and ash that burst from a vent under high pressure go twice as fast as sound does in them, once they have spread out
    // to the pressure of the air: half of that at the vent, and as much again from the pressure there.
    const Mixture magma{1 - kWater, kWater};
    const double all = ashKgPerSecond / magma.ash, ground = still().pressure(0);
    Slice foot{0, 0, 2 * std::sqrt(magma.gas() * kMagmaK), kMagmaK, magma.density(kMagmaK, ground), magma.ash, magma.water};
    foot.radiusM = std::sqrt(all / (kPlumePi * foot.kgM3 * foot.upMps));
    falls = !rise(foot);
    if (falls)
    {
        // The flows draw in air and shed ash until the rest is no heavier than the air above. Only the first is followed here.
        double low = 0, high = 100; // air for each kilogram of magma
        Mixture mix = magma;
        for (int i = 0; i < 50; ++i)
        {
            const double air = (low + high) / 2;
            mix = {magma.ash / (1 + air), magma.water / (1 + air)};
            foot.kelvin = (magma.heat() * kMagmaK + air * kAirHeat * kelvinOf(0)) / (magma.heat() + air * kAirHeat);
            foot.kgM3 = mix.density(foot.kelvin, ground);
            (foot.kgM3 > 0.98 * still().density(0) ? low : high) = air;
        }
        foot.ash = mix.ash, foot.water = mix.water;
        foot.radiusM = std::max(flowsM, 1000.0);
        foot.upMps = all * (1 + low) / (foot.kgM3 * kPlumePi * foot.radiusM * foot.radiusM);
        rise(foot);
    }
    if (levelM <= 0)
        levelM = topM;
    m_seconds.assign(slices.size(), 0);
    // The front of a new column goes 0.6 times as fast as the column behind it. [BW]
    for (std::size_t i = 1; i < slices.size(); ++i)
        m_seconds[i] = m_seconds[i - 1] + (slices[i].heightM - slices[i - 1].heightM) / (0.6 * std::max(slices[i].upMps, 1.0));
}

AshColumn::AshColumn(const Eruption &eruption) : AshColumn(eruption.kgPerSecond(), std::sqrt(eruption.flowsM2().best / kPlumePi)) {}

AshColumn::Slice AshColumn::at(double heightM) const
{
    if (slices.empty())
        return {};
    const double i = std::clamp((heightM - slices.front().heightM) / kStep, 0.0, static_cast<double>(slices.size()) - 1);
    const std::size_t a = static_cast<std::size_t>(i), b = std::min(a + 1, slices.size() - 1);
    const double t = i - static_cast<double>(a);
    const auto mix = [&](double Slice::*what) { return slices[a].*what * (1 - t) + slices[b].*what * t; };
    return {heightM, mix(&Slice::radiusM), mix(&Slice::upMps), mix(&Slice::kelvin), mix(&Slice::kgM3), mix(&Slice::ash), mix(&Slice::water)};
}

double AshColumn::secondsTo(double heightM) const
{
    if (m_seconds.empty())
        return 0;
    const double i = std::clamp(heightM / kStep, 0.0, static_cast<double>(m_seconds.size()) - 1);
    return m_seconds[static_cast<std::size_t>(i)];
}

CloudFilm filmOf(const Eruption &eruption, const AshFall &ash, double latitudeDeg)
{
    const AshColumn plume(eruption);
    const Umbrella flat(eruption, latitudeDeg);
    const double high = eruption.columnM(), tall = high / plume.topM; // drawn to the height that is printed, which is from a law of its own
    const double climbs = plume.secondsTo(plume.topM), ends = flat.seconds;
    // Above the level where the column is as heavy as the air around, only its middle shoots on and falls back, as a dome.
    const AshColumn::Slice widest = plume.at(plume.levelM);
    const auto slice = [&](double z) {
        AshColumn::Slice s = plume.at(z / tall);
        if (const double over = (z / tall - plume.levelM) / std::max(plume.topM - plume.levelM, 1.0); over > 0)
            s.radiusM = widest.radiusM * std::sqrt(std::max(0.0, 1 - over * over)), s.upMps = std::min(s.upMps, widest.upMps);
        return s;
    };
    // Where the front of the column is, or, once the eruption is over, its last bit.
    const auto reached = [&](double seconds) {
        double low = 0, top = plume.topM;
        for (int i = 0; i < 24; ++i)
        {
            const double z = (low + top) / 2;
            (plume.secondsTo(z) < seconds ? low : top) = z;
        }
        return low * tall;
    };

    // The steam freezes on the ash when it gets cold, and goes where that goes.
    const double ice = AshColumn::kWater / (1 - AshColumn::kWater) * CloudFilm::kDropsM2Kg / ash.shadeM2Kg();
    const double lump = std::min(1.2 * widest.radiusM, 0.35 * high);
    constexpr double kWidest = 1500e3; // of a picture. Further out the cloud is as good as flat, and AshFall::veil will do
    CloudFilm film;
    film.power = 0.5;
    // While the column climbs, while the cloud spreads, while the column ends, and until the ash is down.
    constexpr int kClimb = 14, kEnd = 5, kAfter = 9, kSpread = CloudFilm::kFrames - kClimb - kEnd - kAfter;
    std::vector<double> moments;
    for (int i = 0; i < kClimb; ++i)
        moments.push_back(climbs * std::pow(0.03, 1 - i / (kClimb - 1.0)));
    for (int i = 1; i <= kSpread; ++i)
        moments.push_back(climbs * std::pow(std::max(ends, 1.2 * climbs) / climbs, static_cast<double>(i) / kSpread));
    for (int i = 1; i <= kEnd; ++i)
        moments.push_back(moments[kClimb + kSpread - 1] + climbs * i / kEnd);
    const double over = moments.back();
    for (int i = 1; i <= kAfter; ++i)
        moments.push_back(over + 48 * 3600.0 * std::pow(static_cast<double>(i) / kAfter, 2));

    std::vector<float> grains;
    // So few grains left the volcano early on that they show one by one, so each is spread over its neighbours.
    const auto smooth = [&grains](int step, int count, int times) {
        std::vector<float> old;
        for (; times > 0; --times)
        {
            old = grains;
            for (int i = 0; i < static_cast<int>(grains.size()); ++i)
            {
                const int k = i / step % count;
                const std::size_t here = static_cast<std::size_t>(i);
                grains[here] = 0.5F * old[here] + 0.25F * old[k ? here - static_cast<std::size_t>(step) : here] + 0.25F * old[k + 1 < count ? here + static_cast<std::size_t>(step) : here];
            }
        }
    };
    for (const double now : moments)
    {
        const double front = now < climbs ? reached(now) : high, foot = now > ends ? reached(now - ends) : 0, later = std::max(0.0, now - 0.7 * climbs), gone = std::clamp((now - ends) / (6 * 3600), 0.0, 1.0);
        const double spread = std::max(flat.radiusM(later), 1.0), body = std::max(slice(std::min(front, plume.levelM * tall)).radiusM, slice(0).radiusM);
        CloudFilm::Frame f;
        f.seconds = now;
        f.smokeRadiusM = std::min(lump, 1.2 * body), f.smokeMiddleM = front / 2;
        f.topM = 1.12 * std::max(front, 0.02 * high) + 0.3 * f.smokeRadiusM, f.smokeTopM = f.topM;
        f.cloudRadiusM = std::max(spread, body), f.radiusM = std::min(std::max(1.25 * spread, 2.2 * body), kWidest), f.cloudTopM = front;
        f.hottestK = AshColumn::kMagmaK;
        f.cellM = 0.05 * f.smokeRadiusM;
        film.frames.push_back(f);
        ash.side(later, grains);
        const int times = later < 0.05 * ends ? 8 : later < 0.3 * ends ? 4 : 2;
        smooth(1, AshFall::kLevels, times);
        smooth(AshFall::kLevels, AshFall::kRings, std::min(times, 3) - 1);
        const double grows = (flat.radiusM(later + 30) - flat.radiusM(later)) / 30;
        // Meanwhile the winds pull it out of round, so that veil() takes over from the film. How fast is drawn.
        const double pulled = std::clamp((later / ends - 0.12) / 0.33, 0.0, 1.0), taken = pulled * pulled * (3 - 2 * pulled);
        // The flat cloud lies around the height where the ash is as heavy as the air, as thick as its volume makes it. AshFall lets the
        // ash go at every height up to the tip of the column, so what it has within the cloud is pressed together or pulled apart to fit.
        // That the cloud is thickest in the middle, round at its edge, and domed around the tip of the column is drawn.
        const double thick = flat.thicknessM(later), low = std::max(flat.heightM - 0.5 * thick, 0.3 * high);
        const auto lies = [&](double r) {
            const double x = std::min(r / (1.1 * spread), 1.0), half = 0.5 * thick * 1.25 * std::sqrt(1 - x * x), dome = r / std::max(1.6 * widest.radiusM, 0.12 * spread);
            const double up = std::min(flat.heightM + half, high);
            return std::pair<double, double>{std::max(flat.heightM - half, low), up + (front - up) * std::exp(-dome * dome)};
        };
        for (int row = 0; row < CloudFilm::kRows; ++row)
        {
            const double z = f.topM * (row + 0.5) / CloudFilm::kRows;
            const AshColumn::Slice s = slice(z);
            const double air = kelvinOf(z);
            // The front of a new column is round.
            const double cap = std::max(body, 1.0), below = (front - z) / cap;
            const double radius = z > front || z < foot ? 0 : s.radiusM * (below < 1 && front < plume.levelM * tall ? std::sqrt(below * (2 - below)) : 1);
            for (int i = 0; i < CloudFilm::kColumns; ++i)
            {
                const double r = f.radiusM * film.columnAt(i);
                const double soft = 0.12 * s.radiusM + 0.01 * f.radiusM, within = radius > 0 ? std::clamp((radius - r) / soft + 0.5, 0.0, 1.0) : 0;
                // Light stopped in a metre, by the ash of the column and by the grains that have left it.
                // There is so much of it that one sees the first few grains as its edge. They fade in slowly, or that would follow the cells of the film.
                const double column = within * within * within * s.kgM3 * s.ash * ash.shadeM2Kg();
                double loose = 0;
                const auto [bottom, top] = lies(r);
                // Below the cloud what falls from it is as high as it is. Within, `bottom` to `top` stands for `low` to `high`.
                const double press = z < low ? 1 : (high - low) / std::max(top - bottom, 0.03 * high);
                const double level = (z < low ? z : z < bottom ? low : low + (z - bottom) * press) / high * AshFall::kLevels - 0.5;
                const double soft1 = std::max(0.12 * (top - bottom), 0.6 * f.topM / CloudFilm::kRows);
                if (level < AshFall::kLevels - 0.5 && z < front && z < top)
                {
                    const double ring = AshFall::ringAt(r);
                    const int a = std::clamp(static_cast<int>(ring), 0, AshFall::kRings - 2), b = std::clamp(static_cast<int>(level), 0, AshFall::kLevels - 2);
                    const double x = std::clamp(ring - a, 0.0, 1.0), y = std::clamp(level - b, 0.0, 1.0);
                    const auto at = [&](int q, int l) { return static_cast<double>(grains[static_cast<std::size_t>(q * AshFall::kLevels + l)]); };
                    loose = (at(a, b) * (1 - x) + at(a + 1, b) * x) * (1 - y) + (at(a, b + 1) * (1 - x) + at(a + 1, b + 1) * x) * y;
                    loose *= std::min(press, 4.0) * std::clamp((top - z) / soft1, 0.0, 1.0);
                }
                // The film is the same on every side. What the winds have carried out from under the flat cloud is left to AshFall::veil.
                // So is all of it in the hours after the eruption is over.
                // What falls has left the cloud when that was smaller, and half a millimetre of ash falls at some 5 m/s.
                const double was = z < bottom ? std::max(flat.radiusM(std::max(later - (bottom - z) / 5, 0.0)), 1.3 * s.radiusM) : spread;
                loose *= std::clamp((1.15 * was - r) / ((0.15 + 0.8 * gone) * was), 0.0, 1.0) * (1 - gone) * std::exp(-8 * taken);
                const double kelvin = air + within * (s.kelvin - air), dust = std::max(column, loose) * std::clamp((kWidest - r) / (0.2 * kWidest), 0.0, 1.0), frozen = kelvin < 253 ? ice : 0;
                film.matter.push_back({static_cast<float>(dust / CloudFilm::kDustM2Kg), static_cast<float>(dust * frozen / CloudFilm::kDropsM2Kg), 0.0F, static_cast<float>(kelvin)});
                film.motion.push_back({static_cast<float>(r < radius ? 0 : grows * std::min(1.0, r / spread)), static_cast<float>(within * s.upMps), 0.0F, 0.0F});
            }
        }
    }
    return film;
}
} // namespace impact
