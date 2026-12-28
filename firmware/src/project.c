/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Misha Mashina
 * Adapted shared project UI hooks: Copyright (C) 2026 Leo Kuroshita
 * (@kurogedelic), Hügelton Instruments; Juan Ignacio Antonucci (Juan Jiant).
 * MATRIX project UI adapter. All save, load, rename, clear and undo records
 * are MXP1, in volatile RAM. No inherited FUN, MPR, song or patch codecs.
 */
#define PROJ_NAME_LEN MXP_NAME_LEN
#define PROJ_NO_SLOT 255u
_Static_assert(MASHINA_PROJECT_COUNT==MXP_SLOTS,"MATRIX RAM project slots");
static mxp_slots projects __attribute__((section(".pool")));
static mx_performance project_work __attribute__((section(".pool")));
static mx_performance project_undo __attribute__((section(".pool")));
static char proj_name[PROJ_NAME_LEN+1];
static uint8_t proj_cur=PROJ_NO_SLOT, undo_slot=PROJ_NO_SLOT;
static uint8_t persist_boot_hold;

static int project_used(uint32_t slot) { return mxps_used(&projects,slot); }
static int project_name(uint32_t slot,char *b) { return mxps_name(&projects,slot,b); }
static void project_cur_name(char *b) { str_cpy(b,proj_name,sizeof proj_name); }
static void project_active(uint32_t slot,const uint8_t *name)
{
    memcpy(proj_name,name,PROJ_NAME_LEN); proj_name[PROJ_NAME_LEN]=0;
    proj_cur=(uint8_t)slot;
    live.cur=slot<MXP_SLOTS?(int8_t)slot:-1;
    ++projects.revision;
    ui.force=1;
}
static int project_recall_slot(void)
{
    return project_used(proj_cur)?(int)proj_cur:-1;
}
static void random_saved_live(uint32_t slot)
{
    (void)slot;
    for(unsigned k=0;k<3;++k) {
        random_baseline_valid[k]=random_variation_active[k]=0;
        random_capture_track(k);
    }
    random_reset_pending=0;
}
static int project_save_as(uint32_t slot,const char *name)
{
    if(slot>=MXP_SLOTS) return 1;
    if(transport_busy()) {ui_message("STOP TO SAVE");return 1;}
    if(!mxp_capture(&project_work,name?name:proj_name) ||
       !mxps_save(&projects,slot,&project_work)) {
        ui_message("INVALID PERFORMANCE"); return 2;
    }
    project_active(slot,project_work.b+MXP_NAME);
    random_saved_live(slot);
    ui_message("SAVED IN RAM");
    return 0;
}
static int project_save(uint32_t slot) {return project_save_as(slot,0);}
static int project_clear_slot(uint32_t slot)
{
    if(transport_busy() || !mxps_clear(&projects,slot)) return 1;
    if(proj_cur==slot) {proj_cur=PROJ_NO_SLOT;live.cur=-1;}
    ui.force=1;ui_message("PROJECT SLOT CLEARED");return 0;
}
static int project_rename(uint32_t slot,const char *name)
{
    if(transport_busy() || !mxps_rename(&projects,slot,name)) return 1;
    if(proj_cur==slot) project_active(slot,projects.record[slot].b+MXP_NAME);
    ui.force=1;ui_message("RENAMED IN RAM");return 0;
}
/* Validation/copy runs outside the critical section. No physical I/O.
 * Core 0's audio IRQ dispatches core 1; hold IRQ and park outstanding work
 * before publishing new routing and controls. Drop pre-recall MIDI owners
 * and queued input so stale Note Offs cannot affect the new performance. */
