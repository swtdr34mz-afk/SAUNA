/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SAUNA) */
/* The presets: Init and sketches for the listening rounds (the 3 SIGNATURE sounds come out of these). */
#include "sauna.h"

#include <cstring>

namespace sna
{
namespace
{
struct Set {
    int p;
    float v;
};
struct Pre {
    const char *name;
    Set s[40];
};
/* the factory: Init and the three SIGNATURE sounds (a poly, a pad, a bass) - learning examples, not a library */
const Pre PRE[] = {
    {"Init", {{-1, 0}}},
    /* BASS: boiler pressure - a mono brass lip, bound legato with a short glide, the bell open, the bore steepening
       when you lean in (pressure), slide bites the lips */
    {"KESSELDRUCK",
     {{P_EXCITER, 3}, {V_MODE, 1}, {S_LEGATO, 1}, {V_PORTA, 1}, {V_GLIDE, 0.18f}, {S_MIX, 0.05f}, {S_GAIN, 0.66f},
      {S_ATT, 0.06f}, {S_DEC, 0.4f}, {S_SUS, 0.8f}, {S_REL, 0.2f}, {S_VEL, 0.6f}, {S_CHIFF, 0.15f}, {P_EMB, 0.45f},
      {P_BELL, 0.75f}, {P_BRASS, 0.65f}, {P_SAT, 0.45f}, {P_SYM, 0.3f}, {P_LPF, 56}, {P_VOL, 0.654f}, {P_DIFF, 0.15f}, {V_VIB, 0.06f},
      {M_PRESS_GEN, 0.5f}, {M_PRESS_LPF, 0.2f}, {R_MIX, 0.12f}, {R_SIZE, 0.3f}, {-1, 0}}},
    /* POLY: struck hot stones - a split, stretched pipe hit by a burst of steam, a breath of push that keeps it glowing,
       a little grit in the saturator; pressure blows into it, the wheel opens it */
    {"HOT STONES",
     {{S_MIX, 0.85f}, {N_CUT, 88}, {N_ENV, 0.3f}, {S_GAIN, 0.75f}, {P_VOL, 1.0f}, {MASTER, 0.95f}, {S_ATT, 0.0f}, {S_DEC, 0.22f}, {S_SUS, 0.12f},
      {S_REL, 0.3f}, {S_VEL, 0.75f}, {S_CHIFF, 0.3f}, {P_PUSH, 0.18f}, {P_DECAY, 0.66f}, {P_RELEASE, 0.48f},
      {P_SPLIT, 1}, {P_SPLITPT, 0.29f}, {P_STIFF, 0.22f}, {P_DIFF, 0.35f}, {P_APTUNE, 0.55f}, {P_DECKEY, 0.5f},
      {P_SAT, 0.25f}, {P_SYM, 0.15f}, {P_LPF, 34}, {P_HPF, -20}, {V_DETUNE, 0.15f}, {V_SPREAD, 0.55f}, {R_MIX, 0.32f},
      {R_SIZE, 0.55f}, {R_SPIN, 0.5f}, {R_HIGH, 0.3f}, {-1, 0}}},
    /* PAD: the infusion - a slow, breathing organ pipe, the chiff of the first puff, vibrato that comes in late, the
       LPF breathing with a slow LFO, a huge spinning room */
    {"AUFGUSS",
     {{S_MIX, 0.12f}, {S_GAIN, 0.56f}, {S_ATT, 0.47f}, {S_DEC, 0.5f}, {S_SUS, 0.85f}, {S_REL, 0.55f}, {S_CHIFF, 0.35f},
      {P_PUSH, 0.4f}, {P_LPF, 34}, {P_HPF, -22}, {P_SAT, 0.2f}, {P_DIFF, 0.4f}, {V_VIB, 0.15f}, {V_VIBRATE, 0.4f},
      {V_DETUNE, 0.2f}, {V_SPREAD, 0.7f}, {L1_DEST, 10}, {L1_SPEED, 0.12f}, {L1_AMT, 0.15f}, {L1_SHAPE, 0.0f},
      {R_MIX, 0.55f}, {R_SIZE, 0.85f}, {R_SPIN, 0.65f}, {R_LOW, 0.55f}, {R_HIGH, 0.4f}, {-1, 0}}},
};
constexpr int NPRE = (int)(sizeof(PRE) / sizeof(PRE[0]));
}

int numPresets() { return NPRE; }
const char *presetName(int i) { return i >= 0 && i < NPRE ? PRE[i].name : ""; }
void presetValues(int i, float *v)
{
    for (int k = 0; k < NPARAMS; ++k)
        v[k] = PARAMS[k].def;
    if (i < 0 || i >= NPRE)
        return;
    for (const Set *s = PRE[i].s; s->p >= 0; ++s)
        v[s->p] = s->v;
}
}
