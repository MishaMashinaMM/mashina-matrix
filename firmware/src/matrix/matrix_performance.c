/* SPDX-License-Identifier: GPL-3.0-only
 * MATRIX MXP2 performance records. Unity module after params, voice and MIDI.
 * Fixed v1 field order, explicit bytes (no persisted C structs, engine IDs,
 * legacy project data, or pointers). Caller owns quiescing audio at restore.
 */
static const uint8_t mxp_track_ids[] = {
    P_LEVEL,P_ATK,P_DEC,P_SUS,P_REL,P_ED_FLT,P_ED_PIT,P_ED_SHP,P_ELOOP,
    P_LRATE,P_LWAVE,P_LPHASE,P_LFADE,P_LD_PIT,P_LD_FLT,P_LD_SHP,P_LD_AMP,
    P_AMODE,P_ARATE,P_AOCT,P_AGATE,P_ASWING,P_APROB,P_AHOLD,P_AORDER,
    P_ROOT,P_SCALE,P_QUANT,P_TRANS,P_CHRD,P_CVOI,P_CSTR,
    P_DIST,P_CHOR,P_DLY,P_REV,P_DTYPE,P_DTONE,P_VOICE,P_GLIDE,P_PAN,P_MUTE,
    P_GLMODE,P_PRIO,P_ALLOC,P_DETUNE,P_APDEP,P_APRATE,P_APWAVE,P_APSYNC,
    P_M1SRC,P_M1DST,P_M1AMT,P_M2SRC,P_M2DST,P_M2AMT,
    P_M3SRC,P_M3DST,P_M3AMT,P_M4SRC,P_M4DST,P_M4AMT,
    P_MSLEN,P_MSDIV,P_MSSLW,
    P_MS0,P_MS0+1,P_MS0+2,P_MS0+3,P_MS0+4,P_MS0+5,P_MS0+6,P_MS0+7,
    P_MS0+8,P_MS0+9,P_MS0+10,P_MS0+11,P_MS0+12,P_MS0+13,P_MS0+14,P_MS15,
    P_FTYPE,P_FCUT,P_FRES,P_MORPH,P_DRIFT,
    P_E0,P_E1,P_E2,P_E3,P_E4,P_E5,P_E6,P_E7,P_LN8,P_LN9,P_LN10,P_LN11,
    P_MX_A_PATH,P_MX_A_RATE,P_MX_A_X,P_MX_A_Y,P_MX_A_MODE,P_MX_A_PHASE,P_MX_A_ROT,P_MX_A_SEED,
    P_MX_B_PATH,P_MX_B_RATE,P_MX_B_X,P_MX_B_Y,P_MX_B_MODE,P_MX_B_PHASE,P_MX_B_ROT,P_MX_B_SEED
};
static const uint8_t mxp_global_ids[] = {
    G_BPM,G_SWING,G_CLOCK,G_TUNE,G_MIDI,G_ROUTE,G_DJF,G_CLIP,G_STRN,
    G_DTIME,G_DFDBK,G_DCOLOR,G_DMIX,G_DTYPE,G_DPING,G_DMOD,G_DPIT,G_DSPRY,G_WIDTH,
    G_RTYPE,G_RSIZE,G_RDAMP,G_RMOD,G_RRATE,G_RPRE,G_RFILT,G_RWIDE,
    G_CRATE,G_CDEPTH,G_CSTER,
    G_SLMODE,G_SLPAT,G_SLRATE,G_SLDEP,G_SLT1,G_SLT1+1,G_SLT1+2,G_SLT1+3,
    G_SLT1+4,G_SLT6,G_SLFX,G_SLPLEN,G_SLPQ,
    G_SLP0,G_SLP0+1,G_SLP0+2,G_SLP0+3,G_SLP0+4,G_SLP0+5,G_SLP0+6,G_SLP0+7,
    G_SLP0+8,G_SLP0+9,G_SLP0+10,G_SLP0+11,G_SLP0+12,G_SLP0+13,G_SLP0+14,G_SLP15
};
enum {
    MXP_NAME=8, MXP_NAME_LEN=12, MXP_SEL=20, MXP_TRACKS=21, MXP_OCT=22,
    MXP_FXQ=23, MXP_EQ=24, MXP_MACRO=28, MXP_BANKS=32,
    MXP_GLOBAL=MXP_BANKS+8*8,
    MXP_TPARAM=NELEM(mxp_track_ids), MXP_GPARAM=NELEM(mxp_global_ids),
    MXP_MIDI=MXP_TPARAM, MXP_TRACK_BYTES=MXP_TPARAM+10,
    MXP_TRACK=MXP_GLOBAL+MXP_GPARAM, MXP_CC=MXP_TRACK+6*MXP_TRACK_BYTES,
    MXP_CC_BYTES=6, MXP_CRC=MXP_CC+1+32*MXP_CC_BYTES, MXP_BYTES=MXP_CRC+4
};
_Static_assert(NTRK==6 && MATRIX_BANK_SLOTS==8 && CM_N==32 && CM_ROW_SIZE==7 && Z_FIELDS==4,
               "MXP2 wire format constants");
