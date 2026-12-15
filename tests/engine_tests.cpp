#include <string>
/* SAUNA's engine tests (no JUCE):  cmake -S tests -B build-tests && cmake --build build-tests && build-tests/engine_tests */
#include "sauna.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <algorithm>
#include <functional>

using namespace sna;
static int fails = 0;
#define CHECK(c, ...)                                                                                                  \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            std::printf("FAIL %s:%d  ", __FILE__, __LINE__);                                                           \
            std::printf(__VA_ARGS__);                                                                                  \
            std::printf("\n");                                                                                         \
            ++fails;                                                                                                   \
        }                                                                                                              \
    } while (0)

static const int SR = 48000;

static void load(Engine &e, int preset)
{
    float v[NPARAMS];
    presetValues(preset, v);
    for (int k = 0; k < NPARAMS; ++k)
        e.setParam(k, v[k]);
}
static std::vector<float> run(Engine &e, int samples, int block = 256, std::vector<float> *right = nullptr)
{
    std::vector<float> out, l(block), r(block);
    for (int s = 0; s < samples; s += block) {
        int n = std::min(block, samples - s);
        e.render(l.data(), r.data(), n);
        out.insert(out.end(), l.begin(), l.begin() + n);
        if (right)
            right->insert(right->end(), r.begin(), r.begin() + n);
    }
    return out;
}
/* the period the ear hears: the best normalised autocorrelation near the expected one */
static float heardHz(const std::vector<float> &x, float expect)
{
    int P = (int)(SR / expect), lo = (int)(P * 0.85f), hi = (int)(P * 1.15f) + 1, n = (int)x.size() - hi;
    auto C = [&](int lag) {
        double s = 0, a = 0, b = 0;
        for (int i = 0; i < n; ++i) {
            s += x[i] * x[i + lag];
            a += x[i] * x[i];
            b += x[i + lag] * x[i + lag];
        }
        return s / std::sqrt(a * b + 1e-20);
    };
    int bi = lo;
    double best = -2;
    for (int l = lo; l <= hi; ++l) {
        double c = C(l);
        if (c > best) {
            best = c;
            bi = l;
        }
    }
    double y0 = C(bi - 1), y1 = C(bi), y2 = C(bi + 1);
    return SR / (float)(bi + 0.5 * (y0 - y2) / (y0 - 2 * y1 + y2));
}
static float peak(const std::vector<float> &x)
{
    float p = 0;
    for (float v : x)
        p = std::max(p, std::fabs(v));
    return p;
}
static bool finite(const std::vector<float> &x)
{
    for (float v : x)
        if (!std::isfinite(v))
            return false;
    return true;
}

/* the reported crackle: KESSELDRUCK in a huge room, the filters swept. The limiter must ride it smoothly
   (no hard knee, no jumps): peaks under the soft ceiling's knee, the sweep no rougher than standing still */
static void bigRoomSweep()
{
    int kd = -1;
    for (int p = 0; p < numPresets(); ++p)
        if (std::string(presetName(p)) == "KESSELDRUCK") kd = p;
    CHECK(kd == 1, "KESSELDRUCK is not the sound the plugin opens with (%d)", kd);
    for (int prm : {P_LPF, P_HPF})
        for (int sweep = 0; sweep < 2; ++sweep) {
            static double still[2];
            Engine e;
            e.prepare(SR, 512);
            load(e, kd);
            e.setParam(R_SIZE, 1.0f);
            e.setParam(R_MIX, 0.85f);
            e.setParam(P_LPF, PARAMS[P_LPF].max);
            std::vector<float> l(512), r(512);
            float p1 = 0, p2 = 0, p3 = 0;
            double worst = 0, pk = 0;
            const int N = SR * 6 / 512;
            for (int b = 0; b < N; ++b) {
                if (b % (SR / 512) == 0) e.noteOn(0, (b / (SR / 512)) % 2 ? 36 : 43, 1.0f);
                if (sweep && b > N / 3) {
                    float t = (float)(b - N / 3) / (float)(N - N / 3), x = 0.5f - 0.5f * std::cos(t * 6.2831853f * 3.0f);
                    e.setParam(prm, PARAMS[prm].min + (PARAMS[prm].max - PARAMS[prm].min) * x);
                }
                e.render(l.data(), r.data(), 512);
                for (int i = 0; i < 512; ++i) {
                    float d3 = l[i] - 3 * p1 + 3 * p2 - p3;
                    p3 = p2; p2 = p1; p1 = l[i];
                    if (b > N / 3) worst = std::max(worst, (double)std::fabs(d3));
                    pk = std::max(pk, (double)std::fabs(l[i]));
                }
            }
            CHECK(pk < 0.64, "big room %s: peak %.3f into the soft ceiling", PARAMS[prm].name, pk);
            if (!sweep) still[prm == P_HPF] = worst;
            else CHECK(worst < still[prm == P_HPF] * 1.6 + 0.01, "big room %s sweep: rough %.3f vs %.3f", PARAMS[prm].name, worst, still[prm == P_HPF]);
        }
}

