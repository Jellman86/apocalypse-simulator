// Sources, by the names used below:
//   [PC] Lonzaga et al. (2022), PCBoom Version 7 Technical Reference, NASA/TM-20220007177. https://ntrs.nasa.gov/citations/20220007177
//        Eq. 28: the front of a shock in real air rises as (1 + tanh(t / T)) / 2. Eq. 29: T = 1 ms for a pound per square foot,
//        and shorter in proportion for stronger ones. Measured on sonic booms and, around ten pounds, on blast waves.
//   [F]  Friedlander, F. G. (1946), Proc. R. Soc. A 186, 322. https://doi.org/10.1098/rspa.1946.0046
//        The usual shape of a blast wave behind its front: (1 - t/L) exp(-t/L).
//   [PL] Plotkin, Maglieri & Sullivan (2005), AIAA-2005-2949. https://ntrs.nasa.gov/citations/20050182123
//        Eq. 1, after Crow (1969): turbulent air adds ripples behind the front that are (tc/t)^(7/12) as strong as the front itself.
//        Crow worked out tc = 0.7 ms. Flights gave 0.2 and 1.2 ms.
//   [S]  Seidman et al. (2017), https://doi.org/10.1177/0194599817715250: wind in an ear, 84.9 dB at 10 miles per hour and
//        120.3 dB at 60.
//   [K]  Krenz et al. (2023), https://doi.org/10.1785/0120220225: ground that moves pushes the air above it with the pressure (density) x
//        (speed of sound) x (speed of the ground), after Cook (1971).
//   [AH] Anderson & Hough (1984), https://doi.org/10.1785/BSSA0740051969: the ground swallows fast shaking as exp(-pi kappa f), with
//        kappa about 0.04 s.
#include "ImpactCore/Sound.h"

#include "ImpactCore/Comet.h"
#include "ImpactCore/Nuclear.h"
#include "ImpactCore/Strike.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace impact
{
namespace
{
constexpr double kPi = std::numbers::pi;
constexpr double kPoundPerFt2 = 47.88;
constexpr double kAirImpedance = 1.225 * 340.3; // of air at the ground, Pa for each m/s
constexpr double kRippleS = 0.7e-3;             // tc of [PL]
constexpr double kLowestHertz = 20;             // that people hear
constexpr double kHeadM = 0.175;                // across

double riseS(double peakPa) { return 1e-3 * kPoundPerFt2 / std::max(peakPa, 1e-3); } // [PC] Eq. 29

// Dice that are the same everywhere. Marsaglia (2003), https://doi.org/10.18637/jss.v008.i14.
struct Dice
{
    uint32_t state = 1;
    double one() // from 0 to 1
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state / 4294967296.0;
    }
    double noise() { return (2 * one() - 1) * 1.7320508; } // as often above as below 0, and 1 strong on average
};

// Lets through what changes more slowly than `hertz`.
struct Slow
{
    double value = 0;
    static double share(double hertz, double rate) { return 1 - std::exp(-2 * kPi * hertz / rate); }
    double next(double in, double s) { return value += s * (in - value); }
};

// Noise that is as strong in every octave. The filter is by Paul Kellet, for 44,100 samples a second; at others it is a little
// off at the lowest tones, which are taken out anyway.
struct Pink
{
    double a = 0, b = 0, c = 0;
    double next(double white)
    {
        a = 0.99765 * a + white * 0.0990460;
        b = 0.96300 * b + white * 0.2965164;
        c = 0.57000 * c + white * 1.0526913;
        return (a + b + c + white * 0.1848) * 0.33568; // which makes it 1 strong
    }
};

// Only what is faster than `hertz` gets through, or only what is slower. Second order, after Butterworth, twice in a row (Linkwitz & Riley).
struct Sieve
{
    struct Once
    {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    };
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    std::array<Once, 2> twice;
    void tune(double hertz, double rate, bool faster)
    {
        const double w = 2 * kPi * std::min(hertz, 0.45 * rate) / rate, alpha = std::sin(w) / std::numbers::sqrt2, k = std::cos(w), a0 = 1 + alpha;
        b0 = (faster ? 1 + k : 1 - k) / 2 / a0, b1 = (faster ? -(1 + k) : 1 - k) / a0, b2 = b0;
        a1 = -2 * k / a0, a2 = (1 - alpha) / a0;
    }
    double next(double x)
    {
        for (Once &o : twice)
        {
            const double y = b0 * x + b1 * o.x1 + b2 * o.x2 - a1 * o.y1 - a2 * o.y2;
            o.x2 = o.x1, o.x1 = x, o.y2 = o.y1, o.y1 = y;
            x = y;
        }
        return x;
    }
};

// Deep, middle and high tones, each turned down by itself. An ear does the same, in many more parts: a deep rumble does not drown a window
// that rattles.
struct Band
{
    Sieve above, below;
    double loud = 0; // how strong it has lately been
};
constexpr std::array<double, 4> kBandHertz{kLowestHertz, 150, 1500, 20000};
} // namespace

