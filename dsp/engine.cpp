/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SAUNA) */
#include "sauna.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstring>
#include <vector>
#include <cstdio>
#include <cstdlib>

namespace sna
{
namespace
{
constexpr float PI = 3.14159265358979f, TWO_PI = 6.28318530717959f;
constexpr int CR = 16;                    /* control rate */
constexpr float CEIL = 0.7f;              /* -3.1 dBFS */
constexpr float LIM = 0.62f, KNEE = 0.64f;   /* (the limiter holds the peaks under the knee: the soft ceiling only for strays) */
constexpr int NAP = 4;                    /* stiffness allpasses */
constexpr int OS = 2;                     /* voice oversampling */
constexpr int NDEC = 47;                  /* the decimator's taps (half-band) */

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
inline float ftanh(float x)
{
    x = clampf(x, -4.5f, 4.5f);
    float x2 = x * x;
    return clampf(x * (27.0f + x2) / (27.0f + 9.0f * x2), -1.0f, 1.0f);
}
inline float mtof(float m) { return 440.0f * std::pow(2.0f, (m - 69.0f) / 12.0f); }
/* 0..1 onto lo..hi on a log scale */
inline float logmap(float x, float lo, float hi) { return lo * std::pow(hi / lo, clampf(x, 0.0f, 1.0f)); }
/* OG: the hardware's PIPE LPF knob (measured at C2). Below 44 % the pipe does not speak; between 44 and 59 % it
   starts, weak at first, already near its full colour; from there it hardly brightens until the last eighth.
   ogLpf: semitones over the note in and out; ogLpfDb: the level of the weak start */
inline float ogLerp(const float (*t)[2], int n, float u)
{
    if (u <= t[0][0]) return t[0][1];
    for (int i = 1; i < n; ++i)
        if (u <= t[i][0]) return t[i - 1][1] + (t[i][1] - t[i - 1][1]) * (u - t[i - 1][0]) / (t[i][0] - t[i - 1][0]);
    return t[n - 1][1];
}
/* SAUNA's knob is laid over the hardware's useful part (47..100 %): every patch keeps sounding, and the bottom of the
   knob is the hardware's weak start */
inline float ogU(float semis) { return 0.47f + 0.53f * clampf((semis - 6.0f) / 78.0f, 0.0f, 1.0f); }
inline float ogLpf(float semis)
{
    static const float T[][2] = {{0.0f, -12.0f}, {0.44f, 2.0f}, {0.5f, 44.0f}, {0.59f, 48.0f}, {0.88f, 54.0f}, {1.0f, 64.0f}};
    return ogLerp(T, 6, ogU(semis));
}
inline float ogLpfDb(float semis)
{
    static const float T[][2] = {{0.44f, -40.0f}, {0.47f, -14.0f}, {0.5f, -7.0f}, {0.53f, -3.3f}, {0.56f, -2.5f}, {0.59f, 0.0f}};
    return ogLerp(T, 6, ogU(semis));
}

struct Rng {
    uint32_t s = 0x9e3779b9u;
    uint32_t next()
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    float uni() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }
    float bi() { return uni() * 2.0f - 1.0f; }
};

struct Delay {
    std::vector<float> b;
    uint32_t mask = 0, w = 0;
    void init(int minLen)
    {
        uint32_t n = 16;
        while ((int)n < minLen)
            n <<= 1;
        b.assign(n, 0.0f);
        mask = n - 1;
        w = 0;
    }
    void clear() { std::fill(b.begin(), b.end(), 0.0f); }
    void push(float x)
    {
        b[w] = x;
        w = (w + 1) & mask;
    }
    float tap(int d) const { return b[(w - 1u - (uint32_t)d) & mask]; }
    /* the sample d ago, cubic (Hermite); d >= 1 */
    float read(float d) const
    {
        float fl = std::floor(d);
        int i = (int)fl;
        float f = d - fl;
        float xm = tap(i - 1), x0 = tap(i), x1 = tap(i + 1), x2 = tap(i + 2);
        float c1 = 0.5f * (x1 - xm), c2 = xm - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
    int size() const { return (int)b.size(); }
};

/* a phase delay (in samples) of a filter at w */
inline float phaseDelay(std::complex<float> h, float w)
{
    float ph = std::arg(h);
    return -ph / w;
}

/* the ADSR of the steam: times in seconds, exponential segments */
struct Env {
    enum { IDLE, ATT, DEC, SUS, REL } st = IDLE;
    float lv = 0.0f;
    void gate(bool on, bool legato)
    {
        if (on) {
            if (!(legato && st != IDLE && st != REL))
                st = ATT;
        } else if (st != IDLE)
            st = REL;
    }
    /* one control step of n samples */
    float step(float att, float dec, float sus, float rel, float sr, int n)
    {
        auto k = [&](float t) { return 1.0f - std::exp(-(float)n / (std::max(t, 0.0005f) * sr)); };
        switch (st) {
        case ATT:
            lv += (1.25f - lv) * k(att * 0.6f);
            if (lv >= 1.0f) {
                lv = 1.0f;
                st = DEC;
            }
            break;
        case DEC:
            lv += (sus - lv) * k(dec * 0.35f);
            if (std::fabs(lv - sus) < 1e-4f)
                st = SUS;
            break;
        case SUS: lv += (sus - lv) * k(0.01f); break;
        case REL:
            lv += (0.0f - lv) * k(rel * 0.35f);
            if (lv < 1e-5f) {
                lv = 0.0f;
                st = IDLE;
            }
            break;
        default: break;
        }
        return lv;
    }
};

struct Lfo {
    float ph = 0.0f, sh = 0.0f, shPrev = 0.0f;
    Rng r;
    float value(float shape) const
    {
        float s = std::sin(TWO_PI * ph);
        float t = ph < 0.25f ? 4.0f * ph : ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f;
        float sw = 2.0f * ph - 1.0f;
        float sq = ph < 0.5f ? 1.0f : -1.0f;
        float w[5] = {s, t, sw, sq, sh};
        float x = clampf(shape, 0.0f, 1.0f) * 4.0f;
        int i = std::min((int)x, 3);
        float f = x - (float)i;
        return w[i] + f * (w[i + 1] - w[i]);
    }
    void advance(float hz, float dt)
    {
        ph += hz * dt;
        if (ph >= 1.0f) {
            ph -= std::floor(ph);
            shPrev = sh;
            sh = r.bi();
        }
    }
};

struct Voice {
    bool active = false, gate = false, sustained = false;
    int note = 60, ch = 0;
    uint32_t age = 0;
    float vel = 1.0f;
    float pitch = 60.0f;                  /* glided note */
    float bend = 0.0f, press = 0.0f, slide = 0.0f;
    float detune = 0.0f, pan = 0.0f;
    Env env;
    Rng rng;
    /* steam */
    float gen = 0.0f, genTo = 0.0f, mix = 0.0f;
    float nlp1 = 0.0f, ns1 = 0.0f, ns2 = 0.0f, ng = 0.1f, nk = 1.0f, na = 0.1f;
    bool n1pole = false;
    /* pipe */
    Delay da, db;
    float L = 100.0f, Lto = 100.0f, La = 60.0f, Lb = 40.0f;
    float lpA = 1.0f, hpB = 0.99f, apA = 0.0f, dcB = 0.999f;
    float lpZ = 0.0f, hpX = 0.0f, hpY = 0.0f, dcX = 0.0f, dcY = 0.0f;
    float apX[NAP] = {}, apY[NAP] = {};
    float fb = 0.99f, pol = 1.0f, push = 0.0f, satH = 0.0f, symA = 0.0f, symB = 0.0f, vol = 0.5f;
    bool split = false;
    float last = 0.0f, energy = 0.0f, eAcc = 0.0f, gStep = 0.0f, LStep = 0.0f;
    int quiet = 0;
    float relTime = 0.0f;
    /* auto tune */
    bool tuneOn = false;
    float corr = 1.0f, tunePeriod = 100.0f;
    int tuneTick = 0, tuneCalm = 0;   /* (calm: looks in a row that found it in tune) */
    /* the exciters beyond steam, the bell, articulation, vibrato, ensemble */
    int mode = 0, pend = 0;
    Delay dj;
    float jetRatio = 0.3f, emb = 0.5f, reedOff = 0.7f, reedSlope = -0.3f, jetLen = 10.0f, lb0 = 0.0f, la1 = 0.0f, la2 = 0.0f, lz1 = 0.0f,
          lz2 = 0.0f, lx1 = 0.0f, lx2 = 0.0f, bell = 0.0f, radA = 0.1f, radLp = 0.0f, steep = 0.0f, mgain = 1.0f;
    float chiff = 0.0f, chiffDec = 0.999f, tongue = 0.0f, tongueDec = 0.999f, vibPh = 0.0f, vibAge = 0.0f;
    /* diffusion allpass, decimator, drift */
    Delay dap;
    int dLen = 8;
    float dg = 0.0f, drift = 0.0f;
    /* what the loop uses, sample by sample, gliding to the control step's targets (no zipper, no clicks when turned) */
    float cLpA = 1.0f, cHpB = 0.99f, cNg = 0.1f, cNa = 0.1f, cPush = 0.0f, pushD = 1.0f, cPushD = 1.0f, cVol = 0.5f, cDg = 0.0f, cDLen = 8.0f, cFb = 0.0f;
};

/* THE REVERBERATOR: a figure-of-eight plate tank (Dattorro's topology) - input diffusion, two cross-fed halves,
   their first allpasses swept by a slow sine AND a slow random wander (SPIN: the detuning that makes it full),
   highs damped inside the loop (TREBLE), lows kept or let go (BASS), SIZE scales every length and the decay. */
struct Reverb {
    static constexpr float BASE = 29761.0f;   /* the lengths below are in samples at this rate */
    Delay pre, in[4], ap1[2], d1[2], ap2[2], d2[2];
    float inG[4] = {0.75f, 0.75f, 0.625f, 0.625f};
    int inLen[4] = {142, 107, 379, 277};
    float k = 1.0f, scale = 1.0f, decay = 0.5f, hiA = 0.5f, loA = 0.01f, loKeep = 1.0f, bw = 0.9995f;
    float bwZ = 0.0f, damp[2] = {}, lo[2] = {}, fb[2] = {};
    float ph[2] = {0.0f, 0.37f}, rate = 0.0f, depth = 0.0f, wander[2] = {}, wanderTo[2] = {}, energy = 0.0f;
    int quiet = 0, wanderTick = 0;
    bool asleep = true;
    Rng rng;
    float L1[2], Ld1[2], L2[2], Ld2[2];   /* the current lengths: they glide to the targets (SIZE turned: no clicks) */
    float tL1[2] = {}, tLd1[2] = {}, tL2[2] = {}, tLd2[2] = {}, tDecay = 0.5f, tDepth = 0.0f, tHiA = 0.5f, glide = 0.0001f;
    bool first = true;
    float tScale = 1.0f, sScale = 1.0f;
    void init(float sr)
    {
        k = sr / BASE;
        const float maxScale = 4.0f;
        pre.init((int)(0.12f * sr) + 8);
        for (int i = 0; i < 4; ++i)
            in[i].init((int)(inLen[i] * k * maxScale) + 8);
        const int a1[2] = {672, 908}, dd1[2] = {4453, 4217}, a2[2] = {1800, 2656}, dd2[2] = {3720, 3163};
        for (int s = 0; s < 2; ++s) {
            ap1[s].init((int)((a1[s] + 64) * k * maxScale) + 8);
            d1[s].init((int)(dd1[s] * k * maxScale) + 8);
            ap2[s].init((int)(a2[s] * k * maxScale) + 8);
            d2[s].init((int)(dd2[s] * k * maxScale) + 8);
        }
        rng.s = 0xdeadbeefu;
    }
    void clear()
    {
        pre.clear();
        for (auto &x : in)
            x.clear();
        for (int s = 0; s < 2; ++s) {
            ap1[s].clear();
            d1[s].clear();
            ap2[s].clear();
            d2[s].clear();
            damp[s] = lo[s] = fb[s] = 0.0f;
        }
        bwZ = 0.0f;
        energy = 0.0f;
        asleep = true;
    }
    void set(float sr, float size, float spin, float low, float high)
    {
        /* SIZE: from a small room to a cathedral and beyond (the original: 2.6 m .. 666 m) */
        scale = logmap(size, 0.4f, 3.9f);
        tScale = scale;
        float t60 = logmap(size, 0.5f, 45.0f);
        const float a1[2] = {672, 908}, dd1[2] = {4453, 4217}, a2[2] = {1800, 2656}, dd2[2] = {3720, 3163};
        float loop = 0.0f;
        for (int s = 0; s < 2; ++s) {
            tL1[s] = a1[s] * k * scale;
            tLd1[s] = dd1[s] * k * scale;
            tL2[s] = a2[s] * k * scale;
            tLd2[s] = dd2[s] * k * scale;
            loop += tL1[s] + tLd1[s] + tL2[s] + tLd2[s];
        }
        /* four decay multipliers per trip round the whole figure of eight */
        tDecay = std::min(std::pow(10.0f, -0.75f * loop / (t60 * sr)), 0.995f);
        tHiA = 1.0f - std::exp(-TWO_PI * logmap(high, 1200.0f, 14000.0f) / sr);
        loA = 1.0f - std::exp(-TWO_PI * 220.0f / sr);
        loKeep = 0.82f + 0.2f * low;   /* how much of the lows survives each pass, against the rest */
        rate = logmap(spin, 0.12f, 0.9f) / sr;
        tDepth = spin * 14.0f * k * std::sqrt(scale);
        glide = 1.0f - std::exp(-1.0f / (0.2f * sr));   /* (200 ms: like a tape slowing, never a jump) */
        if (first) {
            first = false;
            for (int s = 0; s < 2; ++s) {
                L1[s] = tL1[s];
                Ld1[s] = tLd1[s];
                L2[s] = tL2[s];
                Ld2[s] = tLd2[s];
            }
            decay = tDecay;
            sScale = tScale;
            depth = tDepth;
            hiA = tHiA;
        }
        bw = 1.0f - std::exp(-TWO_PI * 11000.0f / sr);
    }
    static float allpass(Delay &d, float x, float len, float g)
    {
        float y = d.read(std::max(1.0f, len - 1.0f));
        float v = x + g * y;
        d.push(v);
        return y - g * v;
    }
    void run(float inL, float inR, float &oL, float &oR, float width)
    {
        /* the input: mono, band-limited, through four short diffusers */
        float x = 0.5f * (inL + inR);
        pre.push(x);
        x = pre.read(std::max(1.0f, 0.012f * k * BASE * std::min(sScale, 2.0f)));
        bwZ += bw * (x - bwZ);
        x = bwZ;
        for (int i = 0; i < 4; ++i)
            x = allpass(in[i], x, inLen[i] * k * std::min(sScale, 1.6f), inG[i]);
        /* SIZE, SPIN, TREBLE gliding */
        for (int s = 0; s < 2; ++s) {
            L1[s] += (tL1[s] - L1[s]) * glide;
            Ld1[s] += (tLd1[s] - Ld1[s]) * glide;
            L2[s] += (tL2[s] - L2[s]) * glide;
            Ld2[s] += (tLd2[s] - Ld2[s]) * glide;
        }
        decay += (tDecay - decay) * glide;
        sScale += (tScale - sScale) * glide;
        depth += (tDepth - depth) * glide;
        hiA += (tHiA - hiA) * glide;
        /* the slow movement */
        for (int s = 0; s < 2; ++s) {
            ph[s] += rate * (s ? 1.13f : 1.0f);
            if (ph[s] >= 1.0f)
                ph[s] -= 1.0f;
            wander[s] += 0.00003f * (wanderTo[s] - wander[s]);
        }
        if (++wanderTick >= 6000) {
            wanderTick = 0;
            for (float &w : wanderTo)
                w = rng.bi();
        }
        float e = 0.0f;
        float cross[2] = {fb[1], fb[0]};
        for (int s = 0; s < 2; ++s) {
            float m = depth * (0.6f * std::sin(TWO_PI * ph[s]) + 0.4f * wander[s]);
            float t = x + cross[s];
            t = allpass(ap1[s], t, L1[s] + m + depth + 2.0f, -0.7f);
            d1[s].push(t);
            t = d1[s].read(Ld1[s] - 1.0f);
            damp[s] += hiA * (t - damp[s]);                    /* treble dies out */
            lo[s] += loA * (damp[s] - lo[s]);
            t = (damp[s] - lo[s]) + lo[s] * loKeep;          /* bass: kept or let go */
            t *= decay;
            t = allpass(ap2[s], t, L2[s], 0.5f);
            d2[s].push(t);
            fb[s] = clampf(d2[s].read(Ld2[s] - 1.0f) * decay, -3.0f, 3.0f);
            e += t * t;
        }
        energy += 0.001f * (e - energy);
        /* the output taps (scaled like the lines) */
        auto T = [&](Delay &d, float n) { return d.read(std::max(1.0f, n * k * sScale)); };
        float yl = T(d1[1], 266) + T(d1[1], 2974) - T(ap2[1], 1913) + T(d2[1], 1996) - T(d1[0], 1990) - T(ap2[0], 187) -
                   T(d2[0], 1066);
        float yr = T(d1[0], 353) + T(d1[0], 3627) - T(ap2[0], 1228) + T(d2[0], 2673) - T(d1[1], 2111) - T(ap2[1], 335) -
                   T(d2[1], 121);
        float mid = 0.5f * (yl + yr), side = 0.5f * (yl - yr) * width;
        oL = (mid + side) * 0.6f;
        oR = (mid - side) * 0.6f;
    }
};
}

static const float SYNC_BEATS[NSYNC] = {16.0f, 8.0f, 4.0f, 2.0f, 1.0f, 2.0f / 3.0f, 0.5f, 1.0f / 3.0f, 0.25f, 1.0f / 6.0f, 0.125f, 0.0625f};
const char *syncName(int i)
{
    static const char *n[NSYNC] = {"4 BARS", "2 BARS", "1 BAR", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/64"};
    return i >= 0 && i < NSYNC ? n[i] : "?";
}
int syncIndex(float speed) { return std::max(0, std::min(NSYNC - 1, (int)(speed * NSYNC))); }

const char *lfoDestName(int d)
{
    static const char *n[NLFODEST] = {"OFF",   "STEAM", "DC/NOISE", "NOISE CUT", "PITCH", "PUSH",   "SATURATION", "SYMMETRY",
                                      "STIFFNESS", "HPF", "LPF", "DECAY", "REVERB MIX", "SIZE", "VOLUME"};
    return d >= 0 && d < NLFODEST ? n[d] : "?";
}

#define P(e, id, name, mn, mx, def, kind) {id, name, mn, mx, def, kind},
const ParamDef PARAMS[NPARAMS] = {
#include "params.inc"
};
#undef P

int paramIndex(const char *id)
{
    for (int i = 0; i < NPARAMS; ++i)
        if (!std::strcmp(PARAMS[i].id, id))
            return i;
    return -1;
}

struct Engine::Impl {
    float smooth2ms = 0.005f, smooth1ms = 0.007f, smooth20ms = 0.0005f;
    int tuneEvery = 24, tuneBudget = 1, tuneLooks = 0;   /* (one voice looks per control step: no spikes when many start at once) */
    float sr = 48000.0f, vsr = 96000.0f;   /* the voices run at twice the rate: a smoother, cleaner loop */
    float p[NPARAMS];
    Voice v[NV];
    Lfo lfo[5];
    float lfoFade = 1.0f, lfoTime = 0.0f;
    double bpm = 120.0;
    Reverb rev;
    float wheel = 0.0f, breath = 0.0f, chPress = 0.0f, chSlide = 0.5f, chBend = 0.0f;
    bool sustain = false;
    uint32_t clock = 0;
    int ctl = 0;
    int stack[16] = {}, nstack = 0;   /* mono / unison: held notes */
    /* output */
    float dcL = 0, dcR = 0, dcxL = 0, dcxR = 0, limEnv = 0, hfL = 0, hfR = 0, hfEnv = 0;
    /* the limiter looks 1 ms ahead: the gain is down before the peak arrives, never a jump in the wave */
    int LA = 48, laPos = 0;
    std::vector<float> laL, laR;
    float limT = 1.0f, limG = 1.0f, limAtt = 0.08f, limRel = 0.0001f;
    float revMixMod = 0.0f, sizeMod = 0.0f, volMod = 0.0f;
    float revMixS = 0.25f, wetS = 0.38f, dryS = 0.92f, masterS = 0.79f;
    bool revOff = false;
    std::vector<float> bufL, bufR;
    Rng rng;

    float lfoOff[NLFODEST] = {};
    float tuneMem[4][128];   /* per exciter and key */
    float decK[NDEC], dhL[2 * NDEC] = {}, dhR[2 * NDEC] = {};
    int dhw = 0;
    bool decQuiet = true;
    std::vector<float> vbL, vbR;
    std::vector<float> acBuf;

    void prepare(double s, int maxBlock)
    {
        sr = (float)s;
        vsr = sr * OS;
        smooth2ms = 1.0f - std::exp(-1.0f / (0.002f * vsr));
        smooth20ms = 1.0f - std::exp(-1.0f / (0.02f * vsr));
        LA = std::max(8, (int)std::lround(0.001 * sr));
        laL.assign((size_t)LA, 0.0f);
        laR.assign((size_t)LA, 0.0f);
        laPos = 0;
        limAtt = 1.0f - std::exp(-4.0f / (float)LA);              /* (98 % there within the look-ahead) */
        limRel = 1.0f - std::exp(-1.0f / (0.25f * (float)sr));     /* (a quarter second back up) */
        tuneEvery = std::max(24, (int)(0.008f * sr / (float)CR));   /* (auto tune: a look every 8 ms or so, at any rate) */
        smooth1ms = 1.0f - std::exp(-1.0f / (0.005f * vsr));   /* (the pipe's length: 5 ms, a pitch never jumps) */
        int maxLen = (int)(vsr / 7.0f) + 64;   /* down to ~7 Hz */
        for (int i = 0; i < NV; ++i) {
            v[i].da.init(maxLen);
            v[i].db.init(maxLen);
            v[i].dap.init(maxLen / 2 + 16);
            v[i].dj.init(maxLen / 2 + 16);
            v[i].rng.s = 0x1234567u + 7919u * (uint32_t)i;
            v[i].detune = ((float)((i * 5) % 8) / 7.0f) * 2.0f - 1.0f;
        }
        rev.init(sr);
        {   /* the half-band decimator: a windowed sinc (Blackman-Harris), cut at a quarter of the voice rate */
            const int M = NDEC - 1;
            float sum = 0.0f;
            for (int k = 0; k < NDEC; ++k) {
                float t = (float)k - 0.5f * (float)M;
                float sinc = t == 0.0f ? 1.0f : std::sin(PI * 0.5f * t) / (PI * 0.5f * t);
                float w = 0.35875f - 0.48829f * std::cos(TWO_PI * k / M) + 0.14128f * std::cos(2 * TWO_PI * k / M) -
                          0.01168f * std::cos(3 * TWO_PI * k / M);
                decK[k] = sinc * w;
                sum += decK[k];
            }
            for (float &c : decK)
                c /= sum;
        }
        for (int m = 0; m < 4; ++m)
            for (float &t : tuneMem[m])
                t = 1.0f;   /* a jet sits flat on its own: start near where it settles */
        bufL.assign((size_t)std::max(maxBlock, 16), 0.0f);
        vbL.assign((size_t)(CR * OS), 0.0f);
        vbR = vbL;
        bufR = bufL;
        reset();
    }
    void reset()
    {
        for (auto &x : v) {
            x.active = x.gate = x.sustained = false;
            x.da.clear();
            x.db.clear();
            x.env = Env();
            x.lpZ = x.hpX = x.hpY = x.dcX = x.dcY = x.nlp1 = x.ns1 = x.ns2 = x.last = x.energy = 0.0f;
            std::fill(x.apX, x.apX + NAP, 0.0f);
            std::fill(x.apY, x.apY + NAP, 0.0f);
        }
        rev.clear();
        nstack = 0;
        dcL = dcR = dcxL = dcxR = limEnv = hfL = hfR = hfEnv = 0.0f;
        std::fill(laL.begin(), laL.end(), 0.0f);
        std::fill(laR.begin(), laR.end(), 0.0f);
        laPos = 0;
        limT = limG = 1.0f;
        ctl = 0;
    }

    int mode() const { return (int)std::lround(p[V_MODE]); }
    bool mpe() const { return p[V_MPE] > 0.5f; }

    float src(const Voice &x, int s) const
    {
        switch (s) {
        case SRC_WHEEL: return wheel;
        case SRC_PRESS: return mpe() ? std::max(x.press, chPress) : std::max(x.press, chPress);
        case SRC_BREATH: return breath;
        default: return ((mpe() ? x.slide : chSlide) - 0.5f) * 2.0f;   /* slide rests in the middle (MPE: 64) */
        }
    }
    float mod(const Voice &x, int firstDest /* M_WHEEL_x */) const
    {
        float s = 0.0f;
        const int stride = M_PRESS_GEN - M_WHEEL_GEN;
        for (int k = 0; k < NSRC; ++k)
            s += p[firstDest + k * stride] * src(x, k);
        return s;
    }
    float lfoTo(int dest) const { return lfoOff[dest]; }
    /* a parameter plus its LFO offset, kept in range */
    float pm(int param, int dest) const
    {
        const ParamDef &d = PARAMS[param];
        /* (the LFO's depth as before the ranges were trimmed on 14.12.2026: PUSH, HPF, LPF) */
        const float span = param == P_PUSH ? 2.0f : param == P_HPF ? 84.0f : param == P_LPF ? 96.0f : d.max - d.min;
        return clampf(p[param] + lfoOff[dest] * span * 0.5f, d.min, d.max);
    }

    /* everything a voice needs for the next CR samples */
    void control(Voice &x)
    {
        /* glide */
        float target = (float)x.note;
        if (p[V_PORTA] > 0.5f) {
            float t = logmap(p[V_GLIDE], 0.005f, 4.0f);
            x.pitch += (target - x.pitch) * (1.0f - std::exp(-(float)CR / (t * sr)));
        } else
            x.pitch = target;
        /* DRIFT: a fixed offset per voice plus a slow wander of its own, like an air column that never sits still */
        x.drift = x.drift * 0.996f + x.rng.bi() * 0.045f;
        float det = (mode() == 2 ? x.detune * 0.5f : x.detune * 0.12f) * p[V_DETUNE] + x.drift * p[V_DETUNE] * 0.3f;
        float bendSemis = mpe() ? x.bend * p[V_MPEBEND] + chBend * p[V_BEND] : chBend * p[V_BEND];
        /* VIBRATO: pitch, level and brightness move together, it comes in after the attack, its rate not quite steady */
        const float cdt = (float)CR / sr;
        x.vibAge += cdt;
        x.vibPh += logmap(p[V_VIBRATE], 3.0f, 8.0f) * (1.0f + 0.08f * x.drift) * cdt;
        x.vibPh -= std::floor(x.vibPh);
        float vib = p[V_VIB] * clampf((x.vibAge - 0.3f) / 0.6f, 0.0f, 1.0f) * std::sin(TWO_PI * x.vibPh);
        bendSemis += vib * 0.35f;
        float note = x.pitch + std::round(p[P_TUNE]) + p[P_FINE] * 0.01f + det + bendSemis + lfoTo(4) * 2.0f +
                     mod(x, M_WHEEL_PIT) * 12.0f;
        float f0 = clampf(mtof(note), 7.5f, sr * 0.3f);

        /* the steam */
        float kt = std::pow(2.0f, -p[S_KEYT] * (x.pitch - 60.0f) / 12.0f);
        float att = logmap(p[S_ATT], 0.001f, 10.0f) * kt, dec = logmap(p[S_DEC], 0.005f, 20.0f) * kt;
        float rel = logmap(p[S_REL], 0.005f, 20.0f) * kt;
        /* og: the voicing measured on the hardware (the default); the OG key brings back SAUNA's first voicing */
        const bool og = p[P_OG] < 0.5f;
        if (og) {
            /* OG (measured on the hardware): the steam's times double about every 8 % of the knob, and the pipe takes
               its time to speak (about 0.13 s at C3, longer low, shorter high) */
            att = std::max(0.9f * std::exp2((p[S_ATT] - 0.5f) * 14.0f), 0.09f * std::pow(f0 / 131.0f, -0.75f)) * kt;
            dec = 0.6f * std::pow(2.3f, (p[S_DEC] - 0.5f) * 12.0f) * kt;
            rel = 0.8f * std::pow(2.9f, (p[S_REL] - 0.5f) * 12.0f) * kt;
        }
        float e = x.env.step(att, dec, p[S_SUS], rel, sr, CR);
        float velAmt = 1.0f - p[S_VEL] * (1.0f - x.vel);
        float gain = clampf(pm(S_GAIN, 1) + mod(x, M_WHEEL_GEN), 0.0f, 1.0f);
        x.genTo = e * velAmt * gain * 1.6f * (1.0f + 0.12f * vib);
        x.mix = pm(S_MIX, 2);
        float ncut = pm(N_CUT, 3) + p[N_KEY] * (x.pitch - 60.0f) + p[N_ENV] * e * 60.0f;
        float nf = clampf(mtof(ncut), 20.0f, sr * 0.45f);
        x.n1pole = p[N_1POLE] > 0.5f;
        x.na = 1.0f - std::exp(-TWO_PI * nf / vsr);
        x.ng = std::tan(PI * nf / vsr);
        x.nk = 2.0f - 1.9f * p[N_RES];

        /* the pipe */
        x.mode = (int)std::lround(p[P_EXCITER]);
        x.emb = clampf(p[P_EMB] + mod(x, M_WHEEL_EMB), 0.0f, 1.0f);
        x.pol = p[P_POL] > 0.5f || x.mode == 1 ? -1.0f : 1.0f;   /* a reed closes its end: odd harmonics */
        /* LIPS: a bore twice as long, the lips pick the harmonic (like a real horn's natural tones) */
        float period = vsr / f0 * (x.pol < 0.0f ? 0.5f : x.mode == 3 ? 2.0f : 1.0f);
        float w0 = TWO_PI * f0 / vsr;
        float lpSemis = (og ? ogLpf(pm(P_LPF, 10)) : pm(P_LPF, 10)) + mod(x, M_WHEEL_LPF) * 48.0f + vib * 4.0f;
        float hpSemis = pm(P_HPF, 9) + mod(x, M_WHEEL_HPF) * 48.0f;
        float lpHz = mtof(x.pitch + lpSemis), hpHz = mtof(x.pitch + hpSemis);
        x.lpA = lpHz > vsr * 0.45f ? 1.0f : 1.0f - std::exp(-TWO_PI * lpHz / vsr);
        x.hpB = std::exp(-TWO_PI * clampf(hpHz, 1.0f, vsr * 0.45f) / vsr);
        x.dcB = std::exp(-TWO_PI * 6.0f / vsr);
        float stiff = pm(P_STIFF, 8);
        x.apA = -0.85f * stiff;
        /* the filters' phase delay, weighted over the first harmonics (1/k), so the note as a whole is in tune;
           the fundamental alone would sound out of tune against its overtones */
        using cx = std::complex<float>;
        float tLp = 0.0f, tHp = 0.0f, tDc = 0.0f, tAp = 0.0f, wsum = 0.0f;
        for (int k = x.pol < 0.0f ? 3 : 2; k <= 12; k += (x.pol < 0.0f ? 2 : 1)) {
            float w = w0 * (float)k;
            if (w > 2.8f)
                break;
            cx z1 = std::polar(1.0f, -w);
            cx hl = x.lpA / (1.0f - (1.0f - x.lpA) * z1), hh = x.hpB * (1.0f - z1) / (1.0f - x.hpB * z1);
            /* weighted by how loud the harmonic is in the loop */
            float wt = std::abs(hl) * std::abs(hh) / std::sqrt((float)k);
            tLp += wt * phaseDelay(hl, w);
            tHp += wt * phaseDelay(hh, w);
            tDc += wt * phaseDelay(x.dcB * (1.0f - z1) / (1.0f - x.dcB * z1), w);
            tAp += wt * NAP * phaseDelay((x.apA + z1) / (1.0f + x.apA * z1), w);
            wsum += wt;
        }
        wsum = std::max(wsum, 1e-6f);
        tLp /= wsum;
        tHp /= wsum;
        tDc /= wsum;
        tAp /= wsum;
        /* the diffusion allpass: its length tuned against the pipe, its delay part of the pipe (always compensated) */
        float dif = pm(P_DIFF, 0);
        x.dg = dif * 0.72f;
        float tDif = 0.0f;
        if (x.dg > 0.0f) {
            float ratio = logmap(p[P_APTUNE], 0.03f, 0.9f);
            x.dLen = std::max(2, std::min((int)std::lround(ratio * period), x.dap.size() - 4));
            /* (-g + z^-M) / (1 - g z^-M) = z^-M (1 - g z^M) / (1 - g z^-M): delay M minus twice the phase of
               (1 - g e^jMw), over the same harmonics as the filters (the fundamental too when the pipe oscillates) */
            auto tauAt = [&](float w) {
                float Mw = (float)x.dLen * w;
                return (float)x.dLen - 2.0f * std::atan2(-x.dg * std::sin(Mw), 1.0f - x.dg * std::cos(Mw)) / w;
            };
            float ws = 0.0f;
            for (int k = x.pol < 0.0f ? 3 : 2; k <= 12; k += (x.pol < 0.0f ? 2 : 1)) {
                float w = w0 * (float)k;
                if (w > 2.8f)
                    break;
                float wt = 1.0f / std::sqrt((float)k);
                tDif += wt * tauAt(w);
                ws += wt;
            }
            tDif = ws > 0.0f ? tDif / ws : tauAt(w0);
        }
        float L = period - p[P_LPCOMP] * tLp - p[P_HPCOMP] * tHp - tDc - tAp - tDif;
        /* AUTO TUNE: a pipe that oscillates (PUSH) settles where its overtones agree, not where the filters say;
           the voice measures its own period and pulls the delay until it plays in tune (learnt per key) */
        x.tunePeriod = vsr / f0;
        x.tuneOn = p[P_AUTOTUNE] > 0.5f && (x.mode != 0 || std::fabs(p[P_PUSH]) > 0.08f);
        if (x.tuneOn && ++x.tuneTick >= tuneEvery * (x.tuneCalm >= 3 ? 4 : 1) && tuneBudget > 0 && x.energy > 1e-4f && x.age > 8) {
            /* the period the ear hears: where the last ~40 ms of the pipe best repeat (autocorrelation, near the
               target only); the delay is pulled towards it a little each time and learnt per key.
               (cost: one voice per control step; a coarse look over every other lag, then the best one and its
               neighbours in full; once in tune it looks four times less often) */
            x.tuneTick = 0;
            --tuneBudget;
            ++tuneLooks;
            float P = x.tunePeriod;
            const float wlo = 0.9f, whi = 1.1f;
            int lo = (int)(P * wlo), hi = (int)(P * whi) + 1;
            int W = std::min((int)(0.04f * vsr), x.da.size() - hi - 8);
            if (W > 64 && lo > 4) {
                auto corrAt = [&](int lag, int stride) {
                    float sxy = 0.0f, sxx = 0.0f, syy = 0.0f;
                    for (int i = 0; i < W; i += stride) {
                        float a0 = x.da.tap(i), b0 = x.da.tap(i + lag);
                        sxy += a0 * b0;
                        sxx += a0 * a0;
                        syy += b0 * b0;
                    }
                    return sxy / std::sqrt(sxx * syy + 1e-20f);
                };
                float cb = -2.0f;
                int cbi = lo;
                for (int lag = lo; lag <= hi; lag += 2) {
                    float r = corrAt(lag, 8);
                    if (r > cb) {
                        cb = r;
                        cbi = lag;
                    }
                }
                /* the full look around the coarse best */
                float best = -1.0f, c[3] = {0, 0, 0};
                int bi = cbi;
                std::vector<float> &cc = acBuf;
                const int flo = std::max(lo, cbi - 3), fhi = std::min(hi, cbi + 3);
                cc.assign((size_t)(fhi - flo + 1), 0.0f);
                for (int lag = flo; lag <= fhi; ++lag) {
                    float r = corrAt(lag, 2);
                    cc[(size_t)(lag - flo)] = r;
                    if (r > best) {
                        best = r;
                        bi = lag;
                    }
                }
                if (best > 0.6f && bi > flo && bi < fhi) {
                    c[0] = cc[(size_t)(bi - flo - 1)];
                    c[1] = cc[(size_t)(bi - flo)];
                    c[2] = cc[(size_t)(bi - flo + 1)];
                    float den = c[0] - 2.0f * c[1] + c[2];
                    float meas = (float)bi + (std::fabs(den) > 1e-9f ? 0.5f * (c[0] - c[2]) / den : 0.0f);
                    float r = clampf(P / meas, 0.97f, 1.03f);
                    x.tuneCalm = std::fabs(r - 1.0f) < 0.002f ? x.tuneCalm + 1 : 0;
                    x.corr = x.mode == 2 ? clampf(x.corr * std::pow(r, 0.45f), 0.55f, 1.6f) : clampf(x.corr * std::pow(r, 0.45f), 0.85f, 1.15f);
                    tuneMem[x.mode & 3][x.note & 127] = x.corr;
                } else
                    x.tuneCalm = 0;
            }
        }
        if (x.mode == 2) {
            /* JET: the junction (-0.5 + g/2 * e^-jwJ, the jet's slope g ~ 1.6 when blown) turns the phase; the jet's
               length is a share of the pipe's, so solve the two together (three rounds are plenty) */
            float jr = (0.12f + 0.36f * (1.0f - clampf(p[P_EMB] + mod(x, M_WHEEL_EMB), 0.0f, 1.0f))) *
                       (1.15f - 0.3f * clampf(x.genTo, 0.0f, 1.0f));
            float Lj = L;
            for (int it = 0; it < 3; ++it) {
                float J = jr * Lj;
                std::complex<float> h = -0.5f + 0.8f * std::polar(1.0f, -w0 * J);
                float ph = std::arg(h);   /* in (-pi, pi]: -pi..0 is a delay, beyond that it wraps */
                if (ph > 0.0f)
                    ph -= TWO_PI;
                Lj = L + ph / w0;
            }
            L = std::max(4.0f, Lj * 1.152f);   /* the rest of the offset, measured over the keyboard */
            x.jetRatio = jr;
        }
        if (x.tuneOn)
            L *= x.corr;
        x.Lto = clampf(L, 3.0f, (float)x.da.size() - 8.0f);
        if (!x.active || x.age < 2)
            x.L = x.Lto;
        if (!x.active || x.age < 2) {
            x.cLpA = x.lpA;
            x.cHpB = x.hpB;
            x.cNg = x.ng;
            x.cNa = x.na;
        }
        float sp = p[P_SPLITPT];
        x.split = p[P_SPLIT] > 0.5f;
        float decT = logmap(clampf(pm(P_DECAY, 11), 0.0f, 1.0f), 0.01f, 60.0f), relT = logmap(p[P_RELEASE], 0.01f, 60.0f);
        float t60 = (x.gate || x.sustained ? decT : relT) * std::pow(2.0f, -p[P_DECKEY] * (x.pitch - 60.0f) / 12.0f);
        if (og && !(x.gate || x.sustained))   /* OG: the hardware's pipe rings on after the key (-20 dB in 0.37 s up to
                                                 C3, shorter above); in this loop -20 dB comes at about T60 / 9 */
            t60 = std::max(t60, 9.0f * 0.37f * std::pow(std::max(f0, 131.0f) / 131.0f, -0.55f));
        float loopLen = period;
        x.fb = std::min(std::pow(10.0f, -3.0f * loopLen / (t60 * vsr)), 0.99995f);
        if (!x.active || x.age < 2)
            x.cFb = x.fb;
        x.push = pm(P_PUSH, 5) * 1.4f;
        /* REED, JET, LIPS: PUSH is how hard the pipe pushes back on the mouth. REED and JET only speak above a
           threshold, so their whole travel lies above it; LIPS: at 0.42 (where it starts) as before */
        {
            const float pu = clampf(pm(P_PUSH, 5), 0.0f, 1.0f);
            x.pushD = x.mode == 1 || x.mode == 2 ? 1.0f + 0.6f * pu : std::exp2((pu - 0.42f) * 1.6f);
        }
        if (!x.active || x.age < 2)
            x.cPushD = x.pushD;
        x.satH = pm(P_SAT, 6);
        float sym = pm(P_SYM, 7);
        bool modeB = p[P_SYMMODE] > 0.5f;
        x.symA = modeB ? 0.0f : sym * 0.7f;
        x.symB = modeB ? sym * 0.12f * period : 0.0f;
        x.vol = p[P_VOL] * (1.0f + lfoTo(14) * 0.5f);
        /* the four exciters at about the same loudness (measured over many settings, STEAM = 1) */
        static const float EXC_LEVEL[4] = {1.0f, 0.24f, 0.2f, 1.3f};
        x.vol *= EXC_LEVEL[x.mode & 3];
        if (og)   /* OG: SATURATION gets louder as on the hardware (+4.5 dB over the knob, SAUNA has +2); LPF's weak start */
            x.vol *= (1.0f + 0.35f * p[P_SAT]) * std::pow(10.0f, ogLpfDb(pm(P_LPF, 10)) / 20.0f);
        /* the exciters (after the STK family of wind models): REED a reed table, JET a jet delay and its cubic,
           LIPS a resonant lip; the EMBOUCHURE bites, shortens the jet or tightens the lips */
        const float em = x.emb;
        x.reedOff = 0.6f + 0.2f * em;
        x.reedSlope = -0.22f - 0.25f * em;
        x.jetLen = clampf(x.Lto * x.jetRatio, 2.0f,
                          (float)x.dj.size() - 4.0f);
        {
            float fl = clampf(f0 * std::pow(2.0f, (em - 0.5f) * 1.4f), 20.0f, vsr * 0.4f),
                  rr = vsr == 96000.0f ? 0.997f : std::pow(0.997f, 96000.0f / vsr);   /* (the same width in Hz at any rate) */
            x.la1 = -2.0f * rr * std::cos(TWO_PI * fl / vsr);
            x.la2 = rr * rr;
            x.lb0 = 0.5f - 0.5f * rr * rr;
        }
        /* the bell lets the highs out (a shelf on what is heard, not in the loop); brassiness: loud waves
           run faster and steepen (the delay shortens with the pressure) */
        x.bell = p[P_BELL] * (x.mode == 3 ? 1.0f : x.mode == 1 ? 0.6f : x.mode == 2 ? 0.3f : 0.15f);
        x.radA = 1.0f - std::exp(-TWO_PI * 1400.0f / vsr);
        x.steep = p[P_BRASS] * period * (x.mode == 3 ? 0.035f : x.mode == 1 ? 0.015f : 0.0f);
        static const float MG[4] = {1.0f, 5.5f, 7.0f, 1.0f};   /* the exciters' own loudness, evened out */
        x.mgain = MG[x.mode & 3];
        if (x.pend > 0 && --x.pend == 0)
            x.env.gate(true, false);   /* ensemble: this player comes in a moment later */
        x.La = sp;
        x.Lb = 1.0f - sp;
        x.gStep = (x.genTo - x.gen) / (float)(CR * OS);
        x.LStep = (x.Lto - x.L) / (float)(CR * OS);
        ++x.age;
    }

    inline float saturate(const Voice &x, float s) const
    {
        float a = s + x.symA;
        float soft = ftanh(a), hard = clampf(a, -1.0f, 1.0f);
        float y = soft + x.satH * (hard - soft);
        if (x.symA != 0.0f) {
            float b = ftanh(x.symA) + x.satH * (clampf(x.symA, -1.0f, 1.0f) - ftanh(x.symA));
            y -= b;
        }
        return y;
    }

    void renderVoice(Voice &x, float *l, float *r, int n)
    {
        const float sm = smooth2ms, smL = smooth1ms, smD = smooth20ms, gStep = x.gStep, seed = x.env.st != Env::IDLE ? 1e-4f : 0.0f, chiffAmt = p[S_CHIFF];
        float panL = std::sqrt(0.5f * (1.0f - x.pan)), panR = std::sqrt(0.5f * (1.0f + x.pan));
        float e = 0.0f;
        for (int i = 0; i < n * OS; ++i) {
            x.gen += gStep;
            x.L += (x.Lto - x.L) * smL;
            x.cLpA += (x.lpA - x.cLpA) * sm;
            x.cHpB += (x.hpB - x.cHpB) * sm;
            x.cNg += (x.ng - x.cNg) * sm;
            x.cNa += (x.na - x.cNa) * sm;
            x.cPush += (x.push - x.cPush) * sm;
            x.cPushD += (x.pushD - x.cPushD) * sm;
            x.cVol += (x.vol - x.cVol) * sm;
            x.cDg += (x.dg - x.cDg) * smD;
            x.cFb += (x.fb - x.cFb) * smD;   /* (the key let go: the pipe's decay eases over, never a step in the loop) */
            x.cDLen += ((float)x.dLen - x.cDLen) * smD;
            /* steam: DC and filtered noise */
            float nz = x.rng.bi();
            float nf;
            if (x.n1pole)
                nf = x.nlp1 += x.cNa * (nz - x.nlp1);
            else {   /* TPT state-variable low-pass */
                float g = x.cNg, k = x.nk;
                float hp = (nz - (g + k) * x.ns1 - x.ns2) / (1.0f + g * (g + k));
                float bp = g * hp + x.ns1;
                x.ns1 = g * hp + bp;
                float lp = g * bp + x.ns2;
                x.ns2 = g * bp + lp;
                nf = lp;
            }
            /* breath: the noise rides on the oscillation (turbulence follows the flow), the chiff and the tongue on top */
            x.chiff *= x.chiffDec;
            x.tongue *= x.tongueDec;
            float pr = std::max(0.0f, x.gen * (1.0f + x.tongue));
            float nfm = nf * std::max(0.0f, 1.0f + 0.8f * x.last);
            float steam = pr * ((1.0f - x.mix) + x.mix * nfm * 2.2f) + seed * nz + x.chiff * chiffAmt * nf * 1.2f;   /* the chiff through the steam filter: no hiss on top */
            /* the pipe */
            float readL = x.L - 1.0f + x.symB * x.last - x.steep * std::max(x.last, 0.0f);
            float o;
            float bOut = 0.0f;
            if (x.split) {
                float la = std::max(2.0f, x.L * x.La), lb = std::max(2.0f, x.L * x.Lb);
                float ya = x.da.read(std::max(1.0f, la - 1.0f + x.symB * x.last * x.La));
                float yb = x.db.read(std::max(1.0f, lb - 1.0f));
                const float c = 0.83f, s = 0.557f;   /* the two halves coupled (a rotation, no loss) */
                o = c * yb + s * ya;
                bOut = (c * ya - s * yb) * x.cFb;
            } else
                o = x.da.read(std::max(1.0f, readL));
            float z;
            switch (x.mode) {
            case 1: {   /* REED: the pressure across the reed opens or closes it */
                float pd = -0.95f * x.cFb * o * x.cPushD - steam;
                float rt = clampf(x.reedOff + x.reedSlope * pd, -1.0f, 1.0f);
                z = steam + pd * rt;
                break;
            }
            case 2: {   /* JET: the air sheet crosses the mouth, a little late, and flips around the edge */
                float pd = 1.4f * steam + 0.5f * x.cFb * o * x.cPushD;   /* the bore's return arrives inverted at the open mouth */
                x.dj.push(pd);
                float jo = x.dj.read(std::max(1.0f, x.jetLen - 1.0f));
                z = clampf(jo * (jo * jo - 1.0f), -1.0f, 1.0f) - 0.5f * x.cFb * o;
                break;
            }
            case 3: {   /* LIPS: the lips are a resonance of their own, driven by the pressure in the mouthpiece;
                           their opening lets the breath through in bursts (the tighter, the higher the natural tone) */
                float y = x.lb0 * (o * x.cPushD - x.lx2) - x.la1 * x.lz1 - x.la2 * x.lz2;   /* a resonant band-pass, gain 1 */
                x.lx2 = x.lx1;
                x.lx1 = o * x.cPushD;
                x.lz2 = x.lz1;
                x.lz1 = y;
                float open = clampf(0.5f + 2.0f * y, 0.0f, 1.0f);
                z = steam * open + 0.85f * x.cFb * o;
                break;
            }
            default: z = x.cFb * x.pol * o + steam + x.cPush * x.gen * x.pol * o;
            }
            /* the loop filters */
            float hy = x.cHpB * (x.hpY + z - x.hpX);
            x.hpX = z;
            x.hpY = hy;
            float dy = x.dcB * (x.dcY + hy - x.dcX);
            x.dcX = hy;
            x.dcY = dy;
            x.lpZ += x.cLpA * (dy - x.lpZ);
            float a = x.lpZ;
            for (int k = 0; k < NAP; ++k) {
                float y = x.apA * a + x.apX[k] - x.apA * x.apY[k];
                x.apX[k] = a;
                x.apY[k] = y;
                a = y;
            }
            if (x.cDg > 1e-4f || x.dg > 0.0f) {   /* DIFFUSION: a tuned allpass in the pipe, air scattering off its walls */
                float yd = x.dap.read(std::max(1.0f, x.cDLen - 1.0f));
                float v = a + x.cDg * yd;
                x.dap.push(v);
                a = yd - x.cDg * v;
            } else
                x.dap.push(a);
            float out = saturate(x, a);
            x.da.push(out);
            if (x.split)
                x.db.push(bOut);
            x.last = out;
            e += out * out;
            x.radLp += x.radA * (out - x.radLp);
            float s = (out + x.bell * 1.5f * (out - x.radLp)) * x.cVol * 0.42f * x.mgain;
            l[i] += s * panL;   /* still at the voice rate: the bus goes back down once, for all voices */
            r[i] += s * panR;
        }
        x.eAcc += e;
    }

    void voiceEnd(Voice &x)
    {
        x.energy = x.eAcc / (float)(CR * OS);
        x.eAcc = 0.0f;
        if (!std::isfinite(x.last) || !std::isfinite(x.L)) {   /* broken numbers: silence, a clean restart */
            x.da.clear();
            x.db.clear();
            x.active = false;
            x.lpZ = x.hpX = x.hpY = x.dcX = x.dcY = x.last = x.gen = 0.0f;
            std::fill(x.apX, x.apX + NAP, 0.0f);
            std::fill(x.apY, x.apY + NAP, 0.0f);
            return;
        }
        if (x.env.st == Env::IDLE && !x.gate && !x.sustained) {
            if (x.energy < 1e-9f && ++x.quiet > 8) {
                x.active = false;
                x.da.clear();
                x.db.clear();
            }
        } else
            x.quiet = 0;
    }

    void startVoice(Voice &x, int ch, int note, float vel, bool legato)
    {
        bool was = x.active && (x.gate || x.env.st != Env::IDLE);
        if (!x.active) {
            x.da.clear();
            x.db.clear();
            x.lpZ = x.hpX = x.hpY = x.dcX = x.dcY = x.last = x.gen = 0.0f;
            std::fill(x.apX, x.apX + NAP, 0.0f);
            std::fill(x.apY, x.apY + NAP, 0.0f);
            x.age = 0;
            x.gStep = x.LStep = x.eAcc = 0.0f;
            x.dap.clear();
            x.dj.clear();
            x.lz1 = x.lz2 = x.lx1 = x.lx2 = x.radLp = 0.0f;
            x.pitch = (float)note;
        } else if (p[V_PORTA] < 0.5f)
            x.pitch = (float)note;
        if (mpe() && !was) {
            x.bend = 0.0f;
            x.press = 0.0f;
            x.slide = 0.5f;
        }
        x.active = true;
        x.gate = true;
        x.sustained = false;
        x.note = note;
        x.corr = tuneMem[(int)std::lround(p[P_EXCITER]) & 3][note & 127];
        x.tuneTick = 0;
        x.tuneCalm = 0;
        x.ch = ch;
        x.vel = vel;
        x.quiet = 0;
        x.age = x.active ? x.age : 0;
        x.env.gate(true, legato && was);
        x.pend = 0;
        /* articulation: a tongued start (harder with velocity) or, bound legato, a short dip in the breath */
        const float vs = (float)vsr;
        x.chiffDec = std::exp(-1.0f / (0.035f * vs));
        x.tongueDec = std::exp(-1.0f / (0.018f * vs));
        if (legato && was) {
            x.tongue = -0.35f;
            x.chiff = 0.35f;
        } else {
            x.tongue = 0.45f * vel;
            x.chiff = 0.4f + 0.6f * vel;
            x.vibAge = 0.0f;
        }
        x.relTime = 0.0f;
        bool anyOn = false;
        for (auto &y : v)
            anyOn |= (&y != &x && y.gate);
        if (!anyOn) {
            lfoTime = 0.0f;
        }
    }

    int pickVoice(int ch, int note)
    {
        for (int i = 0; i < NV; ++i)
            if (v[i].active && v[i].note == note && (!mpe() || v[i].ch == ch))
                return i;
        int best = -1;
        uint32_t oldest = 0;
        for (int i = 0; i < NV; ++i)
            if (!v[i].active)
                return i;
        for (int i = 0; i < NV; ++i)   /* the oldest released */
            if (!v[i].gate && clock - v[i].age >= oldest) {
                oldest = clock - v[i].age;
                best = i;
            }
        if (best >= 0)
            return best;
        for (int i = 0; i < NV; ++i)
            if (clock - v[i].age >= oldest) {
                oldest = clock - v[i].age;
                best = i;
            }
        return best < 0 ? 0 : best;
    }

    void noteOn(int ch, int note, float vel)
    {
        ++clock;
        int m = mode();
        if (m == 0) {
            int i = pickVoice(ch, note);
            startVoice(v[i], ch, note, vel, false);
            v[i].age = clock;   /* age: when it started (for stealing) */
            v[i].age = clock;
            return;
        }
        /* mono / unison: a note stack, last note wins */
        if (nstack < 16)
            stack[nstack++] = note;
        bool legato = p[S_LEGATO] > 0.5f;
        int n = m == 1 ? 1 : NV;
        for (int i = 0; i < n; ++i) {
            bool fresh = !(v[i].active && v[i].gate);
            startVoice(v[i], ch, note, vel, legato);
            v[i].pan = m == 2 ? p[V_SPREAD] * (((float)i / (NV - 1)) * 2.0f - 1.0f) : 0.0f;
            /* ENSEMBLE (unison): every player breathes in on their own, a few milliseconds apart */
            if (m == 2 && i > 0 && fresh) {
                float ms = rng.uni() * (4.0f + 30.0f * p[V_DETUNE]);
                int steps = (int)(ms * 0.001f * sr / (float)CR);
                if (steps > 0) {
                    v[i].env.st = Env::IDLE;
                    v[i].pend = steps;
                }
            }
        }
    }
    void noteOff(int ch, int note)
    {
        int m = mode();
        if (m != 0) {
            int k = 0;
            for (int i = 0; i < nstack; ++i)
                if (stack[i] != note)
                    stack[k++] = stack[i];
            nstack = k;
            int n = m == 1 ? 1 : NV;
            if (nstack > 0) {
                for (int i = 0; i < n; ++i)
                    if (v[i].gate) {
                        v[i].note = stack[nstack - 1];
                        if (p[V_PORTA] < 0.5f)
                            v[i].pitch = (float)v[i].note;
                    }
                return;
            }
            for (int i = 0; i < n; ++i)
                release(v[i]);
            return;
        }
        for (auto &x : v)
            if (x.active && x.gate && x.note == note && (!mpe() || x.ch == ch))
                release(x);
    }
    void release(Voice &x)
    {
        x.gate = false;
        if (sustain)
            x.sustained = true;
        else
            x.env.gate(false, false);
    }

    void render(float *outL, float *outR, int n)
    {
        std::fill(outL, outL + n, 0.0f);
        std::fill(outR, outR + n, 0.0f);
        bool idle = decQuiet && rev.asleep;
        for (auto &x : v)
            idle &= !x.active;
        if (idle)   /* nothing sounds: nothing to compute (the LFOs wait) */
            return;
        int done = 0;
        while (done < n) {
            if (ctl == 0)
                controlStep();
            int m = std::min(n - done, ctl == 0 ? CR : ctl);
            if (ctl == 0)
                ctl = CR;
            float *l = outL + done, *r = outR + done;
            bool any = false;
            std::fill(vbL.begin(), vbL.begin() + m * OS, 0.0f);
            std::fill(vbR.begin(), vbR.begin() + m * OS, 0.0f);
            for (auto &x : v)
                if (x.active) {
                    renderVoice(x, vbL.data(), vbR.data(), m);
                    any = true;
                }
            if (any || !decQuiet) {   /* back to the host's rate: a half-band low-pass, every second sample */
                float tail = 0.0f;
                for (int i = 0; i < m * OS; ++i) {
                    dhL[dhw] = dhL[dhw + NDEC] = vbL[(size_t)i];
                    dhR[dhw] = dhR[dhw + NDEC] = vbR[(size_t)i];
                    dhw = dhw + 1 == NDEC ? 0 : dhw + 1;
                    if (i & 1) {
                        const float *a = dhL + dhw, *b = dhR + dhw;
                        float al = 0.0f, ar = 0.0f;
                        for (int k = 0; k < NDEC; ++k) {
                            al += a[k] * decK[k];
                            ar += b[k] * decK[k];
                        }
                        l[i >> 1] = al;
                        r[i >> 1] = ar;
                        tail += std::fabs(al) + std::fabs(ar);
                    }
                }
                decQuiet = !any && tail == 0.0f;
            }
            ctl -= m;
            if (ctl == 0)
                for (auto &x : v)
                    if (x.active)
                        voiceEnd(x);
            post(l, r, m, any);
            done += m;
        }
    }

    void controlStep()
    {
        float dt = (float)CR / sr;
        lfoTime += dt;
        for (int k = 0; k < NLFODEST; ++k)
            lfoOff[k] = 0.0f;
        const int st = L2_DEST - L1_DEST;
        for (int k = 0; k < 5; ++k) {
            int dest = (int)std::lround(p[L1_DEST + k * st]);
            float hz = logmap(p[L1_SPEED + k * st], 0.01f, 50.0f);   /* as firmware 1.1: 0.01 .. 50 Hz */
            if (p[L1_SYNC + k * st] > 0.5f)   /* SYNC: SPEED picks a division of the host's beat */
                hz = (float)(bpm / 60.0) / SYNC_BEATS[syncIndex(p[L1_SPEED + k * st])];
            lfo[k].advance(hz, dt);
            if (dest <= 0 || dest >= NLFODEST)
                continue;
            float del = logmap(p[L1_DELAY + k * st], 0.001f, 10.0f) * (p[L1_DELAY + k * st] > 0.001f ? 1.0f : 0.0f);
            float fade = del <= 0.0011f ? 1.0f : clampf(lfoTime / del, 0.0f, 1.0f);
            lfoOff[dest] += lfo[k].value(p[L1_SHAPE + k * st]) * p[L1_AMT + k * st] * fade;
        }
        int m = mode();
        tuneBudget = 1;
        for (int i = 0; i < NV; ++i) {
            Voice &x = v[i];
            if (m == 0)
                x.pan = p[V_SPREAD] * ((i & 1) ? 1.0f : -1.0f) * (0.35f + 0.65f * (float)(i >> 1) / 3.0f);
            if (x.active)
                control(x);
        }
        float revMod = 0.0f;
        for (auto &x : v)
            if (x.active && x.gate)
                revMod = std::max(revMod, mod(x, M_WHEEL_REV));
        revMixS = clampf(pm(R_MIX, 12) + revMod, 0.0f, 1.0f);
        rev.set(sr, pm(R_SIZE, 13), p[R_SPIN], p[R_LOW], p[R_HIGH]);
    }

    void post(float *l, float *r, int n, bool any)
    {
        /* off: REVERB key out, or MIX at 0 (nothing modulating it) - fades to dry, then the reverb is not computed */
        revOff = p[R_BYPASS] > 0.5f || revMixS < 0.0005f;
        if (revOff && wetS < 1e-4f) {
            if (!rev.asleep)
                rev.clear();   /* (no old tail coming back when it is switched on again) */
        } else if (any)
            rev.asleep = false;
        bool runRev = !rev.asleep;
        /* MIX: 0 dry, 100 all wet (equal power in between) */
        const float wetT = revOff ? 0.0f : std::sin(revMixS * PI * 0.5f), dryT = revOff ? 1.0f : std::cos(revMixS * PI * 0.5f),
                    masterT = p[MASTER] * p[MASTER] * 1.4f;
        const float ps = 1.0f - std::exp(-1.0f / (0.004f * sr));
        const float hfA = 1.0f - std::exp(-TWO_PI * 5000.0f / sr);
        const float dcA = std::exp(-TWO_PI * 8.0f / sr);
        for (int i = 0; i < n; ++i) {
            float a = l[i], b = r[i];
            wetS += (wetT - wetS) * ps;
            dryS += (dryT - dryS) * ps;
            masterS += (masterT - masterS) * ps;
            const float wet = wetS, dry = dryS, master = masterS;
            if (runRev) {
                float wl, wr;
                rev.run(a, b, wl, wr, p[R_SPREAD]);
                a = a * dry + wl * wet * 1.0f;
                b = b * dry + wr * wet * 1.0f;
            } else {
                a *= dry;
                b *= dry;
            }
            a *= master;
            b *= master;
            /* hearing protection: DC out, shrill highs ridden down, a soft ceiling at -3 dBFS */
            float ya = dcA * (dcL + a - dcxL);
            dcxL = a;
            dcL = ya;
            float yb = dcA * (dcR + b - dcxR);
            dcxR = b;
            dcR = yb;
            hfL += hfA * (ya - hfL);
            hfR += hfA * (yb - hfR);
            float hl = ya - hfL, hr = yb - hfR;
            float hlev = std::max(std::fabs(hl), std::fabs(hr));
            hfEnv = hlev > hfEnv ? hfEnv + 0.01f * (hlev - hfEnv) : hfEnv * 0.9995f;
            float hg = hfEnv > 0.25f ? 0.25f / hfEnv : 1.0f;
            ya = hfL + hl * hg;
            yb = hfR + hr * hg;
            float pk = std::max(std::fabs(ya), std::fabs(yb));
            const float need = pk > LIM ? LIM / pk : 1.0f;
            limT = need < limT ? need : limT + (1.0f - limT) * limRel;
            limG += (limT - limG) * limAtt;
            const float da = laL[(size_t)laPos], db = laR[(size_t)laPos];
            laL[(size_t)laPos] = ya;
            laR[(size_t)laPos] = yb;
            if (++laPos >= LA)
                laPos = 0;
            ya = da * limG;
            yb = db * limG;
            auto soft = [](float x) {
                float ax = std::fabs(x);
                if (ax < KNEE)
                    return x;
                float y = KNEE + (CEIL - KNEE) * ftanh((ax - KNEE) / (CEIL - KNEE));
                return x < 0.0f ? -y : y;
            };
            ya = soft(ya);
            yb = soft(yb);
            if (!std::isfinite(ya) || !std::isfinite(yb)) {
                ya = yb = 0.0f;
                reset();
            }
            l[i] = ya;
            r[i] = yb;
        }
        if (runRev && !any) {
            if (rev.energy < 1e-8f) {
                if (++rev.quiet > 2000) {   /* ~0.7 s of nothing */
                    rev.clear();
                }
            } else
                rev.quiet = 0;
        } else
            rev.quiet = 0;
    }
};

Engine::Engine() : d(new Impl)
{
    for (int i = 0; i < NPARAMS; ++i)
        d->p[i] = PARAMS[i].def;
}
Engine::~Engine() = default;
void Engine::prepare(double sr, int maxBlock) { d->prepare(sr, maxBlock); }
void Engine::reset() { d->reset(); }
void Engine::setParam(int i, float v)
{
    if (i < 0 || i >= NPARAMS)
        return;
    const int was = d->mode();
    d->p[i] = clampf(v, PARAMS[i].min, PARAMS[i].max);
    /* MODE changed while keys are down: POLY, MONO and UNISON keep their held notes in different places, so a note
       let go after the switch would not find its voice and ring on. Every held note fades out instead. */
    if (i == V_MODE && d->mode() != was) {
        d->nstack = 0;
        for (auto &y : d->v)
            if (y.active && (y.gate || y.sustained)) {
                y.gate = y.sustained = false;
                y.env.gate(false, false);
            }
    }
}
float Engine::param(int i) const { return i >= 0 && i < NPARAMS ? d->p[i] : 0.0f; }
void Engine::noteOn(int ch, int note, float vel)
{
    if (vel <= 0.0f)
        d->noteOff(ch, note);
    else
        d->noteOn(ch, note, clampf(vel, 0.0f, 1.0f));
}
void Engine::noteOff(int ch, int note) { d->noteOff(ch, note); }
void Engine::pitchBend(int ch, float x)
{
    if (d->mpe() && ch != 0) {
        for (auto &y : d->v)
            if (y.active && y.ch == ch)
                y.bend = x;
    } else
        d->chBend = x;
}
void Engine::pressure(int ch, float x)
{
    if (d->mpe() && ch != 0) {
        for (auto &y : d->v)
            if (y.active && y.ch == ch)
                y.press = x;
    } else
        d->chPress = x;
}
void Engine::polyPressure(int ch, int note, float x)
{
    for (auto &y : d->v)
        if (y.active && y.note == note && (!d->mpe() || y.ch == ch))
            y.press = x;
}
void Engine::controller(int ch, int cc, float x)
{
    if (cc == 1)
        d->wheel = x;
    else if (cc == 2)
        d->breath = x;
    else if (cc == 74) {
        if (d->mpe() && ch != 0) {
            for (auto &y : d->v)
                if (y.active && y.ch == ch)
                    y.slide = x;
        } else
            d->chSlide = x;
    } else if (cc == 64) {
        bool on = x >= 0.5f;
        d->sustain = on;
        if (!on)
            for (auto &y : d->v)
                if (y.sustained) {
                    y.sustained = false;
                    y.env.gate(false, false);
                }
    } else if (cc == 123 || cc == 120)
        allNotesOff();
}
void Engine::allNotesOff()
{
    d->sustain = false;
    d->nstack = 0;
    for (auto &y : d->v)
        if (y.active) {
            y.gate = y.sustained = false;
            y.env.gate(false, false);
        }
}
void Engine::render(float *l, float *r, int n) { d->render(l, r, n); }
void Engine::setTempo(double bpm) { d->bpm = bpm > 20.0 && bpm < 999.0 ? bpm : 120.0; }
int Engine::latency() const { return d->LA; }
int Engine::activeVoices() const
{
    int k = 0;
    for (auto &y : d->v)
        k += y.active;
    return k;
}
bool Engine::reverbRunning() const { return !d->rev.asleep; }
int Engine::tuneLooks() const { return d->tuneLooks; }
bool Engine::sleeping() const { return activeVoices() == 0 && d->rev.asleep; }

void paramText(int i, float v, char *out, int n)
{
    if (i < 0 || i >= NPARAMS)
        return;
    const ParamDef &d = PARAMS[i];
    if (d.kind == S)
        std::snprintf(out, (size_t)n, "%s", v > 0.5f ? "ON" : "OFF");
    else if (i == V_MODE) {
        static const char *m[3] = {"POLY", "MONO", "UNISON"};
        std::snprintf(out, (size_t)n, "%s", m[(int)std::lround(clampf(v, 0, 2))]);
    } else if (i == P_SYMMODE)
        std::snprintf(out, (size_t)n, "%s", v > 0.5f ? "B" : "A");
    else if (d.kind == I)
        std::snprintf(out, (size_t)n, "%s", lfoDestName((int)std::lround(v)));
    else if (i == P_TUNE)
        std::snprintf(out, (size_t)n, "%+d st", (int)std::lround(v));
    else if (i == P_FINE)
        std::snprintf(out, (size_t)n, "%+.0f ct", v);
    else if (i == P_HPF || i == P_LPF)
        std::snprintf(out, (size_t)n, "%+.0f st", v);
    else if (i == N_CUT)
        std::snprintf(out, (size_t)n, "%.0f Hz", mtof(v));
    else
        std::snprintf(out, (size_t)n, "%.0f", (v - d.min) / (d.max - d.min) * 100.0f);
}
}
