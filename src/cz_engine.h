// Contrailz engine. Our own code, written from scratch; no circuit or firmware was copied.
//
//   in --+--> onset detector -> which channel (A, B) takes this note
//        +--> 1.5 s memory --> a capture shortly after the attack
//        |        Blur, Synth:  the capture becomes a list of partials (frequency, level, phase); each channel is
//        |                      rebuilt from its list by overlapping inverse FFT frames, so it holds for ever
//        |        Glitch:       the capture is a short loop with a cross-faded seam
//        |        Swell:        no capture, the live signal is shaped (B: with a sustaining fuzz)
//        |   channel A x envelope A  +  channel B x envelope B
//        |        -> Dimension: moving delay (Blur, Swell), low pass (Synth), loop length or slot (Glitch)
//        +--> dry --(+)--> Drive -> Tone -> Volume -> soft ceiling
//
// Nothing here allocates after the constructor, locks, or calls the host. SPDX-License-Identifier: MIT, (c) 2026 GreasyCratez.
#pragma once
#include "cz_dsp.h"

namespace cz {
enum Voice { vBlur0, vBlurUp, vBlurDn, vBlurBoth, vSynthA, vSynthB, vGlitchA, vGlitchB, vSwellA, vSwellB, vUserA, vUserB, kVoices };
enum Trigger { tPoly, tMono, tManual };
enum Foot { fToggle, fLatch, fMomentary };
enum Wave { wFall, wTri, wSquare, wSine, wRise, wRandom, kWaves };

struct Settings {
    float shape = .4f, time = .25f, dim = .3f, drive = 0, tone = 1, dry = .5f, depth = 0, freq = .4f, sens = .6f, width = 0, outGain = 1;
    int voice = 0, trigger = tMono, foot = fToggle, lfoShape = wSine, modSource = 0, sync = 0;
    bool a = false, b = false, engage = true, autoGain = true, recDim = false, recDrive = false, learn = false, tails = false;
    float flutter = 0, haze = 0, skew = 0, misfire = 0, fizz = 0, cross = 0, sag = 0;
    bool tempoValid = false, ppqValid = false, playing = false; double bpm = 120, ppq = 0;
};

// ---- laws shared with the read-outs --------------------------------------------------------------------------------
static inline int waveOf(float shape) { return std::min(5, int(clamp01(shape) * 6.f)); }
static inline float inZone(float shape) { return clamp01(clamp01(shape) * 6.f - float(waveOf(shape))); }
static inline float repeatSeconds(float shape) { return 2.4f * std::pow(.075f / 2.4f, inZone(shape)); }    // 2.4 s at the start of a zone, 75 ms at its end
static inline float envSeconds(float time) { return .04f * std::pow(200.f, clamp01(time / .8f)); }          // 40 ms .. 8 s
static inline int envEnd(float time) { return time >= .9f ? 2 : time > .8f ? 1 : 0; }                       // 1 infinite, 2 repeat
static inline float lfoHz(float f) { return .05f * std::pow(240.f, clamp01(f)); }                            // 0.05 .. 12 Hz
static inline double syncBeats(int i) { static const double b[] = {0, 32, 16, 8, 4, 2, 1, .5, 1.0 / 3, .25}; return b[std::max(0, std::min(9, i))]; }
static inline float cutoffHz(float d) { return 110.f * std::pow(135.f, clamp01(d)); }                        // 110 Hz .. 14.9 kHz
static inline float delaySeconds(float d, bool lng) { return .014f * std::pow(lng ? 80.f : 36.f, clamp01(d)); }   // 14 ms .. 0.5 s, long 1.1 s
static inline float loopSeconds(int zone) { static const float s[4] = {.045f, .09f, .18f, .36f}; return s[std::max(0, std::min(3, zone))]; }
static inline int loopZone(float d) { return std::min(3, int(clamp01(d) * 4.f)); }
static inline int slotZone(float d) { return std::min(5, int(clamp01(d) * 6.f)); }

// recorded knob movement: one value each 10 ms, at most 10 s
struct Gesture {
    static constexpr int kMax = 1000;
    std::unique_ptr<std::atomic<float>[]> v{new std::atomic<float>[kMax]};
    std::atomic<int> n{0}; std::atomic<bool> play{false};
    bool rec = false; float lo = 0, hi = 0, last = -1; double pos = 0; int grace = 0;
    Gesture() { for (int i = 0; i < kMax; i++) v[i].store(0); }
    void stop() { play.store(false); rec = false; }
    // every 10 ms; returns true when the ten seconds are up
    bool tick(bool key, float knob)
    {
        const bool moved = last >= 0 && std::fabs(knob - last) > .0004f;
        last = knob;
        bool full = false;
        if (key && !rec) { rec = true; play.store(false); n.store(0); lo = hi = knob; }
        if (rec) {
            const int k = n.load(); if (k < kMax) { v[k].store(knob); n.store(k + 1); }
            lo = std::min(lo, knob); hi = std::max(hi, knob);
            full = n.load() >= kMax;
            if (!key || full) { rec = false; pos = 0; play.store(n.load() > 10 && hi - lo > .004f); grace = full ? 100 : 5; }
        }
        else if (play.load()) { if (grace > 0) grace--; if (moved && grace == 0) play.store(false); else { pos += 1; if (pos >= n.load()) pos = 0; } }
        return full;
    }
    float value(float knob) const { return play.load() ? v[std::min(kMax - 1, std::max(0, int(pos)))].load() : knob; }
};

struct Envelope {
    bool on = false, gate = false, held = false;       // held: played by a key
    float u = 0, out = 0, rel = 0, relFrom = 0, rnd = 1, rndTo = 1, rndAt = 0;
    static float wave(int w, float u)
    {
        switch (w) {
        case wFall: { const float d = 1.f - u; return .5f * (d + d * d); }
        case wTri: return u < .5f ? 2.f * u : 2.f - 2.f * u;
        case wSine: return smooth(u < .5f ? 2.f * u : 2.f - 2.f * u);
        case wRise: return .5f * (u + u * u);
        default: return 1.f;
        }
    }
    static float attackEnd(int w) { return w == wTri || w == wSine ? .5f : w == wRise ? 1.f : 0.f; }
    void start(bool key, Rng& r) { on = true; gate = true; held = key; u = 0; rel = 0; rnd = .3f + .7f * r.uni(); rndAt = 0; }
    void release() { if (on && gate) { gate = false; rel = 0; relFrom = out; } }
};

struct OutRing { static constexpr int N = 4096; float l[N], r[N]; };

struct Channel {
    Capture cap; bool live = false;                       // partials are sounding
    float ph[Capture::kMax][3];                           // running phase of each partial, one per octave layer
    float dph[Capture::kMax];                             // right minus left phase
    float nph[Capture::kNotes][4];
    int hop = 0;                                          // samples to the next frame
    std::unique_ptr<OutRing> ola{new OutRing()}; int at = 0;
    Envelope env; float gain = 0, step = 0;
    int wait = -1; bool refine = false; int64_t onset = 0; int refineIn = -1;
    // loops
    int rec = -1, recN = 0, recWant = 0; bool recStart = false; float recZone = 0;
    int cur = -1, prev = -1, len = 0, plen = 0; double pos = 0, ppos = 0; float xf = 1; int left = -1; double dir = 1;
    void quiet() { live = false; env = Envelope(); gain = step = 0; wait = -1; refineIn = -1; rec = -1; recStart = false; cur = prev = -1; xf = 1; left = -1; std::memset(ola.get(), 0, sizeof(OutRing)); }
};

class Engine {
public:
    static constexpr int kRing = 1 << 16, kDelay = 1 << 17, kTick = 16, kHop = 1024, kFrame = 2048, kPre = 160, kLoop = 17800, kPool = 9;
    Gesture gDim, gDrive;
    std::atomic<bool> learnDone{false}, recDimDone{false}, recDriveDone{false};
    std::atomic<float> learned{.6f};

