#include "ImpactCore/Inside.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace impact
{
namespace
{
constexpr double kFreezing = 273.15;
constexpr double kKmh = 1 / 3.6;
constexpr std::size_t kSlice = static_cast<std::size_t>(CloudFilm::kColumns * CloudFilm::kRows);
} // namespace

const LayerScale &scale(Inside what)
{
    static const std::array<LayerScale, kInsides> all = {{
        {"heat", {-60, -20, 20, 100, 300, 1000, 3000}, true, true},
        {"rise", {-1000 * kKmh, -300 * kKmh, -100 * kKmh, -30 * kKmh, 0, 30 * kKmh, 100 * kKmh, 300 * kKmh, 1000 * kKmh}, true, true},
        {"swirl", {3 * kKmh, 10 * kKmh, 30 * kKmh, 100 * kKmh, 300 * kKmh}, true},
        {"dust", {1e-7, 1e-6, 1e-5, 1e-4, 1e-3, 1e-2}, true},
        {"drops", {1e-5, 3e-5, 1e-4, 3e-4, 1e-3, 3e-3}, true},
        {"brown", {1e-9, 1e-8, 1e-7, 1e-6, 1e-5}, true},
    }};
    return all[static_cast<std::size_t>(what)];
}

double CloudSample::of(Inside what) const
{
    switch (what)
    {
    case Inside::Heat: return celsius;
    case Inside::Rise: return upMps;
    case Inside::Swirl: return swirlMps;
    case Inside::Dust: return dustKgM3;
    case Inside::Drops: return dropsKgM3;
    case Inside::Brown: return brownKgM3;
    }
    return 0;
}

std::optional<CloudSample> sampleCloud(const CloudFilm &film, double seconds, double distanceM, double heightM)
{
    if (film.frames.empty())
        return std::nullopt;
    const double frame = film.frameAt(seconds);
    const CloudFilm::Frame f = film.between(frame);
    if (!(f.radiusM > 0) || !(f.topM > f.baseM))
        return std::nullopt;
    const double across = distanceM / f.radiusM, upwards = (heightM - f.baseM) / (f.topM - f.baseM);
    if (!(across >= 0 && across <= 1 && upwards >= 0 && upwards <= 1))
        return std::nullopt;
    // Evenly between the eight points around it, as a graphics card does it.
    const double x = std::clamp(std::pow(across, film.power) * CloudFilm::kColumns - 0.5, 0.0, CloudFilm::kColumns - 1.0);
    const double z = std::clamp(upwards * CloudFilm::kRows - 0.5, 0.0, CloudFilm::kRows - 1.0);
    std::array<double, 4> matter{}, motion{};
    for (int corner = 0; corner < 8; ++corner)
    {
        double share = 1;
        const auto pick = [&share](double at, bool next, std::size_t last) {
            const std::size_t first = static_cast<std::size_t>(at);
            const double part = at - static_cast<double>(first);
            share *= next ? part : 1 - part;
            return std::min(first + (next ? 1 : 0), last);
        };
        const std::size_t i = pick(x, (corner & 1) != 0, CloudFilm::kColumns - 1), k = pick(z, (corner & 2) != 0, CloudFilm::kRows - 1), t = pick(frame, (corner & 4) != 0, film.frames.size() - 1);
        const std::size_t at = t * kSlice + k * static_cast<std::size_t>(CloudFilm::kColumns) + i;
        for (std::size_t n = 0; n < 4; ++n)
            matter[n] += share * static_cast<double>(film.matter[at][n]), motion[n] += share * static_cast<double>(film.motion[at][n]);
    }
    return CloudSample{matter[3] - kFreezing, motion[0], motion[1], motion[2], matter[0], matter[1], matter[2]};
}

std::array<bool, kInsides> foundIn(const CloudFilm &film)
{
    std::array<float, 4> matter{}, motion{};
    for (const CloudFilm::Point &p : film.matter)
        for (std::size_t n = 0; n < 4; ++n)
            matter[n] = std::max(matter[n], p[n]);
    for (const CloudFilm::Point &p : film.motion)
        for (std::size_t n = 0; n < 4; ++n)
            motion[n] = std::max(motion[n], std::abs(p[n]));
    const auto reaches = [](Inside what, float most) { return static_cast<double>(most) >= scale(what).stops.front(); };
    return {matter[3] > 0, motion[1] > 1, reaches(Inside::Swirl, motion[2]), reaches(Inside::Dust, matter[0]), reaches(Inside::Drops, matter[1]), reaches(Inside::Brown, matter[2])};
}

bool isFlowing(const CloudFilm &film, double seconds)
{
    if (film.frames.empty())
        return false;
    const std::size_t from = static_cast<std::size_t>(std::lround(film.frameAt(seconds))) * kSlice;
    if (from + kSlice > film.motion.size())
        return false;
    return std::any_of(film.motion.begin() + static_cast<std::ptrdiff_t>(from), film.motion.begin() + static_cast<std::ptrdiff_t>(from + kSlice), [](const CloudFilm::Point &p) { return p[0] != 0 || p[1] != 0; });
}
} // namespace impact
