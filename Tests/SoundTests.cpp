// Checks what is heard against what the pressure should be, and that it stays playable.
//   sound_tests [table | file.wav SCENE]     SCENE: near, far, wind, quake, stones, meteor
#include "ImpactCore/Comet.h"
#include "ImpactCore/Nuclear.h"
#include "ImpactCore/Simulation.h"
#include "ImpactCore/Sound.h"
#include "ImpactCore/Strike.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

using namespace impact;

static int failures = 0, checks = 0;
static bool table = false;

static void inside(const std::string &what, double value, double low, double high)
{
    ++checks;
    const bool ok = value >= low && value <= high;
    if (!ok)
        ++failures;
    if (table || !ok)
        std::printf("%s%-74s %.5g (%.5g to %.5g)\n", ok ? "" : "FAILED ", what.c_str(), value, low, high);
}

constexpr int kRate = 48000;

struct Heard
{
    std::vector<float> left, right;
    double most(double from = 0, double to = 1e9) const
    {
        double peak = 0;
        for (size_t i = static_cast<size_t>(from * kRate); i < left.size() && static_cast<double>(i) < to * kRate; ++i)
            peak = std::max({peak, std::abs(static_cast<double>(left[i])), std::abs(static_cast<double>(right[i]))});
        return peak;
    }
    double usual(double from = 0, double to = 1e9) const // the root of the mean square
    {
        double sum = 0;
        int n = 0;
        for (size_t i = static_cast<size_t>(from * kRate); i < left.size() && static_cast<double>(i) < to * kRate; ++i, ++n)
            sum += static_cast<double>(left[i]) * left[i];
        return std::sqrt(sum / std::max(n, 1));
    }
};

static Heard hear(Hearing &h, double seconds, Hearing::As as)
{
    Heard out;
    const size_t n = static_cast<size_t>(seconds * kRate);
    out.left.resize(n), out.right.resize(n);
    for (size_t i = 0; i < n; i += 512) // as a computer asks for it
        h.fill(out.left.data() + i, out.right.data() + i, static_cast<int>(std::min<size_t>(512, n - i)), as);
    return out;
}

// One blast has the peak, the length and the front that it should.
static void blasts()
{
    const Bang one{0, 1000, 2};
    inside("peak of a blast, Pa", bangPa(one, 1e-3), 990, 1001);
    inside("back to normal after its length", bangPa(one, 2), -0.01, 0.01);
    inside("lower than normal after that", bangPa(one, 4) / 1000, -0.1354, -0.1352);
    // At a pound per square foot it takes 1 ms times 2 artanh(0.8) from a tenth to nine tenths.
    const Bang pound{0, 47.88, 10};
    double low = 0, high = 0;
    for (double t = -0.01; t < 0.01; t += 1e-6)
        low = bangPa(pound, t) < 4.788 ? t : low, high = bangPa(pound, t) < 0.9 * 47.88 ? t : high;
    inside("rise of a boom of 47.88 Pa, ms", (high - low) * 1000, 2.15, 2.25);

    Hearing h(kRate);
    h.add({one}, 0);
    const Heard pa = hear(h, 1, Hearing::As::Pascals);
    inside("the same through the ears, Pa", pa.most(), 950, 1700); // the ripples come on top
    Hearing played(kRate);
    played.add({one}, 0);
    const double strong = 20 * std::log10(hear(played, 1, Hearing::As::Played).most());
    Hearing faint(kRate);
    faint.add({{0, 1000 / std::sqrt(1000.0), 2}}, 0);
    inside("30 dB less are played 10 dB quieter", strong - 20 * std::log10(hear(faint, 1, Hearing::As::Played).most()), 7, 13);
    // It only gets quieter after a bang, and does not swell again.
    Hearing after(kRate);
    after.add({{0, 35000, 1.2}}, 0);
    const Heard roar = hear(after, 20, Hearing::As::Played);
    double swells = 0;
    int seconds = 1;
    for (; seconds < 19 && roar.usual(seconds, seconds + 1) > 1e-3; ++seconds) // 60 dB down is as good as silent
        swells = std::max(swells, roar.usual(seconds, seconds + 1) / roar.usual(seconds - 1, seconds));
    inside("a second against the one before, after a bang", swells, 0, 1.02);
    inside("seconds until it has died away", seconds, 3, 15);

    // Straight ahead both ears hear the same. From the right the left one hears it later and less.
    Hearing right(kRate);
    right.add({{0, 1000, 2}}, 1);
    const Heard aside = hear(right, 0.1, Hearing::As::Pascals);
    size_t a = 0, b = 0;
    while (aside.right[a] < 300)
        ++a;
    while (aside.left[b] < 150)
        ++b;
    inside("later at the far ear, ms", (static_cast<double>(b) - static_cast<double>(a)) / kRate * 1000, 0.6, 0.7);

    // [PL] Eq. 1 with 0.7 ms: a fifth after 10 ms, a twentieth after 0.1 s.
    double sum = 0;
    int n = 0;
    for (uint32_t dice = 1; dice <= 40; ++dice)
    {
        Hearing again(kRate, dice);
        again.add({{0, 1000, 100}}, 0);
        const Heard x = hear(again, 0.12, Hearing::As::Pascals);
        double middle = 0;
        for (size_t i = 4320; i < 5280; ++i)
            middle += x.left[i] / 960;
        for (size_t i = 4320; i < 5280; ++i, ++n)
            sum += (x.left[i] - middle) * (x.left[i] - middle);
    }
    inside("ripples a tenth of a second behind a front, share", std::sqrt(sum / n) / 1000, 0.045, 0.065);
}