    Engine() : inL_(kRing), inR_(kRing), dl_(kDelay), dr_(kDelay), y_(kFrame)
    {
        for (auto& p : pool_) p.reset(new float[size_t(2 * kLoop)]());
        for (auto& c : ch_) c.quiet();
        tables();
    }
    void prepare(float sr) { sr_ = sr; note_ = true; }
    void reset() { note_ = true; }

    int triggers() const { return triggers_; }            // for the tests
    float envOut(int c) const { return ch_[c].env.out; }
    const Capture& capture(int c) const { return ch_[c].cap; }
    float dimension() const { return dimNow_; }

    void process(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        if (note_) { note_ = false; restart(s); }
        for (int i = 0; i < n; i++) {
            if (tick_ == 0) control(s, i, n);
            const float rawL = inL[i], rawR = inR[i], xl = clean(rawL), xr = clean(rawR);
            const int w = int(now_ & (kRing - 1)); inL_[size_t(w)] = xl; inR_[size_t(w)] = xr;
            detect(xl, xr);
            float wl = 0, wr = 0; voice(xl, xr, wl, wr);
            // wet and dry
            dryG_ += dryD_; wetG_ += wetD_; 
            float l = wl * wetG_ + xl * dryG_, r = wr * wetG_ + xr * dryG_;
            output(l, r);
            engG_ += engD_;
            if (engG_ >= 1.f) { outL[i] = l; outR[i] = r; }
            else if (engG_ <= 0.f && !tailOn_) { outL[i] = rawL; outR[i] = rawR; }
            else if (tailOn_) { outL[i] = xl * (1.f - engG_) + l * engG_ + wl * wetHold_ * (1.f - engG_); outR[i] = xr * (1.f - engG_) + r * engG_ + wr * wetHold_ * (1.f - engG_); }
            else { outL[i] = xl + (l - xl) * engG_; outR[i] = xr + (r - xr) * engG_; }
            now_++;
            if (++tick_ == kTick) tick_ = 0;
        }
    }

private:
    // ---- control rate -----------------------------------------------------------------------------------------------
    void restart(const Settings& s)
    {
        keyA_ = s.a; keyB_ = s.b; lastTrig_ = s.trigger;
        for (auto& c : ch_) { c.env.release(); c.wait = -1; c.refineIn = -1; c.recStart = false; c.left = -1; }
        fresh_ = true;                                       // the old voice fades, then the new one may start
        gDim.last = gDrive.last = -1;
    }

    void ramp(float v, float to, float& d, float ms) const { const float k = 1.f - std::exp(-kTick / (ms * .001f * sr_)); d = (to - v) * k / kTick; }

    static float bipolar(int w, float u, Rng& r, float& hold, float& at)
    {
        switch (w) {
        case wFall: return 1.f - 2.f * u;
        case wTri: return u < .5f ? 4.f * u - 1.f : 3.f - 4.f * u;
        case wSquare: return u < .5f ? 1.f : -1.f;
        case wSine: { float s, c; tables().sincos(u, s, c); return s; }
        case wRise: return 2.f * u - 1.f;
        default: { const float seg = std::floor(u * 4.f); if (seg != at) { at = seg; hold = r.bi(); } return hold; }
        }
    }