double decibels(double pascals) { return 20 * std::log10(std::max(std::abs(pascals), 1e-12) / kFaintestPa); }

double playedAs(double pascals)
{
    constexpr double kMostDb = 194; // as strong as the pressure of the air itself: a sound cannot be louder than that
    return std::min(std::pow(10.0, (decibels(pascals) - kMostDb) / 3 / 20), 1.0);
}

double bangPa(const Bang &b, double t)
{
    const double front = 0.5 * (1 + std::tanh(t / riseS(b.peakPa))), x = std::max(t, 0.0) / std::max(b.lengthS, 1e-4);
    return b.peakPa * front * (1 - x) * std::exp(-x);
}

std::vector<Bang> pathBangs(const std::vector<EntryPoint> &path, double alongM, double asideM, const Bang &main, double energyJ, double heightM)
{
    // Into how many pieces it breaks, and that they go off one after the other, is our own. All of them together have the energy that the
    // body loses along the way, and each goes off where the model has it.
    constexpr int kPieces = 40;
    constexpr double kSound = 320; // on average through the lowest tens of kilometres, where it is between 295 and 340 m/s
    std::vector<Bang> all;
    if (path.size() < 2 || main.peakPa <= 0 || energyJ <= 0)
        return all;
    std::vector<double> lost(path.size(), 0.0);
    for (size_t i = 1; i < path.size(); ++i)
        lost[i] = lost[i - 1] + 0.5 * (path[i].depositionJPerM + path[i - 1].depositionJPerM) * std::max(path[i - 1].altitudeM - path[i].altitudeM, 0.0);
    if (lost.back() <= 0)
        return all;

    const double mainM = std::max(std::sqrt(alongM * alongM + asideM * asideM + heightM * heightM), 1.0);
    Dice dice{20130215};
    for (int k = 0; k < kPieces; ++k)
    {
        const double at = (k + dice.one()) / kPieces * lost.back(), share = 0.3 + 1.4 * dice.one();
        const size_t i = std::clamp<size_t>(static_cast<size_t>(std::lower_bound(lost.begin(), lost.end(), at) - lost.begin()), 1, path.size() - 1);
        const double part = lost[i] > lost[i - 1] ? (at - lost[i - 1]) / (lost[i] - lost[i - 1]) : 0;
        const auto mix = [&](double EntryPoint::*what) { return path[i - 1].*what + part * (path[i].*what - path[i - 1].*what); };
        const double heightHere = mix(&EntryPoint::altitudeM), along = alongM + mix(&EntryPoint::downrangeM);
        const double metres = std::max(std::sqrt(along * along + asideM * asideM + heightHere * heightHere), 1.0);
        // Blasts of another energy are the same at distances and after times that go with the cube root of it (Hopkinson). Far out their
        // pressure falls as the distance. From thinner air less gets down, by the sixth root of the pressure there: Sachs' law for the blast
        // and ReVelle (1976), Eq. 8, https://doi.org/10.1029/JA081i007p01217, for the way down. The air thins e-fold every 8 km.
        const double larger = std::cbrt(share * lost.back() / kPieces / energyJ);
        Bang one;
        one.afterS = mix(&EntryPoint::timeSeconds) + (metres - mainM) / kSound;
        one.peakPa = main.peakPa * larger * mainM / metres * std::exp((heightM - heightHere) / 8000 / 6);
        one.lengthS = main.lengthS * larger;
        if (one.peakPa > 0.05)
            all.push_back(one);
    }
    std::sort(all.begin(), all.end(), [](const Bang &a, const Bang &b) { return a.afterS < b.afterS; });
    return all;
}

