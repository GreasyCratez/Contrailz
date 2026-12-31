// Contrailz - a resynthesizer: it listens for your notes, takes each one in one of two channels (A, B) and plays it
// back as a held blur, a synth, a stutter or a swell, shaped by an envelope and moved by one Dimension knob.
// The sound is made in cz_engine.h (signal flow there); this file is the front panel: parameters, read-outs, the keys
// that do a job once (Learn, Record, Save, Defaults), the two User sounds, and the programs.
//
// SPDX-License-Identifier: MIT, (c) 2026 GreasyCratez.
#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "cz_engine.h"

#include <cstdio>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace {
// Order and ids are permanent once released.
enum P {
    pVolume, pShape, pTime, pTrigger, pDrive, pDry, pDim, pVoice, pTone, pLShape, pLFreq, pLDepth, pMod, pA, pB, pEngage,
    pSens, pLearn, pFoot, pGain, pWidth, pSync, pRecDim, pRecDrive, pSaveA, pSaveB, pDefaults, pTails,
    bFlutter, bHaze, bSkew, bMisfire, bStatic, bCross, bSag, bBend, kCount
};
}

class Contrailz : public mpc::Plugin {
    cz::Engine engine;
public:
    static mpc::PluginInfo info()
    {
        mpc::PluginInfo i;
        i.name = "Contrailz"; i.vendor = "GreasyCratez"; i.uniqueId = MPC_FOURCC('C', 't', 'r', 'z');   // == "uid" in plugin.json
        i.version = 1000; i.isInstrument = false; i.numInputs = 2; i.numOutputs = 2; i.sendsMidi = false; i.wantsMidi = false;
        i.tailSamples = 0;
        return i;
    }

    Contrailz() : mpc::Plugin(info())
    {
        auto knob = [&](const char* id, const char* name, float def) { addParam(mpc::floatParam(id, name, 0, 100, def, "", 1)); };
        auto pct = [&](const char* id, const char* name, int def) { addParam(mpc::intParam(id, name, 0, 100, def, "")); };
        auto key = [&](const char* id, const char* name, bool def) { addParam(mpc::boolParam(id, name, def)); };
        addParam(mpc::floatParam("volume", "Volume", -24, 12, 0, "", 1));
        knob("env_shape", "Env Shape", 56);
        knob("env_time", "Env Time", 60);
        addParam(mpc::choiceParam("trigger", "Trigger Mode", {"Poly", "Mono", "Manual"}, 0));
        knob("drive", "Drive", 0);
        knob("dry", "Dry", 50);
        knob("dimension", "Dimension", 42);
        addParam(mpc::choiceParam("voice", "Voice", {"Blur 0", "Blur +1", "Blur -1", "Blur +/-1", "Synth A", "Synth B", "Glitch A", "Glitch B", "Swell A", "Swell B", "User A", "User B"}, 1));
        knob("tone", "Tone", 100);
        addParam(mpc::choiceParam("lfo_shape", "LFO Shape", {"Fall", "Triangle", "Square", "Sine", "Rise", "Random"}, 3));
        knob("lfo_freq", "LFO Freq", 35);
        knob("lfo_depth", "LFO Depth", 0);
        addParam(mpc::choiceParam("mod_source", "Mod Source", {"LFO", "Envelope"}, 0));
        key("a", "A", false);
        key("b", "B", false);
        key("engage", "Engage", true);
        pct("sensitivity", "Sensitivity", 60);
        key("learn", "Learn", false);
        addParam(mpc::choiceParam("foot_mode", "Foot Mode", {"Toggle", "Latch", "Hold"}, 0));
        key("auto_gain", "Auto Gain", true);
        pct("width", "Width", 0);
        addParam(mpc::choiceParam("lfo_sync", "LFO Sync", {"Free", "8 bars", "4 bars", "2 bars", "1/1", "1/2", "1/4", "1/8", "1/8 trip", "1/16"}, 0));
        key("rec_dim", "Record Dim", false);
        key("rec_drive", "Record Drive", false);
        key("save_a", "Save User A", false);
        key("save_b", "Save User B", false);
        key("defaults", "Defaults", false);
        key("tails", "Tails", false);
        pct("b_flutter", "Flutter", 0);
        pct("b_haze", "Haze", 0);
        pct("b_skew", "Skew", 0);
        pct("b_misfire", "Misfire", 0);
        pct("b_static", "Static", 0);
        pct("b_cross", "Crosswind", 0);
        pct("b_sag", "Sag", 0);
        key("b_bend", "Bend", false);
        for (auto& f : pending_) f.store(false);
        for (auto& u : user_) for (auto& v : u.v) v.store(0.f);
        programs();
        sync();
    }

