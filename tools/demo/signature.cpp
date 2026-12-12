/* SAUNA: the SIGNATURE sounds played as they are meant (a poly line, a pad, a bass line) into WAVs.
 *   g++ -O2 -std=c++17 -Idsp tools/demo/signature.cpp dsp/engine.cpp dsp/presets.cpp -o sig && ./sig out/ */
#include "sauna.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace sna;
struct Ev { float t; int on, note; float vel; };
static void wav(const std::string &path, const std::vector<float> &l, const std::vector<float> &r, int sr)
{
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    int n = (int)l.size();
    auto u32 = [&](uint32_t x) { std::fwrite(&x, 4, 1, f); };
    auto u16 = [&](uint16_t x) { std::fwrite(&x, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36 + n * 4); std::fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(1); u16(2); u32(sr); u32(sr * 4); u16(4); u16(16);
    std::fwrite("data", 1, 4, f); u32(n * 4);
    for (int i = 0; i < n; ++i) {
        int16_t a = (int16_t)std::lround(std::fmax(-1.0, std::fmin(1.0, l[i])) * 32767), b = (int16_t)std::lround(std::fmax(-1.0, std::fmin(1.0, r[i])) * 32767);
        std::fwrite(&a, 2, 1, f); std::fwrite(&b, 2, 1, f);
    }
    std::fclose(f);
}
int main(int argc, char **argv)
{
    std::string dir = argc > 1 ? argv[1] : "out/";
    const int sr = 48000, B = 256;
    for (int pi = 1; pi < numPresets(); ++pi) {
        std::vector<Ev> ev;
        float t = 0.2f, len;
        if (std::string(presetName(pi)) == "HOT STONES") {   /* a poly line: arpeggiated chords, some velocity */
            int ch[4][4] = {{57, 64, 69, 72}, {53, 60, 65, 69}, {55, 62, 67, 71}, {52, 59, 64, 67}};
            for (int c = 0; c < 4; c++)
                for (int k = 0; k < 8; k++) {
                    int nt = ch[c][k % 4] + (k >= 4 ? 12 : 0);
                    ev.push_back({t, 1, nt, 0.5f + 0.4f * (float)((k * 37) % 7) / 7.0f});
                    ev.push_back({t + 0.4f, 0, nt, 0});
                    t += 0.25f;
                }
            len = t + 4.0f;
        } else if (std::string(presetName(pi)) == "AUFGUSS") {   /* the pad: long chords */
            int ch[3][4] = {{45, 52, 57, 60}, {41, 48, 57, 64}, {43, 50, 55, 62}};
            for (int c = 0; c < 3; c++) {
                for (int m : ch[c]) { ev.push_back({t, 1, m, 0.7f}); ev.push_back({t + 5.5f, 0, m, 0}); }
                t += 6.0f;
            }
            len = t + 8.0f;
        } else {   /* the bass: a legato line, low */
            int ln[] = {33, 33, 36, 33, 40, 38, 36, 31, 33, 33, 36, 33, 43, 41, 40, 38};
            float d[] = {0.5f, 0.25f, 0.25f, 0.5f, 0.25f, 0.25f, 0.5f, 0.5f, 0.5f, 0.25f, 0.25f, 0.5f, 0.25f, 0.25f, 0.5f, 0.5f};
            for (int k = 0; k < 16; k++) {
                ev.push_back({t, 1, ln[k], 0.6f + 0.3f * (k % 3 == 0)});
                ev.push_back({t + d[k] * 0.9f + 0.03f, 0, ln[k], 0});   /* (overlapping a hair: legato) */
                t += d[k];
            }
            len = t + 2.5f;
        }
        Engine e;
        e.prepare(sr, B);
        float v[NPARAMS];
        presetValues(pi, v);
        for (int k = 0; k < NPARAMS; ++k) e.setParam(k, v[k]);
        int N = (int)(len * sr);
        std::vector<float> L(N), R(N), bl(B), br(B);
        size_t k = 0;
        for (int s = 0; s < N; s += B) {
            std::sort(ev.begin() + (long)k, ev.end(), [](const Ev &a, const Ev &b) { return a.t < b.t || (a.t == b.t && a.on < b.on); });
            while (k < ev.size() && ev[k].t * sr < s + B) {
                if (ev[k].on) e.noteOn(0, ev[k].note, ev[k].vel); else e.noteOff(0, ev[k].note);
                ++k;
            }
            int n = std::min(B, N - s);
            e.render(bl.data(), br.data(), n);
            for (int i = 0; i < n; i++) { L[s + i] = bl[i]; R[s + i] = br[i]; }
        }
        float pk = 0;
        for (int i = 0; i < N; i++) pk = std::fmax(pk, std::fmax(std::fabs(L[i]), std::fabs(R[i])));
        std::string name = presetName(pi);
        for (auto &c : name) if (c == ' ') c = '_';
        wav(dir + "SIGNATURE_" + name + ".wav", L, R, sr);
        std::printf("%-12s peak %.2f\n", presetName(pi), pk);
    }
}
