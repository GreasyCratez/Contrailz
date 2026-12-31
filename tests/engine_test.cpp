// Contrailz's own checks. MIT (c) 2026 GreasyCratez.
#include "common.h"
static int fails = 0, checks = 0;
static void check(bool ok, const char* what, double v = 0)
{
    checks++; if (!ok) fails++;
    std::printf("%s %-70s %.4f\n", ok ? "  ok  " : " FAIL ", what, v);
}
typedef std::vector<std::pair<int, float>> Sets;
static void setAll(Host& h, const Sets& s) { for (auto& p : s) h.set(p.first, p.second); }
static double rms(const Stereo& s, double from, double to)
{
    double e = 0; size_t n = 0;
    for (size_t i = size_t(from * SR); i < size_t(to * SR) && i < s.l.size(); i++) { e += double(s.l[i]) * s.l[i] + double(s.r[i]) * s.r[i]; n += 2; }
    return std::sqrt(e / std::max<size_t>(1, n));
}
static double db(double v) { return 20 * std::log10(v + 1e-12); }
// Goertzel magnitude
static double tone(const Buf& b, double f, double from, double to)
{
    const size_t a = size_t(from * SR), z = std::min(b.size(), size_t(to * SR));
    double re = 0, im = 0;
    for (size_t i = a; i < z; i++) { const double w = .5 - .5 * std::cos(2 * M_PI * double(i - a) / double(z - a)); re += b[i] * w * std::cos(2 * M_PI * f * i / SR); im += b[i] * w * std::sin(2 * M_PI * f * i / SR); }
    return 4 * std::sqrt(re * re + im * im) / double(z - a);
}
static double peakFreq(const Buf& b, double lo, double hi, double from, double to)
{
    double best = lo, bv = 0;
    for (double f = lo; f <= hi; f *= 1.004) { const double m = tone(b, f, from, to); if (m > bv) { bv = m; best = f; } }
    return best;
}
// frequency from rising zero crossings inside the loud parts of one second
static double zeroFreq(const Buf& b, double from)
{
    const size_t a = size_t(from * SR); float pk = 0; for (size_t i = a; i < a + 44100; i++) pk = std::max(pk, std::fabs(b[i]));
    double sum = 0; int n = 0; size_t last = 0;
    for (size_t i = a; i < a + 44100; i++)
        if (b[i - 1] <= 0 && b[i] > 0 && std::fabs(b[i + 10]) > pk * .4f) { if (last && i - last < 200) { sum += double(i - last); n++; } last = i; }
    return n ? SR * n / sum : 0.0;
}
static Stereo burst(float f, float amp, float len, float total)
{
    Stereo s = sine(f, amp, total);
    for (size_t i = 0; i < s.l.size(); i++) { const float t = i / SR; const float g = t > len ? 0.f : std::min(1.f, std::min(t * 500.f, (len - t) * 500.f)); s.l[i] *= g; s.r[i] *= g; }
    return s;
}
static double jolt(const Stereo& s, size_t from, size_t to)
{
    double m = 0;
    for (size_t i = std::max<size_t>(from, 2); i < to && i < s.l.size(); i++) m = std::max(m, std::fabs(double(s.l[i]) - 2.0 * s.l[i - 1] + s.l[i - 2]));
    return m;
}
using namespace cz;
enum { Poly, Mono, Manual };
static const float SQ = 42, INF = 85, REP = 95;
// a quiet sine that starts at once (one trigger), the control moved and moved back; the largest second difference near
// the moves against the same stretch with the control standing still in either place
static double worstClick = 0;
static void clickTest(const char* name, const Sets& base, int param, float a, float b, double limit = 1.0)
{
    const Stereo in = sine(220.f, .2f, 4.f);
    const size_t t1 = 66150, t2 = 110250;
    Host moved; setAll(moved, base); moved.set(param, a);
    const Stereo o = moved.run(in, 64, [&](size_t s) { if (s >= t1 && s < t1 + 64) moved.set(param, b); if (s >= t2 && s < t2 + 64) moved.set(param, a); });
    Host ha; setAll(ha, base); ha.set(param, a); const Stereo sa = ha.run(in, 64);
    Host hb; setAll(hb, base); hb.set(param, b); const Stereo sb = hb.run(in, 64);
    double worst = 0;
    for (size_t t : {t1, t2}) {
        const double still = std::max(jolt(sa, t - 4000, t + 12000), jolt(sb, t - 4000, t + 12000));
        worst = std::max(worst, jolt(o, t, t + 12000) / (still + .0006));
    }
    worstClick = std::max(worstClick, worst / limit);
    char what[96]; std::snprintf(what, sizeof what, "click: %s", name);
    check(worst < 2.0 * limit && finite(o), what, worst);
}
static const char* VN[10] = {"Blur 0", "Blur +1", "Blur -1", "Blur +/-1", "Synth A", "Synth B", "Glitch A", "Glitch B", "Swell A", "Swell B"};
static Sets wet(int voice) { return {{pVoice, float(voice)}, {pDry, 0}, {pTrigger, Mono}, {pShape, SQ}, {pTime, INF}, {pDim, 0}}; }
static double cents(double a, double b) { return 1200 * std::log2(a / b); }

