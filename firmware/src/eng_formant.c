/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
 * Portions Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant) */
/* VOICE: formant oscillator, sung vowels from the keyboard. 4 voices.
 * After D. H. Klatt, "Software for a cascade/parallel formant synthesizer",
 * JASA 67 (1980): a glottal source (derivative of a Rosenberg (1971) pulse,
 * no DC) into four two-pole resonators in cascade, F1 -> F2 -> F3 -> F4.
 * Design follows klattsch by Tony Gies (MIT, design reference only, no code
 * copied). Formant data from Klatt (1980) and Hillenbrand et al. (1995).
 *
 *   source  rising half-sine while opening (Tp), falling quarter-sine while
 *           closing (Tn), 0 while closed; the closure step goes through blep()
 *   BUZZ    open quotient 0.9 .. 0.35 and a one-pole spectral tilt
 *   BREATH  noise, louder while the glottis is open, mixed before the
 *           resonators; at the top the voicing fades out (whisper)
 *   F1..F4  y = A x + B y1 + C y2, C = -r^2, B = 2 r cos(2 pi F / FS),
 *           A = 1 - B - C (unity gain at DC), Q30 coefficients per block;
 *           F4 is fixed at 3300 Hz and moves only with SHIFT / key tracking
 *   PRES    out = y + k (y - y[-1]), a first-difference shelf; k follows BUZZ
 *
 * Voice state: ph[0] glottal phase, ph[1..2] F4 y1 / y2, s[0..5] F1..F3
 * y1 / y2, s[6] tilt, s[7] TALK progress (Q24, bits 0..24) and the note's
 * random vowel (bits 25..31). Formant key tracking is fixed at 30 / 127.
 *
 * (JIANT 0.8.5) WORDS: with LANG on (EDIT > WORDS) the track sings syllables, words and lyrics (sing.c): the formants
 * and the source's gains come from the track's articulation (sing_block, the block hook), the same source and
 * cascade render them (formant_word_render), with noise for the consonants: aspiration into the cascade, frication
 * into F4 (tuned to the consonant while it sounds). The EDIT values read POS THEME ARTIC SHIFT | BUZZ BREATH Q LOOP
 * then (formant_desc). LANG OFF: every sound as before, bit for bit.
 *
 * (0.9.8) A singer: WORDS' frication band-passed (1 - z^-2) and softer, a vibrato on held notes, jitter and shimmer each
 * glottal period, a softer source; VOICE's glide (LANG OFF too) an S-curve in pitch (glide_sung, fmt_sung). */
#define FMT_FOLOW 30
#include "sing.c"
#define FMT_TALK_MASK 0x01FFFFFF

/* formants (Hz) of A E I O U: adult male means, Hillenbrand et al., JASA 97
 * (1995) (/a/ hod, /E/ head, /i/ heed, /o/ hoed, /u/ who'd); bandwidths (Hz)
 * in the range of Klatt (1980) and of measured vowel bandwidths */
static const uint16_t VOWEL_F[5][3] = {
    {768, 1333, 2522}, {580, 1799, 2605}, {342, 2322, 3000}, {497, 910, 2459}, {378, 997, 2343},
};
static const uint8_t VOWEL_B[5][3] = {
    {90, 100, 160}, {70, 100, 170}, {50, 120, 200}, {70, 80, 150}, {60, 80, 150},
};
/* 2^(k/12), Q16, k = 0..12 */
static const uint32_t SEMI_Q16[13] = {
    65536, 69433, 73562, 77936, 82570, 87480, 92682, 98193, 104032, 110218, 116772, 123715, 131072,
};

/* 2^(st16 / 192) in Q16 (st16 in 1/16 semitone), clamped to 1/16 .. 16.
 * Divisions by constants are written as multiplies: -Os keeps them as divides */
static uint32_t fmt_ratio(int32_t st16)
{
    int32_t o, k;
    uint32_t r;
    st16 = clamp(st16, -4 * 192, 4 * 192 - 1) + 4 * 192;   /* 0 .. 8 octaves */
    o = (st16 * 2731) >> 19;                            /* / 192, exact for 0 .. 1535 */
    k = st16 - o * 192;
    r = SEMI_Q16[k >> 4] + (((SEMI_Q16[(k >> 4) + 1] - SEMI_Q16[k >> 4]) * (uint32_t)(k & 15)) >> 4);
    return o >= 4 ? r << (o - 4) : r >> (4 - o);
}