_Static_assert(MXP_TPARAM<255 && MXP_BYTES<2048,"MXP2 bounded record");
typedef struct { uint8_t b[MXP_BYTES]; } mx_performance;
enum { MXP_BAD=0, MXP_OK=1, MXP_BANK_MISMATCH=-1 };
#define MXP_PRESET_NONE 255u /* UI provenance only; not serialized */

static unsigned mxp_index(unsigned id)
{
    for (unsigned i=0;i<MXP_TPARAM;++i) if (mxp_track_ids[i]==id) return i;
    return MXP_TPARAM;
}
static void mxp_put32(uint8_t *p,uint32_t x)
{
    for (unsigned i=0;i<4;++i) p[i]=(uint8_t)(x>>(8*i));
}
static void mxp_seal(mx_performance *p)
{
    mxp_put32(p->b+MXP_CRC,~mx_crc_update(0xffffffffu,p->b,MXP_CRC));
}
static int mxp_encode_value(uint8_t *dst,const param_desc_t *d,int16_t value)
{
    if (value<d->min || value>d->max || d->max-d->min>255) return 0;
    *dst=(uint8_t)(value-d->min);
    return 1;
}
static int mxp_check_value(uint8_t v,const param_desc_t *d)
{
    return d->max>=d->min && d->max-d->min<=255 && v<=d->max-d->min;
}
static int16_t mxp_value(uint8_t v,const param_desc_t *d) { return (int16_t)(d->min+v); }
static int mxp_name_valid(const uint8_t *s)
{
    unsigned ended=0;
    for (unsigned i=0;i<MXP_NAME_LEN;++i) {
        if (!s[i]) ended=1;
        else if (ended || s[i]<32 || s[i]>126) return 0;
    }
    return 1;
}
/* Structural/semantic validation first, before comparing resident banks.
 * Exact size, CRC, ranges, all reserved/unused bytes canonical. */