    void prepare(double rate, int) override { rate_ = rate > 0 ? float(rate) : 44100.f; engine.prepare(rate_); }
    void reset() override { engine.reset(); note_ = true; }

    bool formatValue(int i, float v, std::string& out) override
    {
        char s[40];
        const int n = int(std::floor(v + .5f));
        static const char* wave[6] = {"Fall", "Triangle", "Square", "Sine", "Rise", "Random"};
        const float u = v * .01f;
        switch (i)
        {
        case pVolume: std::snprintf(s, sizeof s, v > .04f ? "+%.1f dB" : v < -.04f ? "%.1f dB" : "0.0 dB", double(v)); break;
        case pShape:
        {
            const int w = cz::waveOf(u);                        // where the rate matters, it is shown
            if (cz::envEnd(get(pTime) * .01f) == 2 || w == cz::wRandom) std::snprintf(s, sizeof s, "%s %.2fs", w == cz::wTri ? "Tri" : wave[w], double(cz::repeatSeconds(u)));
            else std::snprintf(s, sizeof s, "%s", wave[w]);
            break;
        }
        case pTime:
        {
            const int e = cz::envEnd(u); const double t = cz::envSeconds(u);
            if (e == 1) std::snprintf(s, sizeof s, "Infinite"); else if (e == 2) std::snprintf(s, sizeof s, "Repeat");
            else if (t >= 1) std::snprintf(s, sizeof s, "%.1f s", t); else std::snprintf(s, sizeof s, "%.0f ms", t * 1000);
            break;
        }
        case pLFreq: { const double f = cz::lfoHz(u); std::snprintf(s, sizeof s, f < 1 ? "%.2f Hz" : "%.1f Hz", f); break; }
        case pDrive: case pDry: case pDim: case pTone: case pLDepth: case pSens: case pWidth: std::snprintf(s, sizeof s, "%d %%", n); break;
        case pRecDim: case pRecDrive: std::snprintf(s, sizeof s, "%s", v > .5f ? "Recording" : (i == pRecDim ? engine.gDim : engine.gDrive).play.load() ? "Looping" : "Off"); break;
        default:
            if (i >= bFlutter && i < bBend) { if (n == 0) std::snprintf(s, sizeof s, "Off"); else std::snprintf(s, sizeof s, "%d %%", n); break; }
            return false;
        }
        out = s;
        return true;
    }

