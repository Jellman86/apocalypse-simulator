// The values inside a cloud, against a film whose values are known everywhere, and against a simulated one.
#include "ImpactCore/Inside.h"
#include "ImpactCore/Nuclear.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace impact;

static int failures = 0;
static int checks = 0;

static void truth(const std::string &what, bool ok)
{
    ++checks;
    if (!ok)
        ++failures, std::printf("FAIL %s\n", what.c_str());
}

static void near(const std::string &what, double got, double want, double within)
{
    ++checks;
    if (!(std::abs(got - want) <= within))
        ++failures, std::printf("FAIL %s: got %.6g, want %.6g (+/- %.2g)\n", what.c_str(), got, want, within);
}

// Two pictures in which everything changes evenly outwards, upwards and with time.
static CloudFilm evenly()
{
    CloudFilm film;
    for (int t = 0; t < 2; ++t)
    {
        CloudFilm::Frame f;
        f.seconds = t ? 100 : 10, f.radiusM = 1000, f.baseM = 200, f.topM = 2200;
        film.frames.push_back(f);
        for (int row = 0; row < CloudFilm::kRows; ++row)
            for (int column = 0; column < CloudFilm::kColumns; ++column)
            {
                const float r = static_cast<float>(film.columnAt(column) * 1000), z = static_cast<float>(200 + (row + 0.5) / CloudFilm::kRows * 2000);
                film.matter.push_back({1e-6F * r, 1e-6F * z, t ? 2e-7F : 1e-7F, 300 + 0.1F * z});
                film.motion.push_back({0.01F * r, -0.02F * z, 5, 0});
            }
    }
    return film;
}

static void known()
{
    const CloudFilm film = evenly();
    const std::optional<CloudSample> s = sampleCloud(film, 10, 400, 1200);
    truth("a value inside", s.has_value());
    if (!s)
        return;
    near("temperature", s->celsius, 300 + 120 - 273.15, 0.01);
    near("outwards", s->outMps, 4, 1e-3);
    near("upwards", s->upMps, -24, 1e-3);
    near("eddies", s->swirlMps, 5, 1e-6);
    near("dust", s->dustKgM3, 4e-4, 1e-8);
    near("water", s->dropsKgM3, 1.2e-3, 1e-8);
    near("brown gas half way in time", sampleCloud(film, std::sqrt(1000.0), 400, 1200)->brownKgM3, 1.5e-7, 1e-12);
    for (const Inside what : {Inside::Heat, Inside::Rise, Inside::Swirl, Inside::Dust, Inside::Drops, Inside::Brown})
        truth(std::string("one of them: ") + scale(what).id, s->of(what) != 0);
    truth("nothing beyond the side", !sampleCloud(film, 10, 1001, 1200));
    truth("nothing above", !sampleCloud(film, 10, 400, 2201));
    truth("nothing below", !sampleCloud(film, 10, 400, 199));
    truth("nor in an empty film", !sampleCloud(CloudFilm(), 10, 0, 0));
    truth("a number at every edge", sampleCloud(film, 1e9, 1000, 2200) && sampleCloud(film, 0, 0, 200));

    // The columns of a wide cloud are closer together near its axis.
    CloudFilm wide = evenly();
    wide.power = 0.5;
    for (std::size_t i = 0; i < wide.matter.size(); ++i)
        wide.matter[i][0] = static_cast<float>(wide.columnAt(static_cast<double>(i % CloudFilm::kColumns)));
    near("a wide cloud", sampleCloud(wide, 10, 250, 1200)->dustKgM3, 0.25, 1e-3);

    truth("the air moves", isFlowing(film, 10) && isFlowing(film, 1e6));
    CloudFilm held = evenly();
    for (std::size_t i = held.motion.size() / 2; i < held.motion.size(); ++i)
        held.motion[i] = {0, 0, 3, 0};
    truth("and does not where only the spreading is followed", isFlowing(held, 10) && !isFlowing(held, 100));
}

static void scales()
{
    for (int i = 0; i < kInsides; ++i)
    {
        const LayerScale &of = scale(static_cast<Inside>(i));
        for (std::size_t k = 0; k < of.stops.size(); ++k)
        {
            truth(std::string("stops rise: ") + of.id, k == 0 || of.stops[k] > of.stops[k - 1]);
            near(std::string("a stop is where the scale has it: ") + of.id, of.place(of.stops[k]), static_cast<double>(k) / static_cast<double>(of.stops.size()), 1e-9);
        }
    }
}

// A ball of hot air turns into a ring: air shoots up through the middle and comes down around it.
static void bomb()
{
    NuclearScenario s;
    s.yieldKt = 20, s.burstHeightM = 600;
    CloudRun run(CloudCause::fromNuclear(Nuclear(s)), 64);
    run.wait();
    const std::shared_ptr<const CloudFilm> film = run.film();
    truth("there is a film", film != nullptr);
    if (!film)
        return;
    const std::array<bool, kInsides> found = foundIn(*film);
    for (int i = 0; i < kInsides; ++i)
        truth(std::string("a bomb has it: ") + scale(static_cast<Inside>(i)).id, found[static_cast<std::size_t>(i)]);
    const CloudFilm::Frame f = film->between(film->frameAt(30));
    double down = 0;
    for (double r = 0; r < f.radiusM; r += 25)
        if (const std::optional<CloudSample> at = sampleCloud(*film, 30, r, f.smokeMiddleM))
            down = std::min(down, at->upMps);
    const std::optional<CloudSample> middle = sampleCloud(*film, 30, 0, f.smokeMiddleM);
    truth("up in the middle", middle && middle->upMps > 20);
    truth("down around it", down < -3);
    truth("the fireball glows at first", film->frames.front().hottestK > 1500); // cells this large mix it with the cold air around
}

int main()
{
    known();
    scales();
    bomb();
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