int main()
{
    mpc::ScopedDenormalsOff noDenormals;
    std::printf("== pass, bypass, safety\n");
    for (int v = 0; v < 10; v++) {
        Host h; setAll(h, {{pVoice, float(v)}, {pEngage, 0}, {pDrive, 60}, {pTone, 20}, {pVolume, 6}});
        const Stereo in = guitar(2.f); h.run(silence(.2f)); const Stereo o = h.run(in, 97);
        check(o.l == in.l && o.r == in.r, (std::string("Engage off is bit-exact: ") + VN[v]).c_str());
    }
    for (int v = 0; v < 10; v++) {
        Host a; a.set(pVoice, float(v)); a.set(pLDepth, 20); const Stereo in = guitar(4.f); const Stereo o1 = a.run(in, 32);
        Host b; b.set(pVoice, float(v)); b.set(pLDepth, 20); const Stereo o2 = b.run(in, 512);
        double d = 0; for (size_t i = 0; i < o1.l.size(); i++) d = std::max(d, std::fabs(double(o1.l[i]) - o2.l[i]));
        check(d < 1e-6, (std::string("blocks of 32 and 512 sound the same: ") + VN[v]).c_str(), d);
        Host c; c.set(pVoice, float(v)); c.set(pLDepth, 20); for (int i = bFlutter; i < bBend; i++) c.set(i, 80);
        const Stereo o3 = c.run(in, 32); check(o3.l == o1.l && o3.r == o1.r, "   Bend off: bit-identical whatever the bent knobs say");
        Host z; z.set(pVoice, float(v)); check(peak(z.run(silence(2.f))) < 1e-7f, "   silence in, silence out");
        Host n; n.set(pVoice, float(v)); Stereo bad = guitar(4.f);
        for (size_t i = 22050; i < 22100; i++) bad.l[i] = i & 1 ? NAN : INFINITY; for (size_t i = 30000; i < 30040; i++) bad.r[i] = 1e30f;
        const Stereo o4 = n.run(bad); check(finite(o4) && peak(o4) < 1.f && rms(o4, 2, 4) > .005, "   NaN, infinity and 1e30 do not stick", peak(o4));
    }
    std::printf("== blur\n");
    for (float f : {41.2f, 55.f, 82.4f, 146.8f, 440.f, 1318.5f}) {
        Host h; setAll(h, wet(vBlur0));
        const Stereo o = h.run(burst(f, .3f, .4f, 4.f));
        const double got = peakFreq(o.l, f * .9, f * 1.1, 1.5, 3.5);
        char w[80]; std::snprintf(w, sizeof w, "Blur holds %.1f Hz (cents off)", f); check(std::fabs(cents(got, f)) < 8, w, cents(got, f));
        const double lvl = db(rms(o, 1.5, 3.5) / (.3 / std::sqrt(2.0)));
        std::snprintf(w, sizeof w, "   level against the note (dB)"); check(std::fabs(lvl) < 4, w, lvl);
    }
    {
        Host h; setAll(h, wet(vBlur0)); const Stereo o = h.run(burst(220, .3f, .4f, 62.f));
        check(std::fabs(db(rms(o, 58, 61) / rms(o, 1, 4))) < .3, "Infinite: the same level after a minute (dB)", db(rms(o, 58, 61) / rms(o, 1, 4)));
        double lo = 9, hi = 0; for (double t = 1; t < 5; t += .02) { const double r = rms(o, t, t + .02); lo = std::min(lo, r); hi = std::max(hi, r); }
        check(hi / lo < 1.1, "   and no flutter in the held note (max / min of 20 ms)", hi / lo);
    }
    for (int v = vBlur0; v <= vBlurBoth; v++) {
        Host h; setAll(h, wet(v)); const Stereo o = h.run(burst(330, .3f, .4f, 4.f));
        const double a = tone(o.l, 330, 1.5, 3.5), up = tone(o.l, 660, 1.5, 3.5), dn = tone(o.l, 165, 1.5, 3.5);
        const bool wantUp = v == vBlurUp || v == vBlurBoth, wantDn = v == vBlurDn || v == vBlurBoth;
        check((up / a > .5) == wantUp && (up / a < .02) == !wantUp, (std::string(VN[v]) + ": octave above").c_str(), up / a);
        check((dn / a > .5) == wantDn && (dn / a < .02) == !wantDn, "   octave below", dn / a);
    }
    {   // the attack is gone: the wet starts after the note and carries none of its click
        Host h; setAll(h, wet(vBlur0)); const Stereo o = h.run(burst(220, .3f, .5f, 2.f));
        size_t first = 0; for (size_t i = 0; i < o.l.size(); i++) if (std::fabs(o.l[i]) > .05f) { first = i; break; }
        check(first > 1500 && first < 4000, "the held note speaks 35 to 90 ms after the attack (ms)", first / 44.1);
        // pitch bend while Dimension moves
        Host k; setAll(k, wet(vBlur0)); k.set(pDim, 60);
        const Stereo q = k.run(burst(440, .3f, .4f, 6.f), 64, [&](size_t s) { if (s >= 132300) k.set(pDim, 80); });
        const double in = tone(q.l, 440, 1.5, 2.9), side = [&] { double m = 0; for (double f = 230; f < 425; f += 4) m = std::max(m, tone(q.l, f, 3.0, 3.3)); return m; }();
        check(side > in * .04, "Dimension on the move bends the pitch down (level of the bent sound)", side / in);
        const double later = [&] { double m = 0; for (double f = 230; f < 425; f += 4) m = std::max(m, tone(q.l, f, 4.8, 5.8)); return m; }();
        check(later < in * .02, "   and it settles", later / in);
    }
    std::printf("== synth\n");
    for (int v : {int(vSynthA), int(vSynthB)}) for (float f : {55.f, 110.f, 261.6f, 523.f}) {
        Host h; setAll(h, wet(v)); h.set(pDim, 100); const Stereo o = h.run(burst(f, .3f, .4f, 4.f));
        const double got = peakFreq(o.l, f * .9, f * 1.1, 1.5, 3.5), a = tone(o.l, got, 1.5, 3.5);
        double b = 0; for (int k = 3; k < 8; k++) { double m = 0; for (double d = -.006; d < .0061; d += .0005) m = std::max(m, tone(o.l, got * k * (1 + d), 1.5, 3.5)); b += m; }
        char w[80]; std::snprintf(w, sizeof w, "%s: %.0f Hz stays in tune (cents off)", VN[v], f); check(std::fabs(cents(got, f)) < 12, w, cents(got, f));
        check(b / a > (v == vSynthA ? .35 : .08), "   and has harmonics the sine did not have", b / a);
    }
    {
        Host h; setAll(h, wet(vSynthB)); h.set(pDim, 80);
        Stereo in = burst(220, .15f, .5f, 4.f); for (float f : {277.2f, 329.6f}) { const Stereo b = burst(f, .15f, .5f, 4.f); for (size_t i = 0; i < in.l.size(); i++) { in.l[i] += b.l[i]; in.r[i] += b.r[i]; } }
        h.run(in); check(h.p->core().capture(0).notes == 3, "a chord of three notes is heard as three", h.p->core().capture(0).notes);
        double last = 0; bool ok = true;
        for (float d : {0.f, 30.f, 60.f, 100.f}) { Host k; setAll(k, wet(vSynthA)); k.set(pDim, d); const Stereo o = k.run(burst(110, .3f, .4f, 3.f)); double hi = 0; for (size_t i = 44100; i < 110000; i++) hi += std::fabs(o.l[i] - o.l[i - 1]) / 66000; ok = ok && hi > last; last = hi; }
        check(ok, "Dimension opens the low pass (the brightness grows at every step)", last);
    }
    std::printf("== envelope\n");
    for (float t : {20.f, 40.f, 60.f}) {
        Host h; setAll(h, wet(vBlur0)); h.set(pTime, t); const Stereo o = h.run(burst(330, .3f, .15f, 4.f));
        double a = -1, b = 0; for (double x = 0; x < 3.9; x += .005) if (rms(o, x, x + .005) > .04) { if (a < 0) a = x; b = x; }
        char w[80]; std::snprintf(w, sizeof w, "Env Time %.0f lasts %.3f s", t, double(envSeconds(t * .01f))); check(std::fabs((b - a) - envSeconds(t * .01f)) < .035, w, b - a);
    }
    {
        const char* n[5] = {"Fall", "Triangle", "Square", "Sine", "Rise"}; const float at[5] = {8, 25, 42, 58, 75};
        for (int k = 0; k < 5; k++) {
            Host h; setAll(h, wet(vBlur0)); h.set(pTime, 60); h.set(pShape, at[k]); const Stereo o = h.run(burst(330, .3f, .15f, 4.f));
            const double T = envSeconds(.6f), s = .062, a = rms(o, s + T * .08, s + T * .14), m = rms(o, s + T * .47, s + T * .53), z = rms(o, s + T * .86, s + T * .92);
            const bool ok = k == 0 ? a > m && m > z : k == 1 || k == 3 ? m > 1.9 * a && m > 1.9 * z : k == 2 ? a > .9 * m && z > .9 * m : z > m && m > a;
            char w[80]; std::snprintf(w, sizeof w, "%s: start %.2f middle %.2f end %.2f", n[k], a / .21, m / .21, z / .21); check(ok, w);
        }
        Host h; setAll(h, wet(vBlur0)); h.set(pTime, 60); h.set(pShape, 92); const Stereo o = h.run(burst(330, .3f, .15f, 4.f));
        double lo = 9, hi = 0; for (double x = .15; x < 1.6; x += .05) { const double r = rms(o, x, x + .02); lo = std::min(lo, r); hi = std::max(hi, r); } check(hi > lo * 1.8, "Random: the level jumps about", hi / lo);
    }
    for (float sh : {36.f, 42.f, 48.f}) {
        Host h; setAll(h, wet(vBlur0)); h.set(pTime, REP); h.set(pShape, sh); const Stereo o = h.run(burst(330, .3f, .15f, 12.f));
        int edges = 0; double first = 0, lastE = 0; bool up = false;
        for (double x = 0; x < 11.9; x += .002) { const double r = rms(o, x, x + .004); if (!up && r > .12) { up = true; if (!edges) first = x; lastE = x; edges++; } if (up && r < .05) up = false; }
        const double p = (lastE - first) / std::max(1, edges - 1), want = repeatSeconds(sh * .01f);
        char w[80]; std::snprintf(w, sizeof w, "Repeat Waveform at shape %.0f: every %.3f s", sh, want); check(std::fabs(p - want) < want * .03, w, p);
    }
    {   // poly channels half a turn apart, mono in step
        for (int m : {int(Poly), int(Mono)}) {
            Host h; setAll(h, wet(vBlur0)); h.set(pTrigger, float(m)); h.set(pTime, REP); h.set(pShape, 44);
            Stereo in = burst(330, .3f, .2f, 8.f); const Stereo b = burst(495, .3f, .2f, 8.f); for (size_t i = 22050; i < in.l.size(); i++) { in.l[i] += b.l[i - 22050]; in.r[i] += b.r[i - 22050]; }
            const Stereo o = h.run(in); double ab = 0, na = 0, nb = 0;
            for (double x = 2; x < 7.5; x += .04) { const double a = tone(o.l, 330, x, x + .04), c = tone(o.l, 495, x, x + .04); ab += a * c; na += a * a; nb += c * c; }
            if (m == Poly) check(ab / std::sqrt(na * nb) < .35, "Poly repeats: A and B take turns (likeness)", ab / std::sqrt(na * nb));
            else check(na < nb * .02, "Mono: the second note cancels the first", na / nb);
        }
    }
    std::printf("== triggers and keys\n");
    {
        for (int k = 0; k < 3; k++) { Host h; const Stereo in = k == 0 ? guitar(4.f) : k == 1 ? drums(4.f) : bass808(6.f); h.run(in); const int want = k == 0 ? 8 : k == 1 ? 8 : 8, got = h.p->core().triggers();
            check(k == 1 ? got >= 7 && got <= 20 : got == want, k == 0 ? "8 chords, 8 triggers" : k == 1 ? "drums: at least each kick and snare" : "8 bass notes, 8 triggers", got); }
        Host a, b; a.set(pSens, 0); b.set(pSens, 100); Stereo in = guitar(4.f); for (auto& v : in.l) v *= .15f; in.r = in.l; a.run(in); b.run(in);
        check(a.p->core().triggers() == 0 && b.p->core().triggers() >= 8, "quiet playing: nothing at Sensitivity 0, every chord at 100", b.p->core().triggers());
        Host l; l.set(pLearn, 1); Stereo q = guitar(5.f); for (auto& v : q.l) v *= .3f; q.r = q.l; l.run(q);
        check(!l.p->getBool(pLearn) && l.p->get(pSens) > 40, "Learn: sets Sensitivity by itself and goes out", l.p->get(pSens));
        Host l2; l2.set(pLearn, 1); q = guitar(5.f); for (auto& v : q.l) v *= 2.f; q.r = q.l; l2.run(q); check(l2.p->get(pSens) < l.p->get(pSens) - 15, "   harder playing makes it less sensitive", l2.p->get(pSens));
    }
    for (int v : {int(vBlur0), int(vSynthA), int(vGlitchA)}) {
        Host h; setAll(h, wet(v)); h.set(pTrigger, Manual); h.set(pDim, v == vSynthA ? 80 : 0); h.set(pTime, 40);
        const Stereo o = h.run(sine(330, .2f, 6.f), 64, [&](size_t s) { const double t = s / 44100.; h.set(pA, t > 1 && t < 3 ? 1 : 0); });
        check(rms(o, 0, .99) < 1e-6 && rms(o, 1.4, 2.95) > .03 && rms(o, 3.8, 6) < 1e-4, (std::string("Manual, Toggle: A on at 1 s, off at 3 s: ") + VN[v]).c_str(), rms(o, 1.4, 2.95));
    }
    {
        Host h; setAll(h, wet(vBlur0)); h.set(pTrigger, Manual); h.set(pFoot, 1);
        Stereo in = sine(330, .2f, 3.f); const Stereo b = sine(550, .2f, 6.f); in.l.insert(in.l.end(), b.l.begin(), b.l.end()); in.r = in.l;
        const Stereo o = h.run(in, 64, [&](size_t s) { const double t = s / 44100.; h.set(pA, (t > 1) + (t > 4) + (t > 6) + (t > 6.2) & 1 ? 1.f : 0.f); });
        check(tone(o.l, 330, 2, 3.8) > .1 && tone(o.l, 550, 4.3, 5.8) > .1 && tone(o.l, 330, 4.3, 5.8) < .01, "Latch: a second press takes a new note", tone(o.l, 550, 4.3, 5.8));
        check(rms(o, 8.2, 9) < 1e-3, "   and a quick double press clears it", rms(o, 8.2, 9));
        Host two; setAll(two, wet(vBlur0)); two.set(pTrigger, Manual);
        const Stereo p = two.run(in, 64, [&](size_t s) { const double t = s / 44100.; two.set(pA, t > 1); two.set(pB, t > 4); });
        check(tone(p.l, 330, 6, 8) > .1 && tone(p.l, 550, 6, 8) > .1, "A and B hold two different notes at once", tone(p.l, 330, 6, 8));
    }
    for (int on = 0; on < 2; on++) {
        Host h; setAll(h, wet(vBlur0)); h.set(pTime, 60); h.set(pTails, float(on));
        const Stereo in = burst(330, .3f, 1.f, 5.f);
        const Stereo o = h.run(in, 64, [&](size_t s) { h.set(pEngage, s < 44100 ? 1.f : 0.f); });
        if (on) check(rms(o, 1.05, 1.2) > .005 && rms(o, 4.5, 5) < 1e-5, "Tails on: the effect rings out after Engage goes off, then stops", rms(o, 1.05, 1.2));
        else check(rms(o, 1.05, 5) == 0, "Tails off: nothing is left after Engage goes off", rms(o, 1.05, 5));
    }
    std::printf("== glitch\n");
    for (int z = 0; z < 4; z++) {
        Host h; setAll(h, wet(vGlitchA)); h.set(pDim, 12.5f + 25 * z); Stereo in = silence(4.f); for (size_t i = 22050; i < 22350; i++) in.l[i] = in.r[i] = .5f * std::sin(.3f * (i - 22050)) * (1 - (i - 22050) / 300.f);
        const Stereo o = h.run(in); std::vector<double> at; for (size_t i = 0; i < o.l.size(); i++) if (std::fabs(o.l[i]) > .15f && (at.empty() || i - at.back() > 900)) at.push_back(double(i));
        const double p = at.size() > 2 ? (at.back() - at.front()) / (at.size() - 1) / SR : 0; char w[80]; std::snprintf(w, sizeof w, "Glitch A: loop %d is %.0f ms", z + 1, loopSeconds(z) * 1000); check(std::fabs(p - loopSeconds(z)) < .002, w, p * 1000);
    }
    {
        // six notes, one after the other; then Dimension scrolls through the memory
        Host h; setAll(h, wet(vGlitchB)); Stereo in = silence(40.f); const float notes[8] = {200, 260, 330, 420, 520, 640, 800, 1000};
        for (int k = 0; k < 48; k++) { const size_t a = size_t(k * .5 * SR); for (size_t i = 0; i < 13000; i++) { const float g = std::min(1.f, i / 60.f) * std::min(1.f, (13000 - i) / 300.f); in.l[a + i] = in.r[a + i] = .3f * g * std::sin(6.2831853f * notes[k % 8] * i / SR); } }
        const Stereo o = h.run(in, 64, [&](size_t s) { const double t = s / 44100.; if (t > 26) h.set(pDim, float(std::fmod((t - 26) / 6.0, 1.0) * 100)); });
        int heard = 0; double last = 0; for (int k = 0; k < 6; k++) { double bf = 0, bv = 0; for (float f : notes) { const double m = tone(o.l, f, 26.2 + k, 26.8 + k); if (m > bv) { bv = m; bf = f; } } if (bv > .05 && bf != last) heard++; last = bf; }
        check(heard >= 4, "Glitch B: Dimension scrolls through the stored notes (changes in six steps)", heard);
        int n0 = 0; for (float t : {0.f, 40.f, 85.f}) { Host k; setAll(k, wet(vGlitchB)); k.set(pTime, t); k.set(pDry, 20); k.set(pShape, SQ); const Stereo g = guitar(30.f); const Stereo r = k.run(g); int on = 0; for (double x = 0; x < 29.9; x += .1) { double d = 0; for (size_t i = size_t(x * SR); i < size_t((x + .1) * SR); i++) d += std::fabs(r.l[i] - g.l[i] * .2f); if (d / 4410 > .01) on++; } std::printf("       Env Time %.0f: a loop is heard %.0f %% of the time\n", t, on / 2.99); if (t == 0) n0 = on; else if (t == 85) check(on > n0 * 2 && n0 > 0, "   Env Time: seldom at 0, after every note at Infinite"); }
        Host d; setAll(d, wet(vGlitchB)); d.set(pTime, 30); d.set(pDry, 0); const Stereo g = guitar(12.f), r = d.run(g); int same = 0, other = 0; for (double x = .5; x < 11.9; x += .05) { double e = 0, s0 = 0; for (size_t i = size_t(x * SR); i < size_t((x + .05) * SR); i++) { e += std::fabs(r.l[i] - g.l[i]); s0 += std::fabs(g.l[i]); } (e < .06 * s0 ? same : other)++; }
        check(same > 20 && other > 10, "Glitch B, Dry 0: the loops interrupt the dry sound (50 ms pieces of pure dry)", same);
    }
    std::printf("== swell\n");
    for (int v : {int(vSwellA), int(vSwellB)}) {
        Host h; setAll(h, wet(v)); h.set(pTime, 48); h.set(pShape, 75); const Stereo o = h.run(sine(220, .25f, 3.f));
        check(rms(o, 0, .08) < .25 * rms(o, 1.2, 2.5) && rms(o, 1.2, 2.5) > .04, (std::string(VN[v]) + ", Mono: rises, then stays open").c_str(), rms(o, 1.2, 2.5));
        h.set(pTrigger, Poly); Host p; setAll(p, wet(v)); p.set(pTrigger, Poly); p.set(pTime, 48); p.set(pShape, 25); const Stereo q = p.run(sine(220, .25f, 3.f)); check(rms(q, 1.6, 2.9) < 1e-3, "   Poly: the whole shape, then shut", rms(q, 1.6, 2.9));
        Host m; setAll(m, wet(v)); m.set(pTrigger, Manual); m.set(pDim, 60); const Stereo r = m.run(sine(220, .25f, 5.f), 64, [&](size_t s) { const double t = s / 44100.; m.set(pB, t > 1 && t < 2); });
        check(rms(r, 0, .99) < 1e-6 && rms(r, 1.2, 1.9) > .04 && rms(r, 2.15, 2.5) > .003 && rms(r, 4.6, 5) < .02, "   Manual: passes while B is down, the delay rings after", rms(r, 2.15, 2.5));
    }
    {
        Host h; setAll(h, wet(vSwellB)); Stereo in = sine(220, .25f, 3.f); for (size_t i = 0; i < in.l.size(); i++) in.l[i] = in.r[i] = in.l[i] * std::exp(-1.6f * i / SR); const Stereo o = h.run(in);
        check(db(rms(o, 2, 2.5) / rms(o, .3, .8)) > -9, "Swell B sustains: the note falls 24 dB, the fuzz less than 9", db(rms(o, 2, 2.5) / rms(o, .3, .8)));
        const double a = tone(o.l, 220, .5, 2), c = tone(o.l, 660, .5, 2); check(c > a * .15, "   with harmonics", c / a);
    }
    std::printf("== movement\n");
    {
        Host h; setAll(h, wet(vBlur0)); h.set(pDim, 50); h.set(pLDepth, 20); h.set(pLFreq, 70); h.set(pLShape, 1); float lo = 9, hi = 0; h.run(sine(220, .1f, 6.f), 64, [&](size_t p) { if (p < 22050) return; const float d = h.p->core().dimension(); lo = std::min(lo, d); hi = std::max(hi, d); });
        check(std::fabs(lo - .4f) < .02f, "LFO: Dimension 50, Depth 20 (manual: 40 to 60): lowest", lo); check(std::fabs(hi - .6f) < .02f, "   highest", hi);
        Host s; setAll(s, wet(vBlur0)); s.bpm = 120; s.playing = true; s.set(pSync, 6); s.set(pDim, 50); s.set(pLDepth, 30); s.set(pLShape, 2); int flips = 0; bool was = false; s.run(silence(8.f), 64, [&](size_t) { const bool up = s.p->core().dimension() > .5f; if (up != was) flips++; was = up; });
        check(std::abs(flips - 32) <= 2, "LFO Sync 1/4 at 120: two turns a second (flips in 8 s)", flips);
        Host e; setAll(e, wet(vBlur0)); e.set(pMod, 1); e.set(pDim, 20); e.set(pLDepth, 50); e.set(pLFreq, 55); e.set(pLShape, 0); float a = 0, b = 0, c = 0; e.run(burst(220, .3f, .5f, 5.f), 64, [&](size_t p) { const float d = e.p->core().dimension(); if (p < 4000) a = std::max(a, d); if (p > 176400) { b = d; } c = d; }); (void)c;
        check(a > .55f && std::fabs(b - .2f) < .01f, "Envelope source: plays once per note, then rests on the knob", a);
    }
    for (int which = 0; which < 2; which++) {
        const int knob = which ? pDrive : pDim, rec = which ? pRecDrive : pRecDim;
        Host h; setAll(h, wet(vBlur0)); h.set(knob, 20);
        std::vector<float> seen; h.run(sine(220, .1f, 9.f), 64, [&](size_t s) { const double t = s / 44100.; if (t > 1 && t < 2) { h.set(rec, 1); h.set(knob, float(20 + 60 * (t - 1))); } else if (t >= 2 && t < 7) h.set(rec, 0); else if (t >= 7) h.set(knob, 10); if (!which) seen.push_back(h.p->core().dimension()); });
        if (!which) { const size_t k = seen.size() / 9; float lo = 9, hi = 0; for (size_t i = 3 * k; i < 6 * k; i++) { lo = std::min(lo, seen[i]); hi = std::max(hi, seen[i]); } check(lo < .3f && hi > .7f, "Record Dim: the movement loops after the key goes out (range)", hi - lo); check(std::fabs(seen.back() - .1f) < .01f, "   and the knob takes over when it is moved", seen.back()); }
        else check(!h.p->core().gDrive.play.load(), "Record Drive: stops when the knob is moved");
        Host t; t.set(rec, 1); t.run(silence(10.6f), 64, [&](size_t s) { t.set(knob, float((s / 4410) % 50)); }); check(!t.p->getBool(rec) && (which ? t.p->core().gDrive : t.p->core().gDim).play.load(), "   ten seconds: stops by itself and loops");
    }
    std::printf("== output stage\n");
    {
        for (float d : {0.f, 25.f, 50.f, 75.f, 100.f}) { Host h; setAll(h, wet(vSwellA)); h.set(pTrigger, Manual); h.set(pDrive, d); h.set(pDry, 50); const Stereo o = h.run(sine(220, .25f, 1.5f)); const double lv = db(rms(o, .5, 1.5) / (.25 / std::sqrt(2.))); char w[80]; std::snprintf(w, sizeof w, "Drive %.0f, Auto Gain: level against dry (dB)", d); check(std::fabs(lv + 1.1) < 2.2, w, lv); }
        { double was = 0; bool moves = true; for (float d : {30.f, 40.f, 50.f, 60.f, 70.f, 80.f, 90.f, 100.f}) {           // dry over effect, a held 220 against a dry 660
            Host h; setAll(h, wet(vBlur0)); h.set(pTrigger, Manual); h.set(pDry, d); h.run(sine(220, .2f, .5f)); h.set(pA, 1); h.run(sine(220, .2f, .3f));
            const Stereo o = h.run(sine(660, .2f, 2.f)); const double ratio = tone(o.l, 660, 1, 2) / std::max(1e-9, tone(o.l, 220, 1, 2)); if (ratio < was * 1.02) moves = false; was = ratio;
            if (d == 100.f) check(std::fabs(db(rms(o, 1, 2) / (.2 / std::sqrt(2.)))) < .8, "Dry 100: the dry sound at its own level (dB)", db(rms(o, 1, 2) / (.2 / std::sqrt(2.)))); }
          check(moves, "Dry: every step from 30 to 100 brings the dry sound further forward"); }
        Host g; setAll(g, wet(vSwellA)); g.set(pTrigger, Manual); g.set(pDrive, 80); g.set(pDry, 50); g.set(pGain, 0); const Stereo o = g.run(sine(220, .1f, 1.5f)); check(db(rms(o, .5, 1.5) / .0707) > 6, "Auto Gain off: Drive also makes it louder (dB)", db(rms(o, .5, 1.5) / .0707));
        Host al; setAll(al, wet(vSwellA)); al.set(pTrigger, Manual); al.set(pDry, 50); al.set(pDrive, 100); const Stereo q = al.run(sine(5000, .3f, 1.5f)); double worst = 0; const double f0 = tone(q.l, 5000, .5, 1.5); for (double f = 300; f < 4700; f += 50) worst = std::max(worst, tone(q.l, f, .5, 1.5)); check(db(worst / f0) < -34, "Drive full on 5 kHz: the worst fold-back below it (dB)", db(worst / f0));
        double hi[3]; int k = 0; for (float t : {100.f, 50.f, 0.f}) { Host h; setAll(h, wet(vSwellA)); h.set(pTrigger, Manual); h.set(pDry, 50); h.set(pTone, t); hi[k++] = db(rms(h.run(sine(6000, .2f, 1.f)), .4, 1) / (.2 / std::sqrt(2.))); } check(hi[0] > -2.5 && hi[1] < hi[0] - 5 && hi[2] < hi[1] - 15, "Tone: open at 100, rolls the highs off below (dB at 6 kHz, Tone 0)", hi[2]);
        for (float f : {41.f, 60.f, 100.f}) { Host h; const Stereo r = h.run(sine(f, .3f, 3.f)); const double lv = db(rms(r, 1.5, 3) / (.3 / std::sqrt(2.))); char w[80]; std::snprintf(w, sizeof w, "Init keeps the lows: %.0f Hz (dB)", f); check(lv > -3, w, lv); }
    }
    std::printf("== User sounds, Defaults, project\n");
    {
        Host h; setAll(h, {{pVoice, vSynthB}, {pDim, 77}, {pDry, 11}, {pTime, 85}}); h.run(silence(.1f)); h.set(pSaveA, 1); h.run(silence(1.f)); check(!h.p->getBool(pSaveA), "Save User A: done, and its lamp goes out");
        setAll(h, {{pVoice, vBlur0}, {pDim, 5}, {pDry, 90}, {pTime, 10}}); h.run(silence(.5f)); h.set(pVoice, vUserA); h.run(silence(.5f));
        check(h.p->get(pDim) == 77 && h.p->get(pDry) == 11 && h.p->settings().voice == vSynthB, "Voice on User A brings the saved knobs and voice back", h.p->get(pDim));
        const std::vector<uint8_t> st = h.p->internalSaveState(); Host n; const bool ok = n.p->internalLoadState(st.data(), st.size()); n.p->reset(); n.run(silence(.3f)); n.set(pVoice, 0); n.run(silence(.3f)); n.set(pDim, 1); n.set(pVoice, vUserA); n.run(silence(.3f));
        check(ok && n.p->get(pDim) == 77 && n.p->settings().voice == vSynthB, "a saved project keeps the User sounds", n.p->get(pDim));
        for (size_t cut : {size_t(20), st.size() / 2, st.size() - 3}) { Host c; c.p->internalLoadState(st.data(), cut); c.p->reset(); check(finite(c.run(guitar(.5f))), "   a cut-off project file is survived"); }
        h.set(pDefaults, 1); h.run(silence(1.f)); check(h.p->get(pDry) == 11 && h.p->getBool(pDefaults), "Defaults: one press only arms it"); h.set(pDefaults, 0); h.run(silence(.2f)); check(h.p->get(pDry) == 50 && h.p->getInt(pVoice) == 1, "   the second press does it");
        Host w; w.set(pDry, 3); w.set(pDefaults, 1); w.run(silence(5.f)); check(w.p->get(pDry) == 3 && !w.p->getBool(pDefaults), "   left alone it disarms after four seconds");
        Host g; setAll(g, wet(vBlur0)); g.run(silence(2.f), 64, [&](size_t s) { g.set(pRecDim, s < 44100); if (s < 44100) g.set(pDim, float(s) / 441); }); const std::vector<uint8_t> s2 = g.p->internalSaveState(); Host g2; g2.p->internalLoadState(s2.data(), s2.size()); g2.p->reset(); g2.run(silence(.2f)); check(g2.p->core().gDim.play.load() && g2.p->core().gDim.n.load() > 80, "a saved project keeps the recorded movement", g2.p->core().gDim.n.load());
    }
    std::printf("== clicks (1 is the sound standing still)\n");
    for (int v = 0; v < 10; v++) {
        Sets b = wet(v); b.push_back({pDry, 30}); b.push_back({pDim, 40}); auto T = [&](const char* n, int p, float x, float y, double lim = 1.0) { clickTest((std::string(VN[v]) + " " + n).c_str(), b, p, x, y, lim); };
        T("Volume", pVolume, 0, -20); T("Dry", pDry, 0, 100, 1.2); T("Dimension", pDim, 20, 90, v == vSwellB ? 2.0 : 1.6); T("Drive", pDrive, 0, 60, 1.2); T("Tone", pTone, 100, 20); T("Engage", pEngage, 1, 0, 1.3); T("Env Time", pTime, 85, 20, 1.2); T("Env Shape", pShape, 8, 75, 1.2); T("Width", pWidth, 0, 100, 1.4);
        T("Trigger", pTrigger, 1, 2, 1.2); T("Bend", bBend, 0, 1, 1.0); T("Voice", pVoice, float(v), float((v + 3) % 10), 1.5); T("LFO Depth", pLDepth, 0, 60, 1.6);
        Sets c = b; c.push_back({pTrigger, Manual}); clickTest((std::string(VN[v]) + " key A").c_str(), c, pA, 0, 1, 1.5);
    }
    std::printf("== extremes, one minute\n");
    for (int v = 0; v < 10; v++) {
        Host h; setAll(h, wet(v)); h.set(pTrigger, Poly); h.set(pDry, 50); h.set(pDim, 100); h.set(pDrive, 100); h.set(pVolume, 12); h.set(pLDepth, 100); h.set(pLFreq, 100); h.set(pLShape, 5); h.set(pWidth, 100); h.set(bBend, 1); for (int i = bFlutter; i < bBend; i++) h.set(i, 100);
        Stereo in = drums(60.f); const Stereo g = guitar(60.f); for (size_t i = 0; i < in.l.size(); i++) { in.l[i] = clampf2(in.l[i] + 2 * g.l[i]); in.r[i] = clampf2(in.r[i] - g.l[i]); }
        const Stereo o = h.run(in, 256); check(finite(o) && peak(o) < .96f, (std::string("everything full: ") + VN[v]).c_str(), peak(o));
    }
    std::printf("\n%d checks, %d failures; worst click %.2f of its limit\n", checks, fails, worstClick / 2);
    return fails ? 1 : 0;
}
