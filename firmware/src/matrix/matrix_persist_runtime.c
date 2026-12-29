/* SPDX-License-Identifier: GPL-3.0-only
 * Private old-chip persistence coordinator. Boot binding and resumable
 * confirmed saves with quiesced, validated identical-bank rebinding.
 */
#include "fm1_matrix_persist.h"
static unsigned matrix_resident_staged,mps_restore_dirty;
static const uint8_t *mps_map(void *ctx,uint32_t off,uint32_t n)
{
    (void)ctx;uint32_t p;
    return mxl_translate(MXL_MAP,off,n,&p)?fm1_xip_ptr(p):0;
}
static int mps_compare(uint32_t off,uint32_t n,const uint8_t *data)
{
    uint8_t raw[32],mapped[32];uint32_t p;
    if(!mxl_translate(MXL_READ,off,n,&p))return -1;
    for(uint32_t i=0;i<n;i+=sizeof raw) {
        uint32_t k=n-i;if(k>sizeof raw)k=sizeof raw;
        if(matrix_probe_raw(0,p+i,raw,k) ||
           matrix_probe_map(0,p+i,mapped,k))return -1;
        for(unsigned j=0;j<k;++j) {
            uint8_t expected=data?data[i+j]:255u;
            if(raw[j]!=expected || mapped[j]!=expected)return -1;
        }
    }
    return 0;
}
static int mps_quiet_ready(void)
{
#if FELUCCA_DUAL_CORE
    return fm1_mc_storage_ready();
#else
    return 1; /* no core 1 dispatch in this build */
#endif
}
static int mps_erase(void *ctx,uint32_t off)
{
    (void)ctx;fm1_wdt_feed();
    if(!mps_quiet_ready() || !mfg_range(mps_mode,MXL_ERASE,off,MXL_SECTOR)) {
        mps_mode=MFG_CLOSED;return -1;
    }
    if(mps_mode==MFG_RESTORE)mps_restore_dirty=1;
    if(mps_mutate(MXL_ERASE,off,MXL_SECTOR,&matrix_probe_diag) ||
       mps_compare(off,MXL_SECTOR,0)) {mps_mode=MFG_CLOSED;return -1;}
    return 0;
}
static int mps_program(void *ctx,uint32_t off,const uint8_t *src,uint32_t n)
{
    (void)ctx;fm1_wdt_feed();
    if(!mps_quiet_ready() || !src || !mfg_range(mps_mode,MXL_PROGRAM,off,n)) {mps_mode=MFG_CLOSED;return -1;}
    memcpy(mps_page,src,n);
    if(mps_mutate(MXL_PROGRAM,off,n,&matrix_probe_diag) ||
       mps_compare(off,n,mps_page)) {mps_mode=MFG_CLOSED;return -1;}
    return 0;
}
static const mxn_storage mps_store={.read=matrix_probe_store_read,.erase=mps_erase,
    .program=mps_program,.map=mps_map,.region_bytes=MXL_END-MXL_BEGIN};
static int mps_read_proven(void)
{
    return matrix_probe_result.status==MXQ_MATCH && matrix_probe_result.jedec==MXL_OLD_JEDEC &&
        matrix_probe_result.checked==2u*MXQ_SAMPLE*((MXL_END-MXL_BEGIN)/MXL_SECTOR);
}
static int mps_stage_boot(void)
{
    mx_restore_workspace *w=&matrix_restore_workspace;
    if(!mps_read_proven() || matrix_probe_result.store!=MX_STORE_OK ||
       mxn_stage(&mps_store,&w->info,&w->state,w->banks)!=MXA_OK)return 0;
    if(!matrix_bind_banks(w->banks,MXA_MAX_BANKS))return 0;
    matrix_resident_staged=1;
    return 1;
}
static int mps_publish_boot(void)
{
    mx_restore_workspace *w=&matrix_restore_workspace;
    if(!matrix_resident_staged)return 0;
    matrix_resident_staged=0;
    if(mxb_publish_runtime(&w->state,&w->info)!=MXA_OK)return -1;
    matrix_resident_loaded=1;return 1;
}
/* Explicit local confirmation, audio/USB/IRQ/core shutdown and fresh
 * physical probe are performed by the main-loop storage-pause coordinator.
 * Initial save has only factory sources; subsequent saves preserve all
 * resident bank extents and may mutate metadata only. */