static void steady()
{
    for (const auto &[mph, db] : {std::pair{10.0, 84.9}, {60.0, 120.3}})
    {
        Hearing h(kRate);
        h.set({.windMps = mph * 0.44704});
        const Heard x = hear(h, 21, Hearing::As::Pascals);
        inside("wind of " + std::to_string(static_cast<int>(mph)) + " miles per hour, dB", decibels(x.usual(1)), db - 2, db + 2);
    }
    // Ground that goes to and fro at 0.1 m/s at most pushes the air with 42 Pa, most of it too slowly to be heard.
    Hearing h(kRate);
    h.set({.groundMps = 0.1, .groundHertz = 1});
    const Heard x = hear(h, 21, Hearing::As::Pascals);
    inside("air pushed by ground that moves at 0.1 m/s, Pa", x.most(1), 15, 70);
    Hearing hail(kRate);
    hail.set({.stonesKgM2S = 0.17, .stoneM = 0.024});
    inside("stones of 2.4 cm raining down, dB", decibels(hear(hail, 11, Hearing::As::Pascals).usual(1)), 80, 115);
}

// Nothing is ever louder than a loudspeaker can be, not a number, or heard when nothing happens.
static void playable()
{
    Hearing still(kRate);
    inside("silence", hear(still, 2, Hearing::As::Played).most(), 0, 0);
    inside("which it knows", still.quiet(), 1, 1);
    Hearing h(kRate);
    std::vector<Bang> many;
    for (int i = 0; i < 300; ++i)
        many.push_back({i * 0.02, std::pow(10.0, i % 8), 0.01 + i % 5});
    h.add(many, -0.5);
    h.set({.windMps = 340, .groundMps = 5, .groundHertz = 0.3, .rattle = 1, .stonesKgM2S = 50, .stoneM = 0.3});
    const std::clock_t from = std::clock();
    const Heard x = hear(h, 10, Hearing::As::Played);
    inside("work for a second of everything at once, share of a core", static_cast<double>(std::clock() - from) / CLOCKS_PER_SEC / 10, 0, 0.12);
    inside("never too loud", x.most(), 0.5, 1);
    double odd = 0;
    for (size_t i = 0; i < x.left.size(); ++i)
        odd += !std::isfinite(x.left[i]) || !std::isfinite(x.right[i]);
    inside("always a number", odd, 0, 0);
    h.hush(), h.set({});
    hear(h, 4, Hearing::As::Played);
    inside("it dies away", hear(h, 2, Hearing::As::Played).most(), 0, 0.002);
}

