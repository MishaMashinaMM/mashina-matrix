/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
 * Portions Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant) */
/* Engine table (order = PRESETS browsing order and the engine numbers of the editor protocol), the
 * factory patterns (SEQ > PATTERNS) and the parts' sounds at power-on. */
#include "dsp.c"
#if MASHINA_MATRIX_DEV
#include "eng_matrix.c"
#endif
#include "eng_formant.c"
#include "eng_drum.c"           /* DRUM: the 8-lane DRUM-X kit (drumx_voice.c) */
#include "eng_drumlab.c"        /* Stage 20A: independent electronic percussion */
#include "eng_drumac.c"         /* DRUM-AC: independent synthesized acoustic kit */
#include "eng_drumind.c"        /* DRUM-IND: non-tonal noise-driven factory kit */
#include "eng_fm6.c"            /* FM6: 6-operator FM, msfa ported (fm6_core.c, Apache-2.0) */

/* Only MATRIX can appear in the registry. Reserved entries have no
 * sound, callbacks or presets; the old numeric IDs are temporary guards
 * for shared code, not engine implementations or a compatible format. */
static const engine_t ENG_GONE = {.name="-"};
/* Temporary comparison tokens for unreachable shared pages. */
#define ENG_LOFI ENG_GONE
#define ENG_NOISE ENG_GONE
#define ENG_ANALOG ENG_GONE
#define ENG_PHASE ENG_GONE
#define ENG_INDUSTRIAL ENG_GONE
#define ENG_BRASS ENG_GONE
#define ENG_ATMOS ENG_GONE
#define ENG_WHEEL ENG_GONE
#define ENGI_PHYS_TO ENGI_MATRIX
static const engine_t *const ENGINES[NENGINES] = {
    &ENG_GONE,&ENG_GONE,&ENG_GONE,&ENG_GONE,&ENG_GONE,&ENG_GONE,&ENG_GONE,
    &ENG_GONE,&ENG_GONE,&ENG_GONE,&ENG_GONE,&ENG_GONE,&ENG_GONE,&ENG_GONE,
    &ENG_GONE,&ENG_GONE,&ENG_GONE,&ENG_GONE,&ENG_GONE,&ENG_GONE,&ENG_GONE,
    &ENG_MATRIX
};
static inline uint32_t eng_idx(uint32_t e) { (void)e; return ENGI_MATRIX; }
static int eng_ok(uint32_t e) { return e==ENGI_MATRIX; }
static uint32_t eng_live(uint32_t e) { return eng_idx(e); }
static uint32_t eng_vis(uint32_t n) { (void)n; return ENGI_MATRIX; }
static uint32_t eng_rank(uint32_t e) { (void)e; return 0; }
static uint32_t eng_step(uint32_t e,int32_t dir) { (void)e;(void)dir;return ENGI_MATRIX; }

/* factory sequence patterns: SEQ > PATTERNS loads one into the selected track (ui.c pat_load); a preset
 * only suggests one with PAT(n), loading a sound never touches the steps. Absolute notes, loaded as they
 * are (DRUM plays them as GM drums, SLICE as slices; SCL TRANS and OCT transpose): 0 = rest;
 * flags 1 = accent, 2 = slide, 4 = tie (holds the previous note). Names: at most 8 characters */
#define T_ 4
static const struct {
    const char *name;
    uint8_t note[16], flags[16];
} PATTERNS[] = {
    {"ACID", {45, 45, 57, 45, 0, 48, 45, 55, 45, 0, 57, 52, 45, 48, 0, 50},          /* 1 */
     {1, 0, 2, 0, 0, 0, 1, 2, 0, 0, 1, 0, 0, 2, 0, 1}},
    {"OFFBEAT", {0, 36, 0, 36, 0, 36, 0, 48, 0, 36, 0, 36, 0, 39, 0, 43},          /* 2 bass */
     {0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0}},
    {"MELODY", {60, 0, 67, 0, 72, 67, 0, 64, 62, 0, 69, 0, 74, 69, 0, 67},         /* 3 pluck */
     {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}},
    {"LEAD", {72, 0, 0, 74, 0, 0, 76, 0, 79, 0, 76, 0, 74, 0, 0, 0},               /* 4 */
     {1, T_, 0, 2, T_, 0, 0, 0, 1, 0, 2, 0, 0, T_, T_, 0}},
    {"PAD", {60, 0, 0, 0, 0, 0, 0, 0, 57, 0, 0, 0, 55, 0, 0, 0},                   /* 5 long notes */
     {0, T_, T_, T_, T_, T_, T_, 0, 0, T_, T_, 0, 0, T_, T_, 0}},
    {"KEYS", {0, 0, 60, 0, 0, 63, 0, 0, 0, 0, 60, 0, 0, 65, 0, 63},                /* 6 offbeat stabs */
     {0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0}},
    {"BELL", {72, 0, 0, 79, 0, 0, 84, 0, 0, 0, 76, 0, 0, 0, 0, 0},                 /* 7 sparse */
     {1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {"SUB", {36, 0, 0, 0, 0, 0, 0, 36, 0, 0, 34, 0, 0, 0, 0, 0},                   /* 8 low, held */
     {1, T_, T_, T_, 0, 0, 0, 0, 0, 0, 0, T_, T_, T_, 0, 0}},
    /* SLICE (eng_slice.c): note = C4 + slice */
    {"CHOP", {60, 61, 62, 67, 64, 65, 60, 69, 68, 70, 62, 67, 72, 72, 74, 64},     /* 9 16 slices re-ordered */
     {1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0}},
    {"STUTTER", {60, 60, 61, 61, 62, 0, 63, 63, 64, 65, 65, 0, 66, 66, 66, 67},    /* 10 8 slices, repeats */
     {1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0}},
    {"SLICES", {60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75},   /* 11 in order */
     {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}},
    /* DRUM (General MIDI: 36 kick, 38 snare, 42 closed / 46 open hi-hat) */
    {"BEAT", {36, 42, 42, 42, 38, 42, 36, 42, 36, 42, 42, 36, 38, 42, 46, 42},     /* 12 */
     {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}},
    /* 16ths up a C minor arpeggio, twice: the line the ARP presets (RAVE, ARP 8BIT, ARP LEAD) suggest
     * now that the arpeggiator is the track's and a preset no longer switches it on */
    {"ARP", {48, 51, 55, 60, 63, 67, 72, 75, 48, 51, 55, 60, 63, 67, 72, 75},       /* 13 */
     {1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0}},
};
#undef T_
#define NPATTERNS (sizeof PATTERNS / sizeof PATTERNS[0])

/* All six independent parts start in MATRIX. Different presets refer
 * to the resident slots; a missing bank is intentionally silent. */
static const uint8_t TRK_DEF[NPART][3] = {
    {ENGI_MATRIX,0,0},{ENGI_MATRIX,1,0},{ENGI_MATRIX,2,0},
    {ENGI_MATRIX,3,0},{ENGI_MATRIX,0,0},{ENGI_MATRIX,1,0}
};
#define TRK_OLD TRK_DEF
static uint32_t trk_old_engine(uint32_t i) { (void)i; return ENGI_MATRIX; }
static uint32_t trk_def_engine(uint32_t i) { (void)i; return ENGI_MATRIX; }
