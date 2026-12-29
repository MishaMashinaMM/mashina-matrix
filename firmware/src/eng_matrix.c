/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Misha Mashina
 * MATRIX development engine: existing MASHINA voices, envelopes, filter,
 * modulation and mixer, plus the independent matrix oscillator core.
 * No firmware storage writes or USB calls. Unity build, after dsp/analog.
 */
#include "matrix/matrix.c"
#include "matrix/matrix_store.c"
#include "matrix/matrix_motion.c"

#define MATRIX_BANK_SLOTS MX_STORE_SLOTS
typedef struct { const void *bytes; size_t length; } matrix_blob;
static mx_bank matrix_banks[MATRIX_BANK_SLOTS];
static uint8_t matrix_banks_bound;
/* Content identity cached only at the quiesced bind boundary. */
static uint32_t matrix_bank_sizes[MATRIX_BANK_SLOTS], matrix_bank_crcs[MATRIX_BANK_SLOTS];

/* Validate the entire set before publication. A runtime identical-content
 * rebind is permitted only at the acknowledged storage-pause boundary. */
static int matrix_publish_banks(const matrix_blob *blobs, unsigned count, int same)
{
    mx_bank checked[MATRIX_BANK_SLOTS] = {{0}};
    if (matrix_banks_bound != !!same || !blobs || !count || count > MATRIX_BANK_SLOTS)
        return 0;
    for (unsigned i = 0; i < count; ++i) {
        if (!blobs[i].bytes && !blobs[i].length) continue;
        if (!mx_bank_open(&checked[i], blobs[i].bytes, blobs[i].length)) return 0;
    }
    unsigned active = 0;
    for (unsigned i = 0; i < count; ++i) active += checked[i].payload != 0;
    if (!active) return 0;
    if (same==1) for (unsigned i=0;i<MATRIX_BANK_SLOTS;++i) {
        uint32_t n=checked[i].payload?(uint32_t)blobs[i].length:0;
        if(n!=matrix_bank_sizes[i])return 0;
        if(n && (~mx_crc_update(UINT32_MAX,blobs[i].bytes,n)!=matrix_bank_crcs[i] ||
                 memcmp(blobs[i].bytes,matrix_banks[i].payload-MX_HEADER_BYTES,n)))return 0;
    }
    for (unsigned i = 0; i < MATRIX_BANK_SLOTS; ++i) {
        matrix_banks[i] = checked[i];
        matrix_bank_sizes[i] = checked[i].payload ? (uint32_t)blobs[i].length : 0;
        matrix_bank_crcs[i] = checked[i].payload ?
            ~mx_crc_update(0xffffffffu, blobs[i].bytes, blobs[i].length) : 0;
    }
    matrix_banks_bound = 1;
    return 1;
}

static int matrix_bind_banks(const matrix_blob *blobs, unsigned count)
{
    return matrix_publish_banks(blobs,count,0);
}
static int matrix_rebind_same(const matrix_blob *blobs, unsigned count)
{
    return matrix_publish_banks(blobs,count,1);
}

/* A different bank set may be published only by the fully verified,
 * quiesced whole-archive restore coordinator. Never read old XIP views. */
static int matrix_rebind_restore(const matrix_blob *blobs,unsigned count)
{
    return matrix_publish_banks(blobs,count,2);
}

/* First target preview: resident banks live in the ordinary application
 * image, not any guessed flash sector. Bind before audio/USB startup. */
#if defined(MATRIX_FREESTANDING) || defined(MASHINA_MATRIX_FACTORY_PREVIEW)
#include "matrix_factory.h"
static int matrix_bind_factory(void)
{
    const matrix_blob blobs[] = {
        {matrix_factory_additive, sizeof matrix_factory_additive},
        {matrix_factory_fm, sizeof matrix_factory_fm},
        {matrix_factory_formant, sizeof matrix_factory_formant}
    };
    return matrix_bind_banks(blobs, sizeof blobs / sizeof blobs[0]);
}
#endif

/* Mount verified resident bytes at a startup/quiesced lifetime boundary.
 * No file handle, USB pointer or mutable storage is retained by the DSP. */