static mx_status mps_save_confirmed(void)
{
    mx_restore_workspace *w=&matrix_restore_workspace;
    mps_mode=MFG_CLOSED;
    if(!mps_quiet_ready() || !mps_read_proven())return MX_STORE_INVALID;
    unsigned mode=matrix_resident_loaded?MFG_METADATA:MFG_INIT;
    if(mode==MFG_METADATA && matrix_probe_result.store!=MX_STORE_OK)return MX_STORE_INVALID;
    if(mode==MFG_INIT && matrix_probe_result.store!=MX_STORE_EMPTY &&
       matrix_probe_result.store!=MX_STORE_CORRUPT)return MX_STORE_INVALID;
    if(mode==MFG_INIT)for(unsigned i=0;i<MXA_MAX_BANKS;++i)if(mxa_resident(i)) {
        const uint8_t *p=mxa_resident(i);
        if(p!=matrix_factory_additive && p!=matrix_factory_fm && p!=matrix_factory_formant)
            return MX_STORE_INVALID;
    }
    if(mxb_prepare_runtime(&w->state.live,&w->state.device,&w->stream)!=MXA_OK)return MX_STORE_INVALID;
    mx_source src=mxb_stream_source(&w->stream);mxn_reader out;
    mps_mode=mode;
    mx_status st=mxn_replace(&mps_store,&src,
        mode==MFG_METADATA?MXN_SAVE_METADATA:MXN_RESTORE_CONFIRMED,&out);
    mps_mode=MFG_CLOSED;
    /* mxn_replace has remounted and verified the full committed archive.
     * Publish only identical bank contents: no project/voice state reload. */
    if(st==MX_STORE_OK) {
        memset(w->banks,0,sizeof w->banks);
        for(unsigned i=0;i<MXA_MAX_BANKS;++i)if(out.info.sizes[i])
            w->banks[i]=(matrix_blob){mps_map(0,out.physical[i],out.info.sizes[i]),out.info.sizes[i]};
        if(matrix_rebind_same(w->banks,MXA_MAX_BANKS)) {
            matrix_resident_loaded=1;
            matrix_probe_result.store=MX_STORE_OK;
            return MX_STORE_OK;
        }
        st=MX_STORE_CORRUPT;
    }
    /* A failed initial save cannot modify factory bytes; metadata mode
     * cannot modify bank extents. Revalidate every old view before resume.
     * If even those bytes fail integrity, mute banks and refuse further saves. */
    for(unsigned i=0;i<MXA_MAX_BANKS;++i)
        w->banks[i]=(matrix_blob){mxa_resident(i),matrix_bank_sizes[i]};
    if(!matrix_rebind_same(w->banks,MXA_MAX_BANKS)) {
        memset(matrix_banks,0,sizeof matrix_banks);
        memset(matrix_bank_sizes,0,sizeof matrix_bank_sizes);
        memset(matrix_bank_crcs,0,sizeof matrix_bank_crcs);
        matrix_probe_result.status=MXQ_MISMATCH;
    }
    mxn_reader mounted;
    matrix_probe_result.store=(int8_t)mxn_mount(&mps_store,&mounted,0);
    return st;
}


/* Fast advisory reference indicators for the UI; the confirmed
 * transaction validates every complete record again, under quiescence. */