    void control(const Settings& s, int i, int n)
    {
        s_ = s;
        voice_ = std::max(0, std::min(int(vSwellB), s.voice));
        const float dt = kTick / sr_;
        // recorded knob movements run on a 10 ms clock
        gclock_ += dt;
        if (gclock_ >= .01f) {
            gclock_ -= .01f;
            if (gDim.tick(s.recDim, s.dim)) recDimDone.store(true);
            if (gDrive.tick(s.recDrive, s.drive)) recDriveDone.store(true);
        }
        // LFO or envelope on Dimension
        double per = 1.0 / lfoHz(s.freq);
        if (s.sync > 0 && s.tempoValid && s.bpm > 20) per = syncBeats(s.sync) * 60.0 / s.bpm;
        if (s.sync > 0 && s.tempoValid && s.ppqValid && s.playing && s.bpm > 20) {
            const double b = (s.ppq + double(i) / sr_ * s.bpm / 60.0) / syncBeats(s.sync); lfo_ = float(b - std::floor(b));
        } else { lfo_ += float(dt / per); lfo_ -= std::floor(lfo_); }
        (void)n;
        float m;
        if (s.modSource == 0) m = .5f * bipolar(s.lfoShape, lfo_, rng_, lfoHold_, lfoAt_);      // the manual's example: Depth 20 at 50 swings 40 to 60
        else {
            if (egU_ < 1.f) egU_ = std::min(1.f, egU_ + float(dt / per));
            m = egU_ >= 1.f ? 0.f : s.lfoShape == wRandom ? .5f + .5f * bipolar(wRandom, egU_, rng_, lfoHold_, lfoAt_) : s.lfoShape == wSquare ? 1.f : Envelope::wave(s.lfoShape, egU_);
        }
        const float dimTo = clamp01(gDim.value(s.dim) + m * s.depth);
        dim_ += (dimTo - dim_) * (1.f - std::exp(-dt / .006f)); dimNow_ = dim_;
        const float driveTo = clamp01(gDrive.value(s.drive));
        drive_ += (driveTo - drive_) * (1.f - std::exp(-dt / .008f));

        // bent wander
        if ((bentClock_ += dt) > .012f) { bentClock_ = 0; walk_ += (rng_.bi() * 1.6f - walk_) * .13f; walk2_ += (rng_.bi() * 1.6f - walk2_) * .09f; }

        voiceSwitch(dt);
        keys(s);
        envelopes(s, dt);
        dimension(s, dt);

        // dry and wet
        const float d = s.dry;
        float dryTo = d <= .5f ? d * 2.f : 1.f + .5f * (d - .5f), wetTo = d <= .75f ? 1.f : 1.f - .78f * (d - .75f) * 4.f;
        dryTo *= .5f * (1.f + dryTo) ;                        // finer steps near zero
        if (voice_ == vGlitchB && d < .15f) dryTo = 1.f - clamp01(ch_[0].env.out * 1.6f);
        const float sum = voice_ == vGlitchB && d < .15f ? 0.f : dryTo * dryTo * wetTo * wetTo * .55f;               // the two together stay near the level of either alone
        const float even = 1.f / (std::max(1.f, dryTo) * std::sqrt(1.f + sum));                   // past the middle the dry gains on the effect, not on the output
        static const float trim[10] = {.84f, .70f, .70f, .60f, 1.f, 1.f, .84f, .86f, .96f, .90f};
        // the leveller: over a second or two the held sound may not grow louder than the playing it came from. Both
        // powers are averaged only while there is something to hear, so a held note keeps its level when you stop.
        {
            const float pi = inPow_, pw = wetPow_ * trim[playing_] * trim[playing_], k = dt / 1.3f;
            if (pi > 1e-6f && pi > .03f * refIn_) { inW_ += (1.f - inW_) * k; inAcc_ += (pi - inAcc_) * k; refIn_ = inAcc_ / inW_; }
            if (pw > 1e-7f && pw > .03f * refWet_) { wetW_ += (1.f - wetW_) * k; wetAcc_ += (pw - wetAcc_) * k; refWet_ = wetAcc_ / wetW_; }
            const float room = (1.15f - .62f * std::min(1.f, dryTo * dryTo)) * (playing_ == vSwellB ? 3.f : 1.f);     // the fuzz is meant to outlast the note
            const float gt = refIn_ > 0 && refWet_ > refIn_ * room ? std::max(.4f, std::sqrt(refIn_ * room / refWet_)) : 1.f;
            gov_ += (gt - gov_) * (1.f - std::exp(-dt / .25f));
        }
        const float tr = trim[playing_] * gov_;
        ramp(dryG_, dryTo * even, dryD_, 6); ramp(wetG_, wetTo * even * tr, wetD_, 6);

        // engage; the pedal is truly out of the path when it is off
        const float to = s.engage ? 1.f : 0.f, stepE = kTick / (.008f * sr_);
        engD_ = std::max(-stepE, std::min(stepE, to - engG_)) / kTick;
        if (std::fabs(to - engG_) < 1e-4f) { engG_ = to; engD_ = 0; }
        // Tails lets a note end by itself; one that would never end fades in 1.5 s
        const bool ring = s.tails && envEnd(s.time) == 0 && playing_ != vGlitchB;
        if (!s.engage && !ring) for (auto& c : ch_) if (c.env.gate && !c.env.held) c.env.release();
        tailOn_ = s.tails && (!s.engage || engG_ < 1.f) && wetLevel_ > 1e-5f;
        wetHold_ = tr * .9f * s.outGain;

        // drive: how much of the shaped signal, how hot, and what brings the level back
        const float g = std::pow(44.f, drive_);
        const float m2 = clamp01(drive_ * 9.f);
        ramp(shapeMix_, smooth(m2), shapeMixD_, 6);
        ramp(preG_, g, preD_, 6);
        const float ref = .24f * g, comp = .24f * std::sqrt(1.f + ref * ref) / ref;       // level kept at a typical playing level
        ramp(postG_, s.autoGain ? comp / (1.f + .35f * drive_ * drive_) : 1.f / std::pow(g, .22f), postD_, 6);
        // tone: a high roll-off, out of the path when fully up
        ramp(toneMix_, clamp01((.995f - s.tone) * 25.f), toneMixD_, 20);
        toneG_ = std::tan(kPi * std::min(.42f, 600.f * std::pow(30.f, s.tone) / sr_));
        ramp(vol_, s.outGain, volD_, 6);
        for (Svf* f : {&toneL_, &toneR_, &synL_, &synR_, &syn2L_, &syn2R_}) f->flush();
    }

    // a new voice: fade the old one out, clear the channels, let the new one in
    void voiceSwitch(float dt)
    {
        const float was = swap_;
        if (voice_ != playing_ || fresh_) {
            bool idle = !swell(); for (auto& c : ch_) if (c.env.on || c.gain > 0.f || c.wait >= 0 || c.recStart) idle = false;
            swap_ -= idle ? 1.f : dt / .010f;
            if (swap_ <= 0.f) {
                swap_ = 0.f; for (auto& c : ch_) c.quiet(); playing_ = voice_; fresh_ = false; if (idle) swap_ = 1.f; for (int& k : slots_) k = -1; lastSlot_ = -1;
                swellG_ = 0; fuzzEnv_ = 0; manual_[0] = manual_[1] = false;
                synL_ = synR_ = syn2L_ = syn2R_ = Svf(); 
            }
        } else if (swap_ < 1.f) swap_ = std::min(1.f, swap_ + dt / .010f);
        swapG_ = was; swapD_ = (swap_ - was) / kTick;
    }

    bool blur() const { return playing_ <= vBlurBoth; }
    bool synth() const { return playing_ == vSynthA || playing_ == vSynthB; }
    bool swell() const { return playing_ == vSwellA || playing_ == vSwellB; }

    void keys(const Settings& s)
    {
        if (s.trigger != lastTrig_) { lastTrig_ = s.trigger; for (auto& c : ch_) c.env.release(); keyA_ = s.a; keyB_ = s.b; }
        const bool k[2] = {s.a, s.b}; bool* was[2] = {&keyA_, &keyB_};
        for (int c = 0; c < 2; c++) {
            since_[c] = std::min(10.f, since_[c] + kTick / sr_);
            if (k[c] == *was[c]) continue;
            *was[c] = k[c];
            if (s.trigger != tManual || swell()) continue;
            Channel& ch = ch_[playing_ == vGlitchB ? 0 : c];
            if (s.foot == fLatch) {
                if (since_[c] < .35f) { ch.env.release(); ch.wait = -1; ch.recStart = false; since_[c] = 10.f; }
                else { capture(playing_ == vGlitchB ? 0 : c, true, now_); since_[c] = 0; }
            }
            else if (k[c]) capture(playing_ == vGlitchB ? 0 : c, true, now_);
            else { manual_[c] = false; ch.env.release(); ch.wait = -1; if (ch.recStart) ch.recStart = false; }
        }
    }

