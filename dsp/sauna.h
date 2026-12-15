/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SAUNA) */
/* SAUNA: an eight-voice physical modelling synth in the spirit of a steam-and-pipe instrument.
 *
 *   STEAM         the generator: air pressure (DC) and filtered noise, shaped by an ADSR - how hard you blow
 *   PIPE          a tuned delay with feedback (Karplus-Strong, heavily bent): high- and low-pass in the loop
 *                 (where it resonates, overblowing), a saturator (how harsh, odd/even), PUSH (the steam pushed or
 *                 pulled by what is in the pipe: this makes it oscillate like a flute or a reed), STIFFNESS
 *                 (stretched harmonics), SPLIT (two coupled delays: bells, wood), POLARITY (odd harmonics)
 *   REVERBERATOR  a big modulated stereo room
 *   MODULATOR     five LFOs; wheel, pressure, breath and slide (MPE: per note) onto steam, pitch, filters, reverb
 *
 * No JUCE in here. All calls from the audio thread except prepare(). Control rate: every 16 samples. */
#pragma once
#include <cstdint>
#include <memory>

namespace sna
{
enum Kind { C, S, I };

#define P(e, id, name, mn, mx, def, kind) e,
enum ParamId {
#include "params.inc"
    NPARAMS
};
#undef P

struct ParamDef {
    const char *id, *name;
    float min, max, def;
    int kind;
};
extern const ParamDef PARAMS[NPARAMS];
int paramIndex(const char *id);
void paramText(int i, float v, char *out, int n);

constexpr int NV = 8;
constexpr int NLFODEST = 15;
const char *lfoDestName(int d);
constexpr int NSYNC = 12;
const char *syncName(int i);   /* the divisions SPEED picks when an LFO is synced */
int syncIndex(float speed);

enum Src { SRC_WHEEL, SRC_PRESS, SRC_BREATH, SRC_SLIDE, NSRC };

/* the presets: Init and the SIGNATURE sounds */
int numPresets();
const char *presetName(int i);
void presetValues(int i, float *v);   /* fills all NPARAMS */

class Engine
{
  public:
    Engine();
    ~Engine();
    void prepare(double sampleRate, int maxBlock);
    void reset();
    void setParam(int i, float v);    /* in the parameter's own units */
    float param(int i) const;

    void noteOn(int ch, int note, float vel);    /* ch 0..15 */
    void noteOff(int ch, int note);
    bool reverbRunning() const;   /* the REVERBERATOR is being computed */
    int tuneLooks() const;        /* auto tune: how many times a voice has measured itself (for the tests) */
    void pitchBend(int ch, float v);             /* -1..1 */
    void pressure(int ch, float v);              /* channel pressure 0..1 */
    void polyPressure(int ch, int note, float v);
    void controller(int ch, int cc, float v);    /* 0..1 */
    void allNotesOff();
    void setTempo(double bpm);                   /* the host's tempo (LFO SYNC) */

    void render(float *outL, float *outR, int n);  /* replaces */
    int activeVoices() const;
    int latency() const;   /* samples (the limiter's look-ahead) */
    bool sleeping() const;                       /* nothing plays, the reverb tail is gone */

    struct Impl;

  private:
    std::unique_ptr<Impl> d;
};
}
