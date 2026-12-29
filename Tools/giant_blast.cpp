// The blast of one giant explosion around a vertical axis: compressible air over flat ground, through the standard
// atmosphere or through even air. Method as in Shock.cpp: differences from still air, MUSCL-Hancock with the MC
// limiter, HLLC, and Strang's order of sweeps. Tools/giant_blast.py runs it for the table in
// Source/ImpactCore/Private/GiantBlast.inc, and Docs/NUCLEAR.md says how well it does.
//   c++ -std=c++20 -O3 -ISource/ImpactCore/Public Tools/giant_blast.cpp out/libImpactCore.a -o out/giant_blast
//   out/giant_blast MEGATONS HEIGHT_KM EVEN(0/1) CELLS_PER_LENGTH SHARE_IN_THE_BLAST REACH_KM > FILE
//   out/giant_blast MEGATONS HEIGHT_KM    # what the published formulas say for even air: km, Pa
#include "ImpactCore/Nuclear.h"
#include "ImpactCore/Shock.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace impact;
using V = std::vector<double>;
constexpr double G = 1.4, P0 = 101325, D0 = 1.225;
struct State
{
    double d, u, v, p;
}; // density, along the sweep, across it, pressure as a difference
static double mc(double a, double b)
{
    return a * b > 0 ? std::copysign(std::min(std::abs(a + b) / 2, 2 * std::min(std::abs(a), std::abs(b))), a) : 0;
}

struct Flux
{
    double d, m, n, e;
};
// Whole values left and right; `still` is the pressure that is left out of the push.
static Flux hllc(const State &l, const State &r, double still)
{
    const double cl = std::sqrt(G * l.p / l.d), cr = std::sqrt(G * r.p / r.d);
    const double sl0 = std::sqrt(l.d), sr0 = std::sqrt(r.d), a = sl0 / (sl0 + sr0);
    const double el = l.p / (G - 1) + 0.5 * l.d * (l.u * l.u + l.v * l.v),
                 er = r.p / (G - 1) + 0.5 * r.d * (r.u * r.u + r.v * r.v);
    const double um = a * l.u + (1 - a) * r.u;
    const double cm = std::sqrt(a * cl * cl + (1 - a) * cr * cr + 0.5 * a * (1 - a) * (r.u - l.u) * (r.u - l.u));
    const double sl = std::min(l.u - cl, um - cm), sr = std::max(r.u + cr, um + cm);
    const auto flux = [&](const State &s, double e) {
        return Flux{s.d * s.u, s.d * s.u * s.u + s.p - still, s.d * s.u * s.v, (e + s.p) * s.u};
    };
    if (sl >= 0)
        return flux(l, el);
    if (sr <= 0)
        return flux(r, er);
    const double ss =
        (r.p - l.p + l.d * l.u * (sl - l.u) - r.d * r.u * (sr - r.u)) / (l.d * (sl - l.u) - r.d * (sr - r.u));
    const auto star = [&](const State &s, double e, double w) {
        const double k = s.d * (w - s.u) / (w - ss);
        Flux f = flux(s, e);
        f.d += w * (k - s.d), f.m += w * (k * ss - s.d * s.u), f.n += w * (k * s.v - s.d * s.v);
        f.e += w * (k * (e / s.d + (ss - s.u) * (ss + s.p / (s.d * (w - s.u)))) - e);
        return f;
    };
    return ss >= 0 ? star(l, el, sl) : star(r, er, sr);
}

