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
const Pre PRE[] = {
    {"Init", {{-1, 0}}},
    /* a flute: open pipe, breathy, pushed */
    {"Steam Flute",
     {{S_MIX, 0.16f}, {N_CUT, 88}, {S_GAIN, 0.6f}, {P_PUSH, 0.45f}, {P_LPF, 26}, {P_HPF, -10}, {P_SAT, 0.15f},
      {S_ATT, 0.22f}, {S_REL, 0.38f}, {L1_DEST, 4}, {L1_SPEED, 0.52f}, {L1_AMT, 0.05f}, {L1_DELAY, 0.55f},
      {M_PRESS_GEN, 0.4f}, {M_WHEEL_LPF, 0.35f}, {R_MIX, 0.28f}, {-1, 0}}},
    /* a clarinet: closed pipe (polarity), reedy */
    {"Reed Pipe",
     {{P_POL, 1}, {S_MIX, 0.12f}, {S_GAIN, 0.62f}, {P_PUSH, 0.5f}, {P_LPF, 34}, {P_HPF, -14}, {P_SAT, 0.45f},
      {P_SYM, 0.1f}, {S_ATT, 0.16f}, {S_REL, 0.3f}, {M_PRESS_GEN, 0.4f}, {M_WHEEL_LPF, 0.3f}, {R_MIX, 0.22f}, {-1, 0}}},
    /* a brass-ish horn: symmetry B (self phase modulation), harder */
    {"Rail Horn",
     {{S_MIX, 0.08f}, {S_GAIN, 0.75f}, {P_PUSH, 0.6f}, {P_LPF, 40}, {P_HPF, -6}, {P_SAT, 0.6f}, {P_SYM, 0.55f},
      {P_SYMMODE, 1}, {P_DIFF, 0.12f}, {S_ATT, 0.25f}, {S_DEC, 0.5f}, {S_SUS, 0.85f}, {S_REL, 0.3f}, {V_MODE, 2}, {V_DETUNE, 0.18f},
      {R_MIX, 0.3f}, {R_SIZE, 0.55f}, {-1, 0}}},
    /* a plucked string: noise burst, no push, long feedback */
    {"Pluck",
     {{S_MIX, 1.0f}, {N_CUT, 110}, {N_ENV, 0.3f}, {S_GAIN, 0.8f}, {S_ATT, 0.0f}, {S_DEC, 0.12f}, {S_SUS, 0.0f},
      {S_REL, 0.1f}, {P_PUSH, 0.0f}, {P_DECAY, 0.62f}, {P_RELEASE, 0.35f}, {P_LPF, 44}, {P_HPF, -24}, {P_SAT, 0.1f},
      {P_STIFF, 0.1f}, {P_DIFF, 0.08f}, {S_VEL, 0.8f}, {R_MIX, 0.2f}, {-1, 0}}},
    /* a bell: split box, stiff, struck */
    {"Bell Split",
     {{S_MIX, 1.0f}, {N_CUT, 120}, {S_GAIN, 0.7f}, {S_ATT, 0.0f}, {S_DEC, 0.06f}, {S_SUS, 0.0f}, {S_REL, 0.05f},
      {P_PUSH, 0.0f}, {P_DECAY, 0.7f}, {P_RELEASE, 0.6f}, {P_LPF, 60}, {P_HPF, -24}, {P_SPLIT, 1}, {P_SPLITPT, 0.31f},
      {P_STIFF, 0.45f}, {P_SAT, 0.05f}, {R_MIX, 0.35f}, {R_SIZE, 0.6f}, {-1, 0}}},
    /* an organ: slow breath, chords */
    {"Church Air",
     {{S_MIX, 0.07f}, {S_GAIN, 0.55f}, {P_PUSH, 0.38f}, {P_LPF, 30}, {P_HPF, -12}, {P_SAT, 0.25f}, {S_ATT, 0.3f},
      {S_REL, 0.45f}, {V_DETUNE, 0.12f}, {R_MIX, 0.45f}, {R_SIZE, 0.75f}, {R_SPIN, 0.5f}, {-1, 0}}},
    /* a drone: noise-heavy, overblown by an LFO on the LPF */
    {"Cloud Wisp",
     {{S_MIX, 0.7f}, {N_CUT, 90}, {N_RES, 0.5f}, {S_GAIN, 0.5f}, {P_PUSH, 0.3f}, {P_LPF, 20}, {P_HPF, -8},
      {S_ATT, 0.55f}, {S_REL, 0.6f}, {L1_DEST, 10}, {L1_SPEED, 0.2f}, {L1_AMT, 0.25f}, {L2_DEST, 3}, {L2_SPEED, 0.15f},
      {L2_AMT, 0.3f}, {L2_SHAPE, 1.0f}, {R_MIX, 0.6f}, {R_SIZE, 0.9f}, {R_SPIN, 0.7f}, {-1, 0}}},
    /* the other exciters */
    {"Clarinet Reed",
     {{P_EXCITER, 1}, {S_MIX, 0.06f}, {S_GAIN, 0.6f}, {P_LPF, 52}, {P_BELL, 0.5f}, {P_EMB, 0.45f}, {S_ATT, 0.12f},
      {S_REL, 0.28f}, {V_VIB, 0.15f}, {R_MIX, 0.3f}, {-1, 0}}},
    {"Wood Flute",
     {{P_EXCITER, 2}, {S_MIX, 0.18f}, {N_CUT, 90}, {S_GAIN, 0.62f}, {P_LPF, 40}, {S_CHIFF, 0.45f}, {S_ATT, 0.14f},
      {S_REL, 0.3f}, {V_VIB, 0.3f}, {V_VIBRATE, 0.45f}, {R_MIX, 0.35f}, {R_SIZE, 0.6f}, {-1, 0}}},
    {"Brass Lips",
     {{P_EXCITER, 3}, {S_MIX, 0.04f}, {S_GAIN, 0.7f}, {P_LPF, 44}, {P_BELL, 0.7f}, {P_BRASS, 0.6f}, {P_EMB, 0.5f},
      {S_ATT, 0.1f}, {S_REL, 0.25f}, {V_VIB, 0.12f}, {R_MIX, 0.28f}, {-1, 0}}},
    {"Brass Section",
     {{P_EXCITER, 3}, {V_MODE, 2}, {V_DETUNE, 0.35f}, {V_SPREAD, 0.8f}, {S_MIX, 0.04f}, {S_GAIN, 0.68f}, {P_LPF, 42},
      {P_BELL, 0.6f}, {P_BRASS, 0.5f}, {S_ATT, 0.16f}, {S_REL, 0.3f}, {V_VIB, 0.1f}, {R_MIX, 0.35f}, {R_SIZE, 0.65f},
      {-1, 0}}},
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
