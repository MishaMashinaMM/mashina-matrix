/* SPDX-License-Identifier: GPL-3.0-only
 * MASHINA DRUM-AC: first acoustic percussion milestone.
 * Independent kick, snare and crash models, all generated in fixed point.
 * No sample data, no dependence on DRUM-X/DRUM-LAB patches.
 * Twelve individually editable sounds in one repeated chromatic octave.
 * Any MIDI note triggers the instrument at the same semitone in C2..B2.
 */
enum { AC_KICK, AC_SNARE, AC_CRASH, AC_HAT_C, AC_HAT_O,
       AC_FLOOR, AC_TOM_L, AC_TOM_M, AC_TOM_H, AC_CLAP,
       AC_RIDE_BELL, AC_RIDE_SPLASH, AC_NPAD };
/* Keep pad indices stable for project compatibility. The canonical octave
 * covers each semitone exactly once, so the keyboard can repeat the entire
 * 12-pad kit at every octave (the same behavior as DRUM-LAB). */
static const uint8_t AC_NOTES[AC_NPAD] = {
    36, 38, 37, 42, 46, 41, 43, 45, 47, 39, 40, 44
};
#include "percussion_state.h"
/* Three damped, independently noise-excited cymbal-plate bandpass modes.
 * State lives in POOL, not the FM1's tightly constrained audio .bss. */
/* Patch data remains independent of voice state. */
static uint8_t ac_patch[NPART][AC_NPAD][8];
static uint8_t ac_ready[NPART];
static uint16_t ac_dirty[NPART]; /* 12 pad mask, sparse project storage */
static uint8_t ac_override[NPART][AC_NPAD]; /* one bit per overridden field */

static void ac_patch_ensure(track_t *t)
{
    uint32_t ti = (uint32_t)(t - trk), k, j;
    if (ti >= NPART || ac_ready[ti]) return;
    for (k = 0; k < AC_NPAD; k++)
        for (j = 0; j < 8u; j++)
            ac_patch[ti][k][j] = (uint8_t)clamp(t->p[P_E0 + j], 0, 127);
    /* Give the acoustic snare a membrane-first default rather than a
     * maximum-rattle starting point. All other saved edits stay untouched. */
    ac_patch[ti][AC_SNARE][4] = 43u;
    ac_ready[ti] = 1u;
}
static uint8_t *ac_patch_of(track_t *t, uint32_t instrument)
{
    if ((uint32_t)(t - trk) >= NPART || instrument >= AC_NPAD) return 0;
    ac_patch_ensure(t);
    return ac_patch[t - trk][instrument];
}
static void ac_patch_reset(track_t *t)
{
    uint32_t ti = (uint32_t)(t - trk);
    if (ti >= NPART) return;
    ac_ready[ti] = 0;
    ac_dirty[ti] = 0;
    memset(ac_override[ti], 0, sizeof ac_override[ti]);
}
static uint8_t ac_param_value(track_t *t, uint32_t instrument, uint32_t field)
{
    uint8_t *patch = ac_patch_of(t, instrument);
    if (!patch || field >= 8u) return 0u;
    /* Kit-wide acoustic controls are a separate DSP stage. They must never
     * multiply or rewrite a pad's independently editable 0..127 fields. */
    return patch[field];
}
static void ac_patch_set(track_t *t, uint32_t instrument, uint32_t field, uint32_t value)
{
    uint8_t *p = ac_patch_of(t, instrument);
    if (!p || field >= 8u) return;
    /* Pad edits are always stored directly; global tone, damping etc.
     * are applied independently during synthesis. */
    p[field] = (uint8_t)clamp(value, 0, 127);
    ac_override[t - trk][instrument] |= (uint8_t)(1u << field);
    ac_dirty[t - trk] |= (uint16_t)(1u << instrument);
}


static uint32_t ac_random(uint32_t *s)
{
    uint32_t x = *s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    *s = x;
    return x;
}
static uint32_t ac_kind(uint32_t note)
{
    uint32_t i, slot = 36u + note % 12u;
    for (i = 0; i < AC_NPAD; i++)
        if (slot == AC_NOTES[i]) return i;
    return AC_NPAD;
}
static uint32_t ac_is_tom(uint32_t kind)
{
    return kind >= AC_FLOOR && kind <= AC_TOM_H;
}
static uint32_t ac_is_metal(uint32_t kind)
{
    return kind == AC_CRASH || kind == AC_RIDE_BELL || kind == AC_RIDE_SPLASH;
}
/* Centre newly extended modulation at the preset's original field value.
 * Its 0 delta produces precisely the existing sound; projects and individual
 * pad overrides keep the same stored values and MIDI behaviour. */
static int32_t ac_mod_delta(track_t *t, uint32_t kind, uint32_t field, int32_t value)
{
    int32_t origin = kind == AC_SNARE && field == 4u ?
                     43 : clamp(t->p[P_E0 + field], 0, 127);
    return value - origin;
}

static int32_t ac_amp(track_t *t, voice_t *v, int32_t adsr)
{
    uint32_t slot = (uint32_t)(v - t->v);
    if (slot >= NVOICE || !AC_STATE(t - trk,slot).active) {
        v->active = v->gate = 0;
        v->stage = 0;
        v->env = 0;
        return 0;
    }
    if (v->stage == 4u) return adsr;
    v->env = 1 << 24;
    return 32767;
}
/* Noise-excited transient models for acoustic-style KICK and SNARE.
 * Their low and mid bodies are filtered aperiodic noise: no sine, pitch
 * sweep, repeating phase, or ring oscillator. TUNE sets body filter colour,
 * not a musical pitch. CRASH retains its separate metallic oscillators.
 * Decays are calculated once per audio block. */

static const preset_t AC_PRESETS[] = {
    {"KRIPKE-1", {64, 64, 85, 80, 92, 87, 65, 64}, {0, 127, 127, 127}, 0, TAG(DRUM)},
    {"KRIPKE-2", {64, 105, 65, 95, 68, 93, 54, 64}, {0, 127, 127, 127}, 0, TAG(DRUM)},
    {"KRIPKE-3", {64, 28, 119, 88, 108, 102, 98, 64}, {0, 127, 127, 127}, 0, TAG(DRUM)},
};
/* Retired identity sentinel for shared code pending UI cleanup. */
static const engine_t ENG_DRUMAC = {0};