// Every yield is one megaton at another scale there, and up to 10 Mt the app uses the formulas as they are.
static int formulas(double mt, double heightKm)
{
    const double root = std::cbrt(mt);
    NuclearScenario one;
    one.yieldKt = 1000, one.burstHeightM = 1000 * heightKm / root;
    const Nuclear bomb(one);
    for (double km = 1; km < 3000; km *= 1.02)
        if (const auto blast = bomb.effectsAt(1000 * km / root).blast)
            printf("%.6g %.6g\n", km, blast->overpressurePa);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 3)
        return formulas(atof(argv[1]), atof(argv[2]));
    if (argc != 7)
    {
        fprintf(stderr, "giant_blast MEGATONS HEIGHT_KM EVEN(0/1) CELLS_PER_LENGTH SHARE_IN_THE_BLAST REACH_KM\n");
        return 2;
    }
    const double mt = atof(argv[1]), high = atof(argv[2]) * 1e3;
    const bool even = atoi(argv[3]);
    const double per = atof(argv[4]), share = atof(argv[5]), reach = atof(argv[6]) * 1e3;
    const double energy = mt * 4.184e15 * share, length = std::cbrt(energy / P0), dr = length / per;
    const StillAir air = even ? StillAir::even(P0, D0) : StillAir::standard();
    const double g = even ? 0 : air.gravity();
    // Levels: even up to a height, then each a little thicker than the one below.
    V zf{0};
    const double dz0 = std::min(dr, even ? dr : 500.0), fine = std::max(high + 0.3 * length, 2 * length),
                 top = even ? std::max(reach, high) : 250e3;
    const double evenTo = even ? 0.45 * reach : std::min(fine, 40e3);
    for (double dz = dz0; zf.back() < top;)
    {
        if (zf.back() > evenTo)
            dz *= 1.05;
        zf.push_back(zf.back() + dz);
    }
    const int nz = static_cast<int>(zf.size()) - 1, nr = static_cast<int>(reach / dr) + 1;
    V zc(nz), pz(nz), dz_(nz), dd(nz), pf(nz + 1), df(nz + 1);
    for (int k = 0; k < nz; ++k)
        zc[k] = (zf[k] + zf[k + 1]) / 2, dz_[k] = zf[k + 1] - zf[k], pz[k] = air.pressure(zc[k]),
        dd[k] = air.density(zc[k]);
    for (int k = 0; k <= nz; ++k)
        pf[k] = air.pressure(zf[k]), df[k] = air.density(zf[k]);
    // Differences: density, momentum outwards, momentum up, energy.
    const size_t n = static_cast<size_t>(nr) * nz;
    V q[4];
    for (V &one : q)
        one.assign(n, 0.0);
    const auto at = [&](int i, int k) { return static_cast<size_t>(k) * nr + i; };
    // The heat: a ball that is even inside, 0.06 lengths wide, and never less than three cells.
    const double ball = std::max(0.06 * length, 3 * dr);
    double volume = 0;
    V part(n, 0.0);
    for (int k = 0; k < nz; ++k)
        for (int i = 0; i < nr && i * dr < 1.5 * ball; ++i)
        {
            const double s = std::hypot((i + 0.5) * dr, zc[k] - high) / ball,
                         w = s < 0.7   ? 1
                             : s < 1.3 ? 0.5 * (1 + std::cos(M_PI * (s - 0.7) / 0.6))
                                       : 0;
            part[at(i, k)] = w, volume += w * 2 * M_PI * (i + 0.5) * dr * dr * dz_[k];
        }
    for (size_t j = 0; j < n; ++j)
        q[3][j] = part[j] * energy / volume;
    int out = static_cast<int>(1.5 * ball / dr) + 8, up = nz;
    double t = 0;
    long steps = 0;
    V peak(nr, 0.0), when(nr, 0.0), begun(nr, 0.0), ended(nr, 0.0), impulse(nr, 0.0), wind(nr, 0.0), push(nr, 0.0);
    std::vector<PressureGauge> gauge(nr);
    const auto whole = [&](int i, int k) {
        const size_t j = at(i, k);
        const double d = std::max(dd[k] + q[0][j], 1e-3 * dd[k]), u = q[1][j] / d, w = q[2][j] / d;
        const double p = std::max((G - 1) * (q[3][j] - 0.5 * d * (u * u + w * w)), -0.98 * pz[k]);
        return State{d, u, w, p};
    };
    std::vector<State> row(std::max(nr, nz) + 4), lo(row.size()), hi(row.size());
    std::vector<Flux> f(row.size());
    const auto along = [&](double dt) {
        for (int k = 0; k < up; ++k)
        {
            const int m = std::min(out, nr);
            for (int i = 0; i < m; ++i)
                row[i + 2] = whole(i, k);
            row[1] = row[2], row[1].u *= -1, row[0] = row[3], row[0].u *= -1, row[m + 2] = row[m + 3] = row[m + 1];
            for (int i = 1; i < m + 3; ++i)
            {
                const State &a = row[i - 1], &b = row[i], &c = row[i + 1];
                const double p = b.p + pz[k];
                State s{mc(b.d - a.d, c.d - b.d), mc(b.u - a.u, c.u - b.u), mc(b.v - a.v, c.v - b.v),
                        mc(b.p - a.p, c.p - b.p)};
                const double h = 0.5 * dt / dr; // half a step of the plain equations
                const State mid{b.d - h * (b.u * s.d + b.d * s.u), b.u - h * (b.u * s.u + s.p / b.d),
                                b.v - h * b.u * s.v, p - h * (b.u * s.p + G * p * s.u)};
                lo[i] = {mid.d - s.d / 2, mid.u - s.u / 2, mid.v - s.v / 2, mid.p - s.p / 2},
                hi[i] = {mid.d + s.d / 2, mid.u + s.u / 2, mid.v + s.v / 2, mid.p + s.p / 2};
                if (std::min(lo[i].d, hi[i].d) < 0.05 * b.d || std::min(lo[i].p, hi[i].p) < 0.05 * p)
                    lo[i] = hi[i] = {b.d, b.u, b.v, p};
            }
            for (int i = 0; i <= m; ++i)
                f[i] = hllc(hi[i + 1], lo[i + 2], pz[k]);
            for (int i = 0; i < m; ++i)
            {
                const double a = i / (i + 0.5), b = (i + 1) / (i + 0.5), h = dt / dr;
                const size_t j = at(i, k);
                q[0][j] -= h * (b * f[i + 1].d - a * f[i].d),
                    q[1][j] -= h * (b * f[i + 1].m - a * f[i].m - (b - a) * row[i + 2].p);
                q[2][j] -= h * (b * f[i + 1].n - a * f[i].n), q[3][j] -= h * (b * f[i + 1].e - a * f[i].e);
            }
        }
    };
    const auto upwards = [&](double dt) {
        const int m = std::min(out, nr);
        for (int i = 0; i < m; ++i)
        {
            for (int k = 0; k < nz; ++k)
            {
                State s = whole(i, k);
                row[k + 2] = {s.d / dd[k], s.v, s.u, s.p / pz[k]};
            } // shares of still air, which change slowly
            row[1] = row[2], row[1].u *= -1, row[0] = row[3], row[0].u *= -1, row[nz + 2] = row[nz + 3] = row[nz + 1];
            for (int j = 1; j < nz + 3; ++j)
            {
                const State &a = row[j - 1], &b = row[j], &c = row[j + 1];
                const int k = std::clamp(j - 2, 0, nz - 1);
                State s{mc(b.d - a.d, c.d - b.d), mc(b.u - a.u, c.u - b.u), mc(b.v - a.v, c.v - b.v),
                        mc(b.p - a.p, c.p - b.p)};
                const double fd = j < 2 ? dd[0] : df[k + 1], fp = j < 2 ? pz[0] : pf[k + 1], gd = j < 2 ? dd[0] : df[k],
                             gp = j < 2 ? pz[0] : pf[k];
                const double d = b.d * dd[k], p = pz[k] * (1 + b.p), h = 0.5 * dt / dz_[k];
                // the slopes of the whole, which hold those of still air as well, and gravity
                const double sd = (b.d + s.d / 2) * fd - (b.d - s.d / 2) * gd,
                             sp = (1 + b.p + s.p / 2) * fp - (1 + b.p - s.p / 2) * gp;
                const double pull = j < 2 ? 0
                                          : (s.p / 2 * (fp + gp) + b.p * (fp - gp)) / d +
                                                (fp - gp) * (1 / d - 1 / dd[k]); // of what is not held up
                const double md = -h * (b.u * sd + d * s.u), mu = -h * (b.u * s.u + pull), mv = -h * b.u * s.v,
                             mp = -h * (b.u * sp + G * p * s.u);
                lo[j] = {(b.d - s.d / 2) * gd + md, b.u - s.u / 2 + mu, b.v - s.v / 2 + mv,
                         (1 + b.p - s.p / 2) * gp + mp};
                hi[j] = {(b.d + s.d / 2) * fd + md, b.u + s.u / 2 + mu, b.v + s.v / 2 + mv,
                         (1 + b.p + s.p / 2) * fp + mp};
                if (lo[j].d < 0.05 * d * gd / dd[k] || hi[j].d < 0.05 * d * fd / dd[k] ||
                    lo[j].p < 0.05 * p * gp / pz[k] || hi[j].p < 0.05 * p * fp / pz[k])
                    lo[j] = {b.d * gd, b.u, b.v, (1 + b.p) * gp}, hi[j] = {b.d * fd, b.u, b.v, (1 + b.p) * fp};
            }
            {
                State s = lo[2];
                s.u *= -1;
                f[0] = hllc(s, lo[2], pf[0]);
            }
            for (int k = 1; k < nz; ++k)
                f[k] = hllc(hi[k + 1], lo[k + 2], pf[k]);
            f[nz] = hllc(hi[nz + 1], hi[nz + 1], pf[nz]);
            for (int k = 0; k < nz; ++k)
            {
                const double h = dt / dz_[k];
                const size_t j = at(i, k);
                const double more = q[0][j];
                q[0][j] -= h * (f[k + 1].d - f[k].d), q[2][j] -= h * (f[k + 1].m - f[k].m) + dt * g * more;
                q[1][j] -= h * (f[k + 1].n - f[k].n),
                    q[3][j] -= h * (f[k + 1].e - f[k].e) + dt * g * 0.5 * (f[k + 1].d + f[k].d);
            }
        }
    };
    std::vector<float> told;
    std::vector<double> clock_;
    const double end = reach / 290 + 0.02 * length + 1;
    double said = 0;
    while (t < end)
    {
        double fastest = 0;
        for (int k = 0; k < nz; ++k)
            for (int i = 0; i < std::min(out, nr); ++i)
            {
                const State s = whole(i, k);
                const double c = std::sqrt(G * (s.p + pz[k]) / s.d);
                fastest = std::max({fastest, (std::abs(s.u) + c) / dr, (std::abs(s.v) + c) / dz_[k]});
            }
        const double dt = (steps < 20 ? 0.1 : 0.42) / fastest;
        if (steps % 2)
            along(dt), upwards(dt);
        else
            upwards(dt), along(dt);
        t += dt, ++steps;
        clock_.push_back(t);
        {
            const size_t was = told.size();
            told.resize(was + nr, 0.F);
            for (int i = 0; i < std::min(out, nr); ++i)
                told[was + i] = static_cast<float>(whole(i, 0).p);
        }
        for (int i = 0; i < std::min(out, nr); ++i)
        {
            const State s = whole(i, 0);
            gauge[i].record(t, dt, static_cast<float>(s.p));
            if (s.p > 1 && !begun[i])
                begun[i] = t;
            if (s.p > peak[i])
                peak[i] = s.p, when[i] = t;
            if (s.p > 0)
                push[i] += s.p * dt;
            else
            {
                if (push[i] > impulse[i])
                    impulse[i] = push[i], ended[i] = t;
                push[i] = 0;
            }
            wind[i] = std::max(wind[i], std::abs(s.u));
        }
        while (out < nr)
        {
            bool stir = false;
            for (int k = 0; k < nz && !stir; ++k)
                stir = std::abs(whole(out - 4, k).p) > 1e-6 * pz[k];
            if (!stir)
                break;
            ++out;
        }
        if (t > said)
        {
            double all = 0, mass = 0, high_ = 0; // energy with that of height, and mass, above still air, and what of
                                                 // the energy is over 100 km
            for (int k = 0; k < nz; ++k)
                for (int i = 0; i < nr; ++i)
                {
                    const double v_ = 2 * M_PI * (i + 0.5) * dr * dr * dz_[k],
                                 e_ = (q[3][at(i, k)] + g * zc[k] * q[0][at(i, k)]) * v_;
                    all += e_, mass += q[0][at(i, k)] * v_;
                    if (zc[k] > 1e5)
                        high_ += e_;
                }
            fprintf(
                stderr,
                "%.0f s, %ld steps, out to %.0f km: energy %.3f, above 100 km %.3f, mass %.2e kg, fastest %.0f per s\n",
                t, steps, out * dr / 1e3, all / energy, high_ / energy, mass, fastest);
            said += end / 10;
        }
        if (t > end - 1)
            break; // the waves that come first are the weak ones through the thin air above
        if (!(fastest < 1e9))
        {
            fprintf(stderr, "lost at %g s\n", t);
            return 1;
        }
    }
    printf("# %g Mt at %g m, %s air, %g cells a length of %g m, %d x %d cells, %ld steps. km, Pa at the front, Pa in "
           "the cells, s of the front, s until it is over, wind, gauge\n",
           mt, high, even ? "even" : "real", per, length, nr, nz, steps);
    const int many = static_cast<int>(clock_.size());
    for (int i = 0; i < nr - 6; ++i)
    {
        const auto p = [&](int n_) { return static_cast<double>(told[static_cast<size_t>(n_) * nr + i]); };
        int top = 0;
        for (int n_ = 1; n_ < many; ++n_)
            if (p(n_) > p(top))
                top = n_;
        int rise = top;
        while (rise > 0 && p(rise) > 0.5 * p(top))
            --rise;
        int over = top;
        while (over < many - 1 && p(over) > 0)
            ++over;
        const double front = clock_[rise], late = clock_[top] - front,
                     cell = dr / 330; // how long the rise takes, against how long the front needs for a cell
        // Behind the smeared top the wave falls as it would behind the real front: carry that back to where the front
        // is.
        double sum[5] = {};
        for (int n_ = top; n_ < over; ++n_)
            if (clock_[n_] >= clock_[top] + late && clock_[n_] <= clock_[top] + 3 * late && p(n_) > 0.3 * p(top))
            {
                const double x = clock_[n_] - front, y = p(n_);
                sum[0] += 1, sum[1] += x, sum[2] += y, sum[3] += x * x, sum[4] += x * y;
            }
        double best = p(top);
        if (sum[0] > 2)
        {
            const double slope = (sum[0] * sum[4] - sum[1] * sum[2]) / (sum[0] * sum[3] - sum[1] * sum[1]),
                         base = (sum[2] - slope * sum[1]) / sum[0];
            if (slope < 0)
                best = std::max(best, base);
        }
        const double sharp =
            std::clamp(2 - late / (3 * cell), 0.0, 1.0); // a rise that is slow in itself is left as it is
        best = p(top) + sharp * (best - p(top));
        printf("%.4g %.4g %.4g %.4g %.4g %.4g %.4g\n", (i + 0.5) * dr / 1e3, best, p(top), front,
               over < many - 1 ? clock_[over] - front : 0, wind[i], static_cast<double>(gauge[i].peakPa()));
    }
}