/* the reported click when the last key is let go: the pipe's decay switched from DECAY to RELEASE in one step.
   Every exciter, KESSELDRUCK's mono glide, filter wide open: the release no rougher than the held note */
static void releaseClick()
{
    for (int ex = 0; ex < 4; ++ex) {
        Engine e;
        e.prepare(SR, 256);
        load(e, 1);
        e.setParam(P_EXCITER, (float)ex);
        e.setParam(P_LPF, PARAMS[P_LPF].max);
        e.setParam(R_BYPASS, 1);
        std::vector<float> l(64), r(64);
        float p1 = 0, p2 = 0, p3 = 0;
        double held = 0, rel = 0;
        const int on2 = SR, off = SR * 3;
        e.noteOn(0, 40, 0.9f);
        for (int s = 0; s < SR * 4; s += 64) {
            if (s == on2) e.noteOn(0, 47, 0.9f);
            if (s == off) { e.noteOff(0, 40); e.noteOff(0, 47); }
            e.render(l.data(), r.data(), 64);
            for (int i = 0; i < 64; ++i) {
                float d3 = l[i] - 3 * p1 + 3 * p2 - p3;
                p3 = p2; p2 = p1; p1 = l[i];
                int t = s + i;
                if (t > on2 + SR / 2 && t < off) held = std::max(held, (double)std::fabs(d3));
                if (t >= off && t < off + SR / 10) rel = std::max(rel, (double)std::fabs(d3));
            }
        }
        CHECK(rel < held * 1.3 + 0.002, "exciter %d: click on release %.4f vs held %.4f", ex, rel, held);
    }
}

/* the reported stuck notes: MODE switched while a chord is held, then the keys let go. Every switch
   (POLY, MONO, UNISON both ways) with the keys down: all voices must end */
static void modeSwitchHeld()
{
    for (int from = 0; from < 3; ++from)
        for (int to = 0; to < 3; ++to) {
            if (from == to) continue;
            Engine e;
            e.prepare(SR, 256);
            load(e, 0);
            e.setParam(R_BYPASS, 1);
            e.setParam(V_MODE, (float)from);
            std::vector<float> l(256), r(256);
            const int notes[3] = {48, 52, 55};
            for (int n : notes) e.noteOn(0, n, 0.8f);
            for (int b = 0; b < SR / 2 / 256; ++b) e.render(l.data(), r.data(), 256);
            e.setParam(V_MODE, (float)to);
            for (int b = 0; b < SR / 10 / 256; ++b) e.render(l.data(), r.data(), 256);
            for (int n : notes) e.noteOff(0, n);
            for (int b = 0; b < SR * 60 / 256 && e.activeVoices() > 0; ++b) e.render(l.data(), r.data(), 256);
            CHECK(e.activeVoices() == 0, "MODE %d -> %d with keys held: %d voices stuck", from, to, e.activeVoices());
        }
}

/* the second report: changing the patch with keys down (KESSELDRUCK is MONO, the others POLY). Every patch to
   every other one with a chord held, then the keys let go: all voices must end */