static uint32_t project_quiet_begin(void)
{
    uint32_t f=motion_guard();
#if FELUCCA_DUAL_CORE
    fm1_mc_park();
#endif
    seq_stop(); transport_req=0; panic_req=panic_all_req=0;
    perf_solo=0; perf_latched=0; perf_kill=1;
    for(unsigned i=0;i<4;++i) perf_m[i]=0;
    live_return((1u<<NTRK)-1u);
    mo_flush_of((1u<<NTRK)-1u);
    for(unsigned k=0;k<NTRK;++k) {
        midi_silence_track(k);
        memset(trk[k].v,0,sizeof trk[k].v);
        trk[k].xf_on=0;
        motion_clear(&trk[k]);
    }
    memset(midi_ch,0,sizeof midi_ch);
    memset(midi_sel_on,0,sizeof midi_sel_on); midi_route_setup=0;
    memset((void *)midi_pc_req,0,sizeof midi_pc_req); midi_song_req=0;
    mi_r=mi_w; midi_in_overflow=0;
    kb_prev=fm1_in.notes; memset(kb_note,KB_SILENT,sizeof kb_note);
    memset(kb_on,0,sizeof kb_on); memset(kb_sn,0,sizeof kb_sn);
    return f;
}
static void project_quiet_end(uint32_t f)
{
    trks_put(trk_live==NTRK);
    lfo_fade_restart((1u<<NTRK)-1u);
    for(unsigned k=0;k<NTRK;++k) {
        trk[k].engine=trk[k].eng_req=ENGI_MATRIX;
        trk[k].user=0;
        motion_rebase(&trk[k]);
    }
    midi_route_update();
    motion_unguard(f);
    random_saved_live(proj_cur);
    sync_reload=1; ui.force=1;
}
static int project_apply(const mx_performance *p)
{
    int status=mxp_validate(p->b,MXP_BYTES);
    if(status!=MXP_OK) {
        ui_message(status==MXP_BANK_MISMATCH?"BANKS DO NOT MATCH":"INVALID PROJECT");
        return 1;
    }
    uint32_t f=project_quiet_begin();
    mxp_apply_validated(p->b);
    for(unsigned k=0;k<NTRK;++k) trk[k].preset=MXP_PRESET_NONE;
    project_quiet_end(f);
    return 0;
}
static void undo_mark(void)
{
    undo_ok=(uint8_t)mxp_capture(&project_undo,proj_name);
    undo_slot=proj_cur;
}
static int undo_do(void)
{
    if(!undo_ok || !mxp_capture(&project_work,proj_name)) return 1;
    uint8_t cur=proj_cur;
    if(project_apply(&project_undo)) return 1;
    project_active(undo_slot,project_undo.b+MXP_NAME);
    project_undo=project_work; undo_slot=cur;
    return 0;
}
static int project_load_checked(uint32_t slot)
{
    if(!project_used(slot)) {ui_message("EMPTY PROJECT");return 1;}
    const mx_performance *p=&projects.record[slot];
    int status=mxp_validate(p->b,MXP_BYTES);
    if(status!=MXP_OK) {ui_message(status==MXP_BANK_MISMATCH?"BANKS DO NOT MATCH":"INVALID PROJECT");return 2;}
    undo_mark();
    uint32_t f=project_quiet_begin();
    mxp_apply_validated(p->b);
    for(unsigned k=0;k<NTRK;++k) trk[k].preset=MXP_PRESET_NONE;
    project_quiet_end(f);
    project_active(slot,p->b+MXP_NAME);ui_message("PROJECT LOADED");
    return 0;
}
static void project_load(uint32_t slot) {(void)project_load_checked(slot);}
static int project_live_sounds(uint32_t slot) {return project_load_checked(slot);}
/* EDIT > RECALL SOUND and dice CANCEL: only selected track sound, keep mix
 * and routing. All project bank dependencies must still match. */