    cz::Settings settings() const
    {
        auto U = [&](int i) { return get(i) * .01f; };
        cz::Settings s;
        s.outGain = std::fabs(get(pVolume)) < .02f ? 1.f : std::pow(10.f, get(pVolume) * .05f);
        s.shape = U(pShape); s.time = U(pTime); s.dim = U(pDim); s.drive = U(pDrive); s.dry = U(pDry); s.tone = U(pTone);
        s.depth = U(pLDepth); s.freq = U(pLFreq); s.lfoShape = getInt(pLShape); s.modSource = getInt(pMod); s.sync = getInt(pSync);
        s.trigger = getInt(pTrigger); s.foot = getInt(pFoot); s.a = getBool(pA); s.b = getBool(pB);
        const int v = getInt(pVoice);
        s.voice = v < cz::vUserA ? v : user_[v - cz::vUserA].voice.load();
        s.engage = getBool(pEngage); s.sens = U(pSens); s.learn = getBool(pLearn); s.autoGain = getBool(pGain); s.width = U(pWidth);
        s.recDim = getBool(pRecDim); s.recDrive = getBool(pRecDrive); s.tails = getBool(pTails);
        if (getBool(bBend))
        {
            s.flutter = U(bFlutter); s.haze = U(bHaze); s.skew = U(bSkew); s.misfire = U(bMisfire);
            s.fizz = U(bStatic); s.cross = U(bCross); s.sag = U(bSag);
        }
        return s;
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0 || ctx.numInputs < 1 || ctx.numOutputs < 1 || !ctx.inputs || !ctx.outputs) return;
        jobs(n);
        cz::Settings s = settings();
        s.tempoValid = ctx.transport.tempoValid;
        s.ppqValid = ctx.transport.ppqValid;
        s.playing = ctx.transport.playing;
        s.bpm = ctx.transport.bpm;
        s.ppq = ctx.transport.ppqPos;
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 && ctx.inputs[1] ? ctx.inputs[1] : inL;
        if (ctx.numOutputs > 1 && ctx.outputs[1]) engine.process(s, inL, inR, ctx.outputs[0], ctx.outputs[1], n);
        else
        {
            float spare[64];
            for (int at = 0; at < n; at += 64) engine.process(s, inL + at, inR + at, ctx.outputs[0] + at, spare, std::min(64, n - at));
        }
    }

    // ---- what a project keeps besides the parameters: the two User sounds and the recorded knob movements ---------------
    void saveExtraState(std::vector<uint8_t>& out) override
    {
        out.push_back(1); out.push_back(uint8_t(kCount));
        auto f32 = [&](float v) { uint8_t b[4]; std::memcpy(b, &v, 4); out.insert(out.end(), b, b + 4); };
        auto moves = [&](const cz::Gesture& g) {
            const int n = g.n.load(); out.push_back(g.play.load() ? 1 : 0); out.push_back(uint8_t(n & 255)); out.push_back(uint8_t(n >> 8));
            for (int i = 0; i < n; i++) { const int q = int(g.v[i].load() * 65535.f + .5f); out.push_back(uint8_t(q & 255)); out.push_back(uint8_t(q >> 8)); }
        };
        moves(engine.gDim); moves(engine.gDrive);
        for (auto& u : user_) {
            out.push_back(u.full.load() ? 1 : 0); out.push_back(uint8_t(u.voice.load()));
            for (auto& v : u.v) f32(v.load());
            moves(u.dim); moves(u.drive);
        }
    }
    void loadExtraState(const uint8_t* d, size_t size) override      // UI thread; the audio thread takes it over in reset()
    {
        size_t at = 0; bool ok = true;
        auto byte = [&]() -> int { if (at >= size) { ok = false; return 0; } return d[at++]; };
        if (byte() != 1) return;
        const int count = byte(); if (count > 200) return;
        Loaded& L = loaded_;
        loadReady_.store(false);
        auto moves = [&](Loaded::Moves& m) {
            m.play = byte() != 0; const int lo = byte(), hi = byte(); m.n = lo | hi << 8; if (m.n > cz::Gesture::kMax) { ok = false; m.n = 0; return; }
            for (int i = 0; i < m.n && ok; i++) { const int a = byte(), b = byte(); m.v[size_t(i)] = float(a | b << 8) / 65535.f; }
        };
        moves(L.dim); moves(L.drive);
        for (auto& u : L.user) {
            u.full = byte() != 0; u.voice = std::min(int(cz::vSwellB), byte());
            for (int i = 0; i < count; i++) {
                float v = 0; if (at + 4 > size) ok = false; else { std::memcpy(&v, d + at, 4); at += 4; }
                if (i < kCount) u.v[size_t(i)] = std::isfinite(v) ? std::max(param(i).min, std::min(param(i).max, v)) : param(i).def;
            }
            for (int i = count; i < kCount; i++) u.v[size_t(i)] = param(i).def;
            moves(u.dim); moves(u.drive);
        }
        if (ok) loadReady_.store(true);
    }

    cz::Engine& core() { return engine; }      // for the tests

