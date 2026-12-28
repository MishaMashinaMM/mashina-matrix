/* SPDX-License-Identifier: GPL-3.0-only
 * MXM1: independent, bank- and oscillator-neutral named motion preset.
 * Canonical 32 bytes: magic, size, name[12], eight descriptor-relative
 * parameters, CRC32. No transport phase, pointer, bank or synth state. */
enum { MXM_NAME=8, MXM_PARAM=MXM_NAME+MXP_NAME_LEN,
       MXM_CRC=MXM_PARAM+MXM_PARAMS, MXM_BYTES=MXM_CRC+4, MXM_SLOTS=8 };
_Static_assert(MXM_BYTES==32,"MXM1 size");
typedef struct { uint8_t b[MXM_BYTES]; } mx_motion_preset;
typedef struct { mx_motion_preset record[MXM_SLOTS]; } mxm_directory;
static mxm_directory matrix_motion_library;
static int mxm_validate(const void *bytes,size_t length)
{
    if(!bytes || length!=MXM_BYTES) return 0;
    const uint8_t *b=bytes;
    if(memcmp(b,"MXM1",4) || mx_read32(b+4)!=MXM_BYTES ||
       !b[MXM_NAME] || !mxp_name_valid(b+MXM_NAME) ||
       mx_read32(b+MXM_CRC)!=~mx_crc_update(0xffffffffu,b,MXM_CRC)) return 0;
    for(unsigned i=0;i<MXM_PARAMS;++i)
        if(!mxp_check_value(b[MXM_PARAM+i],&TP[P_MX_A_PATH+i])) return 0;
    return 1;
}
static int mxm_capture(mx_motion_preset *r,track_t *t,unsigned lane,const char *name)
{
    if(!r || !t || lane>=2 || !name || !name[0]) return 0;
    memset(r,0,sizeof *r);
    memcpy(r->b,"MXM1",4); mxp_put32(r->b+4,MXM_BYTES);
    for(unsigned i=0;i<MXP_NAME_LEN && name[i];++i) r->b[MXM_NAME+i]=(uint8_t)name[i];
    int ok=1; uint32_t f=motion_guard(); unsigned id=matrix_motion_id(lane);
    for(unsigned i=0;i<MXM_PARAMS;++i)
        ok &= mxp_encode_value(r->b+MXM_PARAM+i,&TP[id+i],t->p[id+i]);
    motion_unguard(f);
    mxp_put32(r->b+MXM_CRC,~mx_crc_update(0xffffffffu,r->b,MXM_CRC));
    if(!ok || !mxm_validate(r->b,MXM_BYTES)) { r->b[0]=0; return 0; }
    return 1;
}
static int mxm_apply(track_t *t,unsigned lane,const mx_motion_preset *r)
{
    if(!t || lane>=2 || !r || !mxm_validate(r->b,MXM_BYTES)) return 0;
    unsigned id=matrix_motion_id(lane);
    uint32_t f=motion_guard();
    for(unsigned i=0;i<MXM_PARAMS;++i)
        t->p[id+i]=mxp_value(r->b[MXM_PARAM+i],&TP[id+i]);
    motion_unguard(f);
    return 1;
}
static int mxm_used(const mxm_directory *d,unsigned slot)
{
    return slot<MXM_SLOTS && mxm_validate(d->record[slot].b,MXM_BYTES);
}
static int mxm_save(mxm_directory *d,unsigned slot,track_t *t,unsigned lane,const char *name)
{
    mx_motion_preset r;
    if(slot>=MXM_SLOTS || !mxm_capture(&r,t,lane,name)) return 0;
    d->record[slot]=r;
    return 1;
}
static int mxm_load(const mxm_directory *d,unsigned slot,track_t *t,unsigned lane)
{
    return slot<MXM_SLOTS && mxm_apply(t,lane,&d->record[slot]);
}
