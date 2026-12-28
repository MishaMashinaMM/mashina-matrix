/* GPL-3.0-only — DRUM-IND: twelve non-tonal industrial percussion textures. */
enum { IND_CLANG, IND_ANVIL, IND_METAL, IND_SCRAPE, IND_WHISTLE, IND_SCREECH,
       IND_BUZZ, IND_LIGHTNING, IND_ENGINE, IND_WHOOSH, IND_MOTOR, IND_EXPLOSION,
       IND_NPAD };
static const char *const IND_NAMES[12] = {
    "CLANG C", "ANVIL C#", "METAL D", "SCRAPE D#", "WHISTLE E", "SCREECH F",
    "BUZZ F#", "LIGHTNING G", "ENGINE G#", "WHOOSH A", "MOTOR A#", "EXPLOSION B"
};
static const char *const IND_FIELDS[8] = {
    "GRAIN", "DECAY", "WEIGHT", "STRIKE", "MOTION", "AIR", "CRUNCH", "TAIL"
};
#include "percussion_state.h"
static uint8_t ind_patch[NPART][12][8] __attribute__((section(".pool")));
static uint8_t ind_override[NPART][12] __attribute__((section(".pool")));
static uint8_t ind_ready[NPART] __attribute__((section(".pool")));
static uint16_t ind_dirty[NPART] __attribute__((section(".pool")));
static void ind_patch_reset(track_t *t)
{
    uint32_t ti = (uint32_t)(t - trk);
    if (ti >= NPART) return;
    ind_ready[ti] = 0; ind_dirty[ti] = 0;
    memset(ind_override[ti], 0, sizeof ind_override[ti]);
}
static void ind_patch_ensure(track_t *t)
{
    uint32_t ti = (uint32_t)(t - trk);
    if (ti >= NPART || ind_ready[ti]) return;
    for (uint32_t k = 0; k < IND_NPAD; k++)
        for (uint32_t f = 0; f < 8u; f++)
            ind_patch[ti][k][f] = (uint8_t)clamp(t->p[P_E0 + f], 0, 127);
    ind_ready[ti] = 1u;
}
static uint8_t *ind_patch_of(track_t *t, uint32_t pad)
{
    if ((uint32_t)(t - trk) >= NPART || pad >= IND_NPAD) return 0;
    ind_patch_ensure(t);
    return ind_patch[t - trk][pad];
}
static uint8_t ind_param_value(track_t *t, uint32_t pad, uint32_t f)
{
    uint8_t *p = ind_patch_of(t, pad);
    return p && f < 8u ? p[f] : 0;
}
static void ind_patch_set(track_t *t, uint32_t pad, uint32_t f, uint32_t value)
{
    uint8_t *p = ind_patch_of(t, pad);
    if (!p || f >= 8u) return;
    p[f] = (uint8_t)clamp(value, 0, 127);
    ind_override[t - trk][pad] |= (uint8_t)(1u << f);
    ind_dirty[t - trk] |= (uint16_t)(1u << pad);
}
static uint32_t ind_random(uint32_t *s)
{
    uint32_t x = *s; x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *s = x;
}

static int32_t ind_amp(track_t *t, voice_t *v, int32_t adsr)
{
    uint32_t slot = (uint32_t)(v - t->v);
    if (slot >= NVOICE || !IND_STATE(t - trk,slot).active) {
        v->active = v->gate = 0; v->stage = 0; v->env = 0; return 0;
    }
    if (v->stage == 4u) return adsr;
    v->env = 1 << 24;
    return 32767;
}
/* Noise spectral profiles, not note frequencies. The last two columns
 * describe one-shot envelope length in milliseconds and initial attack.
 * Narrow noisy whistle/screech sweeps intentionally never settle on a
 * fixed musical pitch; ENGINE and MOTOR pulse irregular noise, not tones. */
static const uint16_t IND_PROFILE[12][5] = {
    {130,2100,11400,440,105}, /* CLANG: existing dense metal impact */
    {350,1150, 8200,260,127}, /* ANVIL: existing heavy hammer impact */
    {110,3600,18800,580, 95}, /* METAL: bright sheet of rattling fragments */
    {120,4300,15900,520, 77}, /* SCRAPE: existing rough drawn metal */
    { 90,1200,10600,600, 36}, /* WHISTLE: swept narrow noisy jet */
    { 90,4600,20000,510, 97}, /* SCREECH: fractured high friction squeal */
    {140,5400,21500,450, 85}, /* BUZZ: abrasive erratic electrical buzz */
    {320,2700,24800,710,127}, /* LIGHTNING: snap / thunder roll */
    {360,1800, 8800,950, 77}, /* ENGINE: slow uneven mechanical chug */
    { 85,3200,17000,850, 50}, /* WHOOSH: existing air sweep */
    {210,3600,13400,880, 92}, /* MOTOR: fast rattling rotary air */
    {520,1700,16300,1020,127} /* EXPLOSION: broad blast / turbulent tail */
};
/* A hash-like, jittered gating function. The periodic *envelope* is fast
 * for BUZZ and MOTOR but no oscillator/fixed pitched carrier is generated. */
static int32_t ind_gate(uint32_t age, int32_t rate, int32_t shape, uint32_t rng)
{
    uint32_t period = (uint32_t)clamp(rate, 120, 9000);
    uint32_t phase = (age + ((rng >> 22) & 31u)) % period;
    uint32_t duty = (uint32_t)clamp(shape, 15, 235);
    return phase*256u<duty*period?256:18; /* exact integer inequality */
}

static const preset_t IND_PRESETS[] = {
    {"BADIOU-1",{64,64,78,86,70,85,80,64},{0,127,127,127},0,TAG(DRUM)},
    {"BADIOU-2",{50,93,95,72,97,96,65,83},{0,127,127,127},0,TAG(DRUM)},
    {"BADIOU-3",{93,38,62,110,115,107,116,61},{0,127,127,127},0,TAG(DRUM)}
};
/* Retired identity sentinel for shared code pending UI cleanup. */
static const engine_t ENG_DRUMIND = {0};