    void envelopes(const Settings& s, float dt)
    {
        const int w = waveOf(s.shape), end = playing_ == vGlitchB ? 1 : envEnd(s.time);
        const float T = envSeconds(s.time), rep = repeatSeconds(s.shape);
        repU_ += dt / rep; repU_ -= std::floor(repU_);
        bool any = false;
        for (int c = 0; c < 2; c++) {
            Envelope& e = ch_[c].env;
            float to = 0;
            if (e.on) {
                any = true;
                if (w == wRandom) { e.rndAt += dt; if (e.rndAt >= rep) { e.rndAt = 0; e.rnd = .08f + .92f * rng_.uni(); } }
                if (!e.gate) {
                    e.rel += dt / (e.held ? (end ? 1.5f : std::max(.03f, T)) : s.tails && !s.engage ? 1.5f : .012f);
                    if (e.rel >= 1.f) { e.on = false; to = 0; } else { const float d = 1.f - e.rel; to = e.relFrom * d * d; }
                }
                else if (end == 2) {
                    float u = repU_ + (s.trigger != tMono && c == 1 ? .5f : 0.f); u -= std::floor(u);
                    to = w == wRandom ? e.rnd : w == wSquare ? (u < .5f ? 1.f : 0.f) : Envelope::wave(w, u);
                }
                else {
                    const float pk = Envelope::attackEnd(w);
                    if (e.held || end == 1) {                  // rise, then stay
                        e.u = std::min(pk, e.u + dt / (end == 1 ? .7f : std::max(.02f, T)));
                        to = w == wRandom ? e.rnd : pk > 0 ? Envelope::wave(w, e.u) : 1.f;
                    } else {
                        e.u += dt / T;
                        if (e.u >= 1.f) { e.on = false; to = 0; } else to = w == wRandom ? e.rnd : Envelope::wave(w, e.u);
                    }
                }
            }
            const float mx = dt / .005f;                        // nothing moves faster than 5 ms
            e.out += std::max(-mx, std::min(mx, to - e.out));
            if (!e.on && e.out < 1e-6f) e.out = 0;
            ch_[c].step = (e.out - ch_[c].gain) / kTick;
        }
        if (!any) repU_ = 0;
        // Swell: the live signal through one envelope
        if (swell()) {
            float to;
            if (s.trigger == tManual) to = (s.a || s.b) ? 1.f : 0.f;
            else if (s.trigger == tPoly) to = std::max(ch_[0].env.out, ch_[1].env.out);
            else {
                if (end == 2) to = std::max(ch_[0].env.out, ch_[1].env.out);
                else if (swU_ < 0) to = 0;
                else {
                    const float pk = Envelope::attackEnd(w);
                    swU_ = std::min(std::max(pk, .0001f), swU_ + dt / std::max(.02f, end ? .7f : T));
                    if (w == wRandom) { swR_ += dt; if (swR_ >= rep) { swR_ = 0; swV_ = .08f + .92f * rng_.uni(); } to = swV_; }
                    else to = pk > 0 ? Envelope::wave(w, swU_) : 1.f;
                }
            }
            const float mx = dt / .006f;
            const float next = swellG_ + std::max(-mx, std::min(mx, to - swellG_));
            swellD_ = (next - swellG_) / kTick;
        } else swellD_ = 0;
    }

    void dimension(const Settings& s, float dt)
    {
        const float sagTo = 1.f / (1.f + s.sag * 9.f * wetLevel_);
        sag_ += (sagTo - sag_) * (1.f - std::exp(-dt / .045f));
        speed_ = 1.f + s.flutter * (.035f * walk_ + .012f * walk2_) - s.sag * .35f * (1.f - sag_);
        if (synth()) {
            const float g = std::tan(kPi * std::min(.42f, cutoffHz(dim_) / sr_));
            synGD_ = (g - synG_) / kTick;
        } else synGD_ = 0;
        const bool lng = playing_ == vBlurBoth, usesDelay = blur() || swell();
        const float t = delaySeconds(dim_, lng) * (1.f + s.flutter * .10f * walk2_ + s.sag * .5f * (1.f - sag_)) * sr_;
        // the tape-like glide: two smoothings in a row, and never faster than half speed
        glide1_ += (t - glide1_) * (1.f - std::exp(-dt / .035f));
        float d = (glide1_ - delayT_) * (1.f - std::exp(-dt / .035f)) / kTick;
        delayD_ = std::max(-.6f, std::min(.6f, d));
        const float in = usesDelay ? clamp01(dim_ / .12f) : 0.f;
        ramp(delWet_, usesDelay ? .72f * in : 0.f, delWetD_, 10);
        ramp(delFb_, (.70f * std::sqrt(dim_) * (usesDelay ? 1.f : .4f)), delFbD_, 10);
        ramp(delCut_, 1.f - .33f * dim_, delCutD_, 10);
        ramp(widthG_, s.width, widthD_, 10);
        ramp(haze_, s.haze, hazeD_, 10); ramp(skew_, s.skew, skewD_, 10); ramp(fizz_, s.fizz, fizzD_, 10); ramp(cross_, s.cross, crossD_, 10);
        // Glitch
        if (playing_ == vGlitchA) for (auto& c : ch_) if (c.cur >= 0) {
            int z = loopZone(dim_); while (z > 0 && loopLen(z) + kPre + 1 >= have(c)) z--;
            const int L = loopLen(z); if (L != c.len) { startLoop(c, c.cur, L, kPre + std::fmod(std::max(0.0, c.pos - kPre), double(L))); }
        }
        if (playing_ == vGlitchB) {
            const int z = slotZone(dim_);
            if (lastSlot_ < 0) lastSlot_ = z;
            if (z != lastSlot_) {
                lastSlot_ = z; Channel& c = ch_[0];
                if (slots_[z] >= 0 && (s.trigger != tManual || c.env.on)) {
                    startLoop(c, slots_[z], slotLen_[z], kPre);
                    if (!c.env.on) c.env.start(false, rng_);
                    c.left = std::max(c.left, playLength(slotLen_[z]));
                }
            }
        }
    }
    int loopLen(int z) const { return std::min(kLoop - kPre - 8, int(loopSeconds(z) * sr_)); }
    int have(const Channel& c) const { return c.cur == c.rec ? c.recN : c.cur >= 0 ? poolN_[c.cur] : 0; }
    int playLength(int len) { return envEnd(s_.time) ? 1 << 30 : len * (2 + int(rng_.uni() * 6.f)); }