static int mxp_validate_with(const void *bytes,size_t length,
                             const uint32_t *sizes,const uint32_t *crcs)
{
    if (!bytes || length!=MXP_BYTES) return MXP_BAD;
    const uint8_t *b=bytes;
    if (memcmp(b,"MXP2",4) || mx_read32(b+4)!=MXP_BYTES ||
        mx_read32(b+MXP_CRC)!=~mx_crc_update(0xffffffffu,b,MXP_CRC) ||
        !mxp_name_valid(b+MXP_NAME) || (b[MXP_TRACKS]!=4 && b[MXP_TRACKS]!=6) ||
        b[MXP_SEL]>=b[MXP_TRACKS] || b[MXP_OCT]>6 ||
        (b[MXP_FXQ] & (b[MXP_FXQ]>>4)) || b[MXP_EQ]>1) return MXP_BAD;
    for (unsigned i=0;i<3;++i) if(b[MXP_EQ+1+i]>30) return MXP_BAD;
    for (unsigned i=0;i<4;++i) if(b[MXP_MACRO+i]>127) return MXP_BAD;
    for (unsigned i=0;i<MXP_GPARAM;++i)
        if(!mxp_check_value(b[MXP_GLOBAL+i],&GP[mxp_global_ids[i]])) return MXP_BAD;
    unsigned required=0;
    for (unsigned k=0;k<6;++k) {
        const uint8_t *t=b+MXP_TRACK+k*MXP_TRACK_BYTES;
        for (unsigned i=0;i<MXP_TPARAM;++i)
            if(!mxp_check_value(t[i],track_desc(&trk[k],mxp_track_ids[i]))) return MXP_BAD;
        required|=1u<<t[mxp_index(P_E0)] | 1u<<t[mxp_index(P_E1)];
        const uint8_t *m=t+MXP_MIDI;
        if (!m[0] || m[0]>16 || m[1]>72 || m[2]>100 || m[3]>127 ||
            m[4]>50 || m[5]>m[6] || m[6]>127 || !m[7] || m[7]>m[8] ||
            m[8]>127 || m[9]>2 || (k>=3 && m[9])) return MXP_BAD;
    }
    unsigned count=b[MXP_CC];
    if(count>32) return MXP_BAD;
    for(unsigned k=0;k<32;++k) {
        const uint8_t *r=b+MXP_CC+1+k*MXP_CC_BYTES;
        if(k<count) {
            if(r[0]>127 || (r[1]>>4)>=6 || r[2]>=MXP_TPARAM ||
               (r[3]&~7u) || r[4]>127 || r[5]>127) return MXP_BAD;
        } else for(unsigned i=0;i<MXP_CC_BYTES;++i) if(r[i]) return MXP_BAD;
    }
    /* Unused banks are not dependencies; used-but-empty slots remain empty
     * on recall rather than silently introducing a different instrument. */
    int mismatch=0;
    for(unsigned k=0;k<8;++k) {
        const uint8_t *r=b+MXP_BANKS+8*k;
        uint32_t size=mx_read32(r), crc=mx_read32(r+4);
        if(!(required&(1u<<k))) {
            if(size || crc) return MXP_BAD;
        } else {
            if((!size && crc) || (size && (size<MX_HEADER_BYTES ||
               size>MX_HEADER_BYTES+MX_MAX_PAYLOAD))) return MXP_BAD;
            if(size!=sizes[k] || crc!=crcs[k]) mismatch=1;
        }
    }
    return mismatch ? MXP_BANK_MISMATCH : MXP_OK;
}
/* Main-loop snapshot of actual knob/base values, not a factory preset ID.
 * No hardware writes. The output is invalidated on any rejected input. */