static int mps_perf_ref(const uint8_t *b,unsigned slot)
{
    unsigned a=mxp_index(P_E0),z=mxp_index(P_E1);
    for(unsigned i=0;i<NTRK;++i) {
        const uint8_t *t=b+MXP_TRACK+i*MXP_TRACK_BYTES;
        if(t[a]==slot || t[z]==slot)return 1;
    }
    return 0;
}
static unsigned mps_bank_refs(unsigned slot)
{
    if(slot>=MXA_MAX_BANKS)return 7u;
    unsigned flags=0;
    for(unsigned i=0;i<NTRK;++i)
        if(motion_base_value(&trk[i],P_E0)==(int32_t)slot ||
           motion_base_value(&trk[i],P_E1)==(int32_t)slot ||
           trk[i].p[P_E0]==(int32_t)slot || trk[i].p[P_E1]==(int32_t)slot)flags|=1u;
    for(unsigned i=0;i<MXS_SLOTS;++i)if(mxs_used(&user_sounds,i) &&
        (user_sounds.record[i].b[MXS_PARAM]==slot || user_sounds.record[i].b[MXS_PARAM+1]==slot))flags|=2u;
    for(unsigned i=0;i<MXP_SLOTS;++i)if(mxps_used(&projects,i) &&
        mps_perf_ref(projects.record[i].b,slot))flags|=4u;
    return flags;
}
static const char *mps_remove_block(unsigned slot)
{
    if(!mps_read_proven())return "STORAGE LOCKED";
    if(!matrix_resident_loaded)return "SAVE ALL FIRST";
    if(matrix_probe_result.store!=MX_STORE_OK)return "STORAGE LOCKED";
    if(slot>=MXA_MAX_BANKS || !matrix_bank_sizes[slot])return "EMPTY BANK";
    if(mps_bank_refs(slot))return "BANK IN USE";
    unsigned count=0;for(unsigned i=0;i<MXA_MAX_BANKS;++i)count+=matrix_bank_sizes[i]!=0;
    return count<=1?"KEEP ONE MATRIX":0;
}
static mx_status mps_remove_confirmed(unsigned slot)
{
    mx_restore_workspace *w=&matrix_restore_workspace;
    mps_mode=MFG_CLOSED;
    if(!mps_quiet_ready() || mps_remove_block(slot))return MX_STORE_INVALID;
    mxn_reader old,out;
    if(mxn_mount(&mps_store,&old,0)!=MX_STORE_OK)return MX_STORE_INVALID;
    for(unsigned i=0;i<MXA_MAX_BANKS;++i)
        if(old.info.sizes[i]!=matrix_bank_sizes[i] || old.info.crcs[i]!=matrix_bank_crcs[i] ||
           (old.info.sizes[i] && mxa_resident(i)!=mps_map(0,old.physical[i],old.info.sizes[i])))
            return MX_STORE_INVALID;
    if(!mxp_capture(&w->state.live,proj_name) || !mxd_capture_runtime(&w->state.device) ||
       mxi_remove_prepare(slot,&w->state.live,&projects,&user_sounds,&matrix_motion_library,
                          &w->state.device,&w->stream)!=MXA_OK)return MX_STORE_INVALID;
    mx_source src=mxb_stream_source(&w->stream);mxb_info confirmed;
    if(mxb_open(&src,&confirmed,0)!=MXA_OK)return MX_STORE_INVALID;
    /* The existing physical gate permits metadata sectors ONLY. */
    mps_mode=MFG_METADATA;
    mx_status st=mxn_replace_checked(&mps_store,&src,MXN_REMOVE,&out,&confirmed);
    mps_mode=MFG_CLOSED;
    if(st==MX_STORE_OK) {
        memset(w->banks,0,sizeof w->banks);
        for(unsigned i=0;i<MXA_MAX_BANKS;++i)if(out.info.sizes[i])
            w->banks[i]=(matrix_blob){mps_map(0,out.physical[i],out.info.sizes[i]),out.info.sizes[i]};
        if(matrix_rebind_restore(w->banks,MXA_MAX_BANKS)) {
            /* Undo is transient, not a saved project. Invalidate it only
             * if it refers to the removed bank. */
            if(undo_ok && mps_perf_ref(project_undo.b,slot)) {
                undo_ok=0;undo_slot=PROJ_NO_SLOT;
            }
            matrix_probe_result.store=MX_STORE_OK;
            return MX_STORE_OK;
        }
        st=MX_STORE_CORRUPT;
    }
    /* Metadata-only failure cannot have erased a bank extent. Keep the
     * working views only when independently revalidated; old or new
     * committed metadata may be unavailable after interrupted writes. */
    for(unsigned i=0;i<MXA_MAX_BANKS;++i)
        w->banks[i]=(matrix_blob){mxa_resident(i),matrix_bank_sizes[i]};
    if(!matrix_rebind_same(w->banks,MXA_MAX_BANKS)) {
        memset(matrix_banks,0,sizeof matrix_banks);
        memset(matrix_bank_sizes,0,sizeof matrix_bank_sizes);
        memset(matrix_bank_crcs,0,sizeof matrix_bank_crcs);
        matrix_probe_result.status=MXQ_MISMATCH;
    }
    matrix_probe_result.store=(int8_t)mxn_mount(&mps_store,&out,0);
    /* If commit changed but publication failed, refuse further mutations
     * until reboot/independent restore, rather than trusting stale IDs. */
    if(matrix_probe_result.store==MX_STORE_OK &&
       out.info.sizes[slot]!=matrix_bank_sizes[slot])matrix_probe_result.store=MX_STORE_CORRUPT;
    return st;
}