    // ---- triggers ---------------------------------------------------------------------------------------------------
    void detect(float l, float r)
    {
        const float x = .5f * (l + r) ;
        hpL_ += .0057f * (x - hpL_);                            // about 40 Hz
        const float v = std::fabs(x - hpL_) + .35f * std::fabs(l - r);
        fast_ += (v - fast_) * (v > fast_ ? .05f : .0011f);
        slow_ += (fast_ - slow_) * (fast_ > slow_ ? .0011f : .00016f);
        if (quiet_ > 0) quiet_--;
        if (learnOn_) learnPk_ = std::max(learnPk_, fast_);
        const float floor = learnOn_ ? .004f : floor_, ratio = ratio_;
        if (!armed_ && fast_ < slow_ * (1.f + .5f * (ratio - 1.f))) armed_ = true;
        if (armed_ && quiet_ == 0 && fast_ > floor && fast_ > slow_ * ratio) { armed_ = false; quiet_ = int(.055f * sr_); onset(now_ - 60); }
        if (tick_ == 0) {
            floor_ = std::pow(10.f, (-12.f - 46.f * s_.sens) * .05f); ratio_ = 2.2f - .75f * s_.sens;
            if (s_.learn && !learnOn_) { learnOn_ = true; learnPk_ = 0; learnT_ = 0; }
            if (learnOn_ && s_.learn) {
                learnT_ += kTick / sr_;
                if (learnT_ > 3.f) {
                    learnOn_ = false;
                    if (learnPk_ > .004f) { const float db = 20.f * std::log10(learnPk_ * .16f); learned.store(clamp01((-12.f - db) / 46.f)); }
                    else learned.store(s_.sens);
                    learnDone.store(true); learnWait_ = true;
                }
            }
            if (!s_.learn) { learnOn_ = false; learnWait_ = false; } else if (learnWait_) learnOn_ = false;
            if (s_.misfire > 0 && s_.trigger != tManual && (misT_ += kTick / sr_) > .09f) { misT_ = 0; if (fast_ > .001f && rng_.uni() < s_.misfire * .35f) take(now_ - 60); }
        }
    }
    void onset(int64_t at)
    {
        if (s_.trigger == tManual || !s_.engage) return;
        if (s_.misfire > 0 && rng_.uni() < s_.misfire * .45f) return;
        take(at);
    }
    void take(int64_t at)
    {
        triggers_++; egU_ = 0;
        if (swell()) {
            if (s_.trigger == tMono) { swU_ = 0; swR_ = 0; swV_ = .3f + .7f * rng_.uni(); }
            next_ ^= 1; if (s_.trigger == tMono) ch_[next_ ^ 1].env.release();
            ch_[next_].env.start(false, rng_);
            return;
        }
        if (playing_ == vGlitchB) { capture(0, false, at); return; }
        next_ ^= 1;
        capture(next_, false, at);
    }
    void capture(int c, bool key, int64_t at)
    {
        Channel& ch = ch_[c];
        if (key) { egU_ = 0; triggers_++; manual_[c] = true; }
        if (swell()) return;
        if (blur() || synth()) {
            ch.onset = at; ch.refine = !key;
            ch.wait = key ? 1 : int(.056f * sr_);
            ch.refineIn = -1; ch.env.held = ch.env.on ? ch.env.held : key; pendKey_[c] = key;
            return;
        }
        // Glitch: record from here on
        if (playing_ == vGlitchB) {
            if (ch.rec >= 0) return;
            const float p = envEnd(s_.time) || key ? 1.f : .05f + .95f * std::pow(clamp01(s_.time / .8f), 1.4f);
            if (rng_.uni() > p) { if (envEnd(s_.time) == 0) return; }
        } else if (ch.rec >= 0 && ch.recStart) return;          // the last fragment is not finished yet
        int b = -1;
        for (int i = 0; i < kPool && b < 0; i++) {
            bool used = false;
            for (auto& o : ch_) if (o.cur == i || o.prev == i || o.rec == i) used = true;
            for (int k : slots_) if (k == i) used = true;
            if (!used) b = i;
        }
        if (b < 0) return;
        ch.rec = b; ch.recN = 0; ch.recStart = true; pendKey_[c] = key; poolN_[b] = 0;
        static const float lens[6] = {.06f, .09f, .125f, .18f, .25f, .36f};
        ch.recWant = playing_ == vGlitchB ? int(lens[int(rng_.uni() * 5.999f)] * sr_) : 0;
        float* m = pool_[size_t(b)].get();
        for (int i = 0; i < kPre + int(now_ - at); i++) { const size_t k = size_t((at - kPre + i) & (kRing - 1)); m[2 * ch.recN] = inL_[k]; m[2 * ch.recN + 1] = inR_[k]; ch.recN++; }
    }
    void startLoop(Channel& c, int buf, int len, double pos)
    {
        c.prev = c.cur; c.plen = c.len; c.ppos = c.pos; c.xf = 0;
        c.cur = buf; c.len = len; c.pos = pos;
    }
    void begin(int c)                                         // the capture is ready: channel c speaks, in Mono the other one stops
    {
        ch_[c].env.start(pendKey_[c], rng_);
        if (s_.trigger == tMono && !pendKey_[c]) ch_[c ^ 1].env.release();
        if (s_.trigger == tMono) { if (!ch_[c ^ 1].env.on) repU_ = 0; }
        else if (!ch_[c ^ 1].env.on) repU_ = c == 1 ? .5f : 0.f;                 // the first of a pair starts at the start of its shape
    }

