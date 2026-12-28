/* SPDX-License-Identifier: GPL-3.0-only
 * MATRIX integrated engine: exercise the actual MASHINA DSP, voice and MIDI
 * paths, not a separate synth simulation. Native development only.
 */
#include "matrix_host.h"
#include <assert.h>
#include "nor_fixture.h"
static test_nor resident;

static uint8_t *read_bank(const char *path,size_t *size)
{
    FILE *f=fopen(path,"rb");
    assert(f);
    assert(!fseek(f,0,SEEK_END));
    long n=ftell(f);
    assert(n>0 && n<=MX_HEADER_BYTES+MX_MAX_PAYLOAD);
    rewind(f);
    uint8_t *bytes=malloc((size_t)n);
    assert(bytes && fread(bytes,1,(size_t)n,f)==(size_t)n);
    fclose(f);
    *size=(size_t)n;
    return bytes;
}

static voice_t *held(track_t *t,uint32_t note)
{
    for(unsigned i=0;i<NVOICE;++i)
        if(t->v[i].active && t->v[i].gate && t->v[i].note==note) return &t->v[i];
    return 0;
}

static unsigned active_count(void)
{
    unsigned n=0;
    for(unsigned j=0;j<NPART;++j)
        for(unsigned i=0;i<NVOICE;++i) if(trk[j].v[i].active) ++n;
    return n;
}

static void note_event(unsigned ch,unsigned note,unsigned vel)
{
    unsigned st=vel?0x90u:0x80u;
    midi_in_q[mi_w++%MQ]=(vel?0x09u:0x08u)|((st|ch)<<8)|(note<<16)|(vel<<24);
}
static uint64_t energy(const int32_t *o,unsigned n)
{
    uint64_t e=0;
    for(unsigned i=0;i<n;++i) {
        assert(o[i]>=-32768 && o[i]<=32767);
        e+=(uint64_t)((int64_t)o[i]*o[i]);
    }
    return e;
}
static uint64_t render(unsigned blocks)
{
    int32_t o[2*CTL];
    uint64_t e=0;
    for(unsigned i=0;i<blocks;++i) { mix_block(o,CTL); e+=energy(o,2*CTL); }
    return e;
}
static void set_matrix(track_t *t,unsigned preset)
{
    host_preset(t,ENGI_MATRIX,preset);
    matrix_preset_extra(t,preset);
    t->p[P_VOICE]=V_POLY;
    t->p[P_LEVEL]=55;
    t->p[P_ATK]=0; t->p[P_DEC]=20; t->p[P_SUS]=110; t->p[P_REL]=0;
    t->p[P_DIST]=t->p[P_CHOR]=t->p[P_DLY]=t->p[P_REV]=0;
    t->p[P_ED_FLT]=0;
}

static void test_note_delay(void)
{
    track_t *t = &trk[0];
    unsigned blocks = (timing_samples(20)+CTL-1)/CTL;
    assert(blocks>3 && !note_delay_pending);
    track_delay_ms[0]=20;
    note_event(0,60,100);
    render(1);
    assert(!held(t,60) && note_delay_pending==1);
    render(1);
    /* The captured onset delay also delays an early Note Off, even if the
       setting changes while the original note is waiting. */
    track_delay_ms[0]=0;
    note_event(0,60,0);
    render(blocks-3);
    assert(!held(t,60) && note_delay_pending==1);
    render(1);
    assert(held(t,60) && note_delay_pending==1);
    render(1);
    assert(held(t,60));
    render(1);
    assert(!held(t,60) && !note_delay_pending);
    render(256);
    track_delay_ms[0]=50;
    note_event(0,61,100);
    render(1);
    assert(!held(t,61) && note_delay_pending==1);
    trk_all_off(t);
    note_event(0,61,0);
    render((timing_samples(50)+CTL-1)/CTL+4);
    assert(!held(t,61) && !note_delay_pending);
    track_delay_ms[0]=0;
    /* Transpose follows the original owner even when the setting changes,
       and the sustain pedal applies to every pitched track. */
    midi_transpose[0]=12;
    note_event(0,60,100);
    render(1);
    assert(held(t,72));
    midi_control(0,64,127);
    midi_transpose[0]=0;
    note_event(0,60,0);
    render(2);
    assert(held(t,72));
    midi_control(0,64,0);
    render(1);
    assert(!held(t,72));
    render(256);
    puts("MATRIX MIDI transpose ownership and sustain pedal PASS");
    puts("Track MIDI delay: shifted onset/early release, captured offset and all-off cancellation PASS");
}

/* Use the actual renderer with identical voice state and phase on each run.
 * This isolates the individual synthesis controls, independent of mix history. */
