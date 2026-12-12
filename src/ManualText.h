/* SAUNA's offline manual (short; the homepage manual says more) */
#pragma once
#include "SwtdHelp.h"

static const swtd::ManLine kManual[] = {
    { 'P', "A physical modelling synth in the spirit of the Erica Synths Steampipe: no oscillators - steam blown through a tuned pipe, then a big reverberator. Eight voices, MPE.", "" },
    { 'H', "A sound in 10 seconds", "" },
    { 'R', "STEP 1", "Put SAUNA on an instrument track (maker swtdr34mz)." },
    { 'R', "STEP 2", "Turn PROGRAM, or click the display for the list." },
    { 'R', "STEP 3", "Play. Pressure blows harder, the mod wheel overblows, MPE slide bites the reed." },
    { 'H', "How it works", "" },
    { 'P', "The STEAM (envelope and generator) blows into the PIPE (the delay box with its feedback, filters and saturator). PUSH lets the pipe pull the steam into an oscillation, like a flute or a reed. The REVERBERATOR puts it in a room.", "" },
    { 'H', "STUDIO", "" },
    { 'P', "STUDIO turns the left of the panel over: the exciters (STEAM, REED, JET, LIPS), EMBOUCHURE, BELL, BRASSINESS, CHIFF, the diffusion, the expression matrix and the bend ranges.", "" },
    { 'H', "Tuning", "" },
    { 'P', "Filters in a pipe pull its pitch. TUNE (the key) keeps every note in tune by listening to itself and learning each key.", "" },
    { 0, nullptr, nullptr },
};
