// Contrailz building blocks: FFT, partial analysis, shared tables, small filters. Our own code.
// SPDX-License-Identifier: MIT, (c) 2026 GreasyCratez.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace cz {
constexpr float kPi = 3.14159265358979f;
static inline float clamp01(float v) { return v < 0.f ? 0.f : v > 1.f ? 1.f : v; }      // NaN passes the first test as false, so see clean()
static inline float clean(float v) { return (v > -16.f && v < 16.f) ? v : 0.f; }         // NaN, infinity and nonsense become silence
static inline float smooth(float t) { return t * t * (3.f - 2.f * t); }
static inline float mix(float a, float b, float t) { return a + (b - a) * t; }

struct Rng {
    uint32_t s = 0x1234567u;
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return float(next() >> 8) * (1.f / 16777216.f); }
    float bi() { return uni() * 2.f - 1.f; }
};

struct C { float r, i; };

// one sine table and one Hann-lobe table for every instance
struct Tables {
    static constexpr int kSin = 4096, kLobe = 64;
    float sn[kSin + kSin / 4 + 2];
    float lobe[5 * kLobe + 2];                 // the Hann window's own spectrum, distance 0..5 bins, 1 at the centre
    Tables()
    {
        for (int i = 0; i < kSin + kSin / 4 + 2; i++) sn[i] = float(std::sin(2.0 * 3.14159265358979323846 * i / kSin));
        for (int i = 0; i < 5 * kLobe + 2; i++) {
            const double d = double(i) / kLobe;
            double v = 1;
            if (std::fabs(d - 1.0) < 1e-9) v = .5;
            else if (d > 1e-9) v = std::sin(3.14159265358979323846 * d) / (3.14159265358979323846 * d) / (1.0 - d * d);
            lobe[i] = float(v);
        }
    }
    void sincos(float turns, float& s, float& c) const
    {
        const float x = (turns - std::floor(turns)) * kSin; const int i = std::min(kSin - 1, int(x)); const float f = x - float(i);
        s = sn[i] + (sn[i + 1] - sn[i]) * f; c = sn[i + kSin / 4] + (sn[i + kSin / 4 + 1] - sn[i + kSin / 4]) * f;
    }
    float w(float d) const { d = std::fabs(d) * kLobe; const int i = int(d); return i >= 5 * kLobe ? 0.f : lobe[i] + (lobe[i + 1] - lobe[i]) * (d - float(i)); }
};
inline const Tables& tables() { static const Tables t; return t; }

// complex radix-2 FFT, tables made once
template <int LOG> struct Fft {
    static constexpr int N = 1 << LOG;
    std::vector<C> tw; std::vector<uint16_t> rev;
    Fft() : tw(N / 2), rev(N)
    {
        for (int i = 0; i < N / 2; i++) { const double a = -2.0 * 3.14159265358979323846 * i / N; tw[size_t(i)] = {float(std::cos(a)), float(std::sin(a))}; }
        for (int i = 0; i < N; i++) { int r = 0; for (int b = 0; b < LOG; b++) if (i >> b & 1) r |= 1 << (LOG - 1 - b); rev[size_t(i)] = uint16_t(r); }
    }
    void run(C* x, bool inverse) const
    {
        for (int i = 0; i < N; i++) { const int j = rev[size_t(i)]; if (j > i) std::swap(x[i], x[j]); }
        for (int i = 0; i < N; i += 2) { const C a = x[i], b = x[i + 1]; x[i] = {a.r + b.r, a.i + b.i}; x[i + 1] = {a.r - b.r, a.i - b.i}; }
        const float sg = inverse ? -1.f : 1.f;
        for (int len = 4; len <= N; len <<= 1) {
            const int h = len / 2, st = N / len;
            for (int j = 0; j < h; j++) {
                const float wr = tw[size_t(j * st)].r, wi = tw[size_t(j * st)].i * sg;
                for (int i = j; i < N; i += len) {
                    C& a = x[i]; C& b = x[i + h];
                    const float tr = b.r * wr - b.i * wi, ti = b.r * wi + b.i * wr;
                    b = {a.r - tr, a.i - ti}; a = {a.r + tr, a.i + ti};
                }
            }
        }
    }
};