typedef struct { uint64_t energy, hash; } probe_result;
static probe_result voice_probe(track_t *t, int cut,unsigned ax,unsigned bx,
                            unsigned mix,int interval,int ymod, int shape,
                            unsigned bank_a,unsigned bank_b)
{
    voice_t v={0};
    matrix_note_on(t,&v);
    v.pitch16=v.pitch_cur=60*16;
    t->p[P_E0]=bank_a;t->p[P_E1]=bank_b;t->p[P_E2]=mix;
    t->p[P_E4]=cut;t->p[P_E5]=0;t->p[P_FTYPE]=FT_LP;
    t->p[P_E6]=ax;t->p[P_E7]=30;t->p[P_LN8]=bx;t->p[P_LN9]=70;
    t->p[P_LN10]=interval;t->p[P_LN11]=ymod;t->p[P_E3]=0;
    t->mo_cur=0;
    t->mx_phase[0]=t->mx_phase[1]=0;
    uint64_t e=0, hash=1469598103934665603ull;
    vmod_t m={.inc=pitch_inc(60*16),.pitch16=60*16,.amp0=32767,.amp1=32767,
              .shape=shape,.envq15=32767};
    for(unsigned k=0;k<128;++k) {
        int32_t out[CTL]={0};
        matrix_motion_tick(t,CTL);
        matrix_render(t,&v,out,CTL,&m);
        for(unsigned i=0;i<CTL;++i) {
            e+=(uint64_t)((int64_t)out[i]*out[i]);
            hash=(hash^(uint32_t)out[i])*1099511628211ull;
        }
    }
    /* Detuned/interval phase is independent of A's. */
    assert(v.ph[0]==m.inc*(128u*CTL));
    if(!interval) assert(v.ph[1]==0x40000000u+m.inc*(128u*CTL));
    else assert(v.ph[1]!=0x40000000u+m.inc*(128u*CTL));
    /* keep a deterministic fingerprint without claiming any audio quality */
    return (probe_result){e,hash};
}

/* Motion is a layer independent of bank allocation and audio oscillator phase. */
static void test_matrix_motion(void)
{
    mx_performance original;
    assert(mxp_capture(&original,"BEFORE MOTION"));
    for(unsigned path=0;path<MX_PATH_COUNT;++path) {
        int32_t x,y,x0,y0,lastx,lasty;
        mx_motion_point(path,17,0,&x0,&y0);
        mx_motion_point(path,17,0xffffffffu,&lastx,&lasty);
        assert(abs(x0-lastx)<8 && abs(y0-lasty)<8);
        unsigned changed=0;
        for(unsigned k=0;k<256;++k) {
            mx_motion_point(path,17,k<<24,&x,&y);
            assert(x>=-32768 && x<=32767 && y>=-32768 && y<=32767);
            changed|=(x!=x0 || y!=y0);
        }
        assert(!!changed==!!path);
    }
    int32_t x,y,xx,yy;
    mx_motion_point(MX_PATH_WANDER,1,0x67800000u,&x,&y);
    mx_motion_point(MX_PATH_WANDER,1,0x67800000u,&xx,&yy);
    assert(x==xx && y==yy);
    mx_motion_point(MX_PATH_WANDER,2,0x67800000u,&xx,&yy);
    assert(x!=xx || y!=yy);

    track_t *t=&trk[0], *other=&trk[1];
    set_matrix(t,0);
    set_matrix(other,0);
    int16_t *a=t->p+P_MX_A_PATH, *b=t->p+P_MX_B_PATH;
    a[MXM_PATH]=MX_PATH_ORBIT; a[MXM_X]=a[MXM_Y]=127;
    a[MXM_RATE]=100; a[MXM_MODE]=0;
    b[MXM_PATH]=MX_PATH_TRIANGLE; b[MXM_X]=0; b[MXM_Y]=127;
    b[MXM_MODE]=1; b[MXM_RATE]=-5; b[MXM_ROT]=32;
    t->mx_phase[0]=t->mx_phase[1]=0;
    voice_t v1={0},v2={0};
    matrix_note_on(t,&v1); matrix_note_on(t,&v2);
    matrix_motion_tick(t,CTL);
    uint32_t step0=t->mx_step[0], step1=t->mx_step[1];
    assert(step0>0 && step1>0);
    assert(step1==((uint64_t)CTL<<32)/beat_samples());
    int32_t u[2],z[2];
    matrix_motion_voice(t,&v1,0,u); matrix_motion_voice(t,&v2,0,z);
    assert(!memcmp(u,z,sizeof u) && u[0]>16000 && u[1]==0);
    assert(v1.s[2]==0 && v2.s[2]==0);
    matrix_motion_voice(t,&v1,1,u);
    assert(u[0]==0 && (uint32_t)v1.s[3]==step1);
    matrix_motion_tick(t,CTL);
    matrix_motion_voice(t,&v1,1,u);
    matrix_motion_voice(t,&v2,1,z);
    assert((uint32_t)v1.s[3]==2u*step1 && (uint32_t)v2.s[3]==step1);
    assert(u[0]==0 && z[0]==0 && u[1]!=z[1]);
    matrix_note_on(t,&v1);
    matrix_motion_voice(t,&v1,1,u);
    assert(!memcmp(u,z,sizeof u)); /* each new note starts at the configured phase */
    assert(t->mx_phase[0]==2u*step0 && !t->mx_phase[1]);
    matrix_motion_tick(other,CTL);
    assert(other->mx_offset[0][0]==0 && other->mx_offset[0][1]==0);
    song.g[G_CLOCK]=1; midi_beat_samples=18000;
    assert(mx_motion_step(-5,CTL)==((uint64_t)CTL<<32)/18000);
    midi_beat_samples=0;
    b[MXM_PATH]=MX_PATH_OFF; a[MXM_PATH]=MX_PATH_OFF;
    probe_result fixed=voice_probe(t,127,64,64,0,0,0,64*256,0,1);
    a[MXM_PATH]=MX_PATH_ORBIT;
    probe_result moved=voice_probe(t,127,64,64,0,0,0,64*256,0,1);
    assert(fixed.energy && moved.energy && fixed.hash!=moved.hash);
    b[MXM_PATH]=MX_PATH_WANDER;
    assert(voice_probe(t,127,64,64,0,0,0,64*256,0,1).hash==moved.hash); /* muted B cannot alter A */
    b[MXM_PATH]=MX_PATH_OFF; a[MXM_PATH]=MX_PATH_OFF;
    assert(voice_probe(t,127,64,64,0,0,0,64*256,0,1).hash==fixed.hash);

    /* Portable, reusable motion record carries no bank dependency. */
    mxm_directory dir={0}; mx_motion_preset bad;
    a[MXM_PATH]=MX_PATH_WANDER; a[MXM_SEED]=77; a[MXM_PHASE]=35;
    a[MXM_RATE]=-5; a[MXM_ROT]=63;
    assert(mxm_save(&dir,7,t,0,"WALK") && mxm_used(&dir,7));
    assert(!mxm_used(&dir,0) && !mxm_used(&dir,8));
    const mx_motion_preset saved=dir.record[7];
    for(unsigned k=0;k<MXM_BYTES;++k) {
        bad=saved; bad.b[k]^=1;
        assert(!mxm_validate(bad.b,MXM_BYTES) && !mxm_apply(other,1,&bad));
    }
    assert(!mxm_validate(saved.b,MXM_BYTES-1));
    bad=saved; bad.b[MXM_PARAM]=255;
    mxp_put32(bad.b+MXM_CRC,~mx_crc_update(0xffffffffu,bad.b,MXM_CRC));
    assert(!mxm_validate(bad.b,MXM_BYTES));
    int16_t before[P_COUNT]; memcpy(before,other->p,sizeof before);
    assert(mxm_load(&dir,7,other,1));
    for(unsigned i=0;i<P_COUNT;++i) {
        if(i>=P_MX_B_PATH && i<=P_MX_B_SEED) assert(other->p[i]==a[i-P_MX_B_PATH]);
        else assert(other->p[i]==before[i]);
    }
    assert(!mxm_save(&dir,7,t,2,"BAD") && !memcmp(&saved,&dir.record[7],sizeof saved));
    assert(mxp_restore(original.b,MXP_BYTES)==MXP_OK);
    puts("MATRIX motion: 6 closed paths, seed, axis depth, independent clocks, note retrigger, external tempo, renderer and reusable MXM1 PASS");
}

