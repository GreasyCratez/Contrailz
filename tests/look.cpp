// Renders one voice for a look at the numbers and the spectrogram. MIT (c) 2026 GreasyCratez.
#include "common.h"
int main(int, char**)
{
    mpc::ScopedDenormalsOff dn;
    Stereo in = guitar(4.f); const Stereo q = silence(2.f); in.l.insert(in.l.end(), q.l.begin(), q.l.end()); in.r = in.l;
    writeWav("build/demos/look_dry.wav", in);
    for (int v = 0; v < 10; v++) for (int dry : {0}) {
        Host h; h.set(pVoice, float(v)); h.set(pDry, float(dry)); h.set(pTrigger, 1); h.set(pTime, 60); h.set(pShape, 42); h.set(pDim, 40);
        const Stereo o = h.run(in);
        std::printf("voice %d: triggers %d  loud %.1f dB (dry %.1f)  peak %.3f  after %.4f  notes %d partials %d finite %d\n", v, h.p->core().triggers(), loud(o, 0, 176400), loud(in, 0, 176400), peak(o), peak(o, 5 * 44100), h.p->core().capture(0).notes, h.p->core().capture(0).n, finite(o));
        for (int j = 0; j < h.p->core().capture(0).notes; j++) std::printf("   %.2f Hz %.3f", h.p->core().capture(0).nf[j] * SR, h.p->core().capture(0).nl[j]);
        std::printf("\n");
        writeWav(("build/demos/look_" + std::to_string(v) + ".wav").c_str(), o);
    }
}