static int project_sound(const mx_performance *p,uint32_t k)
{
    if(k>=NTRK || mxp_validate(p->b,MXP_BYTES)!=MXP_OK) return 1;
    const uint8_t *t=p->b+MXP_TRACK+k*MXP_TRACK_BYTES;
    uint32_t f=motion_guard();
#if FELUCCA_DUAL_CORE
    fm1_mc_park();
#endif
    load_begin(&trk[k],LOAD_SOUND);
    midi_silence_track(k);
    memset(trk[k].v,0,sizeof trk[k].v);trk[k].xf_on=0;
    for(unsigned j=0;j<27;++j) if(kb_trk[j]==k) {kb_note[j]=KB_SILENT;kb_on[j]=kb_sn[j]=0;}
    for(unsigned i=0;i<MXP_TPARAM;++i) {
        unsigned id=mxp_track_ids[i];
        if(!param_kept(id)) trk[k].p[id]=mxp_value(t[i],track_desc(&trk[k],id));
    }
    trk[k].user=0; trk[k].preset=MXP_PRESET_NONE; load_end(&trk[k]);
    motion_unguard(f);
    if(k==song.sel) sync_reload=1;
    ui.force=1;
    return 0;
}
static int project_recall_sound(uint32_t slot,uint32_t k)
{
    return project_used(slot)?project_sound(&projects.record[slot],k):1;
}
static int undo_sound(uint32_t k) {return undo_ok?project_sound(&project_undo,k):1;}
static void system_init(void)
{
    uint32_t f=project_quiet_begin();
    for(unsigned i=0;i<G_COUNT;++i) if(i!=G_SLOT) song.g[i]=GP[i].def;
    memset(global_eq_gain,0,sizeof global_eq_gain);global_eq_on=1;
    fx_quality_unpack(0);
    midi_zone_reset();memset(midi_transpose,0,sizeof midi_transpose);
    memset(midi_fine,0,sizeof midi_fine);memset(midi_fixed_vel,0,sizeof midi_fixed_vel);
    memset(drum_track_delay,0,sizeof drum_track_delay);
    memset(macro_v,0,sizeof macro_v);memset(cm_rows,0,sizeof cm_rows);cm_count=0;
    midi_live_split_reset();
    for(unsigned k=0;k<NTRK;++k) midi_rx[k]=(uint8_t)(k+1u);
    song.sel=0; song.octave=0;
    for(unsigned k=0;k<NTRK;++k) {
        track_t *t=&trk[k];
        track_defaults(t);
        t->engine=t->eng_req=ENGI_MATRIX;
        apply_preset_to(t,TRK_DEF[k][1]); /* no IRQ enable inside this helper */
        for(unsigned i=0;i<4;++i) t->p[P_DIST+i]=0;
        pat_sig[k]=steps_sig(t);pat_last[k]=0;
    }
    panic_req=0;
    project_quiet_end(f);
    proj_cur=PROJ_NO_SLOT;proj_name[0]=0;live.cur=-1;
}
/* Legacy UI references which are being removed. No legacy record formats,
 * mutation or song arranger are active in the dedicated synth. */
static uint32_t lib_gen(void) {return projects.revision;}
static uint32_t lib_scan(uint32_t n,char *b)
{
    b[0]=0;if(n) return 0;
    (void)project_name(0,b);return projects.used;
}
static int section_jump(uint32_t s)
{
    return project_load_checked(s);
}
static void section_store(uint32_t s) {(void)project_save(s);}
static void section_recall(void) {if(project_recall_slot()>=0) project_load(proj_cur);}
static uint32_t chain_prepare(void) {return 0;}
static int song_select(uint32_t n) {(void)n;return 1;}
static int song_open(uint32_t n) {(void)n;return 1;}
static void song_idx_touch(void) {}
static void song_rec_toggle(void) {}
static void mut_keep(void) {}
static void mut_forget(void) {}
static int mut_back_ok(void) {return 0;}
static int mut_revert(uint32_t mask) {(void)mask;return 1;}
static void mut_revert_ui(int all) {(void)all;ui_message("NO ANCHOR");}
static uint32_t mut_progress(uint32_t k) {(void)k;return 0xffffu;}
/* Device settings remain RAM-only until a verified MATRIX storage adapter. */
static void persist_boot(void) {settings.magic=0; panel.magic=0;}
static void settings_save(void) {}
static void settings_poll(void) {}
static int autosave_quiet(void) {return !transport_busy();}
static void autosave_poll(void) {}
static int autosave_boot(int allowed) {(void)allowed;return 0;}
