/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Misha Mashina
 * Adapted UI hooks: Copyright (C) 2026 Leo Kuroshita (@kurogedelic),
 * Hügelton Instruments.
 * MATRIX user sounds. No inherited UPB1 records, sidecars or flash writes.
 */
static mxs_directory user_sounds __attribute__((section(".pool")));

static int up_used(uint32_t k) {return mxs_used(&user_sounds,k);}
static int up_compatible(uint32_t k)
{
    return up_used(k) && mxs_validate(user_sounds.record[k].b,MXS_BYTES)==MXP_OK;
}
static uint32_t up_engine(uint32_t k) {(void)k;return ENGI_MATRIX;}
static void up_name(uint32_t k,char *b)
{
    unsigned i=0;
    if(up_used(k)) {
        const uint8_t *n=user_sounds.record[k].b+MXS_NAME;
        for(;i<MXP_NAME_LEN && n[i];++i) b[i]=(char)(n[i]>='a' && n[i]<='z'?n[i]-32:n[i]);
    }
    b[i]=0;
}
static void up_slot_label(char *b,uint32_t k)
{
    b[0]='U'; b[1]=(char)('0'+(k+1u)/10u); b[2]=(char)('0'+(k+1u)%10u); b[3]=0;
}
static void up_auto_name(char *b,uint32_t e,uint32_t k)
{
    (void)e;
    char l[4]; up_slot_label(l,k);
    str_cpy(b,"MATRIX ",8); str_cpy(b+7,l+1,3);
}
static uint32_t up_count(void)
{
    uint32_t n=0;
    for(unsigned k=0;k<UP_SLOTS;++k) n+=up_used(k);
    return n;
}
static uint32_t up_nth(uint32_t n)
{
    for(unsigned k=0;k<UP_SLOTS;++k) if(up_used(k) && !n--) return k;
    return 0;
}
static uint32_t up_rank(uint32_t slot)
{
    uint32_t n=0;
    for(unsigned k=0;k<slot && k<UP_SLOTS;++k) n+=up_used(k);
    return n;
}
/* Sounds are not pattern records. Retain inert UI hooks until the old
 * sequencer pattern browser is removed. */
static int up_has_pat(uint32_t k) {(void)k;return 0;}
static uint32_t up_pat_count(void) {return 0;}
static uint32_t up_pat_nth(uint32_t n) {(void)n;return 0;}
static uint32_t up_pat_rank(uint32_t k) {(void)k;return 0;}
static void up_pat_load(track_t *t,uint32_t k) {(void)t;(void)k;}

static void up_detach(uint32_t slot)
{
    for(unsigned k=0;k<NTRK;++k) if(trk[k].user==slot+1u) {
        trk[k].user=0; trk[k].preset=MXP_PRESET_NONE;
    }
}
static int up_load(uint32_t k)
{
    if(!up_used(k)) {ui_message("EMPTY SLOT");return 1;}
    const mx_sound *p=&user_sounds.record[k];
    int status=mxs_validate(p->b,MXS_BYTES);
    if(status!=MXP_OK) {
        ui_message(status==MXP_BANK_MISMATCH?"BANKS DO NOT MATCH":"INVALID SOUND");
        return 2;
    }
    unsigned track=song.sel;
    track_t *t=&trk[track];
    uint32_t f=motion_guard();
#if FELUCCA_DUAL_CORE
    fm1_mc_park();
#endif
    load_begin(t,LOAD_SOUND);
    midi_silence_track(track);
    memset(t->v,0,sizeof t->v); t->xf_on=0;
    for(unsigned j=0;j<27;++j) if(kb_trk[j]==track) {kb_note[j]=KB_SILENT;kb_on[j]=kb_sn[j]=0;}
    mxs_apply_validated(t,p);
    t->user=(uint8_t)(k+1u); t->preset=MXP_PRESET_NONE;
    load_end(t); motion_unguard(f);
    sync_reload=1; ui.force=1;
    return 0;
}
static int up_ui_named(uint32_t op,uint32_t k,const char *name)
{
    if(k>=UP_SLOTS || op>3u) return 1;
    if(op!=2u && !up_used(k)) {ui_message("EMPTY SLOT");return 1;}
    if(op==0u) {
        int rc=up_load(k);
        if(!rc) ui_message("SOUND LOADED");
        return rc;
    }
    if(transport_busy()) {ui_message("STOP TO SAVE");return 2;}
    char b[MXP_NAME_LEN+1];
    if(!name || !name[0]) {up_auto_name(b,ENGI_MATRIX,k);name=b;}
    int ok;
    if(op==1u) {
        ok=mxs_clear(&user_sounds,k);
        if(ok) {up_detach(k);favorite_set(NENGINES,k,0);}
    } else if(op==3u) {
        ok=mxs_rename(&user_sounds,k,name);
    } else {
        mx_sound p;
        ok=mxs_capture(&p,TSEL,name) && mxs_save(&user_sounds,k,&p);
        if(ok) {up_detach(k);TSEL->user=(uint8_t)(k+1u);TSEL->preset=MXP_PRESET_NONE;}
    }
    if(!ok) {ui_message("INVALID SOUND");return 2;}
    ++up_gen;ui.force=1;
    ui_message(op==1u?"SOUND CLEARED":op==3u?"RENAMED IN RAM":"SAVED IN RAM");
    return 0;
}
static void up_ui(uint32_t op,uint32_t k) {(void)up_ui_named(op,k,0);}
