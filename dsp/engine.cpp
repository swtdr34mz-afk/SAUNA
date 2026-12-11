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
constexpr int NAP = 4;                    /* stiffness allpasses */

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
    int tuneTick = 0;
};

struct Reverb {
    static constexpr int N = 8;
    Delay d[N];
    float len[N] = {}, g[N] = {}, lp[N] = {}, ls[N] = {}, ph[N] = {}, rate[N] = {};
    float hiA = 0.5f, loA = 0.05f, loG = 1.0f, spin = 0.0f, energy = 0.0f;
    int quiet = 0;
    bool asleep = true;
    void init(float sr)
    {
        for (int i = 0; i < N; ++i) {
            d[i].init((int)(sr * 0.5f) + 64);
            ph[i] = (float)i / N;
            rate[i] = (0.11f + 0.093f * (float)i) / sr;
        }
    }
    void clear()
    {
        for (int i = 0; i < N; ++i) {
            d[i].clear();
            lp[i] = ls[i] = 0.0f;
        }
        energy = 0.0f;
        asleep = true;
    }
    void set(float sr, float size, float spinP, float low, float high)
    {
        static const float base[N] = {37.1f, 41.3f, 47.9f, 53.3f, 59.9f, 67.1f, 73.7f, 79.3f};
        float scale = logmap(size, 0.35f, 4.2f);
        float t60 = logmap(size, 0.5f, 28.0f);
        for (int i = 0; i < N; ++i) {
            len[i] = std::min(base[i] * 0.001f * scale * sr, (float)d[i].size() - 40.0f);
            g[i] = std::pow(10.0f, -3.0f * len[i] / (t60 * sr));
        }
        hiA = 1.0f - std::exp(-TWO_PI * logmap(high, 900.0f, 16000.0f) / sr);
        loA = 1.0f - std::exp(-TWO_PI * 250.0f / sr);
        loG = 0.55f + 0.5f * low;         /* how much of the lows stays each pass (relative) */
        spin = spinP * 0.0035f * sr;      /* up to 3.5 ms of wobble */
    }
    void run(float inL, float inR, float &oL, float &oR, float width)
    {
        float y[N];
        for (int i = 0; i < N; ++i) {
            ph[i] += rate[i];
            if (ph[i] >= 1.0f)
                ph[i] -= 1.0f;
            float m = spin * (0.5f + 0.5f * std::sin(TWO_PI * ph[i]));
            float v = d[i].read(len[i] + m + 1.0f);
            lp[i] += hiA * (v - lp[i]);                       /* the highs die out */
            ls[i] += loA * (lp[i] - ls[i]);                   /* the lows: kept more or less */
            float lows = ls[i] * std::min(loG, 1.02f);
            y[i] = (lp[i] - ls[i] + lows) * g[i];
        }
        /* Householder mix: x - 2/N * sum */
        float s = 0.0f;
        for (int i = 0; i < N; ++i)
            s += y[i];
        s *= 2.0f / N;
        float e = 0.0f;
        for (int i = 0; i < N; ++i) {
            float in = (i & 1) ? inR : inL;
            float x = y[i] - s + in * 0.35f;
            x = clampf(x, -4.0f, 4.0f);
            d[i].push(x);
            e += x * x;
        }
        energy += 0.001f * (e - energy);
        float l = y[0] + y[2] + y[4] + y[6], r = y[1] + y[3] + y[5] + y[7];
        float mid = 0.5f * (l + r), side = 0.5f * (l - r) * width;
        oL = (mid + side) * 0.5f;
        oR = (mid - side) * 0.5f;
    }
};
}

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
    float sr = 48000.0f;
    float p[NPARAMS];
    Voice v[NV];
    Lfo lfo[5];
    float lfoFade = 1.0f, lfoTime = 0.0f;
    Reverb rev;
    float wheel = 0.0f, breath = 0.0f, chPress = 0.0f, chSlide = 0.0f, chBend = 0.0f;
    bool sustain = false;
    uint32_t clock = 0;
    int ctl = 0;
    int stack[16] = {}, nstack = 0;   /* mono / unison: held notes */
    /* output */
    float dcL = 0, dcR = 0, dcxL = 0, dcxR = 0, limEnv = 0, hfL = 0, hfR = 0, hfEnv = 0;
    float revMixMod = 0.0f, sizeMod = 0.0f, volMod = 0.0f;
    float revMixS = 0.25f;
    std::vector<float> bufL, bufR;
    Rng rng;

    float lfoOff[NLFODEST] = {};
    float tuneMem[128];
    std::vector<float> acBuf;

    void prepare(double s, int maxBlock)
    {
        sr = (float)s;
        int maxLen = (int)(sr / 7.0f) + 64;   /* down to ~7 Hz */
        for (int i = 0; i < NV; ++i) {
            v[i].da.init(maxLen);
            v[i].db.init(maxLen);
            v[i].rng.s = 0x1234567u + 7919u * (uint32_t)i;
            v[i].detune = ((float)((i * 5) % 8) / 7.0f) * 2.0f - 1.0f;
        }
        rev.init(sr);
        for (float &t : tuneMem)
            t = 1.0f;
        bufL.assign((size_t)std::max(maxBlock, 16), 0.0f);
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
        default: return mpe() ? std::max(x.slide, chSlide) : chSlide;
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
        return clampf(p[param] + lfoOff[dest] * (d.max - d.min) * 0.5f, d.min, d.max);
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
        float det = mode() == 2 ? x.detune * p[V_DETUNE] * 0.5f : x.detune * p[V_DETUNE] * 0.12f;
        float bendSemis = mpe() ? x.bend * 48.0f + chBend * p[V_BEND] : chBend * p[V_BEND];
        float note = x.pitch + std::round(p[P_TUNE]) + p[P_FINE] * 0.01f + det + bendSemis + lfoTo(4) * 2.0f +
                     mod(x, M_WHEEL_PIT) * 12.0f;
        float f0 = clampf(mtof(note), 7.5f, sr * 0.3f);

        /* the steam */
        float kt = std::pow(2.0f, -p[S_KEYT] * (x.pitch - 60.0f) / 12.0f);
        float att = logmap(p[S_ATT], 0.001f, 10.0f) * kt, dec = logmap(p[S_DEC], 0.005f, 20.0f) * kt;
        float rel = logmap(p[S_REL], 0.005f, 20.0f) * kt;
        float e = x.env.step(att, dec, p[S_SUS], rel, sr, CR);
        float velAmt = 1.0f - p[S_VEL] * (1.0f - x.vel);
        float gain = clampf(pm(S_GAIN, 1) + mod(x, M_WHEEL_GEN), 0.0f, 1.0f);
        x.genTo = e * velAmt * gain * 1.6f;
        x.mix = pm(S_MIX, 2);
        float ncut = pm(N_CUT, 3) + p[N_KEY] * (x.pitch - 60.0f) + p[N_ENV] * e * 60.0f;
        float nf = clampf(mtof(ncut), 20.0f, sr * 0.45f);
        x.n1pole = p[N_1POLE] > 0.5f;
        x.na = 1.0f - std::exp(-TWO_PI * nf / sr);
        x.ng = std::tan(PI * nf / sr);
        x.nk = 2.0f - 1.9f * p[N_RES];

        /* the pipe */
        x.pol = p[P_POL] > 0.5f ? -1.0f : 1.0f;
        float period = sr / f0 * (x.pol < 0.0f ? 0.5f : 1.0f);
        float w0 = TWO_PI * f0 / sr;
        float lpSemis = pm(P_LPF, 10) + mod(x, M_WHEEL_LPF) * 48.0f;
        float hpSemis = pm(P_HPF, 9) + mod(x, M_WHEEL_HPF) * 48.0f;
        float lpHz = mtof(x.pitch + lpSemis), hpHz = mtof(x.pitch + hpSemis);
        x.lpA = lpHz > sr * 0.45f ? 1.0f : 1.0f - std::exp(-TWO_PI * lpHz / sr);
        x.hpB = std::exp(-TWO_PI * clampf(hpHz, 1.0f, sr * 0.45f) / sr);
        x.dcB = std::exp(-TWO_PI * 6.0f / sr);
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
        float L = period - p[P_LPCOMP] * tLp - p[P_HPCOMP] * tHp - tDc - tAp;
        /* AUTO TUNE: a pipe that oscillates (PUSH) settles where its overtones agree, not where the filters say;
           the voice measures its own period and pulls the delay until it plays in tune (learnt per key) */
        x.tunePeriod = sr / f0;
        x.tuneOn = p[P_AUTOTUNE] > 0.5f && std::fabs(p[P_PUSH]) > 0.08f;
        if (x.tuneOn && ++x.tuneTick >= 24 && x.energy > 1e-4f && x.age > 8) {
            /* the period the ear hears: where the last ~40 ms of the pipe best repeat (autocorrelation, near the
               target only); the delay is pulled towards it a little each time and learnt per key */
            x.tuneTick = 0;
            float P = x.tunePeriod;
            int lo = (int)(P * 0.9f), hi = (int)(P * 1.1f) + 1;
            int W = std::min((int)(0.04f * sr), x.da.size() - hi - 8);
            if (W > 64 && lo > 4) {
                float best = -1.0f, c[3] = {0, 0, 0};
                int bi = lo;
                std::vector<float> &cc = acBuf;
                cc.assign((size_t)(hi - lo + 1), 0.0f);
                for (int lag = lo; lag <= hi; ++lag) {
                    float sxy = 0.0f, sxx = 0.0f, syy = 0.0f;
                    for (int i = 0; i < W; i += 2) {
                        float a0 = x.da.tap(i), b0 = x.da.tap(i + lag);
                        sxy += a0 * b0;
                        sxx += a0 * a0;
                        syy += b0 * b0;
                    }
                    float r = sxy / std::sqrt(sxx * syy + 1e-20f);
                    cc[(size_t)(lag - lo)] = r;
                    if (r > best) {
                        best = r;
                        bi = lag;
                    }
                }
                if (best > 0.6f && bi > lo && bi < hi) {
                    c[0] = cc[(size_t)(bi - lo - 1)];
                    c[1] = cc[(size_t)(bi - lo)];
                    c[2] = cc[(size_t)(bi - lo + 1)];
                    float den = c[0] - 2.0f * c[1] + c[2];
                    float meas = (float)bi + (std::fabs(den) > 1e-9f ? 0.5f * (c[0] - c[2]) / den : 0.0f);
                    float r = clampf(P / meas, 0.97f, 1.03f);
                    x.corr = clampf(x.corr * std::pow(r, 0.7f), 0.85f, 1.15f);
                    tuneMem[x.note & 127] = x.corr;
                }
            }
        }
        if (x.tuneOn)
            L *= x.corr;
        x.Lto = clampf(L, 3.0f, (float)x.da.size() - 8.0f);
        if (!x.active || x.age < 2)
            x.L = x.Lto;
        float sp = p[P_SPLITPT];
        x.split = p[P_SPLIT] > 0.5f;
        float decT = logmap(clampf(pm(P_DECAY, 11), 0.0f, 1.0f), 0.01f, 60.0f), relT = logmap(p[P_RELEASE], 0.01f, 60.0f);
        float t60 = x.gate || x.sustained ? decT : relT;
        float loopLen = period;
        x.fb = std::min(std::pow(10.0f, -3.0f * loopLen / (t60 * sr)), 0.99995f);
        x.push = pm(P_PUSH, 5) * 1.4f;
        x.satH = pm(P_SAT, 6);
        float sym = pm(P_SYM, 7);
        bool modeB = p[P_SYMMODE] > 0.5f;
        x.symA = modeB ? 0.0f : sym * 0.7f;
        x.symB = modeB ? sym * 0.12f * period : 0.0f;
        x.vol = p[P_VOL] * (1.0f + lfoTo(14) * 0.5f);
        x.La = sp;
        x.Lb = 1.0f - sp;
        x.gStep = (x.genTo - x.gen) / (float)CR;
        x.LStep = (x.Lto - x.L) / (float)CR;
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
        const float gStep = x.gStep, LStep = x.LStep, seed = x.env.st != Env::IDLE ? 1e-4f : 0.0f;
        float panL = std::sqrt(0.5f * (1.0f - x.pan)), panR = std::sqrt(0.5f * (1.0f + x.pan));
        float e = 0.0f;
        for (int i = 0; i < n; ++i) {
            x.gen += gStep;
            x.L += LStep;
            /* steam: DC and filtered noise */
            float nz = x.rng.bi();
            float nf;
            if (x.n1pole)
                nf = x.nlp1 += x.na * (nz - x.nlp1);
            else {   /* TPT state-variable low-pass */
                float g = x.ng, k = x.nk;
                float hp = (nz - (g + k) * x.ns1 - x.ns2) / (1.0f + g * (g + k));
                float bp = g * hp + x.ns1;
                x.ns1 = g * hp + bp;
                float lp = g * bp + x.ns2;
                x.ns2 = g * bp + lp;
                nf = lp;
            }
            float steam = x.gen * ((1.0f - x.mix) + x.mix * nf * 2.2f) + seed * nz;
            /* the pipe */
            float readL = x.L - 1.0f + x.symB * x.last;
            float o;
            float bOut = 0.0f;
            if (x.split) {
                float la = std::max(2.0f, x.L * x.La), lb = std::max(2.0f, x.L * x.Lb);
                float ya = x.da.read(std::max(1.0f, la - 1.0f + x.symB * x.last * x.La));
                float yb = x.db.read(std::max(1.0f, lb - 1.0f));
                const float c = 0.83f, s = 0.557f;   /* the two halves coupled (a rotation, no loss) */
                o = c * yb + s * ya;
                bOut = (c * ya - s * yb) * x.fb;
            } else
                o = x.da.read(std::max(1.0f, readL));
            float z = x.fb * x.pol * o + steam + x.push * x.gen * x.pol * o;
            /* the loop filters */
            float hy = x.hpB * (x.hpY + z - x.hpX);
            x.hpX = z;
            x.hpY = hy;
            float dy = x.dcB * (x.dcY + hy - x.dcX);
            x.dcX = hy;
            x.dcY = dy;
            x.lpZ += x.lpA * (dy - x.lpZ);
            float a = x.lpZ;
            for (int k = 0; k < NAP; ++k) {
                float y = x.apA * a + x.apX[k] - x.apA * x.apY[k];
                x.apX[k] = a;
                x.apY[k] = y;
                a = y;
            }
            float out = saturate(x, a);
            x.da.push(out);
            if (x.split)
                x.db.push(bOut);
            x.last = out;
            float s = out * x.vol * 0.42f;
            l[i] += s * panL;
            r[i] += s * panR;
            e += out * out;
        }
        x.eAcc += e;
    }

    void voiceEnd(Voice &x)
    {
        x.energy = x.eAcc / (float)CR;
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
            x.pitch = (float)note;
        } else if (p[V_PORTA] < 0.5f)
            x.pitch = (float)note;
        if (mpe() && !was) {
            x.bend = 0.0f;
            x.press = 0.0f;
            x.slide = 0.0f;
        }
        x.active = true;
        x.gate = true;
        x.sustained = false;
        x.note = note;
        x.corr = tuneMem[note & 127];
        x.tuneTick = 0;
        x.ch = ch;
        x.vel = vel;
        x.quiet = 0;
        x.age = x.active ? x.age : 0;
        x.env.gate(true, legato && was);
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
            startVoice(v[i], ch, note, vel, legato);
            v[i].pan = m == 2 ? p[V_SPREAD] * (((float)i / (NV - 1)) * 2.0f - 1.0f) : 0.0f;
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
        int done = 0;
        while (done < n) {
            if (ctl == 0)
                controlStep();
            int m = std::min(n - done, ctl == 0 ? CR : ctl);
            if (ctl == 0)
                ctl = CR;
            float *l = outL + done, *r = outR + done;
            bool any = false;
            for (auto &x : v)
                if (x.active) {
                    renderVoice(x, l, r, m);
                    any = true;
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
            float hz = logmap(p[L1_SPEED + k * st], 0.02f, 40.0f);
            lfo[k].advance(hz, dt);
            if (dest <= 0 || dest >= NLFODEST)
                continue;
            float del = logmap(p[L1_DELAY + k * st], 0.001f, 10.0f) * (p[L1_DELAY + k * st] > 0.001f ? 1.0f : 0.0f);
            float fade = del <= 0.0011f ? 1.0f : clampf(lfoTime / del, 0.0f, 1.0f);
            lfoOff[dest] += lfo[k].value(p[L1_SHAPE + k * st]) * p[L1_AMT + k * st] * fade;
        }
        int m = mode();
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
        bool bypass = p[R_BYPASS] > 0.5f;
        if (any)
            rev.asleep = false;
        bool runRev = !bypass && !rev.asleep;
        float wet = revMixS, dry = 1.0f - 0.5f * wet;
        float master = p[MASTER] * p[MASTER] * 1.4f;
        const float hfA = 1.0f - std::exp(-TWO_PI * 5000.0f / sr);
        const float dcA = std::exp(-TWO_PI * 8.0f / sr);
        for (int i = 0; i < n; ++i) {
            float a = l[i], b = r[i];
            if (runRev) {
                float wl, wr;
                rev.run(a, b, wl, wr, p[R_SPREAD]);
                a = a * dry + wl * wet * 1.4f;
                b = b * dry + wr * wet * 1.4f;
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
            limEnv = pk > limEnv ? limEnv + 0.05f * (pk - limEnv) : limEnv * 0.99995f;
            float g = limEnv > 0.6f ? 0.6f / limEnv : 1.0f;
            ya *= g;
            yb *= g;
            auto soft = [](float x) {
                float ax = std::fabs(x);
                if (ax < 0.5f)
                    return x;
                float y = 0.5f + (CEIL - 0.5f) * ftanh((ax - 0.5f) / (CEIL - 0.5f));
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
            if (rev.energy < 1e-10f) {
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
    if (i >= 0 && i < NPARAMS)
        d->p[i] = clampf(v, PARAMS[i].min, PARAMS[i].max);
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
int Engine::activeVoices() const
{
    int k = 0;
    for (auto &y : d->v)
        k += y.active;
    return k;
}
bool Engine::sleeping() const { return activeVoices() == 0 && (d->rev.asleep || d->p[R_BYPASS] > 0.5f); }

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