static int matrix_bind_resident(const mx_storage *store)
{
    mx_snapshot snap;
    if (matrix_banks_bound || mx_store_mount(store,&snap)!=MX_STORE_OK) return 0;
    matrix_blob blobs[MATRIX_BANK_SLOTS]={{0}};
    for (unsigned i=0;i<MATRIX_BANK_SLOTS;++i) {
        uint32_t size=0;
        const uint8_t *bytes=mx_store_view(store,&snap,i,&size);
        if (snap.slots[i].size && (!bytes || size!=snap.slots[i].size)) return 0;
        blobs[i]=(matrix_blob){bytes,size};
    }
    return matrix_bind_banks(blobs,MATRIX_BANK_SLOTS);
}

static const mx_bank *matrix_get_bank(unsigned slot)
{
    return matrix_banks_bound && slot < MATRIX_BANK_SLOTS ? &matrix_banks[slot] : 0;
}

/* 0..127 -> exact Q15 axis endpoints; SHAPE is centered Q8; Y movement
 * also accepts the parent MORPH slew and signed Y MOD scaling. */
static uint16_t matrix_axis(int32_t q8)
{
    return (uint16_t)((uint32_t)clamp(q8, 0, 127*256) * 128u / 127u);
}
static uint16_t matrix_param_axis(int32_t p)
{
    return matrix_axis(clamp(p, 0, 127) * 256);
}
#define MX_PACK_BASE 32769
static inline int32_t mx_pack_axes(uint16_t x, uint16_t y)
{
    return x + (int32_t)y * MX_PACK_BASE;
}

/* v->s[0..1]: shared filter state; v->s[4..5]: previous coordinates,
 * s[6]: previous oscillator mix, s[7]: previous banks + initialized flag.
 * Keep the corresponding state on an active retrigger, just like ANALOG. */
static void matrix_note_on(track_t *t, voice_t *v)
{
    (void)t;
    v->ph[1] = v->ph[0] + 0x40000000u;
    v->s[0] = v->s[1] = v->s[2] = v->s[3] = v->s[4] = v->s[5] = v->s[6] = v->s[7] = 0;
}

typedef struct {
    mx_block cur, prev;
    mx_osc osc;
    uint16_t x0, y0, x1, y1;
    uint8_t changing, switching;
} matrix_lane;

static void matrix_lane_prepare(matrix_lane *lane, uint32_t phase, uint32_t inc,
                                unsigned bank, unsigned prev_bank,
                                int32_t prev_axes, uint16_t x, uint16_t y)
{
    lane->osc.phase = phase;
    lane->x0 = (uint16_t)(prev_axes % MX_PACK_BASE);
    lane->y0 = (uint16_t)(prev_axes / MX_PACK_BASE);
    lane->x1 = x; lane->y1 = y;
    lane->changing = lane->x0 != x || lane->y0 != y;
    lane->switching = bank != prev_bank;
    mx_block_prepare(&lane->cur, matrix_get_bank(bank), lane->x0, lane->y0, inc);
    if (lane->switching)
        mx_block_prepare(&lane->prev, matrix_get_bank(prev_bank), lane->x0, lane->y0, inc);
}

static inline int32_t matrix_lane_tick(matrix_lane *lane, unsigned f)
{
    if (lane->changing) {
        uint16_t x = (uint16_t)mx_lerp(lane->x0, lane->x1, f);
        uint16_t y = (uint16_t)mx_lerp(lane->y0, lane->y1, f);
        mx_block_seek(&lane->cur, x, y);
        if (lane->switching) mx_block_seek(&lane->prev, x, y);
    }
    uint32_t phase = lane->osc.phase;
    int32_t sample = mx_osc_tick(&lane->osc, &lane->cur);
    if (lane->switching && f != MX_ONE)
        sample = mx_lerp(mx_sample_at(&lane->prev, phase), sample, f);
    return sample;
}