static void patchSwitchHeld()
{
    for (int a = 0; a < numPresets(); ++a)
        for (int b = 0; b < numPresets(); ++b) {
            if (a == b) continue;
            Engine e;
            e.prepare(SR, 256);
            load(e, a);
            e.setParam(R_BYPASS, 1);
            std::vector<float> l(256), r(256);
            const int notes[3] = {48, 52, 55};
            for (int n : notes) e.noteOn(0, n, 0.8f);
            for (int k = 0; k < SR / 2 / 256; ++k) e.render(l.data(), r.data(), 256);
            load(e, b);
            e.setParam(R_BYPASS, 1);
            for (int k = 0; k < SR / 10 / 256; ++k) e.render(l.data(), r.data(), 256);
            for (int n : notes) e.noteOff(0, n);
            for (int k = 0; k < SR * 60 / 256 && e.activeVoices() > 0; ++k) e.render(l.data(), r.data(), 256);
            CHECK(e.activeVoices() == 0, "%s -> %s with keys held: %d voices stuck", presetName(a), presetName(b), e.activeVoices());
        }
}


/* the REVERB key and MIX at 0: the reverb fades out without a click and is then not computed at all;
   MASTER VOLUME keeps working; switched on again it comes back (empty, no old tail) */
static void reverbOff()
{
    for (int how = 0; how < 2; ++how) {
        Engine e;
        e.prepare(SR, 256);
        load(e, 1);
        e.setParam(R_MIX, 0.6f);
        std::vector<float> l(64), r(64);
        float p1 = 0, p2 = 0, p3 = 0;
        double held = 0, sw = 0;
        const int cut = SR;
        e.noteOn(0, 45, 0.9f);
        for (int s = 0; s < SR * 2; s += 64) {
            if (s == cut) { if (how == 0) e.setParam(R_BYPASS, 1); else e.setParam(R_MIX, 0.0f); }
            e.render(l.data(), r.data(), 64);
            for (int i = 0; i < 64; ++i) {
                float d3 = l[i] - 3 * p1 + 3 * p2 - p3;
                p3 = p2; p2 = p1; p1 = l[i];
                int t = s + i;
                if (t > SR / 2 && t < cut) held = std::max(held, (double)std::fabs(d3));
                if (t >= cut && t < cut + SR / 20) sw = std::max(sw, (double)std::fabs(d3));
            }
        }
        const char *nm = how == 0 ? "REVERB key" : "MIX at 0";
        CHECK(sw < held * 1.3 + 0.002, "%s: click when it goes off %.4f vs held %.4f", nm, sw, held);
        CHECK(!e.reverbRunning(), "%s: the reverb is still computed", nm);
        std::vector<float> loud = run(e, SR / 4);
        e.setParam(MASTER, 0.2f);
        run(e, SR / 10);
        std::vector<float> soft = run(e, SR / 4);
        CHECK(peak(soft) < peak(loud) * 0.5f && peak(soft) > 0.0f, "%s: MASTER VOLUME does nothing", nm);
        if (how == 0) e.setParam(R_BYPASS, 0); else e.setParam(R_MIX, 0.6f);
        run(e, SR / 10);
        CHECK(e.reverbRunning(), "%s: switched on again, the reverb does not run", nm);
    }
}

/* reported: "some knobs do strange things". PUSH must act with every exciter, the four exciters about equally
   loud, and HIGHPASS / LOWPASS still sounding at their ends (Init, a held C3) */
