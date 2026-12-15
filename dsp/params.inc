/* SAUNA's parameters: P(enum, id, name, min, max, default, kind)
 * kind: C continuous, S switch (0/1), I integer choice. Values are in the units the engine uses. */
/* THE STEAM: the generator (DC = air pressure, noise), its envelope and its noise filter */
P(S_ATT,    "s_att",    "Attack",        0.0f, 1.0f, 0.18f, C)   /* 1 ms .. 10 s (log) */
P(S_DEC,    "s_dec",    "Decay",         0.0f, 1.0f, 0.45f, C)
P(S_SUS,    "s_sus",    "Sustain",       0.0f, 1.0f, 0.80f, C)
P(S_REL,    "s_rel",    "Release",       0.0f, 1.0f, 0.35f, C)
P(S_KEYT,   "s_keyt",   "Env Keytrack",  0.0f, 1.0f, 0.0f,  C)
P(S_VEL,    "s_vel",    "Velocity",      0.0f, 1.0f, 0.5f,  C)
P(S_LEGATO, "s_legato", "Legato",        0.0f, 1.0f, 0.0f,  S)
P(S_MIX,    "s_mix",    "DC / Noise",    0.0f, 1.0f, 0.1f,  C)
P(N_CUT,    "n_cut",    "Noise Cutoff",  0.0f, 135.0f, 84.0f, C) /* MIDI pitch */
P(N_RES,    "n_res",    "Noise Reso",    0.0f, 1.0f, 0.2f,  C)
P(N_KEY,    "n_key",    "Noise Keytrack",0.0f, 1.0f, 0.8f,  C)
P(N_ENV,    "n_env",    "Noise Env",    -1.0f, 1.0f, 0.2f,  C)
P(N_1POLE,  "n_1pole",  "1-Pole",        0.0f, 1.0f, 0.0f,  S)
P(S_GAIN,   "s_gain",   "Steam Gain",    0.0f, 1.0f, 0.55f, C)
P(S_CHIFF,  "s_chiff",  "Chiff",         0.0f, 1.0f, 0.25f, C)   /* the puff of air before the pipe speaks */
/* THE PIPE: the delay box and what sits in its feedback */
P(P_EXCITER,"p_exciter","Exciter",       0.0f, 3.0f, 0.0f,  I)   /* STEAM (the original), REED, JET, LIPS */
P(P_EMB,    "p_emb",    "Embouchure",    0.0f, 1.0f, 0.5f,  C)   /* reed bite, jet length, lip tension */
P(P_BELL,   "p_bell",   "Bell",          0.0f, 1.0f, 0.5f,  C)   /* how much the bell radiates the highs */
P(P_BRASS,  "p_brass",  "Brassiness",    0.0f, 1.0f, 0.4f,  C)   /* loud waves steepen in the bore (LIPS, REED) */
P(P_TUNE,   "p_tune",   "Tune",        -24.0f, 24.0f, 0.0f, C)   /* semitones (whole) */
P(P_FINE,   "p_fine",   "Fine",       -100.0f, 100.0f, 0.0f, C)  /* cents */
P(P_STIFF,  "p_stiff",  "Harmonics",     0.0f, 1.0f, 0.0f,  C)
P(P_DIFF,   "p_diff",   "Diffusion",     0.0f, 1.0f, 0.3f,  C)   /* a tuned allpass in the pipe */
P(P_APTUNE, "p_aptune", "Diffusion Tune",0.0f, 1.0f, 0.42f, C)   /* its length against the pipe */
P(P_DECKEY, "p_deckey", "Decay Keytrack",0.0f, 1.0f, 0.3f,  C)   /* higher notes die sooner */
P(P_SPLIT,  "p_split",  "Split",         0.0f, 1.0f, 0.0f,  S)
P(P_SPLITPT,"p_splitpt","Split Point",   0.05f, 0.95f, 0.38f, C)
P(P_POL,    "p_pol",    "Polarity",      0.0f, 1.0f, 0.0f,  S)   /* on: odd harmonics (closed pipe) */
P(P_PUSH,   "p_push",   "Push",         0.0f, 1.0f, 0.42f, C)
P(P_SAT,    "p_sat",    "Saturation",    0.0f, 1.0f, 0.3f,  C)   /* soft .. hard clipping */
P(P_SYM,    "p_sym",    "Symmetry",      0.0f, 1.0f, 0.0f,  C)
P(P_SYMMODE,"p_symmode","Sym Mode",      0.0f, 1.0f, 0.0f,  I)   /* A: shaper, B: self phase modulation */
P(P_HPF,    "p_hpf",    "HPF",         -36.0f, 6.0f, -24.0f, C) /* semitones from the note */
P(P_LPF,    "p_lpf",    "LPF",         6.0f, 84.0f, 38.0f, C)
P(P_DECAY,  "p_decay",  "Feedback Decay",0.0f, 1.0f, 0.85f, C)   /* T60 10 ms .. 60 s (log), note on */
P(P_RELEASE,"p_release","Feedback Release",0.0f,1.0f,0.30f, C)  /* note off */
P(P_HPCOMP, "p_hpcomp", "HP Comp",       0.0f, 1.0f, 1.0f,  C)
P(P_LPCOMP, "p_lpcomp", "LP Comp",       0.0f, 1.0f, 1.0f,  C)
P(P_AUTOTUNE,"p_autotune","Auto Tune",   0.0f, 1.0f, 1.0f,  S)
P(P_VOL,    "p_vol",    "Patch Volume",  0.0f, 1.0f, 0.7f,  C)
/* CONTROL CENTER */
P(V_MODE,   "v_mode",   "Voice Mode",    0.0f, 2.0f, 0.0f,  I)   /* POLY, MONO, UNISON */
P(V_DETUNE, "v_detune", "Detune",        0.0f, 1.0f, 0.08f, C)
P(V_PORTA,  "v_porta",  "Portamento",    0.0f, 1.0f, 0.0f,  S)
P(V_GLIDE,  "v_glide",  "Glide",         0.0f, 1.0f, 0.2f,  C)
P(V_SPREAD, "v_spread", "Voice Spread",  0.0f, 1.0f, 0.4f,  C)
P(V_BEND,   "v_bend",   "Bend Range",    0.0f, 24.0f, 2.0f, C)
P(V_MPEBEND,"v_mpebend","MPE Bend Range",1.0f, 96.0f, 48.0f, C)
P(V_VIB,    "v_vib",    "Vibrato",       0.0f, 1.0f, 0.0f,  C)   /* pitch, level and brightness together */
P(V_VIBRATE,"v_vibrate","Vibrato Rate",  0.0f, 1.0f, 0.5f,  C)
P(V_MPE,    "v_mpe",    "MPE",           0.0f, 1.0f, 1.0f,  S)
P(MASTER,   "master",   "Volume",        0.0f, 1.0f, 0.75f, C)
/* THE REVERBERATOR */
P(R_MIX,    "r_mix",    "Reverb Mix",    0.0f, 1.0f, 0.25f, C)
P(R_SIZE,   "r_size",   "Size",          0.0f, 1.0f, 0.4f,  C)
P(R_SPIN,   "r_spin",   "Spin",          0.0f, 1.0f, 0.35f, C)
P(R_LOW,    "r_low",    "Low",           0.0f, 1.0f, 0.5f,  C)
P(R_HIGH,   "r_high",   "High",          0.0f, 1.0f, 0.45f, C)
P(R_SPREAD, "r_spread", "Reverb Spread", 0.0f, 1.0f, 0.8f,  C)
P(R_BYPASS, "r_bypass", "Reverb Bypass", 0.0f, 1.0f, 0.0f,  S)
/* THE MODULATOR: five LFOs, each onto one destination */
#define LFO(n) \
P(L##n##_DEST, "l" #n "_dest", "LFO" #n " Dest", 0.0f, 14.0f, 0.0f, I) \
P(L##n##_DELAY,"l" #n "_delay","LFO" #n " Delay",0.0f, 1.0f, 0.0f, C) \
P(L##n##_SPEED,"l" #n "_speed","LFO" #n " Speed",0.0f, 1.0f, 0.45f, C) \
P(L##n##_SHAPE,"l" #n "_shape","LFO" #n " Shape",0.0f, 1.0f, 0.0f, C) \
P(L##n##_AMT,  "l" #n "_amt",  "LFO" #n " Amount",0.0f, 1.0f, 0.0f, C) \
P(L##n##_SYNC, "l" #n "_sync", "LFO" #n " Sync",  0.0f, 1.0f, 0.0f, S)
LFO(1) LFO(2) LFO(3) LFO(4) LFO(5)
#undef LFO
/* EXPRESSION: wheel, pressure, breath, slide onto steam, pipe pitch, LPF, HPF, reverb mix, embouchure.
   Out of the box: pressure (and breath) blow harder, the wheel overblows, slide (MPE Y) bites / tightens the lips */
#define MX(s, S, g, l, e) \
P(M_##S##_GEN, "m_" s "_gen", "Mod " s " > Steam", -1.0f, 1.0f, g, C) \
P(M_##S##_PIT, "m_" s "_pit", "Mod " s " > Pitch", -1.0f, 1.0f, 0.0f, C) \
P(M_##S##_LPF, "m_" s "_lpf", "Mod " s " > LPF",   -1.0f, 1.0f, l, C) \
P(M_##S##_HPF, "m_" s "_hpf", "Mod " s " > HPF",   -1.0f, 1.0f, 0.0f, C) \
P(M_##S##_REV, "m_" s "_rev", "Mod " s " > Reverb",-1.0f, 1.0f, 0.0f, C) \
P(M_##S##_EMB, "m_" s "_emb", "Mod " s " > Embouchure",-1.0f, 1.0f, e, C)
MX("wheel", WHEEL, 0.0f, 0.3f, 0.0f) MX("press", PRESS, 0.45f, 0.0f, 0.0f) MX("breath", BREATH, 0.6f, 0.0f, 0.0f)
MX("slide", SLIDE, 0.0f, 0.0f, 0.35f)
#undef MX
/* OG: SAUNA's first voicing (up to 0.1.x). Off (default): knobs and pipe as the measured hardware (C0PYC4T recordings,
   14.12.2026). Projects and patches saved before it existed load with OG on, so they sound as they did */
P(P_OG,     "p_og",     "OG",            0.0f, 1.0f, 0.0f,  S)