/* Blend the shifted F4 ratio toward unity for consonant frication.
 * Large positive SHIFT can exceed 32-bit range before the Q15 shift. */
static inline uint32_t fmt_frication_ratio(uint32_t ratio,int32_t weight)
{
    return ratio+(uint32_t)(((int64_t)(65536-(int32_t)ratio)*weight)>>15);
}

/* the three formants of vowel position pos (0..127 << 8, A E I O U), Hz * 16 */
static void vowel_at(int32_t pos, int32_t *f, int32_t *b)
{
    int32_t x = (clamp(pos, 0, 127 << 8) * 33027) >> 20, i = x >> 8, fr = x & 255, j;   /* * 4 / 127 */
    if (i >= 4) {
        i = 3;
        fr = 256;
    }
    for (j = 0; j < 3; j++) {
        f[j] = (VOWEL_F[i][j] << 4) + (((VOWEL_F[i + 1][j] - VOWEL_F[i][j]) * fr) >> 4);
        b[j] = (VOWEL_B[i][j] << 4) + (((VOWEL_B[i + 1][j] - VOWEL_B[i][j]) * fr) >> 4);
    }
}

/* (0.9.8) VOICE glides as a singer does: the glide's course (pitch_cur, linear in semitones: log frequency, its time
 * GLIDE's; with TIME's fraction carried, gacc) eased in and out, an S-curve (3u^2 - 2u^3 of the way from gfrom), so the
 * pitch leaves the note and lands on the next one gently. In 1/4096 semitone (1/16 st << 8: fmt_sung puts the fraction
 * in the fine tune, no 1/16 st staircase). The other engines: pitch_cur, as before (voice.c, untouched) */
static int32_t glide_sung(const voice_t *v)
{
    int32_t d = v->pitch16 - v->gfrom, u;
    if (!d || v->pitch_cur == v->pitch16)
        return v->pitch_cur << 8;
    u = ((((v->pitch_cur - v->gfrom) << 8) + (d > 0 ? v->gacc : -v->gacc)) << 4) / d;   /* Q12 (|d| < 2048) */
    if ((uint32_t)u > 4096u)                            /* (not this glide's: as it is) */
        return v->pitch_cur << 8;
    u = (((u * u) >> 12) * (3 * 4096 - 2 * u)) >> 12;
    return (v->gfrom << 8) + ((d * u) >> 4);
}
/* the phase increment of the pitch as sung: m's (voice.c: the glide's linear course and the rest) moved by the S-curve's
 * offset from that course; *p16 the pitch (1/16 st). Only while the voice glides (the renders' block header) */
static __attribute__((noinline)) uint32_t fmt_sung(const voice_t *v, const vmod_t *m, int32_t *p16)
{
    int32_t g = glide_sung(v) - (v->pitch_cur << 8), fine = m->fine + (((g & 255) * 237) >> 12);   /* (1/16 st: 14.8 / 4096) */
    uint32_t inc;
    *p16 = clamp(m->pitch16 + (g >> 8), 0, 2047);
    inc = pitch_inc(*p16);
    return fine ? inc + (uint32_t)((int32_t)(inc >> 12) * fine) : inc;
}

typedef struct { int32_t a, b, c; } fres_t;
static int32_t formant_nz = 0x2545F491;                 /* breath noise, one xorshift for all voices */

/* Klatt resonator coefficients (Q30) for F, BW in Hz * 16 */
static void fres_coef(fres_t *r, uint32_t f16, uint32_t bw16)
{
    int32_t s = sine_i(f16 * 3044u);                    /* sin(pi F / FS), Q15 (2^32 / (2 FS) / 16) */
    int32_t x = (int32_t)(bw16 * 4781u);                /* pi BW / FS, Q30 (<= 0.2) */
    int32_t x2 = (int32_t)(((int64_t)x * x) >> 30), x3 = (int32_t)(((int64_t)x2 * x) >> 30);
    int32_t x4 = (int32_t)(((int64_t)x3 * x) >> 30);
    int32_t e = (1 << 30) - x + (x2 >> 1) - (int32_t)(((int64_t)x3 * 178956971) >> 30)   /* exp(-x): x^3 / 6, */
                + (int32_t)(((int64_t)x4 * 44739243) >> 30);                            /* x^4 / 24 */
    int32_t cs = (1 << 30) - 2 * s * s;                 /* cos(2 pi F / FS) = 1 - 2 sin^2, Q30 */
    r->b = (int32_t)(((int64_t)e * cs) >> 29);          /* 2 r cos */
    r->c = -(int32_t)(((int64_t)e * e) >> 30);          /* -r^2 */
    r->a = (1 << 30) - r->b - r->c;
}