namespace
{
constexpr double kRad = kPi / 180, kSoundMps = 340.3;

// Only the strongest of very many, in the order in which they come.
std::vector<Arrival> inOrder(std::vector<Arrival> all)
{
    constexpr size_t kMost = 1000;
    if (all.size() > kMost)
    {
        std::nth_element(all.begin(), all.begin() + kMost, all.end(), [](const Arrival &a, const Arrival &b) { return a.bang.peakPa > b.bang.peakPa; });
        all.resize(kMost);
    }
    std::sort(all.begin(), all.end(), [](const Arrival &a, const Arrival &b) { return a.seconds < b.seconds; });
    return all;
}
} // namespace

std::vector<Arrival> arrivals(const Simulation &hit, double distanceM, double bearingRad, double fromDeg)
{
    const Effects here = hit.effectsAt(distanceM, bearingRad);
    const Summary &s = hit.summary();
    std::vector<Arrival> all;
    if (!hit.heardAt(distanceM, bearingRad) || here.insideCrater)
        return all;
    // As long as the blast of a nuclear explosion with as much energy.
    const double joules = s.surfaceEnergyJ > 0 ? s.surfaceEnergyJ : s.entryEnergyJ;
    const Bang whole{0, here.overpressurePa, blastLengthM(joules / kJoulesPerMt * 1000, distanceM) / kSoundMps, here.windMps};
    all.push_back({here.blastArrivalSeconds, fromDeg, whole});
    for (Bang piece : pathBangs(hit.entry(), distanceM * std::cos(bearingRad), distanceM * std::sin(bearingRad), whole, joules, s.blastAltitudeM))
    {
        const double seconds = here.blastArrivalSeconds + std::exchange(piece.afterS, 0.0);
        all.push_back({seconds, fromDeg, piece});
    }
    return inOrder(std::move(all));
}

std::vector<Arrival> arrivals(const Comet &comet, double latitudeDeg, double longitudeDeg)
{
    std::vector<Arrival> all;
    for (size_t i = 0; i < comet.pieces().size(); ++i)
    {
        const CometPiece &p = comet.pieces()[i];
        const Bearing way = bearingTo(p.latitudeDeg, p.longitudeDeg, latitudeDeg, longitudeDeg), back = bearingTo(latitudeDeg, longitudeDeg, p.latitudeDeg, p.longitudeDeg);
        for (Arrival one : arrivals(comet.hit(i), way.distanceM, (way.degrees - p.headingDeg) * kRad, back.degrees))
            one.seconds += p.seconds, all.push_back(one);
    }
    return inOrder(std::move(all));
}

std::vector<Arrival> arrivals(const Strike &strike, double latitudeDeg, double longitudeDeg)
{
    std::vector<Arrival> all;
    for (size_t i = 0; i < strike.bursts().size(); ++i)
    {
        const Burst &b = strike.bursts()[i];
        const Bearing way = bearingTo(b.latitudeDeg, b.longitudeDeg, latitudeDeg, longitudeDeg);
        const std::optional<NuclearBlast> blast = strike.weapon(i).effectsAt(way.distanceM).blast;
        if (!blast || blast->overpressurePa < kHeardPa)
            continue;
        all.push_back({b.seconds + blast->arrivalSeconds, bearingTo(latitudeDeg, longitudeDeg, b.latitudeDeg, b.longitudeDeg).degrees,
                       {0, blast->overpressurePa, blastLengthM(b.weapon.yieldKt, way.distanceM) / kSoundMps, blast->windMps}});
    }
    return inOrder(std::move(all));
}