static float heldLevel(std::function<void(Engine &)> set, float *bright = nullptr)
{
    Engine e;
    e.prepare(SR, 256);
    load(e, 0);
    e.setParam(R_BYPASS, 1);
    set(e);
    e.noteOn(0, 48, 0.8f);
    run(e, SR);
    std::vector<float> o = run(e, SR / 2);
    double ss = 0, ds = 0;
    for (size_t i = 1; i < o.size(); ++i) { ss += o[i] * o[i]; ds += (o[i] - o[i - 1]) * (o[i] - o[i - 1]); }
    if (bright) *bright = ss > 0 ? (float)std::sqrt(ds / ss) : 0.0f;
    return (float)std::sqrt(ss / o.size());
}
static void controlsDoSomething()
{
    float lv[4];
    for (int m = 0; m < 4; ++m) {
        float b0, b1;
        float l0 = heldLevel([m](Engine &e) { e.setParam(P_EXCITER, (float)m); e.setParam(P_PUSH, 0.15f); }, &b0);
        float l1 = heldLevel([m](Engine &e) { e.setParam(P_EXCITER, (float)m); e.setParam(P_PUSH, 0.95f); }, &b1);
        CHECK(std::fabs(l1 - l0) > 0.05f * l1 || std::fabs(b1 - b0) > 0.05f * b1, "exciter %d: PUSH does nothing (%.3f/%.3f, %.3f/%.3f)", m, l0, l1, b0, b1);
        lv[m] = heldLevel([m](Engine &e) { e.setParam(P_EXCITER, (float)m); });
    }
    for (int m = 1; m < 4; ++m)
        CHECK(lv[m] > lv[0] * 0.5f && lv[m] < lv[0] * 2.0f, "exciter %d is %.2fx as loud as STEAM", m, lv[m] / lv[0]);
    float hp = heldLevel([](Engine &e) { e.setParam(P_HPF, PARAMS[P_HPF].max); });
    float lp = heldLevel([](Engine &e) { e.setParam(P_LPF, PARAMS[P_LPF].min); });
    float pu = heldLevel([](Engine &e) { e.setParam(P_PUSH, 0.1f); });
    CHECK(hp > 0.02f, "HIGHPASS at its top: silent (%.4f)", hp);
    CHECK(lp > 0.02f, "LOWPASS at its bottom: silent (%.4f)", lp);
    CHECK(pu > 0.02f, "PUSH near its bottom: silent (%.4f)", pu);
}

/* The measured hardware voicing is the default (OG off, in every factory patch); OG on brings back SAUNA's first
   voicing. Hardware: the pipe speaks slower, rings on after the key, PIPE LPF closed keeps it from speaking, and
   nothing gets loud or broken */
static float riseTime(bool og)
{
    Engine e;
    e.prepare(SR, 256);
    load(e, 0);
    e.setParam(R_BYPASS, 1);
    e.setParam(S_ATT, 0.0f);
    e.setParam(P_OG, og ? 0.0f : 1.0f);
    e.noteOn(0, 48, 0.8f);
    std::vector<float> o = run(e, SR);
    std::vector<float> rms;
    for (size_t i = 0; i + 480 <= o.size(); i += 480) {
        double a = 0;
        for (size_t j = i; j < i + 480; ++j) a += o[j] * o[j];
        rms.push_back((float)std::sqrt(a / 480));
    }
    float mx = *std::max_element(rms.begin(), rms.end());
    for (size_t i = 0; i < rms.size(); ++i)
        if (rms[i] > mx * 0.7f)
            return (float)i * 0.01f;
    return 1.0f;
}
static float tailTime(bool og)
{
    Engine e;
    e.prepare(SR, 256);
    load(e, 0);
    e.setParam(R_BYPASS, 1);
    e.setParam(S_REL, 0.0f);
    e.setParam(P_OG, og ? 0.0f : 1.0f);
    e.noteOn(0, 48, 0.8f);
    float pk = peak(run(e, SR / 2));
    e.noteOff(0, 48);
    std::vector<float> o = run(e, SR * 2);
    for (size_t i = o.size(); i-- > 0;)
        if (std::fabs(o[i]) > pk * 0.1f)
            return (float)i / SR;
    return 0.0f;
}
static void ogMode()
{
    CHECK(PARAMS[P_OG].def == 0.0f, "OG (the first voicing) is on by default");
    for (int pr = 0; pr < numPresets(); ++pr) {
        float v[NPARAMS];
        presetValues(pr, v);
        CHECK(v[P_OG] == 0.0f, "factory patch %d has OG (the first voicing) on", pr);
    }
    float r0 = riseTime(false), r1 = riseTime(true), t0 = tailTime(false), t1 = tailTime(true);
    CHECK(r1 > r0 * 1.5f && r1 > 0.06f, "hardware voicing: the pipe should speak slower (%.3f vs %.3f s)", r1, r0);
    CHECK(t1 > t0 * 2.0f, "hardware voicing: the pipe should ring on after the key (%.3f vs %.3f s)", t1, t0);
    for (float u : {0.0f, 1.0f}) {
        Engine e;
        e.prepare(SR, 256);
        load(e, 0);
        e.setParam(R_BYPASS, 1);
        e.setParam(P_OG, 0.0f);
        e.setParam(P_LPF, PARAMS[P_LPF].min + u * (PARAMS[P_LPF].max - PARAMS[P_LPF].min));
        e.noteOn(0, 36, 0.8f);
        run(e, SR / 2);
        float pk = peak(run(e, SR / 2));
        if (u < 0.5f) CHECK(pk < 0.15f, "hardware voicing: PIPE LPF closed should be weak (%.4f)", pk);
        else CHECK(pk > 0.05f && pk <= 1.0f, "hardware voicing: PIPE LPF open should sound (%.4f)", pk);
    }
    for (int pr = 0; pr < numPresets(); ++pr)
        for (int ex = 0; ex < 4; ++ex) {
            Engine e;
            e.prepare(SR, 256);
            load(e, pr);
            e.setParam(P_OG, 0.0f);
            e.setParam(P_EXCITER, (float)ex);
            e.noteOn(0, 48, 1.0f);
            e.noteOn(0, 55, 1.0f);
            std::vector<float> o = run(e, SR);
            bool fin = true;
            for (float v : o) fin = fin && std::isfinite(v);
            CHECK(fin && peak(o) <= 1.0f, "hardware voicing: patch %d exciter %d broken or too loud (%.3f)", pr, ex, peak(o));
        }
}