/* Verify the real runtime settings are captured instead of preset IDs.
 * Run before notes/audio are started, matching the restore contract. */
static void test_performance(void)
{
    mx_performance original, saved, again, corrupt;
    assert(mxp_capture(&original,"ORIGINAL"));
    for(unsigned i=0;i<MXP_TPARAM;++i) {
        assert(mxp_index(mxp_track_ids[i])==i); /* no duplicate schema IDs */
        for(unsigned k=0;k<6;++k) {
            const param_desc_t *d=track_desc(&trk[k],mxp_track_ids[i]);
            trk[k].p[mxp_track_ids[i]]=k%2?d->min:d->max;
        }
    }
    for(unsigned i=0;i<MXP_GPARAM;++i) {
        for(unsigned j=0;j<i;++j) assert(mxp_global_ids[i]!=mxp_global_ids[j]);
        song.g[mxp_global_ids[i]]=GP[mxp_global_ids[i]].max;
    }
    /* Require actual resident banks 0,1,2 plus explicitly empty 7. */
    for(unsigned k=0;k<6;++k) {
        trk[k].p[P_E0]=k%3; trk[k].p[P_E1]=k==5?7:(k+1)%3;
        midi_rx[k]=(uint8_t)(16-k); midi_transpose[k]=(int8_t)(k-3);
        midi_fine[k]=(int8_t)(k*10-30); midi_fixed_vel[k]=99;
        track_delay_ms[k]=12; midi_zone[k][0]=12; midi_zone[k][1]=84;
        midi_zone[k][2]=20; midi_zone[k][3]=120;
    }
    song.sel=5; song.octave=-3; midi_live_rx[0]=2;
    macro_v[3]=102; global_eq_gain[0]=-15; global_eq_gain[1]=15; global_eq_on=0;
    fx_quality[0]=0; fx_quality[1]=1;
    cm_count=2;
    uint8_t cm[2][7]={{23,0x53,ENGI_MATRIX,P_LN10,4,9,127},
                      {17,0x10,ENGI_MATRIX,P_MX_B_RATE,7,0,127}};
    memcpy(cm_rows,cm,sizeof cm);
    assert(mxp_capture(&saved,"TEST LIVE"));
    assert(mxp_validate(saved.b,sizeof saved.b)==MXP_OK);
    assert(mxp_restore(original.b,sizeof original.b)==MXP_OK);
    /* Every one-byte change invalidates the CRC, including metadata. */
    for(unsigned i=0;i<MXP_BYTES;++i) {
        corrupt=saved; corrupt.b[i]^=1;
        assert(mxp_validate(corrupt.b,MXP_BYTES)==MXP_BAD);
    }
    assert(mxp_validate(saved.b,MXP_BYTES-1)==MXP_BAD);
    assert(mxp_validate(saved.b,MXP_BYTES+1)==MXP_BAD);
    assert(mxp_validate(0,MXP_BYTES)==MXP_BAD);
    /* Re-sealed malicious input still fails field validation. */
    const unsigned bad_offsets[]={MXP_SEL,MXP_TRACKS,MXP_OCT,MXP_EQ,
        MXP_TRACK+mxp_index(P_E0),MXP_TRACK+MXP_MIDI,MXP_CC,MXP_CC+3,
        MXP_CC+1+2*MXP_CC_BYTES,MXP_BANKS+8*6,MXP_NAME};
    for(unsigned i=0;i<NELEM(bad_offsets);++i) {
        corrupt=saved; corrupt.b[bad_offsets[i]]=255; mxp_seal(&corrupt);
        assert(mxp_restore(corrupt.b,MXP_BYTES)==MXP_BAD);
    }
    /* A valid project with different resident waveforms must not load. */
    uint32_t crc=matrix_bank_crcs[1]; matrix_bank_crcs[1]^=1;
    assert(mxp_restore(saved.b,MXP_BYTES)==MXP_BANK_MISMATCH);
    matrix_bank_crcs[1]=crc;
    matrix_bank_sizes[7]=6160; matrix_bank_crcs[7]=crc;
    assert(mxp_restore(saved.b,MXP_BYTES)==MXP_BANK_MISMATCH);
    matrix_bank_sizes[7]=matrix_bank_crcs[7]=0;
    assert(mxp_capture(&again,"ORIGINAL"));
    assert(!memcmp(original.b,again.b,MXP_BYTES)); /* rejected loads change nothing */
    /* Unreferenced slot changes don't invalidate a project. */
    matrix_bank_crcs[6]=0x12345678; matrix_bank_sizes[6]=6160;
    assert(mxp_restore(saved.b,MXP_BYTES)==MXP_OK);
    matrix_bank_crcs[6]=matrix_bank_sizes[6]=0;
    assert(mxp_capture(&again,"TEST LIVE"));
    assert(!memcmp(saved.b,again.b,MXP_BYTES));
    for(unsigned k=0;k<NPART;++k) assert(track_delay_ms[k]==12);
    assert(!memcmp(cm_rows,cm,sizeof cm));
    mxp_slots slots={0};
    char name[MXP_NAME_LEN+1];
    assert(!mxps_used(&slots,0) && !mxps_name(&slots,0,name));
    assert(mxps_save(&slots,0,&saved) && mxps_save(&slots,3,&original));
    assert(!mxps_save(&slots,4,&saved) && mxps_used(&slots,0) && mxps_used(&slots,3));
    assert(mxps_name(&slots,0,name) && !strcmp(name,"TEST LIVE"));
    uint32_t rev=slots.revision;
    corrupt=saved; corrupt.b[0]^=1;
    assert(!mxps_save(&slots,0,&corrupt) && slots.revision==rev);
    assert(!memcmp(slots.record[0].b,saved.b,MXP_BYTES));
    matrix_bank_crcs[1]^=1;
    assert(!mxps_save(&slots,0,&saved) && slots.revision==rev);
    assert(mxps_rename(&slots,0,"RENAMED"));
    assert(mxp_validate(slots.record[0].b,MXP_BYTES)==MXP_BANK_MISMATCH);
    matrix_bank_crcs[1]^=1;
    assert(mxps_name(&slots,0,name) && !strcmp(name,"RENAMED"));
    assert(mxp_restore(slots.record[0].b,MXP_BYTES)==MXP_OK);
    assert(mxp_capture(&again,"RENAMED") && !memcmp(again.b,slots.record[0].b,MXP_BYTES));
    assert(!mxps_rename(&slots,0,"BAD\nNAME"));
    assert(mxps_clear(&slots,0) && !mxps_used(&slots,0) && mxps_used(&slots,3));
    assert(!mxps_clear(&slots,4) && mxps_used(&slots,3));
    assert(mxp_restore(original.b,MXP_BYTES)==MXP_OK);
    puts("MATRIX project RAM directory: four slots, rename, failed overwrite rollback, recall and clear PASS");
    printf("MXP2: %u-byte six-track live performance, CRC, invalid fields, bank identity and atomic rejection PASS\n",(unsigned)MXP_BYTES);
}