    // ---- channels ---------------------------------------------------------------------------------------------------
    void jobs(int c)
    {
        Channel& ch = ch_[c];
        if (ch.wait > 0 && --ch.wait == 0) {
            ch.wait = -1;
            const bool key = pendKey_[c];
            an_.run(ch.cap, inL_.data(), inR_.data(), kRing - 1, now_, key);
            place(ch, true); begin(c);
            ch.refineIn = key ? -1 : int(.044f * sr_);
        }
        else if (ch.refineIn > 0 && --ch.refineIn == 0) {
            ch.refineIn = -1;
            if (ch_[c ^ 1].wait < 0) { an_.run(ch.cap, inL_.data(), inR_.data(), kRing - 1, now_, true); place(ch, false); }
        }
    }
    // set the phases of a new capture so that it lines up with the note it came from
    void place(Channel& ch, bool start)
    {
        const bool was = ch.live && ch.gain > 1e-4f;
        const Capture& k = ch.cap;
        if (!start && k.n == 0) return;
        const float back = float(now_ - k.at);
        const float base = start && !was ? 0.f : float(ch.hop);              // the middle of the next frame, from now
        for (int j = 0; j < k.n; j++) {
            double t = double(k.p[j].f) * double(back + base + (start && !was ? 0 : kHop)) + k.p[j].pl;
            t -= 4.0 * std::floor(t / 4.0);
            ch.ph[j][0] = float(t - std::floor(t)); ch.ph[j][1] = float(2 * t - std::floor(2 * t)); ch.ph[j][2] = float(.5 * t - std::floor(.5 * t));
            ch.dph[j] = k.p[j].pr - k.p[j].pl;
        }
        if (start) for (int j = 0; j < Capture::kNotes; j++) for (int v = 0; v < 4; v++) ch.nph[j][v] = v == 0 ? 0.f : rng_.uni();
        ch.live = true;
        if (start && !was) {                                                 // silent before: full level at once
            std::memset(ch.ola.get(), 0, sizeof(OutRing)); ch.at = 0;
            frame(ch, -kHop); ch.hop = 0;
        }
    }
    void frame(Channel& ch, int where)                                        // one inverse FFT frame, starting `where` samples from now
    {
        const Capture& k = ch.cap; const Tables& T = tables();
        std::fill(y_.begin(), y_.end(), C{0, 0});
        const float adv = float(kHop) * speed_, wide = s_.width * .55f, haze = s_.haze, skew = s_.skew;
        auto lobe = [&](float f, float ar, float ai, float br, float bi) {      // L = a, R = b (complex, already halved)
            const float fb = f * kFrame; const int c0 = int(fb + .5f);
            for (int b = c0 - 4; b <= c0 + 4; b++) {
                if (b >= kFrame / 2) break;
                const float w = T.w(float(b) - fb) * (b & 1 ? -.5f : .5f);
                const float lr = ar * w, li = ai * w, rr = br * w, ri = bi * w;
                C& p = y_[size_t(b & (kFrame - 1))]; p.r += lr - ri; p.i += li + rr;
                C& q = y_[size_t(-b & (kFrame - 1))]; q.r += lr + ri; q.i += rr - li;
            }
        };
        auto bend = [&](float f, int j) { return f * (1.f + skew * (.02f + .9f * std::sqrt(f)) * (j & 1 ? 1.f : -.45f)); };
        float s, c, s2, c2;
        if (blur()) {
            const float lay[3] = {playing_ == vBlur0 ? 1.f : .86f, playing_ == vBlurUp || playing_ == vBlurBoth ? .72f : 0.f, playing_ == vBlurDn || playing_ == vBlurBoth ? .72f : 0.f};
            const float mul[3] = {1.f, 2.f, .5f};
            for (int j = 0; j < k.n; j++) {
                const Partial& p = k.p[j];
                const float f0 = skew > 0 ? bend(p.f, j) : p.f;
                float g = .5f, extra = 0;
                if (haze > 0) { g *= 1.f - haze * .85f * rng_.uni(); extra = haze * .5f * rng_.bi(); }
                const float pan = (j & 1 ? wide : -wide);
                for (int v = 0; v < 3; v++) {
                    const float f = f0 * mul[v];
                    if (lay[v] <= 0 || f > .40f || f < .00045f) { ch.ph[j][v] += f * adv; ch.ph[j][v] -= std::floor(ch.ph[j][v]); continue; }
                    const float roll = f > .28f ? (.40f - f) * 8.33f : 1.f;
                    T.sincos(ch.ph[j][v] + extra, s, c); T.sincos(ch.ph[j][v] + extra + ch.dph[j] * mul[v], s2, c2);
                    const float al = p.l * g * lay[v] * roll * (1.f - pan), ar = p.r * g * lay[v] * roll * (1.f + pan);
                    lobe(f, al * c, al * s, ar * c2, ar * s2);
                    ch.ph[j][v] += f * adv; ch.ph[j][v] -= std::floor(ch.ph[j][v]);
                }
            }
        } else {
            const bool soft = playing_ == vSynthB;
            float e = 0; for (int j = 0; j < k.notes; j++) e += .5f * (k.nl[j] * k.nl[j] + k.nr[j] * k.nr[j]);
            const float norm = e > 1e-12f ? k.level / std::sqrt(e) : 0.f;
            for (int j = 0; j < k.notes; j++) {
                const float f0 = skew > 0 ? bend(k.nf[j], j) : k.nf[j];
                const float lv = k.nl[j] * norm, rv = k.nr[j] * norm;
                const float hz = haze > 0 ? 1.f - haze * .8f * rng_.uni() : 1.f;
                const int voices = soft ? 4 : 2;
                for (int v = 0; v < voices; v++) {
                    static const float det[4] = {-.0032f, .0036f, .0015f, -.0021f}, pL[4] = {.95f, .25f, .75f, .35f}, pR[4] = {.25f, .95f, .35f, .75f};
                    const float f = soft ? f0 * (v < 2 ? 1.f : 2.f) * (1.f + det[v]) : f0 * (v == 0 ? 1.f : 1.f + .0007f);
                    float gl, gr, hmax;
                    if (soft) { const float a = v < 2 ? .92f : .34f; gl = a * pL[v]; gr = a * pR[v]; hmax = 36; } else { gl = gr = v == 0 ? .52f : .40f; hmax = 260; }
                    gl *= lv * hz * .5f; gr *= rv * hz * .5f;
                    const float ph = ch.nph[j][v] + (haze > 0 ? haze * .3f * rng_.bi() : 0.f);
                    for (int h = 1; h <= int(hmax) && f * float(h) < .36f; h++) {
                        if (f * float(h) < .00045f) continue;
                        // A: a hard pulse and saw (every third harmonic thinner); B: a soft triangle-like fall
                        float a = soft ? 1.f / (float(h) * std::sqrt(float(h))) : (h % 3 == 0 ? .55f : 1.f) / float(h);
                        if (f * float(h) > .28f) a *= (.36f - f * float(h)) * 12.5f;
                        T.sincos(ph * float(h) - .25f, s, c);
                        lobe(f * float(h), a * gl * c, a * gl * s, a * gr * c, a * gr * s);
                    }
                    ch.nph[j][v] += f * adv; ch.nph[j][v] -= std::floor(ch.nph[j][v]);
                }
            }
        }
        syn_.run(y_.data(), true);
        OutRing& o = *ch.ola;
        for (int i = std::max(0, -where); i < kFrame; i++) { const int a = (ch.at + where + i) & (OutRing::N - 1); o.l[a] += y_[size_t(i)].r; o.r[a] += y_[size_t(i)].i; }
    }

    static void read(const float* m, double pos, float& l, float& r)
    {
        const int i = int(pos); const float f = float(pos - i);
        const float* p = m + 2 * i; l = p[0] + (p[2] - p[0]) * f; r = p[1] + (p[3] - p[1]) * f;
    }
    void loopRead(int buf, int len, double& pos, float& l, float& r, double speed)
    {
        const float* m = pool_[size_t(buf)].get();
        read(m, pos, l, r);
        if (pos >= len) { float a, b; const float g = smooth(clamp01(float(pos - len) / kPre)); read(m, pos - len, a, b); l += (a - l) * g; r += (b - r) * g; }
        pos += speed; if (pos >= len + kPre) pos -= len;
    }