private:
    // ---- keys that do a job once, and the User sounds (audio thread, no memory asked for) -------------------------------
    struct User {
        std::atomic<bool> full{false}; std::atomic<int> voice{0}; std::atomic<float> v[kCount]; cz::Gesture dim, drive;
    } user_[2];
    struct Loaded {
        struct Moves { bool play = false; int n = 0; std::vector<float> v = std::vector<float>(size_t(cz::Gesture::kMax)); };
        struct U { bool full = false; int voice = 0; std::vector<float> v = std::vector<float>(size_t(kCount)); Moves dim, drive; } user[2];
        Moves dim, drive;
    } loaded_;
    std::atomic<bool> loadReady_{false}, pending_[kCount];
    bool note_ = false, was_[kCount] = {};
    float rate_ = 44100.f; double clock_ = 0, voiceAt_ = 0, saveAt_ = 0, armAt_ = 0; int voiceSeen_ = 0; bool voiceWaits_ = false;

    void change(int i, float v) { if (get(i) != v) { set(i, v); pending_[i].store(true); } }
    void sync()
    {
        for (int i : {pSaveA, pSaveB, pDefaults}) was_[i] = getBool(i);
        voiceSeen_ = getInt(pVoice); voiceWaits_ = false;
    }
    static void copy(cz::Gesture& to, const cz::Gesture& from)
    {
        to.stop(); const int n = from.n.load(); for (int i = 0; i < n; i++) to.v[i].store(from.v[i].load());
        to.n.store(n); to.pos = 0; to.last = -1; to.play.store(from.play.load() && n > 0);
    }
    static void copy(cz::Gesture& to, const Loaded::Moves& from)
    {
        to.stop(); for (int i = 0; i < from.n; i++) to.v[i].store(from.v[size_t(i)]);
        to.n.store(from.n); to.pos = 0; to.last = -1; to.play.store(from.play && from.n > 0);
    }
    static bool global(int i)                  // stays as it is when a User sound is picked
    {
        return i == pVolume || i == pVoice || i == pA || i == pB || i == pEngage || i == pTails || (i >= pSens && i <= pFoot) || (i >= pRecDim && i <= pDefaults);
    }
    void jobs(int n)
    {
        clock_ += double(n) / rate_;
        if (note_) {                                             // a program was picked or a project loaded: nothing was pressed
            note_ = false; sync(); engine.gDim.stop(); engine.gDrive.stop();
            for (auto& p : pending_) p.store(false);
            if (loadReady_.exchange(false)) {
                copy(engine.gDim, loaded_.dim); copy(engine.gDrive, loaded_.drive);
                for (int k = 0; k < 2; k++) {
                    user_[k].full.store(loaded_.user[k].full); user_[k].voice.store(loaded_.user[k].voice);
                    for (int i = 0; i < kCount; i++) user_[k].v[i].store(loaded_.user[k].v[size_t(i)]);
                    copy(user_[k].dim, loaded_.user[k].dim); copy(user_[k].drive, loaded_.user[k].drive);
                }
            }
        }
        // the lamp of a finished job goes out by itself
        if (engine.learnDone.exchange(false)) { change(pSens, std::floor(engine.learned.load() * 100.f + .5f)); change(pLearn, 0); }
        if (engine.recDimDone.exchange(false)) change(pRecDim, 0);
        if (engine.recDriveDone.exchange(false)) change(pRecDrive, 0);
        // Save User A / B
        for (int k = 0; k < 2; k++) {
            const int p = k ? pSaveB : pSaveA; const bool on = getBool(p);
            if (on && !was_[p]) {
                const int v = getInt(pVoice); const int voice = v < cz::vUserA ? v : user_[v - cz::vUserA].voice.load();
                for (int i = 0; i < kCount; i++) user_[k].v[i].store(get(i));
                user_[k].voice.store(voice); user_[k].full.store(true);
                copy(user_[k].dim, engine.gDim); copy(user_[k].drive, engine.gDrive);
                saveAt_ = clock_;
            }
            was_[p] = on;
            if (on && clock_ - saveAt_ > .7) { change(p, 0); was_[p] = false; }
        }
        // Defaults: the first press lights SURE?, a second one within four seconds does it
        {
            const bool on = getBool(pDefaults);
            if (on && !was_[pDefaults]) armAt_ = clock_;
            else if (!on && was_[pDefaults]) { for (int i = 0; i < kCount; i++) change(i, param(i).def); engine.gDim.stop(); engine.gDrive.stop(); voiceSeen_ = getInt(pVoice); }
            was_[pDefaults] = on;
            if (on && clock_ - armAt_ > 4) { change(pDefaults, 0); was_[pDefaults] = false; }
        }
        // Voice on User A / B: the saved knobs come back, once the knob has rested there
        const int v = getInt(pVoice);
        if (v != voiceSeen_) { voiceSeen_ = v; voiceAt_ = clock_; voiceWaits_ = v >= cz::vUserA; }
        if (voiceWaits_ && clock_ - voiceAt_ > .15) {
            voiceWaits_ = false; const User& u = user_[v - cz::vUserA];
            if (u.full.load()) { for (int i = 0; i < kCount; i++) if (!global(i)) change(i, u.v[i].load()); copy(engine.gDim, u.dim); copy(engine.gDrive, u.drive); }
        }
        // tell the MPC what moved, a few at a time and never while a project opens
        if (clock_ > 2.0) for (int i = 0, sent = 0; i < kCount && sent < 8; i++) if (pending_[i].exchange(false)) { notifyHostParameterChanged(i); sent++; }
    }

    using Set = std::initializer_list<std::pair<int, float>>;
    void prog(const char* name, Set set)
    {
        std::vector<float> v((size_t)numParams(), 0.f);
        for (int i = 0; i < numParams(); i++) v[(size_t)i] = param(i).def;
        for (auto& p : set) v[(size_t)p.first] = p.second;
        addProgram(name, v);
    }
#include "programs.inc"
};
#ifndef CONTRAILZ_NO_ENTRY
GC_PLUGIN_ENTRY(Contrailz)
#endif