static void matrix_render(track_t *t, voice_t *v, int32_t *out,
                          uint32_t n, const vmod_t *m)
{
    if (!n) return;
    const int16_t *p = t->p;
    int32_t shape = clamp(m->shape - (64 * 256), -(127 * 256), 127 * 256);
    int32_t ymod = (shape * clamp(p[P_LN11], -64, 63)) / 64 + t->mo_cur;
    int32_t ma[2],mb[2];
    matrix_motion_voice(t,v,0,ma); matrix_motion_voice(t,v,1,mb);
    uint16_t ax = matrix_axis(clamp(p[P_E6],0,127)*256 + shape + ma[0]);
    uint16_t ay = matrix_axis(clamp(p[P_E7],0,127)*256 + ymod + ma[1]);
    uint16_t bx = matrix_axis(clamp(p[P_LN8],0,127)*256 + shape + mb[0]);
    uint16_t by = matrix_axis(clamp(p[P_LN9],0,127)*256 + ymod + mb[1]);
    unsigned a = (unsigned)clamp(p[P_E0],0,MATRIX_BANK_SLOTS-1);
    unsigned b = (unsigned)clamp(p[P_E1],0,MATRIX_BANK_SLOTS-1);
    uint16_t mix = matrix_param_axis(p[P_E2]);
    uint32_t inc_a = m->inc;
    int32_t det = clamp(p[P_E3], 0, 127), interval = clamp(p[P_LN10],-24,24);
    uint32_t inc_b = det || interval ? cents_inc(m->pitch16 + interval*16, det, m->fine) : inc_a;
    if (!(v->s[7] & 256)) {
        v->s[4] = mx_pack_axes(ax,ay); v->s[5] = mx_pack_axes(bx,by);
        v->s[6] = mix; v->s[7] = (int32_t)(256u | a | (b << 4));
    }
    unsigned old_a = (unsigned)v->s[7] & 15u, old_b = ((unsigned)v->s[7] >> 4) & 15u;
    uint16_t old_mix = (uint16_t)v->s[6];
    matrix_lane la, lb;
    matrix_lane_prepare(&la,v->ph[0],inc_a,a,old_a,v->s[4],ax,ay);
    matrix_lane_prepare(&lb,v->ph[1],inc_b,b,old_b,v->s[5],bx,by);
    int32_t cut = clamp(p[P_E4],0,127)*256 + m->cutoff + (v->pitch16-60*16)*4;
    int32_t res = clamp(p[P_E5],0,127), kd = 8192 - res*7600/127;
    uint32_t ft = (uint32_t)p[P_FTYPE] & 3u;
    int32_t ic1=v->s[0], ic2=v->s[1];
    tsvf_t flt;
    tsvf_coef_cached(&flt,cut,res);
    /* One-block control ramps, no extra allocation/state per voice. On a
     * bank change use the OLD and NEW immutable bank for a short crossfade. */
    unsigned changing = la.changing || lb.changing || la.switching || lb.switching || old_mix != mix;
    unsigned df = MX_ONE / n, accum = 0;
    for (uint32_t i=0;i<n;++i) {
        unsigned f = MX_ONE;
        if (changing) {
            accum += df;
            f = i+1u == n ? MX_ONE : accum;
        }
        unsigned w = (unsigned)mx_lerp(old_mix,mix,f);
        int32_t u = 0, z = 0;
        if (w != MX_ONE) u = matrix_lane_tick(&la,f);
        else la.osc.phase += inc_a;
        if (w) z = matrix_lane_tick(&lb,f);
        else lb.osc.phase += inc_b;
        int32_t s = mx_lerp(u,z,w);
        /* PCM16 full scale, same filter headroom and output convention
         * as ANALOG; comb itself runs once in the parent track_post. */
        int32_t filtered = soft_knee(svf_mode(&flt,s/2,&ic1,&ic2,ft,kd),16000)*2;
        out[i] += voice_amp(filtered,m,i);
    }
    v->ph[0]=la.osc.phase; v->ph[1]=lb.osc.phase;
    v->s[0]=ic1; v->s[1]=ic2;
    v->s[4]=mx_pack_axes(ax,ay); v->s[5]=mx_pack_axes(bx,by);
    v->s[6]=mix; v->s[7]=(int32_t)(256u | a | (b<<4));
#if MASHINA_RENDER_EXPERIMENT
    v->vjit = 0; /* FULL only until reduced-rate dispatch is measured. */
#endif
}

