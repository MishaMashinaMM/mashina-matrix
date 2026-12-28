/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
 * Portions Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant) */
/* Engine table (order = PRESETS browsing order and the engine numbers of the editor protocol), the
 * parts' sounds at power-on. */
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

/* All six independent parts start in MATRIX. Different presets refer
 * to the resident slots; a missing bank is intentionally silent. */
static const uint8_t TRK_DEF[NPART][3] = {
    {ENGI_MATRIX,0,0},{ENGI_MATRIX,1,0},{ENGI_MATRIX,2,0},
    {ENGI_MATRIX,3,0},{ENGI_MATRIX,0,0},{ENGI_MATRIX,1,0}
};
#define TRK_OLD TRK_DEF
static uint32_t trk_old_engine(uint32_t i) { (void)i; return ENGI_MATRIX; }
static uint32_t trk_def_engine(uint32_t i) { (void)i; return ENGI_MATRIX; }