static std::vector<Arrival> meteor()
{
    for (const Preset &p : presets())
        if (std::string(p.id) == "chelyabinsk")
            return arrivals(Simulation(p.scenario), 40e3, 1.7);
    return {};
}

// The path of a meteor: weaker bangs around the main one, the last from far up the path.
static void thunder()
{
    const std::vector<Arrival> all = meteor();
    inside("pieces heard, and the whole", static_cast<double>(all.size()), 30, 41);
    std::vector<double> pa;
    for (const Arrival &a : all)
        pa.push_back(a.bang.peakPa);
    std::sort(pa.rbegin(), pa.rend());
    inside("the strongest piece against the blast as a whole", pa[1] / pa[0], 0.1, 0.6);
    // The film from the city shows the flash, then the first bang after 77 to 157 s, depending on the place (Popova et al. 2013,
    // https://doi.org/10.1126/science.1242642), and several more.
    const auto whole = std::max_element(all.begin(), all.end(), [](const Arrival &a, const Arrival &b) { return a.bang.peakPa < b.bang.peakPa; });
    inside("the bang comes after, s", whole->seconds, 77, 200);
    inside("from the first to the last, s", all.back().seconds - all.front().seconds, 10, 200);
}

// What is heard of several bombs, and where from.
static void bombs()
{
    std::vector<Burst> two(2);
    two[0].latitudeDeg = 1, two[1].longitudeDeg = 0.5, two[1].seconds = 10;
    for (Burst &b : two)
        b.weapon.yieldKt = 300;
    const std::vector<Arrival> all = arrivals(Strike(two), 0, 0);
    inside("bombs heard", static_cast<double>(all.size()), 2, 2);
    inside("the first is the nearer one, although it went off later: from the", all[0].fromDeg, 89.9, 90.1);
    inside("its sound needs, s", all[0].seconds - 10, 150, 168);
    inside("the other one from the", all[1].fromDeg, -0.1, 0.1);
    inside("the nearer one is louder", all[0].bang.peakPa / all[1].bang.peakPa, 1.5, 3.5);
}

static void write(const std::string &file, const Heard &x)
{
    std::FILE *f = std::fopen(file.c_str(), "wb");
    if (!f)
        return;
    const auto four = [f](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    const auto two = [f](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    const uint32_t bytes = static_cast<uint32_t>(x.left.size() * 4);
    std::fputs("RIFF", f), four(36 + bytes), std::fputs("WAVEfmt ", f), four(16), two(1), two(2), four(kRate), four(kRate * 4), two(4), two(16);
    std::fputs("data", f), four(bytes);
    for (size_t i = 0; i < x.left.size(); ++i)
        for (const float v : {x.left[i], x.right[i]})
            two(static_cast<uint16_t>(static_cast<int16_t>(std::clamp(v, -1.F, 1.F) * 32767)));
    std::fclose(f);
}

int main(int count, char **words)
{
    if (count == 3)
    {
        const std::string scene = words[2];
        Hearing h(kRate);
        h.set({.windMps = 4});
        std::vector<float> none(kRate);
        h.fill(none.data(), none.data(), kRate);
        if (scene == "near")
            h.add({{0.5, 35000, 1.2, 70}}, 0.3);
        else if (scene == "far")
            h.add({{0.5, 40, 6}}, 0.3);
        else if (scene == "wind")
            h.set({.windMps = 45});
        else if (scene == "quake")
            h.set({.windMps = 4, .groundMps = 0.3, .groundHertz = 1.5, .rattle = 0.8});
        else if (scene == "stones")
            h.set({.windMps = 4, .stonesKgM2S = 0.17, .stoneM = 0.024});
        else
        {
            std::vector<Bang> all;
            const std::vector<Arrival> heard = meteor();
            for (const Arrival &a : heard)
                all.push_back(a.bang), all.back().afterS = 0.5 + a.seconds - heard.front().seconds;
            h.add(all, 0.3);
        }
        write(words[1], hear(h, scene == "meteor" ? 60 : 12, Hearing::As::Played));
        return 0;
    }
    table = count > 1;
    blasts();
    steady();
    playable();
    thunder();
    bombs();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
