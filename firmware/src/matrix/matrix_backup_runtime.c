/* SPDX-License-Identifier: GPL-3.0-only
 * Target adapter for RAM settings and directories. Included after project.c.
 * No USB IO, storage mutation, or automatic restore. The future coordinator
 * owns validated snapshot identity, stopped transport and quiesced cores,
 * bank rebind, and deferred USB re-enumeration. */
static const uint8_t mxd_menu_rows[]={
    MI_SCOPE,MI_SCROFF,MI_AUDIO_OUT,MI_SCLLED,MI_LOWCUT,MI_LOAD,
    MI_LEVELER,MI_MIDIOUT,MI_BPMLOCK,MI_SERIAL,MI_USB,MI_HOLD,MI_ACCEL,MI_LATCH
};
_Static_assert(NELEM(mxd_menu_rows)==MXD_LATCH-MXD_SCOPE+1,"MXD menu order");
static int mxd_capture_runtime(mx_device *out)
{
    mxd_init(out);
    for(unsigned i=0;i<NELEM(mxd_menu_rows);++i)
        out->b[MXD_SCOPE+i]=(uint8_t)menu_get(mxd_menu_rows[i]);
    mxp_put32(out->b+MXD_FAVORITES,favorites.user);
    for(unsigned i=0;i<ML_N;++i) if(ml_used(i)) {
        const uint8_t *r=ml_tab+3*i;unsigned id=mxp_index(ml_id(r[2]));
        if(id>=MXP_TPARAM) return 0;
        uint8_t *p=out->b+MXD_LEARN+3*i;
        p[0]=r[0];p[1]=r[1];p[2]=(uint8_t)id;
    }
    mxd_seal(out);return mxd_validate(out);
}
/* Already validated; menu_put does not invoke CPU changes for these rows.
 * USB configuration is staged in RAM, not applied to the active host. */
static void mxd_apply_runtime(const mx_device *d)
{
    for(unsigned i=0;i<NELEM(mxd_menu_rows);++i)
        menu_put(mxd_menu_rows[i],d->b[MXD_SCOPE+i]);
    favorites.user=mx_read32(d->b+MXD_FAVORITES);
    memset(ml_tab,0,3u*ML_N);
    for(unsigned i=0;i<ML_N;++i) {
        const uint8_t *r=d->b+MXD_LEARN+3*i;
        if(r[0]) {
            uint8_t *p=ml_tab+3*i;
            p[0]=r[0];p[1]=r[1];p[2]=(uint8_t)ml_code(mxp_track_ids[r[2]]);
        }
    }
    ml_set(0);
}
/* Caller holds stable musical state until serialization completes. */
static int mxb_export_runtime(mx_performance *live,mx_device *device,mxa_write_fn write,void *ctx)
{
    if(!live || !device || !mxp_capture(live,proj_name) || !mxd_capture_runtime(device)) return MXA_BAD;
    return mxb_export(live,&projects,&user_sounds,&matrix_motion_library,device,write,ctx);
}
/* Prepare a random-access source directly from stable runtime metadata
 * and resident banks. No complete-MXB RAM buffer required for a save.
 * Caller owns immutable capture and must discard stream after mutation. */
static int mxb_prepare_runtime(mx_performance *live,mx_device *device,mxb_stream *stream)
{
    if(!live || !device || !stream || !mxp_capture(live,proj_name) || !mxd_capture_runtime(device))return MXA_BAD;
    return mxb_prepare(live,&projects,&user_sounds,&matrix_motion_library,device,stream);
}
/* Only after a fully validated, committed state has been rebound.
 * Restore library masks and live state together in the existing recall
 * critical section. No flash addresses, no automatic call at boot. */
static int mxb_publish_runtime(const mxb_state *s,const mxb_info *info)
{
    if(!mxb_stage_ready(s,info)) return MXA_BAD;
    uint32_t f=project_quiet_begin();
    uint32_t rev=projects.revision+1u;
    projects=s->projects;projects.revision=rev;
    user_sounds=s->sounds;matrix_motion_library=s->motions;
    mxd_apply_runtime(&s->device);
    mxp_apply_validated(s->live.b);
    for(unsigned k=0;k<NTRK;++k) {
        trk[k].preset=MXP_PRESET_NONE;
        trk[k].mx_phase[0]=trk[k].mx_phase[1]=0;
    }
    undo_ok=0;undo_slot=PROJ_NO_SLOT;
    project_active(PROJ_NO_SLOT,s->live.b+MXP_NAME);
    project_quiet_end(f);
    return MXA_OK;
}