/* A sound is independent of unrelated banks and track performance controls. */
static void test_sounds(void)
{
    mx_performance original,before,after;
    mx_sound p,bad;
    static mxs_directory slots;
    assert(mxp_capture(&original,"ORIGINAL"));
    track_t *a=&trk[0], *b=&trk[1];
    for(unsigned i=0;i<NELEM(mxs_ids);++i) {
        unsigned id=mxs_ids[i];
        assert(mxp_index(id)<MXP_TPARAM);
        for(unsigned j=0;j<i;++j) assert(id!=mxs_ids[j]);
        a->p[id]=track_desc(a,id)->max;
        b->p[id]=track_desc(b,id)->min;
    }
    a->p[P_E0]=0; a->p[P_E1]=1;
    assert(mxs_capture(&p,a,"SOUND TEST"));
    assert(mxs_validate(p.b,MXS_BYTES)==MXP_OK);
    for(unsigned i=0;i<MXS_BYTES;++i) {
        bad=p;bad.b[i]^=1;
        assert(mxs_validate(bad.b,MXS_BYTES)==MXP_BAD);
    }
    assert(mxs_validate(p.b,MXS_BYTES-1)==MXP_BAD);
    assert(mxs_validate(p.b,MXS_BYTES+1)==MXP_BAD);
    assert(mxs_validate(0,MXS_BYTES)==MXP_BAD);
    bad=p;bad.b[MXS_PARAM]=8;mxs_seal(&bad);
    assert(mxs_validate(bad.b,MXS_BYTES)==MXP_BAD);
    bad=p;bad.b[MXS_NAME]=1;mxs_seal(&bad);
    assert(mxs_validate(bad.b,MXS_BYTES)==MXP_BAD);
    bad=p;bad.b[MXS_PARAM+1]=0;mxs_seal(&bad);
    assert(mxs_validate(bad.b,MXS_BYTES)==MXP_BAD); /* duplicate slot with different identity */
    bad=p;bad.b[MXS_BANKS]=bad.b[MXS_BANKS+1]=bad.b[MXS_BANKS+2]=bad.b[MXS_BANKS+3]=0;
    bad.b[MXS_BANKS+4]=1;mxs_seal(&bad);
    assert(mxs_validate(bad.b,MXS_BYTES)==MXP_BAD);
    assert(mxs_save(&slots,31,&p) && mxs_used(&slots,31));
    assert(!mxs_save(&slots,32,&p) && !mxs_used(&slots,32));
    assert(!mxs_save(&slots,31,&bad));
    assert(!memcmp(&slots.record[31],&p,sizeof p));
    /* An unrelated bank can change, but either referenced bank cannot. */
    matrix_bank_crcs[2]^=1;
    assert(mxs_validate(p.b,MXS_BYTES)==MXP_OK);
    matrix_bank_crcs[2]^=1;
    matrix_bank_crcs[1]^=1;
    assert(mxs_validate(p.b,MXS_BYTES)==MXP_BANK_MISMATCH);
    assert(!mxs_save(&slots,31,&p));
    assert(mxs_rename(&slots,31,"RENAMED"));
    assert(mxs_validate(slots.record[31].b,MXS_BYTES)==MXP_BANK_MISMATCH);
    matrix_bank_crcs[1]^=1;
    assert(mxs_validate(slots.record[31].b,MXS_BYTES)==MXP_OK);
    assert(!mxs_rename(&slots,31,"BAD\001"));
    assert(!memcmp(slots.record[31].b+MXS_NAME,"RENAMED",7));
    uint32_t size=matrix_bank_sizes[0],crc=matrix_bank_crcs[0];
    matrix_bank_sizes[0]=matrix_bank_crcs[0]=0;
    assert(mxs_validate(p.b,MXS_BYTES)==MXP_BANK_MISMATCH);
    matrix_bank_sizes[0]=size;matrix_bank_crcs[0]=crc;
    /* Capture an explicitly empty slot; adding a bank changes its identity. */
    a->p[P_E1]=7;
    assert(mxs_capture(&bad,a,"EMPTY B"));
    matrix_bank_sizes[7]=size;matrix_bank_crcs[7]=crc;
    assert(mxs_validate(bad.b,MXS_BYTES)==MXP_BANK_MISMATCH);
    matrix_bank_sizes[7]=matrix_bank_crcs[7]=0;
    a->p[P_E1]=1;
    b->p[P_LEVEL]=19;b->p[P_PAN]=41;b->p[P_AMODE]=2;b->p[P_APDEP]=88;
    midi_rx[1]=13;midi_zone[1][0]=22;
    assert(mxp_capture(&before,"COMPARE"));
    int16_t unchanged[P_COUNT];memcpy(unchanged,b->p,sizeof unchanged);
    mxs_apply_validated(b,&p);
    for(unsigned id=0;id<P_COUNT;++id) {
        unsigned i=0;
        while(i<NELEM(mxs_ids) && mxs_ids[i]!=id) ++i;
        assert(b->p[id]==(i<NELEM(mxs_ids)?a->p[id]:unchanged[id]));
    }
    assert(mxp_capture(&after,"COMPARE"));
    /* Restore only the changed sound bytes in the comparison record;
       the rest of the entire performance must remain byte-identical. */
    for(unsigned i=0;i<NELEM(mxs_ids);++i)
        after.b[MXP_TRACK+MXP_TRACK_BYTES+mxp_index(mxs_ids[i])]=
            before.b[MXP_TRACK+MXP_TRACK_BYTES+mxp_index(mxs_ids[i])];
    /* A different oscillator selection can change dependency entries. */
    memcpy(after.b+MXP_BANKS,before.b+MXP_BANKS,8*8);mxp_seal(&after);
    assert(!memcmp(&before,&after,sizeof before));
    assert(mxs_clear(&slots,31) && !mxs_used(&slots,31));
    assert(!mxs_clear(&slots,31) && !mxs_clear(&slots,32));
    assert(mxp_restore(original.b,MXP_BYTES)==MXP_OK);
    printf("MXS2: %u-byte sound, %u RAM slots, independent bank dependencies, CRC and isolated recall PASS\n",
           (unsigned)MXS_BYTES,(unsigned)MXS_SLOTS);
}