    void glitch(int c, float xl, float xr, float& l, float& r)
    {
        Channel& ch = ch_[c];
        if (ch.rec >= 0) {
            float* m = pool_[size_t(ch.rec)].get();
            if (ch.recN < kLoop) { m[2 * ch.recN] = xl; m[2 * ch.recN + 1] = xr; ch.recN++; poolN_[ch.rec] = ch.recN; }
            if (ch.recStart) {
                const int L = playing_ == vGlitchB ? ch.recWant : loopLen(loopZone(dim_));
                if (ch.recN > L + kPre + 4) {
                    ch.recStart = false; startLoop(ch, ch.rec, L, kPre);
                    if (playing_ == vGlitchB) {
                        const int k = std::min(5, int(rng_.uni() * 6.f)); slots_[k] = ch.rec; slotLen_[k] = L; ch.rec = -1;
                        ch.left = pendKey_[0] ? 1 << 30 : playLength(L);
                    } else ch.left = 1 << 30;
                    begin(c);
                }
            }
            if (ch.rec >= 0 && ch.recN >= kLoop) ch.rec = -1;
        }
        l = r = 0;
        if (ch.cur >= 0) {
            double sp = speed_;
            if (s_.skew > 0) sp *= 1.0 + s_.skew * (c ? .5 : -.33) ;
            if (sp > 1.0 && ch.cur == ch.rec && ch.pos + 8 > ch.recN) sp = 0;
            loopRead(ch.cur, ch.len, ch.pos, l, r, sp);
            if (ch.xf < 1.f) {
                float a = 0, b = 0; if (ch.prev >= 0) loopRead(ch.prev, ch.plen, ch.ppos, a, b, sp);
                const float g = smooth(ch.xf); l = a + (l - a) * g; r = b + (r - b) * g;
                ch.xf += 1.f / 200.f; if (ch.xf >= 1.f) ch.prev = -1;
            }
            if (playing_ == vGlitchB && ch.left < (1 << 29)) { if (ch.left > 0) ch.left--; else if (ch.env.gate) { ch.env.release(); } }
            if (!ch.env.on && ch.gain <= 0.f) { ch.cur = ch.prev = -1; ch.xf = 1; }
        }
    }