/* UNISON: eight voices start at once; their auto tune takes turns (never all in the same moment, which made the
   CPU spike), looks less often once in tune, and the stack still plays in tune */
static void unisonCost()
{
    for (int pr = 0; pr < numPresets(); ++pr) {
        Engine e;
        e.prepare(SR, 16);   /* one control step per block */
        load(e, pr);
        e.setParam(V_MODE, 2);
        e.setParam(V_DETUNE, 0);
        e.noteOn(0, 48, 0.9f);
        std::vector<float> l(16), r(16);
        int most = 0, prev = e.tuneLooks();
        for (int s = 0; s < SR; s += 16) {
            e.render(l.data(), r.data(), 16);
            most = std::max(most, e.tuneLooks() - prev);
            prev = e.tuneLooks();
        }
        CHECK(most <= 1, "%s UNISON: %d voices measured themselves in the same moment", presetName(pr), most);
        int first = e.tuneLooks();
        run(e, SR * 2);
        int later = (e.tuneLooks() - first) / 2;
        if (pr == 0)   /* (a steady note; a patch with vibrato or LFO on the pitch keeps it busy, and that is right) */
            CHECK(later < first * 0.7, "%s UNISON: auto tune does not calm down (%d/s, first second %d)", presetName(pr), later, first);
    }
}