/* A failed destructive write may have replaced any mapped bank. Do not
 * inspect old views: factory banks are immutable application data. Reset
 * bank-dependent directories and references, leaving other live controls. */
static void mps_restore_fallback(void)
{
    matrix_banks_bound=0;
    memset(matrix_banks,0,sizeof matrix_banks);
    memset(matrix_bank_sizes,0,sizeof matrix_bank_sizes);
    memset(matrix_bank_crcs,0,sizeof matrix_bank_crcs);
    (void)matrix_bind_factory();
    uint32_t irq=project_quiet_begin();
    uint32_t rev=projects.revision+1;
    memset(&projects,0,sizeof projects);projects.revision=rev;
    memset(&user_sounds,0,sizeof user_sounds);
    memset(&matrix_motion_library,0,sizeof matrix_motion_library);
    for(unsigned k=0;k<NTRK;++k) {
        trk[k].p[P_E0]=trk[k].p[P_E1]=0;
        trk[k].preset=MXP_PRESET_NONE;
    }
    undo_ok=0;undo_slot=PROJ_NO_SLOT;
    static const uint8_t name[PROJ_NAME_LEN]="RECOVERED";
    project_active(PROJ_NO_SLOT,name);
    project_quiet_end(irq);
    matrix_resident_loaded=0;
}
/* Only a locally confirmed, independent USB source reaches this gate.
 * Fresh hardware proof and the acknowledged RAM park are mandatory. */
static mx_status mps_restore_mode(const mx_source *src,const mxb_info *confirmed,unsigned mode)
{
    mx_restore_workspace *w=&matrix_restore_workspace;
    mps_mode=MFG_CLOSED;mps_restore_dirty=0;
    if(!src || !confirmed || !mps_quiet_ready() || !mps_read_proven())return MX_STORE_INVALID;
    mxn_reader out;
    if(mode==MXN_IMPORT) {
        mx_status mounted=mxn_mount(&mps_store,&out,0);
        if(matrix_resident_loaded ? mounted!=MX_STORE_OK :
           (mounted!=MX_STORE_EMPTY && mounted!=MX_STORE_CORRUPT))return MX_STORE_INVALID;
        if(matrix_resident_loaded) {
            for(unsigned i=0;i<MXA_MAX_BANKS;++i) {
                if(out.info.sizes[i]!=matrix_bank_sizes[i] || out.info.crcs[i]!=matrix_bank_crcs[i] ||
                   (out.info.sizes[i] && mxa_resident(i)!=mps_map(0,out.physical[i],out.info.sizes[i])))
                    return MX_STORE_INVALID;
            }
        } else {
            for(unsigned i=0;i<MXA_MAX_BANKS;++i)if(mxa_resident(i)) {
                const uint8_t *p=mxa_resident(i);
                if(p!=matrix_factory_additive && p!=matrix_factory_fm && p!=matrix_factory_formant)
                    return MX_STORE_INVALID;
            }
            mode=MXN_IMPORT_INIT;
        }
    }
    mps_mode=MFG_RESTORE;
    mx_status st=mxn_replace_checked(&mps_store,src,mode,&out,confirmed);
    mps_mode=MFG_CLOSED;
    if(st==MX_STORE_OK) {
        if(mxn_stage(&mps_store,&w->info,&w->state,w->banks)==MXA_OK &&
           matrix_rebind_restore(w->banks,MXA_MAX_BANKS) &&
           mxb_publish_runtime(&w->state,&w->info)==MXA_OK) {
            matrix_resident_loaded=1;matrix_probe_result.store=MX_STORE_OK;
            return MX_STORE_OK;
        }
        st=MX_STORE_CORRUPT;
    }
    if(mps_restore_dirty) {
        mps_restore_fallback();
        matrix_probe_result.store=MX_STORE_CORRUPT;
    }
    return st;
}

static mx_status mps_restore_confirmed(const mx_source *src,const mxb_info *confirmed)
{
    return mps_restore_mode(src,confirmed,MXN_RESTORE_CONFIRMED);
}