struct Partial { float f, l, r, pl, pr; };       // cycles per sample; amplitude left and right; phase (turns) left and right, at the time in Capture::at
struct Capture {
    static constexpr int kMax = 128, kNotes = 5;
    int n = 0, notes = 0;
    Partial p[kMax];
    float nf[kNotes] = {}, nl[kNotes] = {}, nr[kNotes] = {};     // the notes found in it: frequency and level
    float level = 0;                                             // effective level of all the partials
    int64_t at = 0;
};

// A windowed piece of the input -> its strongest partials with exact frequency, level and phase -> the notes they belong to.
struct Analyser {
    static constexpr int LOG = 12, N = 1 << LOG;
    Fft<LOG> fft;
    std::vector<C> x; std::vector<float> pw; std::vector<int> pk; std::vector<int16_t> owner; std::vector<float> winL, winS;
    Analyser() : x(N), pw(N / 2 + 1), pk(N / 2), owner(N / 2 + 1), winL(N), winS(N / 2)
    {
        for (int i = 0; i < N; i++) winL[size_t(i)] = float(.5 - .5 * std::cos(2 * 3.14159265358979 * i / N));
        for (int i = 0; i < N / 2; i++) winS[size_t(i)] = float(.5 - .5 * std::cos(2 * 3.14159265358979 * i / (N / 2)));
    }
    // `ring` holds the input; the window ends at absolute sample `end`
    void run(Capture& c, const float* rl, const float* rr, int mask, int64_t end, bool full)
    {
        const int len = full ? N : N / 2;
        const float* w = full ? winL.data() : winS.data();
        const int64_t start = end - len;
        for (int i = 0; i < len; i++) { const size_t k = size_t((start + i) & mask); x[size_t(i)] = {rl[k] * w[i], rr[k] * w[i]}; }
        for (int i = len; i < N; i++) x[size_t(i)] = {0, 0};
        fft.run(x.data(), false);
        float top = 0;
        for (int k = 0; k <= N / 2; k++) {
            const C a = x[size_t(k)], b = x[size_t((N - k) & (N - 1))];
            pw[size_t(k)] = .5f * (a.r * a.r + a.i * a.i + b.r * b.r + b.i * b.i);       // |L|^2 + |R|^2
            if (k > 1) top = std::max(top, pw[size_t(k)]);
        }
        c.n = 0; c.notes = 0; c.level = 0; c.at = start + len / 2;
        if (!(top > 1e-6f)) return;
        const float least = top * 1e-6f;
        int np = 0;
        for (int k = 2; k < N / 2 - 2; k++)
            if (pw[size_t(k)] > least && pw[size_t(k)] >= pw[size_t(k - 1)] && pw[size_t(k)] > pw[size_t(k + 1)]) pk[size_t(np++)] = k;
        if (np > Capture::kMax) {
            std::nth_element(pk.begin(), pk.begin() + Capture::kMax, pk.begin() + np, [&](int a, int b) { return pw[size_t(a)] > pw[size_t(b)]; });
            np = Capture::kMax; std::sort(pk.begin(), pk.begin() + np);
        }
        const float unit = full ? 1.f : .5f;                      // zero padding: the lobe is twice as wide in these bins
        double e = 0;
        for (int j = 0; j < np; j++) {
            const int k = pk[size_t(j)];
            const float a = std::log(pw[size_t(k - 1)] + 1e-20f), b = std::log(pw[size_t(k)] + 1e-20f), g = std::log(pw[size_t(k + 1)] + 1e-20f);
            const float den = a - 2.f * b + g;
            float d = den < -1e-6f ? .5f * (a - g) / den : 0.f;
            d = std::max(-.5f, std::min(.5f, d));
            const C za = x[size_t(k)], zb = x[size_t(N - k)];
            const C xl = {.5f * (za.r + zb.r), .5f * (za.i - zb.i)}, xr = {.5f * (za.i + zb.i), .5f * (zb.r - za.r)};
            const float amp = 4.f / float(len) / tables().w(d * unit);
            const float turn = full ? (k & 1 ? .5f : 0.f) : float(k & 3) * .25f;        // the phase in the middle of the window
            Partial& q = c.p[c.n];
            q.f = (float(k) + d) / float(N);
            q.l = std::sqrt(xl.r * xl.r + xl.i * xl.i) * amp; q.r = std::sqrt(xr.r * xr.r + xr.i * xr.i) * amp;
            q.pl = std::atan2(xl.i, xl.r) / (2 * kPi) + turn; q.pr = std::atan2(xr.i, xr.r) / (2 * kPi) + turn;
            e += double(q.l) * q.l + double(q.r) * q.r;
            c.n++;
        }
        c.level = float(std::sqrt(e * .25));                       // mean of both sides, as an effective level
        findNotes(c);
    }

private:
    void findNotes(Capture& c)
    {
        // bin -> partial, one bin of slack each side (closer partials win by strength)
        std::fill(owner.begin(), owner.end(), int16_t(-1));
        float res[Capture::kMax]; float top = 0;
        for (int j = 0; j < c.n; j++) { res[j] = c.p[j].l + c.p[j].r; top = std::max(top, res[j]); }
        for (int j = 0; j < c.n; j++) {
            const int k = int(c.p[j].f * N + .5f);
            for (int b = std::max(0, k - 1); b <= std::min(N / 2, k + 1); b++) if (owner[size_t(b)] < 0 || res[owner[size_t(b)]] < res[j]) owner[size_t(b)] = int16_t(j);
        }
        float first = 0;
        for (int it = 0; it < Capture::kNotes; it++) {
            int best = -1; float bs = 0;
            for (int j = 0; j < c.n; j++) {
                const float f = c.p[j].f;
                if (f > 1500.f / 44100.f || res[j] < top * .06f) continue;
                float s = 0, w = 1;
                for (int h = 1; h <= 8; h++, w *= .82f) {
                    const float fb = f * float(h) * N; if (fb > N / 2 - 2) break;
                    const int o = owner[size_t(int(fb + .5f))];
                    if (o >= 0 && std::fabs(c.p[o].f - f * float(h)) < .012f * f * float(h) + .5f / N) s += w * res[o];
                }
                if (s > bs) { bs = s; best = j; }
            }
            if (best < 0 || (it > 0 && bs < first * .22f)) break;
            if (it == 0) first = bs;
            const float f = c.p[best].f;
            float el = 0, er = 0;
            for (int h = 1; h <= 12; h++) {
                const float fb = f * float(h) * N; if (fb > N / 2 - 2) break;
                const int o = owner[size_t(int(fb + .5f))];
                if (o < 0 || std::fabs(c.p[o].f - f * float(h)) > .012f * f * float(h) + .5f / N) continue;
                const float sh = res[o] / (c.p[o].l + c.p[o].r + 1e-12f);
                el += sh * c.p[o].l * c.p[o].l; er += sh * c.p[o].r * c.p[o].r;
                res[o] *= h == 1 ? 0.f : .25f;
            }
            bool same = false;                                   // the same note twice (a split peak) counts once
            for (int k = 0; k < c.notes; k++) if (std::fabs(c.nf[k] - f) < .03f * f) same = true;
            if (same) continue;
            c.nf[c.notes] = f; c.nl[c.notes] = std::sqrt(el * .5f); c.nr[c.notes] = std::sqrt(er * .5f); c.notes++;
        }
    }
};

// two-pole state variable low pass, coefficient ramped by the caller
struct Svf {
    float a = 0, b = 0;
    float lp(float x, float g, float k) { const float h = 1.f / (1.f + g * (g + k)); const float v1 = (a + g * (x - b)) * h, v2 = b + g * v1; a = 2.f * v1 - a; b = 2.f * v2 - b; return v2; }
    void flush() { if (std::fabs(a) < 1e-15f) a = 0; if (std::fabs(b) < 1e-15f) b = 0; }
};

// x / sqrt(1 + x^2) with first-order antiderivative anti-aliasing
struct Sat {
    double x1 = 0, f1 = 1;
    float run(float x)
    {
        const double xd = x, f = std::sqrt(1.0 + xd * xd), d = xd - x1;
        double y;
        if (std::fabs(d) > 1e-4) y = (f - f1) / d; else { const double m = .5 * (xd + x1); y = m / std::sqrt(1.0 + m * m); }
        x1 = xd; f1 = f; return float(y);
    }
};
}  // namespace cz