/* The slot numbers in these native presets refer to startup binding:
 * slot 0 ADDITIVE, slot 1 FM, slot 2 FORMANT. Missing banks are silent. */
static const preset_t MATRIX_PRESETS[] = {
    {"SPECTRAL", {0,1,35,8,100,16,30,48}, {5,50,100,48}, 12, TAG(PAD), FX(0,0,0,0), PAT(0)},
    {"METALLIC", {1,0,20,11,110,32,82,75}, {0,56,75,32}, 14, TAG(LEAD), FX(0,0,0,0), PAT(0)},
    {"VOX",      {2,1,32,5,112,14,60,36}, {22,64,108,60}, 5, TAG(VOX), FX(0,0,0,0), PAT(0)},
    {"LOW WIRE", {0,1,24,3,64,36,55,48}, {0,58,105,24}, 20, TAG(BASS), FX(0,0,0,0), PAT(0)},
    {"ORBITAL",  {0,2,60,7,106,20,64,64}, {42,60,110,64}, 8, TAG(PAD), FX(0,0,0,0), PAT(0)},
    {"WANDER",   {1,1,70,2,112,12,64,64}, {3,55,100,42}, 6, TAG(LEAD), FX(0,0,0,0), PAT(0)},
};
static const int8_t MATRIX_EXTRA_PRESETS[][4] = {
    {84,24,0,16}, {26,76,7,0}, {34,92,0,-16}, {40,17,-12,8},
    {64,64,0,0}, {64,64,0,0}
};
static void matrix_preset_extra(track_t *t, unsigned preset)
{
    for (unsigned i=0;i<4;++i)
        t->p[P_LN8+i] = MATRIX_EXTRA_PRESETS[preset % NELEM(MATRIX_EXTRA_PRESETS)][i];
    /* Reset the complete path configuration when selecting any factory sound.
     * Two additional presets expose both free and note-triggered motion. */
    static const int16_t off[MXM_PARAMS]={0,40,100,100,0,0,0,0};
    static const int16_t examples[2][2][MXM_PARAMS]={
        {{MX_PATH_ORBIT,36,110,95,0,0,0,0},{MX_PATH_FIG8,46,105,95,0,32,12,0}},
        {{MX_PATH_WANDER,-3,127,127,0,0,0,17},{MX_PATH_ZIGZAG,-5,82,108,1,0,0,0}}
    };
    for(unsigned lane=0;lane<2;++lane)
        memcpy(t->p+matrix_motion_id(lane),preset>=4 && preset<6?examples[preset-4][lane]:off,sizeof off);
}
static const param_desc_t MATRIX_EXTRA[4] = {
    {"B X", F_PCT, 0,127,64,0,0}, {"B Y", F_PCT,0,127,64,0,0},
    {"INTERVAL",F_SEMI,-24,24,0,0,0}, {"Y MOD",F_BIPCT,-64,63,0,0,0}
};
static const engine_t ENG_MATRIX = {
    .name = "MATRIX", .page_title = {"BANKS", "XY MORPH"},
    .edit = {
        {"BANK A",F_INT,0,MATRIX_BANK_SLOTS-1,0,0,0},
        {"BANK B",F_INT,0,MATRIX_BANK_SLOTS-1,1,0,0},
        {"MIX",F_PCT,0,127,35,0,0}, {"DETUNE",F_INT,0,127,8,0,"ct"},
        {"CUT",F_CUTOFF,0,127,100,0,0}, {"RES",F_PCT,0,127,16,0,0},
        {"A X",F_PCT,0,127,30,0,0}, {"A Y",F_PCT,0,127,48,0,0},
    },
    .presets = MATRIX_PRESETS, .npresets = NELEM(MATRIX_PRESETS),
    .note_on = matrix_note_on, .render = matrix_render,
    .knob = {P_E6,P_E7,P_LN8,P_LN9},
    .keep = 0xf3u, /* filter state + four control state slots */
};
