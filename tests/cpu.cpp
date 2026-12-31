// CPU of the worst settings, best of 5, and the memory one instance takes. MIT (c) 2026 GreasyCratez.
#include "common.h"
#include <chrono>
#include <cstdlib>
#include <new>
static size_t gBytes = 0;
void* operator new(size_t n) { gBytes += n; if (void* p = std::malloc(n ? n : 1)) return p; std::abort(); }
void* operator new[](size_t n) { return operator new(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, size_t) noexcept { std::free(p); }
void operator delete[](void* p, size_t) noexcept { std::free(p); }
int main()
{
    mpc::ScopedDenormalsOff off;
    const Stereo in = guitar(4.f);
    const size_t before = gBytes; { Host h; std::printf("memory per instance: %.2f MB\n", double(gBytes - before) / 1e6); }
    for (int v = 0; v < 10; v++) for (int k = 0; k < 2; k++) {
        double best = 1e9, block = 0;
        for (int rep = 0; rep < 3; rep++) {
            Host h; h.set(pVoice, float(v)); h.set(pTime, 85);
            if (k == 1) { h.set(pDrive, 70); h.set(pTone, 50); h.set(pLDepth, 50); h.set(pWidth, 60); h.set(bBend, 1); for (int i = bFlutter; i < bBend; i++) h.set(i, 80); }
            const auto a = std::chrono::steady_clock::now(); auto last = a; double worst = 0;
            h.run(in, 128, [&](size_t) { const auto t = std::chrono::steady_clock::now(); worst = std::max(worst, std::chrono::duration<double>(t - last).count()); last = t; });
            const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count(); if (t < best) { best = t; block = worst; }
        }
        std::printf("voice %d %-10s %.2f %% of one PC core, slowest block of 128: %.0f us of 2900\n", v, k ? "everything" : "plain", best / 4.0 * 100, block * 1e6);
    }
}