    void voice(float xl, float xr, float& wl, float& wr)
    {
        float cl[2] = {0, 0}, cr[2] = {0, 0};
        for (int c = 0; c < 2; c++) {
            Channel& ch = ch_[c];
            if (blur() || synth()) {
                jobs(c);
                if (ch.live) {
                    if (ch.hop == 0) { frame(ch, 0); ch.hop = kHop; }
                    ch.hop--;
                    OutRing& o = *ch.ola; cl[c] = o.l[ch.at]; cr[c] = o.r[ch.at]; o.l[ch.at] = o.r[ch.at] = 0; ch.at = (ch.at + 1) & (OutRing::N - 1);
                    if (!ch.env.on && ch.gain <= 0.f && ch.wait < 0) { ch.live = false; ch.refineIn = -1; }
                }
            }
            else if (playing_ == vGlitchA || playing_ == vGlitchB) glitch(c, xl, xr, cl[c], cr[c]);
            ch.gain += ch.step; if (ch.gain < 1e-7f) ch.gain = 0;
            cl[c] *= ch.gain; cr[c] *= ch.gain;
        }
        float l = cl[0] + cl[1], r = cr[0] + cr[1];
        cross_ += crossD_;
        if (cross_ > 1e-4f) {                                  // the two channels multiply each other (alone: against its own past)
            const int k = int((now_ - 977) & (kRing - 1));
            const float al = std::fabs(cl[1]) + std::fabs(cr[1]) > 1e-7f ? cl[1] : inL_[size_t(k)], ar = std::fabs(cl[1]) + std::fabs(cr[1]) > 1e-7f ? cr[1] : inR_[size_t(k)];
            const float bl = swell() ? xl * swellG_ : std::fabs(cl[0]) + std::fabs(cr[0]) > 1e-7f ? cl[0] : cl[1], br = swell() ? xr * swellG_ : std::fabs(cl[0]) + std::fabs(cr[0]) > 1e-7f ? cr[0] : cr[1];
            crossE_ += (std::fabs(al) + std::fabs(bl) + std::fabs(ar) + std::fabs(br) - crossE_) * .002f;
            const float k2 = 5.f / (crossE_ + .02f);
            l = mix(l, al * bl * k2, cross_ * .85f); r = mix(r, ar * br * k2, cross_ * .85f);
        }
        if (swell()) {
            // five milliseconds late, so that the envelope is shut before the attack arrives
            const size_t k = size_t((now_ - 220) & (kRing - 1));
            float a = inL_[k], b = inR_[k];
            swellG_ += swellD_;
            if (playing_ == vSwellB) {
                const float v = std::max(std::fabs(a), std::fabs(b));
                fuzzEnv_ += (v - fuzzEnv_) * (v > fuzzEnv_ ? .02f : .00035f);
                const float g = 3.2f / (fuzzEnv_ + .010f);
                fuzzOut_ += ((fuzzEnv_ > .0006f ? .21f * std::sqrt(std::sqrt(std::min(1.f, fuzzEnv_ * 4.f))) : 0.f) - fuzzOut_) * .0012f;
                a = fzL_.run(a * g) * fuzzOut_; b = fzR_.run(b * g) * fuzzOut_;
                fL_ += .42f * (a - fL_); fR_ += .42f * (b - fR_); a = fL_; b = fR_;
            }
            l = mix(a * swellG_, l, cross_ * .85f); r = mix(b * swellG_, r, cross_ * .85f);
        }
        if (synth()) {
            synG_ += synGD_;
            const float k = playing_ == vSynthA ? .62f : 1.1f;
            l = synL_.lp(syn2L_.lp(l, synG_, 1.4f), synG_, k); r = synR_.lp(syn2R_.lp(r, synG_, 1.4f), synG_, k);
        }
        skew_ += skewD_;
        if (skew_ > 1e-4f && swell()) {
            ringPh_ += (90.f + 700.f * skew_) / sr_; if (ringPh_ >= 1) ringPh_ -= 1;
            float s, c; tables().sincos(ringPh_, s, c); const float m = 1.f - skew_ + skew_ * 1.3f * s; l *= m; r *= m;
        }
        swapG_ += swapD_; l *= swapG_; r *= swapG_;         // the voice on its way out or in; what the delay holds rings on
        // the moving delay
        delayT_ += delayD_; delWet_ += delWetD_; delFb_ += delFbD_; delCut_ += delCutD_; widthG_ += widthD_; haze_ += hazeD_;
        {
            const double t = std::max(8.0, std::min(double(kDelay - 4000), double(delayT_)));
            float a = tap(dl_, t), b = tap(dr_, t * (1.0 + .11 * widthG_));
            const float cut = .62f * delCut_ * delCut_;
            dcL_ += cut * (a - dcL_); dcR_ += cut * (b - dcR_);                         // darker with every repeat
            dhL_ += .009f * (dcL_ - dhL_); dhR_ += .009f * (dcR_ - dhR_);               // and no build-up below 60 Hz
            const float cap = 1.f / std::sqrt(1.f + (a * a + b * b) * .35f);            // bounded
            float fl = (dcL_ - dhL_) * delFb_ * cap, fr = (dcR_ - dhR_) * delFb_ * cap;
            const float on = delWet_ > 1e-5f ? 1.f : 0.f; sendG_ += (on - sendG_) * .003f;
            dl_[size_t(now_ & (kDelay - 1))] = l * sendG_ + fl + 1e-20f; dr_[size_t(now_ & (kDelay - 1))] = r * sendG_ + fr + 1e-20f;
            const float dir = 1.f - .38f * delWet_;
            l = l * dir + a * delWet_; r = r * dir + b * delWet_;
        }
        if (haze_ > 1e-4f) {                                   // a smear of four short all-passes
            float a = l, b = r; static const int len[4] = {347, 613, 1021, 1399};
            for (int k = 0; k < 4; k++) {
                float* m = hz_[k]; const int L = len[k]; int& p = hp_[k];
                const float u = m[2 * p], v = m[2 * p + 1], g = .62f;
                const float y = u - g * a, z = v - g * b; m[2 * p] = a + g * y; m[2 * p + 1] = b + g * z; if (++p >= L) p = 0;
                if (k == 1) { a = z; b = y; } else { a = y; b = z; }
            }
            l = mix(l, a, haze_ * .8f); r = mix(r, b, haze_ * .8f);
        }
        fizz_ += fizzD_;
        if (fizz_ > 1e-4f) {                                   // a starved converter: slow clock, few bits
            fzPh_ += mix(1.f, .055f, std::sqrt(fizz_)); if (fzPh_ >= 1.f) { fzPh_ -= 1.f; const float q = std::pow(2.f, 9.f - 5.f * fizz_); hL_ = std::floor(l * q * 2 + .5f) / (q * 2); hR_ = std::floor(r * q * 2 + .5f) / (q * 2); }
            const float m = clamp01(fizz_ * 5.f); l = mix(l, hL_, m); r = mix(r, hR_, m);
        }
        if (s_.sag > 0 || sag_ < .9999f) { l *= .25f + .75f * sag_; r *= .25f + .75f * sag_; }
        wetPow_ += (.5f * (l * l + r * r) - wetPow_) * .0015f + 1e-24f; inPow_ += (.5f * (xl * xl + xr * xr) - inPow_) * .0015f + 1e-24f;
        wetLevel_ += (std::max(std::fabs(l), std::fabs(r)) - wetLevel_) * .0007f + 1e-20f;
        wl = l; wr = r;
    }
    float tap(const std::vector<float>& d, double t) const
    {
        const double p = double(now_ & (kDelay - 1)) - t; const double fl = std::floor(p); const float f = float(p - fl); const int64_t i = int64_t(fl);
        const float a = d[size_t((i - 1) & (kDelay - 1))], b = d[size_t(i & (kDelay - 1))], c = d[size_t((i + 1) & (kDelay - 1))], e = d[size_t((i + 2) & (kDelay - 1))];
        const float c1 = .5f * (c - a), c2 = a - 2.5f * b + 2.f * c - .5f * e, c3 = .5f * (e - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }

    // ---- output stage -----------------------------------------------------------------------------------------------
    static float ceiling(float x)
    {
        const float a = std::fabs(x); if (a <= .7f) return x;
        const float o = (a - .7f) / .25f, y = .7f + .25f * o / std::sqrt(1.f + o * o); return x < 0 ? -y : y;
    }
    void output(float& l, float& r)
    {
        shapeMix_ += shapeMixD_; preG_ += preD_; postG_ += postD_; toneMix_ += toneMixD_; vol_ += volD_;
        toneNow_ += (toneG_ - toneNow_) * .0015f;
        if (shapeMix_ > 1e-4f) {
            const float a = outL_.run(l * preG_) * postG_, b = outR_.run(r * preG_) * postG_;
            l = mix(l, a, shapeMix_); r = mix(r, b, shapeMix_);
        } else { outL_.run(l * preG_); outR_.run(r * preG_); }
        const float tl = toneL_.lp(l, toneNow_, 1.41f), tr = toneR_.lp(r, toneNow_, 1.41f);
        if (toneMix_ > 1e-4f) { l = mix(l, tl, toneMix_); r = mix(r, tr, toneMix_); }
        l = ceiling(l * vol_); r = ceiling(r * vol_);
    }

    float sr_ = 44100.f; bool note_ = true; Settings s_; int voice_ = 0, playing_ = 0, lastTrig_ = tMono, tick_ = 0; int64_t now_ = 1 << 20;
    std::vector<float> inL_, inR_, dl_, dr_; std::vector<C> y_; Fft<11> syn_; Analyser an_;
    std::unique_ptr<float[]> pool_[kPool]; int poolN_[kPool] = {}; int slots_[6] = {-1, -1, -1, -1, -1, -1}, slotLen_[6] = {}, lastSlot_ = -1;
    Channel ch_[2]; Rng rng_; int next_ = 1, triggers_ = 0; bool pendKey_[2] = {}, manual_[2] = {}, keyA_ = false, keyB_ = false, fresh_ = false; float since_[2] = {10, 10};
    float gclock_ = 0, lfo_ = 0, lfoHold_ = 0, lfoAt_ = -1, egU_ = 1, dim_ = .3f, dimNow_ = .3f, drive_ = 0, bentClock_ = 0, walk_ = 0, walk2_ = 0, repU_ = 0, swap_ = 1, swapG_ = 1, swapD_ = 0;
    float dryG_ = 0, dryD_ = 0, wetG_ = 0, wetD_ = 0, engG_ = 1, engD_ = 0, wetHold_ = 0, wetLevel_ = 0; bool tailOn_ = false;
    float shapeMix_ = 0, shapeMixD_ = 0, preG_ = 1, preD_ = 0, postG_ = 1, postD_ = 0, toneMix_ = 0, toneMixD_ = 0, toneG_ = .5f, toneNow_ = .5f, vol_ = 1, volD_ = 0;
    Sat outL_, outR_, fzL_, fzR_; Svf toneL_, toneR_, synL_, synR_, syn2L_, syn2R_; float synG_ = .1f, synGD_ = 0;
    float swellG_ = 0, swellD_ = 0, swU_ = -1, swR_ = 0, swV_ = 1, fuzzEnv_ = 0, fuzzOut_ = 0, fL_ = 0, fR_ = 0;
    float sag_ = 1, speed_ = 1, glide1_ = 1200, delayT_ = 1200, delayD_ = 0, delWet_ = 0, delWetD_ = 0, delFb_ = 0, delFbD_ = 0, delCut_ = 1, delCutD_ = 0, sendG_ = 0, widthG_ = 0, widthD_ = 0;
    float dcL_ = 0, dcR_ = 0, dhL_ = 0, dhR_ = 0, haze_ = 0, hazeD_ = 0, skew_ = 0, skewD_ = 0, fizz_ = 0, fizzD_ = 0, cross_ = 0, crossD_ = 0, crossE_ = 0, ringPh_ = 0, fzPh_ = 0, hL_ = 0, hR_ = 0;
    float hz_[4][2 * 1400] = {}; int hp_[4] = {};
    float inPow_ = 0, wetPow_ = 0, inAcc_ = 0, inW_ = 0, refIn_ = 0, wetAcc_ = 0, wetW_ = 0, refWet_ = 0, gov_ = 1;
    float hpL_ = 0, fast_ = 0, slow_ = 0, floor_ = .01f, ratio_ = 1.8f, learnPk_ = 0, learnT_ = 0, misT_ = 0; int quiet_ = 0; bool armed_ = true, learnOn_ = false, learnWait_ = false;
};
}  // namespace cz