struct Hearing::Inside
{
    // A bang under way, as each ear hears it.
    struct Going
    {
        Bang bang;
        double seconds = 0;              // since it got to the nearer ear, negative before
        std::array<double, 2> late{}, share{1, 1}; // of each ear
        double ripple = 0;
    };
    // A knock: of a stone on the ground or of something in a house. A tone that dies away quickly.
    struct Knock
    {
        double size = 0, turn = 0, step = 0, fade = 0;
        std::array<double, 2> share{};
    };
    struct Ear
    {
        Slow wind, ground, deeper, deepest;
        Pink ripples;
        std::array<Band, 3> bands;
    };

    double rate = 48000;
    Dice dice;
    std::vector<Going> going;
    std::array<Knock, 48> knocks;
    size_t nextKnock = 0;
    std::array<Ear, 2> ears;
    Steady now, wanted;
    Slow gust;
    double untilStone = 0, untilRattle = 0;
    int still = 0; // samples since there was anything

    void knock(double pascals, double hertz, double seconds)
    {
        Knock &k = knocks[nextKnock++ % knocks.size()];
        const double side = dice.one();
        k.size = pascals, k.turn = 0, k.step = 2 * kPi * hertz / rate, k.fade = std::exp(-1 / (seconds * rate));
        k.share = {std::sqrt(1 - side), std::sqrt(side)};
    }
};

Hearing::Hearing(double samplesPerSecond, uint32_t dice) : m(std::make_unique<Inside>())
{
    m->rate = std::clamp(samplesPerSecond, 8000.0, 384000.0);
    m->dice.state = dice ? dice : 1;
    for (Inside::Ear &ear : m->ears)
        for (size_t b = 0; b < ear.bands.size(); ++b)
            ear.bands[b].above.tune(kBandHertz[b], m->rate, true), ear.bands[b].below.tune(kBandHertz[b + 1], m->rate, false);
}

Hearing::~Hearing() = default;

void Hearing::add(const std::vector<Bang> &bangs, double side)
{
    side = std::clamp(side, -1.0, 1.0);
    // Sound needs up to 0.66 ms longer to the ear that is turned away: Woodworth's formula for a round head (Aaronson & Hartmann 2014,
    // https://doi.org/10.1121/1.4861243). That the head also keeps up to half of it away is our own: it is less for deep tones, more for high ones.
    const double angle = std::asin(std::abs(side)), later = 0.5 * kHeadM / 340.3 * (angle + std::sin(angle)), less = 1 - 0.5 * std::abs(side);
    for (const Bang &bang : bangs)
    {
        if (bang.peakPa <= 0 || m->going.size() >= 256)
            continue;
        Inside::Going one;
        one.bang = bang, one.seconds = -std::max(bang.afterS, 0.0) - 5 * riseS(bang.peakPa);
        one.late[side > 0 ? 0 : 1] = later, one.share[side > 0 ? 0 : 1] = less;
        m->going.push_back(one);
    }
    m->still = 0;
}

void Hearing::set(const Steady &steady) { m->wanted = steady; }
void Hearing::hush() { m->going.clear(); }
bool Hearing::quiet() const { return m->still > m->rate; }

