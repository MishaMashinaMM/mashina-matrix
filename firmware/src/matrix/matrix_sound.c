/* SPDX-License-Identifier: GPL-3.0-only
 * MXS2: fixed individual MATRIX sound record. No C struct serialization,
 * engine aliases, patterns or performance-specific routing.
 */
static const uint8_t mxs_ids[] = {
    P_E0,P_E1,P_E2,P_E3,P_E4,P_E5,P_E6,P_E7,P_LN8,P_LN9,P_LN10,P_LN11,
    P_ATK,P_DEC,P_SUS,P_REL,P_ED_FLT,P_ED_PIT,P_ED_SHP,P_ELOOP,
    P_LRATE,P_LWAVE,P_LPHASE,P_LFADE,P_LD_PIT,P_LD_FLT,P_LD_SHP,P_LD_AMP,
    P_DIST,P_CHOR,P_DLY,P_REV,P_DTYPE,P_DTONE,P_VOICE,P_GLIDE,
    P_GLMODE,P_PRIO,P_ALLOC,P_DETUNE,
    P_M1SRC,P_M1DST,P_M1AMT,P_M2SRC,P_M2DST,P_M2AMT,
    P_M3SRC,P_M3DST,P_M3AMT,P_M4SRC,P_M4DST,P_M4AMT,
    P_MSLEN,P_MSDIV,P_MSSLW,
    P_MS0,P_MS0+1,P_MS0+2,P_MS0+3,P_MS0+4,P_MS0+5,P_MS0+6,P_MS0+7,
    P_MS0+8,P_MS0+9,P_MS0+10,P_MS0+11,P_MS0+12,P_MS0+13,P_MS0+14,P_MS15,
    P_FTYPE,P_FCUT,P_FRES,P_MORPH,P_DRIFT,
    P_MX_A_PATH,P_MX_A_RATE,P_MX_A_X,P_MX_A_Y,P_MX_A_MODE,P_MX_A_PHASE,P_MX_A_ROT,P_MX_A_SEED,
    P_MX_B_PATH,P_MX_B_RATE,P_MX_B_X,P_MX_B_Y,P_MX_B_MODE,P_MX_B_PHASE,P_MX_B_ROT,P_MX_B_SEED
};
enum { MXS_NAME=8, MXS_BANKS=MXS_NAME+MXP_NAME_LEN,
       MXS_PARAM=MXS_BANKS+16, MXS_CRC=MXS_PARAM+NELEM(mxs_ids),
       MXS_BYTES=MXS_CRC+4, MXS_SLOTS=32 };
_Static_assert(MXS_BYTES==132 && MXS_SLOTS==UP_SLOTS && MATRIX_BANK_SLOTS==8,"MXS2 format constants");
typedef struct { uint8_t b[MXS_BYTES]; } mx_sound;
typedef struct { mx_sound record[MXS_SLOTS]; uint32_t used; } mxs_directory;