static void test_matrix_randomization(void)
{
    track_t *t=&trk[0];
    int16_t original[P_COUNT], baseline[P_COUNT];
    memcpy(original,t->p,sizeof original);
    const uint8_t eligible[]={P_E2,P_E4,P_E5,P_E6,P_E7,P_LN8,P_LN9,P_DIST};
    uint8_t pool[16];unsigned n=random_sound_pool(t,pool,sizeof pool);
    assert(n==NELEM(eligible));
    for(unsigned i=0;i<NELEM(eligible);++i) {
        unsigned j=0;while(j<n && pool[j]!=eligible[i])++j;
        assert(j<n);t->p[eligible[i]]=64;
    }
    memcpy(baseline,t->p,sizeof baseline);
    random_sound_changed(0);
    midi_control(12,85,127);
    unsigned changed=0;
    for(unsigned id=0;id<P_COUNT;++id) if(t->p[id]!=baseline[id]) {
        assert(random_sound_param(t,id));++changed;
    }
    assert(changed==2 && random_variation_active[0]);
    midi_control(12,86,127);
    for(unsigned id=0;id<P_COUNT;++id)
        if(!random_sound_param(t,id))assert(t->p[id]==baseline[id]);
    /* A later deliberate edit of non-variation controls must survive reset. */
    t->p[P_E0]=7;t->p[P_LN10]=12;t->p[P_PAN]=14;t->p[P_AMODE]=2;
    midi_control(12,87,127);random_reset_poll();
    for(unsigned i=0;i<NELEM(eligible);++i)assert(t->p[eligible[i]]==64);
    assert(t->p[P_E0]==7 && t->p[P_LN10]==12 && t->p[P_PAN]==14 && t->p[P_AMODE]==2);
    assert(!random_variation_active[0]);
    memcpy(t->p,original,sizeof original);random_sound_changed(0);
    puts("MATRIX MIDI variation: exact eight safe controls, CC85/86/87 and isolated reset PASS");
}
int main(int argc,char **argv)
{
    assert(argc==4);
    /* Test the exact generated app banks in a fresh process, without opening a
       USB file or touching NOR. Keep the parent clean for the resident test. */
    pid_t child=fork();
    assert(child>=0);
    if (!child) {
        assert(matrix_bind_factory());
        assert(!matrix_bind_factory());
        for(unsigned k=0;k<3;++k) {
            assert(matrix_get_bank(k)->payload && matrix_bank_sizes[k]==6160);
        }
        for(unsigned k=3;k<MATRIX_BANK_SLOTS;++k)
            assert(!matrix_get_bank(k)->payload && !matrix_bank_sizes[k]);
        host_tracks_init();
        song.g[G_ROUTE]=2;
        for(unsigned k=0;k<NELEM(MATRIX_PRESETS);++k) {
            set_matrix(&trk[0],k);
            note_event(0,60,100);
            assert(render(80)>0);
            note_event(0,60,0);
            render(256);
        }
        _exit(0);
    }
    int status;
    assert(waitpid(child,&status,0)==child && WIFEXITED(status) && WEXITSTATUS(status)==0);
    puts("Embedded MTR1 factory banks: startup bind, three immutable slots, six sounds PASS");
    matrix_blob files[3];
    uint8_t *bytes[3];
    for(unsigned i=0;i<3;++i) {
        size_t n; bytes[i]=read_bank(argv[i+1],&n);
        files[i]=(matrix_blob){bytes[i],n};
    }
    /* Atomic validation before publish, then immutable through playback. */
    bytes[1][20]^=1;
    assert(!matrix_bind_banks(files,3));
    assert(!matrix_banks_bound && matrix_get_bank(0)==0);
    bytes[1][20]^=1;
    nor_init(&resident);
    mx_storage store=nor_storage(&resident);
    mx_source set[MX_STORE_SLOTS]={{0}};
    test_bytes input[3];
    for(unsigned i=0;i<3;++i) {
        input[i]=(test_bytes){bytes[i],(uint32_t)files[i].length};
        set[i]=bytes_source(&input[i]);
    }
    mx_snapshot snap;
    assert(mx_store_replace(&store,set,&snap)==MX_STORE_OK);
    /* Simulate disconnect: free every input before mounting and rendering. */
    for(unsigned i=0;i<3;++i) { free(bytes[i]);input[i].p=0;files[i]=(matrix_blob){0}; }
    unsigned storage_ops=resident.ops;
    assert(matrix_bind_resident(&store));
    unsigned storage_reads=resident.reads;
    assert(!matrix_bind_resident(&store));
    assert(!matrix_bind_banks(files,3)); /* cannot replace under sounding voices */
    assert(matrix_get_bank(7)->payload==0);
    assert(NENG_SHOWN==1 && GP[G_ENGSEL].def==ENGI_MATRIX);
    for(unsigned i=0;i<NENGINES;++i) {
        assert(eng_ok(i)==(i==ENGI_MATRIX));
        assert(eng_live(i)==ENGI_MATRIX && eng_idx(i)==ENGI_MATRIX);
        assert(eng_step(i,1)==ENGI_MATRIX && eng_step(i,-1)==ENGI_MATRIX);
        if(i!=ENGI_MATRIX) {
            assert(!ENGINES[i]->npresets && !ENGINES[i]->note_on && !ENGINES[i]->render);
        }
    }
    for(unsigned i=0;i<NPART;++i)
        assert(TRK_DEF[i][0]==ENGI_MATRIX && TRK_DEF[i][1]<NELEM(MATRIX_PRESETS));
    const uint8_t xy[4]={P_E6,P_E7,P_LN8,P_LN9};
    unsigned xy_found=0, visible=0, filters=0;
    for(unsigned i=0;i<NPAGES;++i) {
        assert(strcmp(PAGES[i].title,"PHRASES") && strcmp(PAGES[i].title,"USB STORAGE"));
        assert(strcmp(PAGES[i].title,"WORDS") && strcmp(PAGES[i].title,"OPERATOR") &&
               strcmp(PAGES[i].title,"OP ENV") && strcmp(PAGES[i].title,"OPERATOR 2"));
        if(matrix_edit_page(&PAGES[i])) {
            visible++;
            if(!strcmp(PAGES[i].title,"FILTER")) { assert(PAGES[i].id[1]==P_E4);filters++; }
        }
        if(PAGES[i].fam==FAM_EDIT && !strcmp(PAGES[i].title,"EDIT 2")) {
            assert(!memcmp(PAGES[i].id,xy,4));
            assert(PAGES[i].scope==SC_TRACK);
            xy_found++;
        }
    }
    assert(xy_found==1 && visible==10 && filters==1);
    for(unsigned i=0;i<4;++i)
        assert(param_desc_of(ENGI_MATRIX,xy[i])->max==127);
    char slot_text[12];const char *unit;
    param_format(&ENG_MATRIX.edit[0],0,slot_text,&unit);
    assert(!strcmp(slot_text,"1") && !strcmp(unit,"SLOT"));
    param_format(&ENG_MATRIX.edit[1],7,slot_text,&unit);
    assert(!strcmp(slot_text,"8") && !strcmp(unit,"EMPTY"));
    puts("MATRIX-only registry, six startup tracks, XY controls and one-based bank labels PASS");
    assert(eng_ok(ENGI_MATRIX) && eng_vis(eng_rank(ENGI_MATRIX))==ENGI_MATRIX);
    assert(!strcmp(ENGINES[ENGI_MATRIX]->name,"MATRIX"));
    assert(param_desc_of(ENGI_MATRIX,P_LN10)->min==-24);
    host_tracks_init();
    song.g[G_ROUTE]=2;
    mc_host=1; /* native simulation of dispatch across both logical cores */
    gov_cap=24; /* deliberate host stress allowance, not a hardware promise */
    for(unsigned i=0;i<NPART;++i) set_matrix(&trk[i],i%NELEM(MATRIX_PRESETS));
    test_performance();
    test_sounds();
    test_matrix_motion();
    test_matrix_randomization();
    test_note_delay();
    assert(!render_half_available(&trk[0]) && !render_half_set(0,RATE_22K));
    assert(!render_half_set(0,RATE_11K));
    assert(voice_weight(&trk[0])==8);
    /* 6 independent receive channels, two notes per channel. */
    for(unsigned i=0;i<NPART;++i) {
        note_event(i,48+i,74);
        note_event(i,60+i,108);
    }
    assert(render(100)>0);
    for(unsigned i=0;i<NPART;++i) {
        assert(held(&trk[i],48+i));
        assert(held(&trk[i],60+i));
        assert(held(&trk[i],48+i)->ph[0]!=0);
        assert(!held(&trk[i],48+i)->vjit);
    }
    assert(active_count()==12);
    assert(voice_work(0).work==12u*voice_weight(&trk[0]));
    for(unsigned i=0;i<NPART;++i)assert(mc_cost(&trk[i])==1u+2u*voice_weight(&trk[i]));
    voice_t *v=held(&trk[0],48), *v2=held(&trk[0],60);
    trk[0].p[P_ED_SHP]=0;
    trk[0].p[P_LD_SHP]=0;
    trk[0].p[P_E6]=20;
    trk[0].p[P_M1SRC]=MS_VEL;
    trk[0].p[P_M1DST]=MD_SHP;
    trk[0].p[P_M1AMT]=50;
    assert(render(32)>0);
    assert(v->s[4]%MX_PACK_BASE < v2->s[4]%MX_PACK_BASE);
    trk[0].p[P_M1AMT]=0;
    trk[0].p[P_LD_SHP]=50;
    trk[0].p[P_LRATE]=100;
    trk[0].p[P_LN11]=42;
    trk[0].p[P_E6]=64;
    assert(render(16)>0);
    int32_t initial_x=v->s[4], initial_y=v->s[4]/MX_PACK_BASE;
    unsigned moved_x=0,moved_y=0;
    for(unsigned k=0;k<128;++k) {
        render(1);
        moved_x|=(v->s[4]%MX_PACK_BASE != initial_x%MX_PACK_BASE);
        moved_y|=(v->s[4]/MX_PACK_BASE != initial_y);
    }
    assert(moved_x && moved_y && active_count()==12);
    /* Bank change and pitch bend while notes are held. */
    trk[0].p[P_E0]=2;
    midi_event(0xe0,0,127,127);
    assert(render(64)>0 && (v->s[7]&15)==2);
    /* Note Off through MIDI releases every track. */
    for(unsigned i=0;i<NPART;++i) {
        note_event(i,48+i,0);
        note_event(i,60+i,0);
    }
    render(2000);
    assert(active_count()==0);
    assert(render(256)==0);
    /* Per-voice DSP controls all have observable, deterministic outcomes. */
    probe_result a=voice_probe(&trk[0],127,3,80,0,0,0,64*256,0,1);
    probe_result x=voice_probe(&trk[0],127,100,80,0,0,0,64*256,0,1);
    assert(a.hash!=x.hash);
    probe_result b=voice_probe(&trk[0],127,3,80,127,0,0,64*256,0,1);
    probe_result b2=voice_probe(&trk[0],127,3,20,127,0,0,64*256,0,1);
    assert(b.hash!=b2.hash);
    probe_result both=voice_probe(&trk[0],127,3,80,64,0,0,64*256,0,1);
    assert(both.hash!=a.hash && both.hash!=b.hash);
    assert(voice_probe(&trk[0],127,3,80,64,12,0,64*256,0,1).hash!=both.hash);
    assert(voice_probe(&trk[0],127,3,80,64,0,32,90*256,0,1).hash!=both.hash);
    assert(!voice_probe(&trk[0],127,3,80,0,0,0,64*256,7,1).energy);
    assert(!voice_probe(&trk[0],127,3,80,127,0,0,64*256,0,7).energy);
    probe_result closed=voice_probe(&trk[0],0,100,80,0,0,0,64*256,0,1);
    assert(x.energy && closed.energy*20 < x.energy);

    /* Real ADSR attack and release rather than a constant test amplitude. */
    set_matrix(&trk[0],0);
    trk[0].p[P_ATK]=60;
    trk[0].p[P_REL]=30;
    trk[0].p[P_LD_SHP]=trk[0].p[P_ED_SHP]=0;
    note_event(0,60,100);
    render(1);
    voice_t *attack=held(&trk[0],60);
    assert(attack);
    int32_t first=attack->env_out;
    render(50);
    assert(attack->env_out>first);
    note_event(0,60,0);
    render(1);
    assert(attack->active && !attack->gate && attack->stage==3);
    render(4000);
    assert(!active_count() && !render(256));
    /* Exercise the normal stereo mixer and all three effect buses. */
    set_matrix(&trk[0],1);
    trk[0].p[P_PAN]=-64;
    trk[0].p[P_CHOR]=80; trk[0].p[P_DLY]=80; trk[0].p[P_REV]=80;
    note_event(0,60,100);
    assert(render(80)>0);
    uint64_t c=0,d=0,r=0,l=0,right=0;
    for(unsigned i=0;i<CTL;++i) {
        c+=(uint64_t)((int64_t)send_c[i]*send_c[i]);
        d+=(uint64_t)((int64_t)send_d[i]*send_d[i]);
        r+=(uint64_t)((int64_t)send_r[i]*send_r[i]);
        l+=(uint64_t)((int64_t)mix_l[i]*mix_l[i]);
        right+=(uint64_t)((int64_t)mix_r[i]*mix_r[i]);
    }
    assert(c && d && r && l>right);
    note_event(0,60,0);
    render(128);
    assert(!active_count());
    assert(render(64)>0); /* live FX tails after the voice released */
    printf("MATRIX integrated: 6 MIDI tracks, 12 host voices, per-voice velocity/LFO modulation, bank switching, independent oscillators, filter, ADSR, stereo/FX buses, FULL guard PASS\n");
    assert(resident.ops==storage_ops && resident.reads==storage_reads);
    puts("Resident source disconnect and zero storage I/O during rendering PASS");
    return 0;
}