/* WORDS (sing.c): the articulation's formants and gains through the same source and cascade; aspiration noise into
 * F1 with the breath's, frication (first-difference noise: high-passed) into F4, F4 at the consonant's resonance
 * while it sounds (3300 Hz between). The gains ramp across the block (sing_t pv -> gv): no step, no click */


static void formant_block(track_t *t) { sing_block(t); }   /* (LANG OFF: nothing) */
/* WORDS: the release sings the coda (the last consonants) at the level the note had, not faded with the release: the
 * level at the release (s[7]) held while a timed coda phoneme sounds (a held voiced one, n l m, fades as the ADSR
 * does). LANG OFF: the ADSR as it is */
static int32_t formant_amp(track_t *t, voice_t *v, int32_t adsr)
{
    const sing_t *s;
    if (!t->p[P_VLANG])
        return adsr;
    if (v->gate) {
        v->s[7] = adsr;
        return adsr;
    }
    s = sing_view(t);
    return s->cdon && s->i > s->nu && s->i < s->np && s->tb && v->s[7] > adsr ? v->s[7] : adsr;
}

/* WORDS: the EDIT values relabelled (the same ranges and defaults): POS (0 AUTO: each note the next syllable; 1..127
 * that syllable of the lyric at the next note, as it changes: a lock, automation), THEME (the dice's words), ARTIC (the
 * consonants: 100 % crisp .. 0 % slurred; stored the other way, 0 = 100 %), LOOP (the lyric from its start every 1 2 4
 * 8 loops of the pattern, FREE: on through it) */
static const param_desc_t FMT_WDESC[8] = {
    {"POS", F_INT, 0, 127, 0, 0, 0}, {"THEME", F_INT, 0, 127, 64, N_THEME, 0}, {"ARTIC", F_PCTINV, 0, 127, 0, 0, 0},
    {0}, {0}, {0}, {0}, {"LOOP", F_INT, 0, 127, 0, N_LOOP, 0},
};
static const param_desc_t *formant_desc(const track_t *t, uint32_t k)
{
    const param_desc_t *d = &FMT_WDESC[k & 7u];
    return t->p[P_VLANG] && d->label ? d : 0;
}



#if MASHINA_RENDER_EXPERIMENT
/* Klatt resonator at 22.05 kHz. Q29 leaves headroom for a coefficient
 * above 2.0 at bright formants, unlike the original Q30 path.
 * f16/bw16 are physical Hz*16, exactly the original vocal resonances. */
static __attribute__((noinline)) void fres_coef_rate_q29(uint32_t stride,fres_t *r,uint32_t f16,uint32_t bw16)
{
    /* Clamp to the original half-rate coefficient domain before scaling. */
    if(stride==4u){f16=2u*(f16>3800u*16u?3800u*16u:f16);bw16=2u*(bw16>2500u*16u?2500u*16u:bw16);}
    int32_t s=sine_i(f16*6088u),x=(int32_t)(bw16*9562u);
    int32_t x2=(int32_t)(((int64_t)x*x)>>30),x3=(int32_t)(((int64_t)x2*x)>>30);
    int32_t x4=(int32_t)(((int64_t)x3*x)>>30);
    int32_t e=(1<<30)-x+(x2>>1)-(int32_t)(((int64_t)x3*178956971)>>30)
               +(int32_t)(((int64_t)x4*44739243)>>30);
    int32_t cs=(1<<30)-2*s*s;
    r->b=(int32_t)(((int64_t)e*cs)>>30);
    r->c=-(int32_t)(((int64_t)e*e)>>31);
    r->a=(1<<29)-r->b-r->c;
}
static inline void fres_coef_half_q29(fres_t *r,uint32_t f16,uint32_t bw16){fres_coef_rate_q29(2u,r,f16,bw16);}
static inline int32_t fmt_half_older(int32_t current,int32_t old)
{
    int64_t a=(int64_t)current*2-old;
    return a> (1<<28)?(1<<28):a<-(1<<28)?-(1<<28):(int32_t)a;
}






#else
#define formant_dispatch formant_render
#endif

/* Retired identity sentinel for shared code pending UI cleanup. */
static const engine_t ENG_FORMANT = {0};