static void mxs_seal(mx_sound *p)
{
    mxp_put32(p->b+MXS_CRC,~mx_crc_update(0xffffffffu,p->b,MXS_CRC));
}
static int mxs_validate_with(const void *bytes,size_t length,
                             const uint32_t *sizes,const uint32_t *crcs)
{
    if(!bytes || length!=MXS_BYTES) return MXP_BAD;
    const uint8_t *b=bytes;
    if(memcmp(b,"MXS2",4) || mx_read32(b+4)!=MXS_BYTES ||
       mx_read32(b+MXS_CRC)!=~mx_crc_update(0xffffffffu,b,MXS_CRC) ||
       !b[MXS_NAME] || !mxp_name_valid(b+MXS_NAME)) return MXP_BAD;
    for(unsigned i=0;i<NELEM(mxs_ids);++i)
        if(!mxp_check_value(b[MXS_PARAM+i],track_desc(&trk[0],mxs_ids[i]))) return MXP_BAD;
    int mismatch=0;
    for(unsigned i=0;i<2;++i) {
        unsigned slot=b[MXS_PARAM+i]; /* E0/E1: oscillator A/B bank, min=0 */
        const uint8_t *r=b+MXS_BANKS+8*i;
        uint32_t size=mx_read32(r),crc=mx_read32(r+4);
        if(slot>=MATRIX_BANK_SLOTS || (!size && crc) ||
           (size && (size<MX_HEADER_BYTES || size>MX_HEADER_BYTES+MX_MAX_PAYLOAD))) return MXP_BAD;
        if(i && slot==b[MXS_PARAM] && memcmp(r,b+MXS_BANKS,8)) return MXP_BAD;
        if(size!=sizes[slot] || crc!=crcs[slot]) mismatch=1;
    }
    return mismatch?MXP_BANK_MISMATCH:MXP_OK;
}
static int mxs_validate(const void *bytes,size_t length)
{
    return mxs_validate_with(bytes,length,matrix_bank_sizes,matrix_bank_crcs);
}
static int mxs_capture(mx_sound *p,track_t *t,const char *name)
{
    uint8_t *b=p->b;
    memset(b,0,MXS_BYTES);
    memcpy(b,"MXS2",4); mxp_put32(b+4,MXS_BYTES);
    if(name) for(unsigned i=0;i<MXP_NAME_LEN && name[i];++i) b[MXS_NAME+i]=(uint8_t)name[i];
    uint32_t f=motion_guard();
    int ok=1;
    for(unsigned i=0;i<NELEM(mxs_ids);++i) {
        unsigned id=mxs_ids[i];
        ok &= mxp_encode_value(b+MXS_PARAM+i,track_desc(t,id),motion_base_value(t,id));
    }
    for(unsigned i=0;i<2;++i) {
        unsigned slot=b[MXS_PARAM+i];
        if(slot>=MATRIX_BANK_SLOTS) {ok=0;continue;}
        mxp_put32(b+MXS_BANKS+8*i,matrix_bank_sizes[slot]);
        mxp_put32(b+MXS_BANKS+8*i+4,matrix_bank_crcs[slot]);
    }
    motion_unguard(f);
    mxs_seal(p);
    if(!ok || mxs_validate(b,MXS_BYTES)!=MXP_OK) {b[0]=0;return 0;}
    return 1;
}
/* Caller validates and quiesces the selected track. */
static void mxs_apply_validated(track_t *t,const mx_sound *p)
{
    for(unsigned i=0;i<NELEM(mxs_ids);++i) {
        unsigned id=mxs_ids[i];
        t->p[id]=mxp_value(p->b[MXS_PARAM+i],track_desc(t,id));
    }
}
static int mxs_used(const mxs_directory *s,unsigned slot)
{
    return slot<MXS_SLOTS && !!(s->used&(1u<<slot));
}
static int mxs_save(mxs_directory *s,unsigned slot,const mx_sound *p)
{
    if(slot>=MXS_SLOTS || mxs_validate(p->b,MXS_BYTES)!=MXP_OK) return 0;
    s->record[slot]=*p; s->used|=1u<<slot;
    return 1;
}
static int mxs_clear(mxs_directory *s,unsigned slot)
{
    if(!mxs_used(s,slot)) return 0;
    memset(&s->record[slot],0,sizeof s->record[slot]); s->used&=~(1u<<slot);
    return 1;
}
static int mxs_rename(mxs_directory *s,unsigned slot,const char *name)
{
    if(!mxs_used(s,slot) || !name || !name[0]) return 0;
    mx_sound *p=&s->record[slot];
    if(mxs_validate(p->b,MXS_BYTES)==MXP_BAD) return 0;
    uint8_t n[MXP_NAME_LEN]={0};
    for(unsigned i=0;i<MXP_NAME_LEN && name[i];++i) n[i]=(uint8_t)name[i];
    if(!mxp_name_valid(n)) return 0;
    memcpy(p->b+MXS_NAME,n,MXP_NAME_LEN); mxs_seal(p);
    return 1;
}