void Hearing::fill(float *left, float *right, int samples, As as)
{
    Inside &s = *m;
    constexpr int kBlock = 32; // what changes slowly is worked out this seldom
    const double dt = 1 / s.rate;
    const std::array<float *, 2> out{left, right};
    for (int from = 0; from < samples; from += kBlock)
    {
        const int count = std::min(kBlock, samples - from);
        const double pass = count * dt, nearer = 1 - std::exp(-pass / 0.15); // it takes about 0.15 s to change
        const auto glide = [&](double Steady::*what) { s.now.*what += nearer * (s.wanted.*what - s.now.*what); };
        for (double Steady::*what : {&Steady::windMps, &Steady::groundMps, &Steady::groundHertz, &Steady::rattle, &Steady::stonesKgM2S, &Steady::stoneM})
            glide(what);

        // The straight line through both of [S] on a scale of ratios. Wind comes in gusts, a fifth more or less than on average: our own, like
        // which tones it has. Eddies leave a round thing of this size 0.2 times as often as the wind passes it (Strouhal).
        const double gustShare = Slow::share(0.4, 1 / pass), gust = s.gust.next(s.dice.noise(), gustShare) * std::sqrt((2 - gustShare) / gustShare);
        // The wind of a blast goes with its pressure, first away from it and then back.
        double blown = s.now.windMps;
        for (const Inside::Going &one : s.going)
            if (one.seconds > 0 && one.bang.windMps > 0)
                blown = std::hypot(blown, one.bang.windMps * bangPa(one.bang, one.seconds) / one.bang.peakPa);
        const double wind = std::max(blown * (1 + 0.2 * std::clamp(gust, -2.5, 2.5)), 0.0);
        const double windPa = wind < 0.3 ? 0 : kFaintestPa * std::pow(10.0, (84.9 + 35.4 * std::log(wind / 4.4704) / std::log(6.0)) / 20);
        const double windShare = Slow::share(std::max(0.2 * wind / kHeadM, 5.0), s.rate), windUp = windPa * std::sqrt((2 - windShare) / windShare);

        // The ground: noise that is strongest at the pace of the shaking, less above that (Brune 1970) and hardly there where the ground swallows
        // it [AH]. The three filters are the nearest simple thing to that. The speed at most is about three times the usual one.
        const double groundShare = Slow::share(std::max(s.now.groundHertz, 0.1), s.rate), swallow = Slow::share(2 / (kPi * 0.04), s.rate);
        const double groundPa = kAirImpedance * s.now.groundMps / 3 * std::sqrt((2 - groundShare) / groundShare);

        // Stones fall as fast as the air lets them, with a drag of 0.5 and at 2,500 kg/m3. A ten thousandth of what they hit the ground with becomes
        // sound, within 5 ms: our own. Those within 30 m are heard one by one, or as many of them as there is room for.
        if (s.now.stonesKgM2S > 1e-5)
        {
            const double size = std::clamp(s.now.stoneM, 1e-3, 1.0), kg = 2500 * kPi / 6 * size * size * size;
            const double fall = std::sqrt(4 * 2500 * kGravity * size / (3 * 0.5 * 1.225)), joules = 0.5 * kg * fall * fall;
            const double many = s.now.stonesKgM2S / kg * kPi * 30 * 30, heard = std::min(many, 150.0);
            for (s.untilStone -= pass * heard; s.untilStone < 0; s.untilStone += -std::log(std::max(s.dice.one(), 1e-9)))
            {
                const double metres = 30 * std::sqrt(std::max(s.dice.one(), 0.002));
                s.knock(std::sqrt(kAirImpedance * 1e-4 * joules * many / heard / (2 * kPi * metres * metres * 5e-3)),
                        (0.6 + 0.8 * s.dice.one()) * std::clamp(8 / size, 80.0, 3000.0), 5e-3);
            }
        }
        // Creaking walls, rattling windows and dishes: up to about 105 dB, the deeper the stronger. Our own.
        if (s.now.rattle > 0.01)
            for (s.untilRattle -= pass * 80 * s.now.rattle; s.untilRattle < 0; s.untilRattle += -std::log(std::max(s.dice.one(), 1e-9)))
            {
                const double higher = std::pow(30.0, s.dice.one());
                s.knock(3.5 * s.now.rattle * s.dice.one() / std::sqrt(higher), 100 * higher, 0.03 / std::sqrt(higher));
            }

        // All bangs and knocks together. The ripples of several bangs add up like noise does.
        std::array<std::array<double, kBlock>, 2> all{};
        std::array<double, 2> ripples{};
        for (Inside::Going &one : s.going)
        {
            const double middle = one.seconds + 0.5 * pass, rise = riseS(one.bang.peakPa);
            // [PL] Eq. 1 is for a front that the pressure stays up behind. In a wave the push and the pull after it are equal, so their ripples cancel out
            // more and more, as the square of its length against the time. That and the limit right at the front are our own.
            one.ripple = middle <= 0 ? 0 : one.bang.peakPa * std::min(std::pow(kRippleS / middle, 7.0 / 12), 0.3) / (1 + std::pow(middle / one.bang.lengthS, 2));
            for (size_t e = 0; e < 2; ++e)
            {
                const double t = one.seconds - one.late[e];
                if (t + pass < -5 * rise)
                    continue;
                ripples[e] = std::hypot(ripples[e], one.share[e] * one.ripple);
                if (t > 10 * rise && pass < 0.05 * one.bang.lengthS) // the front is by, and what follows is close to a straight line for so short a time
                {
                    const double a = bangPa(one.bang, t), step = (bangPa(one.bang, t + pass) - a) / count;
                    for (int i = 0; i < count; ++i)
                        all[e][static_cast<size_t>(i)] += one.share[e] * (a + i * step);
                }
                else
                    for (int i = 0; i < count; ++i)
                        all[e][static_cast<size_t>(i)] += one.share[e] * bangPa(one.bang, t + i * dt);
            }
        }
        for (Inside::Knock &k : s.knocks)
        {
            if (k.size < 1e-5)
                continue;
            // The next point of a swing follows from the last two.
            double y = std::sin(k.turn), before = std::sin(k.turn - k.step), size = k.size;
            const double twice = 2 * std::cos(k.step);
            for (size_t i = 0; i < static_cast<size_t>(count); ++i, size *= k.fade)
            {
                all[0][i] += size * k.share[0] * y, all[1][i] += size * k.share[1] * y;
                before = std::exchange(y, twice * y - before);
            }
            k.size = size, k.turn = std::fmod(k.turn + count * k.step, 2 * kPi);
        }

        const double release = std::exp(-dt / 2.5); // an ear is dull for a while after a bang. How long is our own
        for (size_t e = 0; e < 2; ++e)
        {
            Inside::Ear &ear = s.ears[e];
            for (int i = 0; i < count; ++i)
            {
                double pa = all[e][static_cast<size_t>(i)];
                if (windPa > 0)
                    pa += windUp * ear.wind.next(s.dice.noise(), windShare);
                if (s.now.groundMps > 1e-7)
                    pa += groundPa * ear.deepest.next(ear.deeper.next(ear.ground.next(s.dice.noise(), groundShare), swallow), swallow);
                if (ripples[e] > 0)
                    pa += ripples[e] * ear.ripples.next(s.dice.noise());

                if (as == As::Pascals)
                {
                    out[e][from + i] = static_cast<float>(pa);
                    continue;
                }
                // People do not hear what is slower than 20 times a second. What is left is played as loud as playedAs() says for how strong it has
                // lately been. The front of a blast is strong in all three parts at once, hence the bend towards the most there is.
                double played = 0, loudest = 0;
                for (Band &band : ear.bands)
                {
                    const double heard = band.below.next(band.above.next(pa));
                    band.loud = std::max(std::abs(heard), band.loud * release), loudest = std::max(loudest, band.loud);
                    if (band.loud > 1e-7)
                        played += heard / band.loud * playedAs(band.loud);
                }
                out[e][from + i] = static_cast<float>(std::tanh(played));
                s.still = loudest > 1e-4 ? 0 : s.still + (e == 0 ? 1 : 0);
            }
        }
        for (Inside::Going &one : s.going)
            one.seconds += pass;
        // The pressure takes long to come back, but too slowly to be heard. The ripples are lost in the wind after a while.
        std::erase_if(s.going, [](const Inside::Going &one) { return one.seconds > 60 || (one.seconds > 1 && one.ripple < 2e-3 && one.seconds > 8 * one.bang.lengthS); });
    }
}
} // namespace impact