static int mxp_validate(const void *bytes,size_t length)
{
    return mxp_validate_with(bytes,length,matrix_bank_sizes,matrix_bank_crcs);
}
static int mxp_capture(mx_performance *p,const char *name)
{
    uint8_t *b=p->b;
    memset(b,0,MXP_BYTES);
    memcpy(b,"MXP2",4); mxp_put32(b+4,MXP_BYTES);
    if(name) for(unsigned i=0;i<MXP_NAME_LEN && name[i];++i) b[MXP_NAME+i]=(uint8_t)name[i];
    uint32_t f=motion_guard();
    int ok=1;
    b[MXP_SEL]=song.sel; b[MXP_TRACKS]=trk_live; b[MXP_OCT]=(uint8_t)(song.octave+3);
    b[MXP_FXQ]=fx_quality_pack(); b[MXP_EQ]=(uint8_t)global_eq_on;
    for(unsigned i=0;i<3;++i) b[MXP_EQ+1+i]=(uint8_t)(global_eq_gain[i]+15);
    memcpy(b+MXP_MACRO,macro_v,4);
    for(unsigned i=0;i<MXP_GPARAM;++i) {
        unsigned id=mxp_global_ids[i];
        ok &= mxp_encode_value(b+MXP_GLOBAL+i,&GP[id],id==G_DJF?motion_djf_value():song.g[id]);
    }
    unsigned required=0;
    for(unsigned k=0;k<6;++k) {
        uint8_t *t=b+MXP_TRACK+k*MXP_TRACK_BYTES;
        for(unsigned i=0;i<MXP_TPARAM;++i) {
            unsigned id=mxp_track_ids[i];
            ok &= mxp_encode_value(t+i,track_desc(&trk[k],id),motion_base_value(&trk[k],id));
        }
        required|=1u<<t[mxp_index(P_E0)] | 1u<<t[mxp_index(P_E1)];
        uint8_t *m=t+MXP_MIDI;
        m[0]=(uint8_t)midi_rx_channel(k); m[1]=(uint8_t)(midi_transpose[k]+36);
        m[2]=(uint8_t)(midi_fine[k]+50); m[3]=midi_fixed_vel[k]; m[4]=track_delay_ms[k];
        memcpy(m+5,midi_zone[k],4); m[9]=midi_live_rx[k];
    }
    for(unsigned k=0;k<8;++k) if(required&(1u<<k)) {
        mxp_put32(b+MXP_BANKS+8*k,matrix_bank_sizes[k]);
        mxp_put32(b+MXP_BANKS+8*k+4,matrix_bank_crcs[k]);
    }
    b[MXP_CC]=cm_count;
    if(cm_count>32) ok=0;
    for(unsigned k=0;k<cm_count && k<32;++k) {
        const uint8_t *r=cm_rows[k]; uint8_t *w=b+MXP_CC+1+k*MXP_CC_BYTES;
        unsigned id=mxp_index(r[3]);
        if(r[2]!=ENGI_MATRIX || id>=MXP_TPARAM) ok=0;
        w[0]=r[0]; w[1]=r[1]; w[2]=(uint8_t)id;
        w[3]=r[4]; w[4]=r[5]; w[5]=r[6];
    }
    motion_unguard(f);
    mxp_seal(p);
    if(!ok || mxp_validate(b,MXP_BYTES)!=MXP_OK) { b[0]=0; return 0; }
    return 1;
}
/* Only for a quiesced, stopped runtime. Future project UI must stop voices,
 * clear/rebase automation and resync panel state around this call.
 * Validation including bank identities precedes every state mutation. */
static void mxp_apply_validated(const uint8_t *b)
{
    song.sel=b[MXP_SEL]; trk_live=b[MXP_TRACKS]; song.octave=(int8_t)(b[MXP_OCT]-3);
    fx_quality_unpack(b[MXP_FXQ]); global_eq_on=b[MXP_EQ];
    for(unsigned i=0;i<3;++i) global_eq_gain[i]=(int16_t)(b[MXP_EQ+1+i]-15);
    memcpy(macro_v,b+MXP_MACRO,4);
    for(unsigned i=0;i<MXP_GPARAM;++i) song.g[mxp_global_ids[i]]=mxp_value(b[MXP_GLOBAL+i],&GP[mxp_global_ids[i]]);
    for(unsigned k=0;k<6;++k) {
        const uint8_t *t=b+MXP_TRACK+k*MXP_TRACK_BYTES;
        for(unsigned i=0;i<MXP_TPARAM;++i) {
            unsigned id=mxp_track_ids[i];
            trk[k].p[id]=mxp_value(t[i],track_desc(&trk[k],id));
        }
        const uint8_t *m=t+MXP_MIDI;
        midi_rx[k]=m[0]; midi_transpose[k]=(int8_t)(m[1]-36); midi_fine[k]=(int8_t)(m[2]-50);
        midi_fixed_vel[k]=m[3]; track_delay_ms[k]=m[4]; memcpy(midi_zone[k],m+5,4);
        midi_live_rx[k]=m[9];
    }
    cm_count=b[MXP_CC]; memset(cm_rows,0,sizeof cm_rows);
    for(unsigned k=0;k<cm_count;++k) {
        const uint8_t *r=b+MXP_CC+1+k*MXP_CC_BYTES; uint8_t *w=cm_rows[k];
        w[0]=r[0]; w[1]=r[1]; w[2]=ENGI_MATRIX; w[3]=mxp_track_ids[r[2]];
        w[4]=r[3]; w[5]=r[4]; w[6]=r[5];
    }
}
/* For callers already in a stopped/quiesced context. */
static int mxp_restore(const void *bytes,size_t length)
{
    int status=mxp_validate(bytes,length);
    if(status==MXP_OK) mxp_apply_validated(bytes);
    return status;
}