int main()
{
    unisonCost();
    ogMode();
    controlsDoSomething();
    reverbOff();
    bigRoomSweep();
    modeSwitchHeld();
    patchSwitchHeld();
    releaseClick();
    /* every preset: finite, under -3 dBFS, makes sound, and the voices end after the release */
    for (int p = 0; p < numPresets(); ++p) {
        Engine e;
        e.prepare(SR, 512);
        load(e, p);
        for (int n : {48, 55, 60, 64, 67})
            e.noteOn(0, n, 0.9f);
        auto a = run(e, SR * 2);
        e.allNotesOff();
        auto b = run(e, SR * 60);   /* the biggest halls ring for a long time */
        CHECK(finite(a) && finite(b), "%s: broken numbers", presetName(p));
        CHECK(peak(a) <= 0.708f && peak(b) <= 0.708f, "%s: peak %.3f over -3 dBFS", presetName(p), std::max(peak(a), peak(b)));
        CHECK(peak(a) > 0.05f, "%s: too quiet (%.3f)", presetName(p), peak(a));
        CHECK(e.activeVoices() == 0, "%s: %d voices still running 60 s after the release", presetName(p), e.activeVoices());
        CHECK(e.sleeping(), "%s: not asleep after the tail", presetName(p));
    }
    /* in tune: the blown presets (auto tune) and the pluck (static compensation), across the keyboard */
    for (int p = 0; p < numPresets(); ++p) {
        for (int note : {45, 57, 69, 81}) {
            const std::string nm = presetName(p);
            if (nm == "HOT STONES" || (nm == "KESSELDRUCK" && note > 70))   /* (HOT STONES: a bell, its own partials; the bass: low) */
                continue;
            Engine e;
            e.prepare(SR, 256);
            load(e, p);
            e.setParam(R_BYPASS, 1);
            e.setParam(V_DETUNE, 0);
            for (int k = 0; k < 5; ++k)
                e.setParam(L1_DEST + k * (L2_DEST - L1_DEST), 0);
            e.noteOn(0, note, 0.8f);
            run(e, SR * 3 / 4);
            auto x = run(e, SR / 6);
            float want = 440.0f * std::pow(2.0f, (note - 69) / 12.0f);
            float c = 1200.0f * std::log2(heardHz(x, want) / want);
            CHECK(std::fabs(c) < 12.0f, "%s note %d: %+.1f cents", presetName(p), note, c);
        }
    }
    /* every exciter (STEAM, REED, JET, LIPS) speaks, in tune, across the keyboard, and survives the worst */
    for (int m = 0; m < 4; ++m) {
        for (int note : {43, 55, 67, 79}) {
            Engine e;
            e.prepare(SR, 256);
            e.setParam(R_BYPASS, 1);
            e.setParam(V_DETUNE, 0);
            e.setParam(P_EXCITER, (float)m);
            e.noteOn(0, note, 0.8f);
            run(e, SR);
            auto x = run(e, SR / 6);
            float want = 440.0f * std::pow(2.0f, (note - 69) / 12.0f);
            float c = 1200.0f * std::log2(heardHz(x, want) / want);
            CHECK(peak(x) > 0.02f, "exciter %d note %d: silent (%.4f)", m, note, peak(x));
            CHECK(std::fabs(c) < 15.0f, "exciter %d note %d: %+.1f cents", m, note, c);
        }
        Engine e;
        e.prepare(SR, 256);
        e.setParam(P_EXCITER, (float)m);
        for (int w : {P_PUSH, S_GAIN, P_DECAY, P_SAT, P_SYM, P_EMB, P_BELL, P_BRASS, P_DIFF, MASTER, P_VOL, S_CHIFF, V_VIB})
            e.setParam(w, PARAMS[w].max);
        e.setParam(P_LPF, 84);
        e.setParam(V_MODE, 2);
        for (int n = 24; n < 108; n += 13)
            e.noteOn(0, n, 1.0f);
        std::vector<float> r;
        auto x = run(e, SR * 2, 256, &r);
        CHECK(finite(x) && finite(r) && peak(x) <= 0.708f && peak(r) <= 0.708f, "exciter %d screaming: peak %.3f", m,
              std::max(peak(x), peak(r)));
    }
    /* other sample rates: every exciter in tune, finite, under the ceiling, and quiet afterwards */
    for (int rate : {44100, 96000, 192000}) {
        for (int m = 0; m < 4; ++m) {
            Engine e;
            e.prepare(rate, 512);
            e.setParam(R_BYPASS, 1);
            e.setParam(V_DETUNE, 0);
            e.setParam(P_EXCITER, (float)m);
            e.noteOn(0, 57, 0.8f);
            std::vector<float> x, l(512), r(512);
            for (int s = 0; s < rate * 6 / 5; s += 512) {
                e.render(l.data(), r.data(), 512);
                if (s >= rate)
                    x.insert(x.end(), l.begin(), l.end());
            }
            /* (heardHz counts at 48 kHz: scale the answer) */
            float hz = heardHz(x, 220.0f * 48000.0f / (float)rate) * (float)rate / 48000.0f;
            float c = 1200.0f * std::log2(hz / 220.0f);
            CHECK(finite(x) && peak(x) <= 0.708f && peak(x) > 0.02f, "%d Hz exciter %d: peak %.3f", rate, m, peak(x));
            CHECK(std::fabs(c) < 15.0f, "%d Hz exciter %d: %+.1f cents", rate, m, c);
        }
    }
    /* any block size renders the same */
    {
        std::vector<float> ref;
        for (int bs : {1, 7, 64, 333, 1024}) {
            Engine e;
            e.prepare(SR, 1024);
            load(e, 2);
            e.noteOn(0, 60, 0.7f);
            auto x = run(e, SR / 2, bs);
            if (ref.empty())
                ref = x;
            else {
                float d = 0;
                for (size_t i = 0; i < x.size(); ++i)
                    d = std::max(d, std::fabs(x[i] - ref[i]));
                CHECK(d < 1e-5f, "block %d differs by %g", bs, d);
            }
        }
    }
    /* idle: exact silence, and asleep from the start */
    {
        Engine e;
        e.prepare(SR, 256);
        auto x = run(e, SR);
        CHECK(peak(x) == 0.0f && e.sleeping(), "idle is not silent");
    }
    /* the screaming patch: everything at its worst, every way - finite and under the ceiling */
    for (int pol = 0; pol < 2; ++pol)
        for (int sm = 0; sm < 2; ++sm)
            for (int sp = 0; sp < 2; ++sp) {
                Engine e;
                e.prepare(SR, 256);
                const int worst[][2] = {{P_PUSH, 1}, {S_GAIN, 1}, {P_DECAY, 1}, {P_SAT, 1}, {P_SYM, 1}, {P_STIFF, 1},
                                        {P_LPF, 84}, {P_HPF, -36}, {N_RES, 1}, {MASTER, 1}, {P_VOL, 1}, {R_MIX, 1}, {R_SIZE, 1}};
                for (auto &w : worst)
                    e.setParam(w[0], (float)w[1]);
                e.setParam(P_POL, (float)pol);
                e.setParam(P_SYMMODE, (float)sm);
                e.setParam(P_SPLIT, (float)sp);
                for (int n = 24; n < 108; n += 11)
                    e.noteOn(0, n, 1.0f);
                for (int k = 0; k < 5; ++k) {
                    e.setParam(L1_DEST + k * (L2_DEST - L1_DEST), (float)(4 + k * 2));
                    e.setParam(L1_AMT + k * (L2_AMT - L1_AMT), 1.0f);
                    e.setParam(L1_SPEED + k * (L2_SPEED - L1_SPEED), 1.0f);
                }
                std::vector<float> r;
                auto x = run(e, SR * 3, 256, &r);
                CHECK(finite(x) && finite(r), "scream pol%d mode%d split%d: broken numbers", pol, sm, sp);
                CHECK(peak(x) <= 0.708f && peak(r) <= 0.708f, "scream pol%d mode%d split%d: peak %.3f", pol, sm, sp,
                      std::max(peak(x), peak(r)));
                double dc = 0;
                for (float v : x)
                    dc += v;
                CHECK(std::fabs(dc / x.size()) < 0.01, "scream: DC %.4f", dc / x.size());
            }
    /* a long release really is long: one second after the key, the note still sounds */
    {
        Engine e;
        e.prepare(SR, 256);
        e.setParam(S_REL, 1.0f);
        e.setParam(P_RELEASE, 1.0f);
        e.setParam(R_BYPASS, 1);
        e.noteOn(0, 60, 0.8f);
        run(e, SR / 2);
        e.noteOff(0, 60);
        run(e, SR);
        auto x = run(e, SR / 10);
        CHECK(peak(x) > 0.05f, "long release gone after 1 s (%.4f)", peak(x));
    }
    /* MPE: a bend on one note's channel moves that note only */
    {
        Engine e;
        e.prepare(SR, 256);
        e.setParam(R_BYPASS, 1);
        e.setParam(V_DETUNE, 0);
        e.setParam(V_SPREAD, 0);
        e.noteOn(2, 57, 0.8f);
        e.pitchBend(2, 1.0f / 48.0f * 2.0f);   /* +2 semitones */
        run(e, SR);
        auto x = run(e, SR / 6);
        float want = 440.0f * std::pow(2.0f, 2.0f / 12.0f) / 2.0f;
        float c = 1200.0f * std::log2(heardHz(x, want) / want);
        CHECK(std::fabs(c) < 12.0f, "MPE bend: %+.1f cents", c);
    }
    std::printf(fails ? "%d FAILED\n" : "all tests passed\n", fails);
    return fails ? 1 : 0;
}
