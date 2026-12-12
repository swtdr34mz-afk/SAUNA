/* SAUNA demo: renders a phrase per preset into WAVs and prints level, pitch and CPU.
 *   g++ -O2 -std=c++17 -Idsp tools/demo/demo.cpp dsp/engine.cpp dsp/presets.cpp -o demo && ./demo out/ */
#include "sauna.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>

using namespace sna;

static void wav(const std::string &path, const std::vector<float> &l, const std::vector<float> &r, int sr)
{
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f)
        return;
    int n = (int)l.size();
    auto u32 = [&](uint32_t x) { std::fwrite(&x, 4, 1, f); };
    auto u16 = [&](uint16_t x) { std::fwrite(&x, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f);
    u32(36 + n * 4);
    std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16);
    u16(1);
    u16(2);
    u32(sr);
    u32(sr * 4);
    u16(4);
    u16(16);
    std::fwrite("data", 1, 4, f);
    u32(n * 4);
    for (int i = 0; i < n; ++i) {
        int16_t a = (int16_t)std::lround(std::fmax(-1.0, std::fmin(1.0, l[i])) * 32767);
        int16_t b = (int16_t)std::lround(std::fmax(-1.0, std::fmin(1.0, r[i])) * 32767);
        std::fwrite(&a, 2, 1, f);
        std::fwrite(&b, 2, 1, f);
    }
    std::fclose(f);
}

struct Ev {
    float t;
    int on, note;
    float vel;
};

int main(int argc, char **argv)
{
    std::string dir = argc > 1 ? argv[1] : "out/";
    const int sr = 48000, B = 256;
    /* a phrase: a melody, then a chord, then a low note held long */
    std::vector<Ev> ev;
    bool pad = getenv("DEMO_PAD") != nullptr;
    int mel[] = {62, 65, 69, 67, 65, 64, 62};
    float t = 0.1f;
    if (pad) {   /* long chords and a slow line on top, like the reference recordings */
        int ch[3][4] = {{50, 57, 60, 64}, {48, 55, 59, 64}, {45, 52, 57, 60}};
        for (int c = 0; c < 3; ++c) {
            for (int m : ch[c]) {
                ev.push_back({t, 1, m, 0.7f});
                ev.push_back({t + 5.6f, 0, m, 0});
            }
            ev.push_back({t + 1.5f, 1, ch[c][3] + 7, 0.6f});
            ev.push_back({t + 4.5f, 0, ch[c][3] + 7, 0});
            t += 6.0f;
        }
    } else {
    for (int m : mel) {
        ev.push_back({t, 1, m, 0.8f});
        ev.push_back({t + 0.42f, 0, m, 0});
        t += 0.5f;
    }
    t += 0.3f;
    for (int m : {50, 57, 62, 65})
        ev.push_back({t, 1, m, 0.75f});
    for (int m : {50, 57, 62, 65})
        ev.push_back({t + 2.2f, 0, m, 0});
    t += 3.0f;
    ev.push_back({t, 1, 38, 0.9f});
    ev.push_back({t + 2.5f, 0, 38, 0});
    }
    float len = t + (pad ? 9.0f : 5.5f);
    std::vector<float> L, R, bl(B), br(B);
    double tot = 0.0, totLen = 0.0;
    for (int pi = 0; pi < numPresets(); ++pi) {
        Engine e;
        e.prepare(sr, B);
        float v[NPARAMS];
        presetValues(pi, v);
        for (int k = 0; k < NPARAMS; ++k)
            e.setParam(k, v[k]);
        if (pad) {
            e.setParam(R_MIX, 0.62f);
            e.setParam(R_SIZE, 0.82f);
            e.setParam(R_SPIN, 0.6f);
            e.setParam(R_SPREAD, 1.0f);
        }
        int N = (int)(len * sr);
        L.assign(N, 0);
        R.assign(N, 0);
        size_t k = 0;
        auto t0 = std::chrono::steady_clock::now();
        for (int s = 0; s < N; s += B) {
            while (k < ev.size() && ev[k].t * sr < s + B) {
                if (ev[k].on)
                    e.noteOn(0, ev[k].note, ev[k].vel);
                else
                    e.noteOff(0, ev[k].note);
                ++k;
            }
            /* a little wheel in the held low note: overblowing */
            float tt = (float)s / sr;
            e.controller(0, 1, !pad && tt > t && tt < t + 2.5f ? std::fmin(1.0f, (tt - t) * 0.5f) : 0.0f);
            int n = std::min(B, N - s);
            e.render(bl.data(), br.data(), n);
            std::memcpy(&L[s], bl.data(), n * 4);
            std::memcpy(&R[s], br.data(), n * 4);
        }
        double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        tot += secs;
        totLen += len;
        float pk = 0, rms = 0;
        for (int i = 0; i < N; ++i) {
            pk = std::fmax(pk, std::fmax(std::fabs(L[i]), std::fabs(R[i])));
            rms += L[i] * L[i];
        }
        rms = std::sqrt(rms / N);
        std::string name = presetName(pi);
        for (auto &c : name)
            if (c == ' ')
                c = '_';
        char fn[64];
        std::snprintf(fn, sizeof fn, "%02d_%s.wav", pi, name.c_str());
        wav(dir + fn, L, R, sr);
        std::printf("%-12s peak %.2f (%.1f dB)  rms %.3f  cpu %.1f%%  voices at end %d\n", presetName(pi), pk,
                    20 * std::log10(pk + 1e-9f), rms, 100.0 * secs / len, e.activeVoices());
    }
    std::printf("cpu all: %.1f%% of one core\n", 100.0 * tot / totLen);
}
