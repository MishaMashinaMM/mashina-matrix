/* SPDX-License-Identifier: GPL-3.0-only
 * MATRIX integrated engine: exercise the actual MASHINA DSP, voice and MIDI
 * paths, not a separate synth simulation. Native development only.
 */
#include "matrix_host.h"
#include "../../firmware/src/matrix/matrix_usb_selection.h"
#include <assert.h>
#include "nor_fixture.h"
#include "../../firmware/src/matrix/matrix_layout.h"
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
typedef struct { uint8_t *data; uint32_t cap, size, fail; } archive_output;
static int archive_write(void *ctx,uint32_t off,const uint8_t *p,uint32_t n)
{
    archive_output *o=ctx;
    if(off!=o->size || off>o->cap || n>o->cap-off || (o->fail && off+n>o->fail)) return -1;
    memcpy(o->data+off,p,n); o->size+=n; return 0;
}
static void archive_reseal(archive_output *o)
{
    mxp_put32(o->data+o->size-4,~mx_crc_update(UINT32_MAX,o->data,o->size-4));
}
static void test_portable_archives(void)
{
    mx_performance original,perf,got;
    assert(mxp_capture(&original,"ORIGINAL"));
    mx_bank saved[8];uint32_t sizes[8],crcs[8];
    memcpy(saved,matrix_banks,sizeof saved);
    memcpy(sizes,matrix_bank_sizes,sizeof sizes);memcpy(crcs,matrix_bank_crcs,sizeof crcs);
    /* Same bytes in two logical slots, plus explicit silence. */
    matrix_banks[3]=saved[0];matrix_bank_sizes[3]=sizes[0];matrix_bank_crcs[3]=crcs[0];
    track_t *t=&trk[0];mx_sound sounds[3],sound;
    t->p[P_E0]=0;t->p[P_E1]=3;t->p[P_MX_A_PATH]=MX_PATH_ORBIT;
    assert(mxs_capture(&sounds[0],t,"DUAL SAME"));
    t->p[P_E0]=1;t->p[P_E1]=0;t->p[P_MX_B_PATH]=MX_PATH_WANDER;
    assert(mxs_capture(&sounds[1],t,"OTHER"));
    t->p[P_E0]=7;t->p[P_E1]=1;
    assert(mxs_capture(&sounds[2],t,"SILENT A"));
    assert(mxp_capture(&perf,"PORTABLE"));
    static mxp_slots stored_projects;static mxs_directory stored_sounds;
    unsigned protected_mask=0;
    assert(mxps_save(&stored_projects,0,&perf));
    assert(mxs_save(&stored_sounds,31,&sounds[2]));
    assert(mxa_protected_empty(&original,&stored_projects,&stored_sounds,&protected_mask)==MXA_OK);
    assert(protected_mask&(1u<<7)); /* intentionally empty references survive other imports */
    archive_output o={malloc(8u*(MX_HEADER_BYTES+MX_MAX_PAYLOAD)+8192u),
                      8u*(MX_HEADER_BYTES+MX_MAX_PAYLOAD)+8192u,0,0};
    assert(o.data);
    mxa_info a; mxa_plan plan;
    assert(mxa_export(MXA_SOUND,sounds,1,archive_write,&o)==MXA_OK);
    assert(o.size==MXA_HEADER+MXS_BYTES+sizes[0]+4); /* dedup even across local slots */
    test_bytes bytes={o.data,o.size};mx_source src=bytes_source(&bytes);
    assert(mxa_open(&src,&a)==MXA_OK && a.banks==1 && a.count==1);
    assert(mxa_plan_import(&src,&a,0,NOR_ARENA,&plan)==MXA_OK && !plan.incoming[0]);
    assert(mxa_record(&src,&a,&plan,0,&sound,sizeof sound)==MXA_OK);
    assert(sound.b[MXS_PARAM]==0 && sound.b[MXS_PARAM+1]==0);
    assert(mxs_validate(sound.b,MXS_BYTES)==MXP_OK);

    o.size=0;
    assert(mxa_export(MXA_PERFORMANCE,&perf,1,archive_write,&o)==MXA_OK);
    bytes.size=src.size=o.size;
    assert(mxa_open(&src,&a)==MXA_OK && a.kind==MXA_PERFORMANCE);
    assert(mxa_plan_import(&src,&a,0,NOR_ARENA,&plan)==MXA_OK);
    assert(mxa_record(&src,&a,&plan,0,&got,sizeof got)==MXA_OK);
    assert(mxp_validate(got.b,MXP_BYTES)==MXP_OK);
    uint8_t expected_map[8]={0,1,2,0,4,5,6,4};
    mxa_remap(MXA_PERFORMANCE,perf.b,expected_map);
    assert(!memcmp(got.b,perf.b,MXP_BYTES));

    o.size=0;o.fail=100;
    assert(mxa_export(MXA_COLLECTION,sounds,3,archive_write,&o)==MXA_IO);
    o.size=0;o.fail=0;
    mx_sound bad=sounds[0];bad.b[MXS_CRC]^=1;
    assert(mxa_export(MXA_SOUND,&bad,1,archive_write,&o)==MXA_BAD && !o.size);
    assert(mxa_export(MXA_COLLECTION,sounds,3,archive_write,&o)==MXA_OK);
    bytes.size=src.size=o.size;
    assert(mxa_open(&src,&a)==MXA_OK && a.banks==3 && a.count==3);
    assert(o.size==MXA_HEADER+3*MXS_BYTES+sizes[0]+sizes[1]+4);
    uint32_t corrupt[]={0,4,8,11,16,MXA_HEADER,MXA_HEADER+MXS_PARAM,
                        a.offsets[0]+17,o.size-1};
    for(unsigned i=0;i<NELEM(corrupt);++i) {
        unsigned k=corrupt[i];o.data[k]^=1;
        assert(mxa_open(&src,&a)==MXA_BAD);o.data[k]^=1;
    }
    assert(mxa_open(&src,&a)==MXA_OK);
    /* Even a valid outer CRC cannot disguise malformed nested content. */
    o.data[a.offsets[0]+20]^=1;archive_reseal(&o);
    assert(mxa_open(&src,&a)==MXA_BAD);
    /* restore exact original archive */
    o.size=0;assert(mxa_export(MXA_COLLECTION,sounds,3,archive_write,&o)==MXA_OK);
    bytes.size=src.size=o.size;
    assert(mxa_open(&src,&a)==MXA_OK);
    src.size--;assert(mxa_open(&src,&a)==MXA_BAD);src.size++;
    assert(mxa_open(&src,&a)==MXA_OK);

    /* Different destination: populated unrelated bank, one matching bank
       at a different slot, two protected empty slots, one missing bank. */
    memset(matrix_banks,0,sizeof matrix_banks);
    memset(matrix_bank_sizes,0,sizeof matrix_bank_sizes);memset(matrix_bank_crcs,0,sizeof matrix_bank_crcs);
    matrix_banks[4]=saved[0];matrix_bank_sizes[4]=sizes[0];matrix_bank_crcs[4]=crcs[0];
    matrix_banks[1]=saved[2];matrix_bank_sizes[1]=sizes[2];matrix_bank_crcs[1]=crcs[2];
    assert(mxa_plan_import(&src,&a,129u,8192,&plan)==MXA_FULL);
    assert(mxa_plan_import(&src,&a,255u,NOR_ARENA,&plan)==MXA_FULL);
    assert(mxa_plan_import(&src,&a,129u,NOR_ARENA,&plan)==MXA_OK);
    assert(plan.slot[0]==4 && plan.slot[1]==2 && plan.slot[2]==0 && plan.incoming[2]==2);
    assert(plan.sizes[1]==sizes[2] && plan.crcs[1]==crcs[2] && !plan.sizes[7]);
    assert(mxa_record(&src,&a,&plan,1,&sound,sizeof sound)==MXA_OK);
    assert(sound.b[MXS_PARAM]==2 && sound.b[MXS_PARAM+1]==4);
    assert(mxs_validate(sound.b,MXS_BYTES)==MXP_BANK_MISMATCH);
    /* Use the existing atomic store with real archive slices as sources.
       This is simulated NOR only, not a hardware adapter. */
    static test_nor destination;nor_init(&destination);
    mx_storage store=nor_storage(&destination); mx_snapshot snap;
    mx_source set[8]={{0}};test_bytes retained[8];mxa_slice slices[8];
    for(unsigned j=0;j<8;++j) if(plan.sizes[j]) {
        if(plan.incoming[j]) {
            assert(mxa_bank_source(&src,&a,&plan,j,&slices[j],&set[j])==MXA_OK);
        } else {
            retained[j]=(test_bytes){mxa_resident(j),plan.sizes[j]};
            set[j]=bytes_source(&retained[j]);
        }
    }
    /* Another valid MTR1 of identical size must not pass the planned
       identity guard, even before the first erase of a new NOR generation. */
    assert(sizes[2]==a.sizes[1]);
    memcpy(o.data+a.offsets[1],saved[2].payload-MX_HEADER_BYTES,sizes[2]);
    assert(mx_store_replace(&store,set,&snap)!=MX_STORE_OK && !destination.ops);
    memcpy(o.data+a.offsets[1],saved[1].payload-MX_HEADER_BYTES,sizes[1]);
    assert(mx_store_replace(&store,set,&snap)==MX_STORE_OK);
    for(unsigned j=0;j<8;++j) if(plan.sizes[j]) {
        uint32_t n=0;const uint8_t *p=mx_store_view(&store,&snap,j,&n);
        assert(n==plan.sizes[j] && mx_bank_open(&matrix_banks[j],p,n));
        matrix_bank_sizes[j]=n;matrix_bank_crcs[j]=~mx_crc_update(UINT32_MAX,p,n);
    }
    assert(mxs_validate(sound.b,MXS_BYTES)==MXP_OK);
    assert(mxa_record(&src,&a,&plan,2,&sound,sizeof sound)==MXA_OK);
    assert(sound.b[MXS_PARAM]==0 && !matrix_bank_sizes[0]);
    assert(mxs_validate(sound.b,MXS_BYTES)==MXP_OK);
    /* No original firmware state or backing resident bytes were mutated. */
    memcpy(matrix_banks,saved,sizeof saved);memcpy(matrix_bank_sizes,sizes,sizeof sizes);
    memcpy(matrix_bank_crcs,crcs,sizeof crcs);
    assert(mxp_restore(original.b,MXP_BYTES)==MXP_OK);
    free(o.data);
    puts("MXA1: portable sound, collection, performance; bank dedup, remap, silence, capacity, corruption and simulated NOR import PASS");
}
/* Keep backup fixtures small enough to exhaustively test every NOR
 * operation under three failure modes, including a completed commit
 * header whose program callback still reports failure. */
typedef struct { test_bytes first,second; unsigned passes; } backup_changing;
static int backup_changing_read(void *ctx,uint32_t off,uint8_t *dst,uint32_t n)
{
    backup_changing *c=ctx;
    if(!off) ++c->passes;
    return bytes_read(c->passes>=3?&c->second:&c->first,off,dst,n);
}
static void fixture_bank(unsigned i,const uint8_t *p,uint32_t n)
{
    assert(mx_bank_open(&matrix_banks[i],p,n));
    matrix_bank_sizes[i]=n;matrix_bank_crcs[i]=~mx_crc_update(UINT32_MAX,p,n);
}
/* Full physical address-space simulation. Deliberately distinct outside
 * bytes detect a bad adapter offset, not just relative-arena corruption. */
typedef struct { uint8_t data[MXL_CAPACITY];unsigned writes,bank_writes,fail_write; } layout_nor;
static int layout_read(void *ctx,uint32_t off,uint8_t *dst,uint32_t n)
{
    layout_nor *f=ctx;uint32_t p;
    if(!mxl_translate(MXL_READ,off,n,&p)) return -1;
    memcpy(dst,f->data+p,n);return 0;
}
static const uint8_t *layout_map(void *ctx,uint32_t off,uint32_t n)
{
    layout_nor *f=ctx;uint32_t p;
    return mxl_translate(MXL_MAP,off,n,&p)?f->data+p:0;
}
static int layout_erase(void *ctx,uint32_t off)
{
    layout_nor *f=ctx;uint32_t p;
    if(!mxl_translate(MXL_ERASE,off,MXL_SECTOR,&p)) return -1;
    if(f->fail_write && f->writes+1u==f->fail_write)return -1;
    memset(f->data+p,255,MXL_SECTOR);++f->writes;f->bank_writes+=off>=MXL_META_BYTES;return 0;
}
static int layout_program(void *ctx,uint32_t off,const uint8_t *src,uint32_t n)
{
    layout_nor *f=ctx;uint32_t p;
    if(!mxl_translate(MXL_PROGRAM,off,n,&p)) return -1;
    if(f->fail_write && f->writes+1u==f->fail_write)return -1;
    for(uint32_t i=0;i<n;++i) {
        assert((f->data[p+i]&src[i])==src[i]);f->data[p+i]&=src[i];
    }
    ++f->writes;f->bank_writes+=off>=MXL_META_BYTES;return 0;
}
static uint8_t layout_sentinel(uint32_t i,unsigned seed)
{
    return (uint8_t)(i^(i>>8)^(i>>15)^seed);
}
static void test_layout_persistence(const mx_source *first,const mx_source *next,const mx_source *metadata)
{
    static layout_nor f;
    for(unsigned chip=0;chip<2;++chip) {
        assert(mxl_geometry(chip?MXL_NEW_JEDEC:MXL_OLD_JEDEC,MXL_CAPACITY,
                            MXL_VM_BEGIN,MXL_VM_BEGIN,MXL_VM_END-MXL_VM_BEGIN));
        f.writes=f.bank_writes=0;
        for(uint32_t i=0;i<MXL_CAPACITY;++i) f.data[i]=layout_sentinel(i,chip?0x35:0xc2);
        mxn_storage s={&f,layout_read,layout_erase,layout_program,layout_map,MXL_END-MXL_BEGIN};
        mxn_reader snap;
        /* Another firmware's data is not implicit permission to format. */
        assert(mxn_mount(&s,&snap,0)==MX_STORE_CORRUPT && !f.writes);
        assert(mxn_replace(&s,first,MXN_SAVE_METADATA,&snap)==MX_STORE_INVALID && !f.writes);
        assert(mxn_replace(&s,first,0,&snap)==MX_STORE_INVALID && !f.writes);
        assert(mxn_replace(&s,first,MXN_RESTORE_CONFIRMED,&snap)==MX_STORE_OK);
        uint32_t kept=snap.physical[0];unsigned bw=f.bank_writes;
        assert(mxn_replace(&s,next,MXN_RESTORE_CONFIRMED,&snap)==MX_STORE_OK);
        assert(snap.physical[0]==kept && f.bank_writes>bw);
        bw=f.bank_writes;
        assert(mxn_replace(&s,metadata,MXN_SAVE_METADATA,&snap)==MX_STORE_OK && f.bank_writes==bw);
        static mxb_state stage;mxb_info info;matrix_blob banks[8];
        assert(mxn_stage(&s,&info,&stage,banks)==MXA_OK && stage.valid && info.crc==snap.info.crc);
        for(uint32_t i=0;i<MXL_CAPACITY;++i)
            if(i<MXL_BEGIN || i>=MXL_END)assert(f.data[i]==layout_sentinel(i,chip?0x35:0xc2));
        assert(layout_erase(&f,MXL_END-MXL_BEGIN)==-1);
        assert(layout_program(&f,0xffffffffu,(const uint8_t *)"x",1)==-1);
    }
    assert(MXL_BANK_BYTES==278528u);
    assert(mxb_metadata_bytes(15,UINT32_MAX,255)+4==10220u);
    puts("MXN1 full 1 MiB NOR: explicit destructive restore, metadata-only writes, both chip geometries and excluded bytes unchanged PASS");
}
static mxn_storage test_persist_storage(test_nor *n)
{
    return (mxn_storage){n,nor_read,nor_erase,nor_program,nor_map,sizeof n->data};
}
static void test_backup_persistence(void)
{
    mx_performance original,live;
    assert(mxp_capture(&original,"BEFORE BACKUP"));
    mx_bank saved[8];uint32_t sizes[8],crcs[8];
    memcpy(saved,matrix_banks,sizeof saved);memcpy(sizes,matrix_bank_sizes,sizeof sizes);
    memcpy(crcs,matrix_bank_crcs,sizeof crcs);
    memset(matrix_banks,0,sizeof matrix_banks);
    memset(matrix_bank_sizes,0,sizeof matrix_bank_sizes);memset(matrix_bank_crcs,0,sizeof matrix_bank_crcs);
    fixture_bank(0,matrix_factory_additive,sizeof matrix_factory_additive);
    fixture_bank(3,matrix_factory_additive,sizeof matrix_factory_additive); /* alias */
    fixture_bank(2,matrix_factory_formant,sizeof matrix_factory_formant); /* unreferenced bank */
    for(unsigned i=0;i<NTRK;++i) {
        trk[i].p[P_E0]=0;trk[i].p[P_E1]=i==5?7:3;
    }
    trk[0].p[P_MX_A_PATH]=MX_PATH_ORBIT;
    assert(mxp_capture(&live,"LIVE EDIT"));
    static mxp_slots stored;static mxs_directory sounds;static mxm_directory motions;
    memset(&stored,0,sizeof stored);memset(&sounds,0,sizeof sounds);memset(&motions,0,sizeof motions);
    assert(mxps_save(&stored,3,&live));
    mx_sound sound;
    assert(mxs_capture(&sound,&trk[0],"SOUND") && mxs_save(&sounds,31,&sound));
    assert(mxm_save(&motions,7,&trk[0],0,"MOTION"));
    mx_device device;mxd_init(&device);device.b[MXD_SCOPE]=1;device.b[MXD_USB]=5;
    device.b[MXD_LOAD]=2;device.b[MXD_SLEEP]=4;
    mxp_put32(device.b+MXD_FAVORITES,1u<<31);
    unsigned cc=2;while(!ml_free_cc(cc))++cc;
    device.b[MXD_LEARN]=128u|cc;device.b[MXD_LEARN+1]=5;
    device.b[MXD_LEARN+2]=(uint8_t)mxp_index(P_MX_B_RATE);mxd_seal(&device);
    assert(mxd_validate(&device));
    mx_device duplicate=device;
    memcpy(duplicate.b+MXD_LEARN+3,device.b+MXD_LEARN,3);mxd_seal(&duplicate);
    assert(!mxd_validate(&duplicate));
    archive_output old={malloc(65536),65536,0,0},newer={malloc(65536),65536,0,0};
    assert(old.data && newer.data);
    assert(mxb_export(&live,&stored,&sounds,&motions,&device,archive_write,&old)==MXA_OK);
    assert(old.size==mxb_metadata_bytes(8,1u<<31,128)+2*sizeof matrix_factory_additive+4);
    test_bytes first={old.data,old.size};mx_source src=bytes_source(&first);
    mxb_info info;static mxb_state stage;
    assert(mxb_open(&src,&info,&stage)==MXA_OK && stage.valid && mxb_stage_ready(&stage,&info));
    assert(info.offsets[0]==info.offsets[3] && info.sizes[2] && !info.sizes[7]);
    assert(stage.projects.used==8 && stage.sounds.used==(1u<<31) && info.motions==128);
    assert(!memcmp(&stage.live,&live,sizeof live) && !memcmp(stage.device.b,device.b,MXD_BYTES));
    assert(!memcmp(&stage.projects.record[3],&stored.record[3],sizeof live));
    assert(!memcmp(stage.sounds.record[31].b,sound.b,MXS_BYTES));
    assert(!memcmp(stage.motions.record[7].b,motions.record[7].b,MXM_BYTES));
    unsigned offsets[]={0,8,10,MXB_BANKS+8,MXB_HEADER+MXP_CRC,
        MXB_HEADER+MXP_BYTES+MXD_CRC,info.offsets[2]+20,old.size-1};
    for(unsigned i=0;i<NELEM(offsets);++i) {
        old.data[offsets[i]]^=1;
        assert(mxb_open(&src,&info,&stage)==MXA_BAD && !stage.valid);
        old.data[offsets[i]]^=1;
    }
    assert(mxb_open(&src,&info,&stage)==MXA_OK);
    /* Re-sealed invalid preference never becomes staged state. */
    mx_device bad=device;bad.b[MXD_USB]=6;mxd_seal(&bad);
    memcpy(old.data+MXB_HEADER+MXP_BYTES,bad.b,MXD_BYTES);archive_reseal(&old);
    assert(mxb_open(&src,&info,&stage)==MXA_BAD && !stage.valid);
    memcpy(old.data+MXB_HEADER+MXP_BYTES,device.b,MXD_BYTES);archive_reseal(&old);
    assert(mxb_open(&src,&info,&stage)==MXA_OK);
    src.size--;assert(mxb_open(&src,&info,&stage)==MXA_BAD && !stage.valid);src.size++;

    static test_nor nor,initial,trial;
    nor_init(&nor);mxn_storage store=test_persist_storage(&nor);mxn_reader snap,prior;
    assert(mxn_mount(&store,&snap,0)==MX_STORE_EMPTY);
    mxn_storage tiny=store;tiny.region_bytes=MXN_META_BYTES+MX_STORE_SECTOR;
    assert(mxn_replace(&tiny,&src,MXN_RESTORE_CONFIRMED,&snap)==MX_STORE_FULL && !nor.ops);
    assert(mxn_replace(&store,&src,MXN_SAVE_METADATA,&snap)==MX_STORE_INVALID && !nor.ops);
    assert(mxn_replace(&store,&src,MXN_RESTORE_CONFIRMED,&prior)==MX_STORE_OK);
    initial=nor;initial.ops=initial.reads=0;
    /* Change one bank AND live/device state. Identical bank is retained. */
    fixture_bank(2,matrix_factory_fm,sizeof matrix_factory_fm);
    trk[0].p[P_E4]=17;assert(mxp_capture(&live,"NEW LIVE"));
    device.b[MXD_SLEEP]=1;mxd_seal(&device);
    assert(mxb_export(&live,&stored,&sounds,&motions,&device,archive_write,&newer)==MXA_OK);
    assert(newer.size==old.size);
    test_bytes second={newer.data,newer.size};mx_source next=bytes_source(&second);
    uint32_t before=nor.ops;
    assert(mxn_replace(&store,&next,MXN_SAVE_METADATA,&snap)==MX_STORE_INVALID && nor.ops==before);
    assert(mxn_replace_checked(&store,&next,MXN_RESTORE_CONFIRMED,&snap,&prior.info)==MX_STORE_INVALID && nor.ops==before);
    mxb_info confirmed;assert(mxb_open(&next,&confirmed,0)==MXA_OK);
    assert(mxn_replace_checked(&store,&next,MXN_RESTORE_CONFIRMED,&snap,&confirmed)==MX_STORE_OK);
    unsigned operations=nor.ops-before;
    uint32_t newcrc=snap.info.crc;
    assert(newcrc!=prior.info.crc && operations>2 && snap.physical[0]==prior.physical[0]);
    assert(snap.physical[0]==snap.physical[3] && snap.physical[0]!=snap.physical[2]);
    matrix_blob banks[8];
    assert(mxn_stage(&store,&info,&stage,banks)==MXA_OK);
    assert(stage.valid && !memcmp(stage.live.b,live.b,MXP_BYTES));
    assert(banks[0].bytes==banks[3].bytes && !banks[7].bytes);
    assert(banks[2].length==sizeof matrix_factory_fm &&
           !memcmp(banks[2].bytes,matrix_factory_fm,banks[2].length));
    assert(mxb_stage_ready(&stage,&info));
    /* A mounted virtual MXB reconstructs exactly the original backup. */
    mx_source mounted=mxn_source(&snap);
    uint8_t buf[333];
    for(uint32_t off=0;off<mounted.size;) {
        uint32_t n=mounted.size-off;if(n>sizeof buf)n=sizeof buf;
        assert(!mounted.read(mounted.ctx,off,buf,n) && !memcmp(buf,newer.data+off,n));off+=n;
    }
    /* On interruption the old/new verified state OR an unavailable state
       is allowed, never a mixed successful mount. No automatic recovery. */
    unsigned unavailable=0;
    for(unsigned mode=0;mode<3;++mode)for(unsigned cut=1;cut<=operations;++cut) {
        trial=initial;trial.cut=cut;trial.partial=(int)mode;
        mxn_storage ts=test_persist_storage(&trial);
        assert(mxn_replace(&ts,&next,MXN_RESTORE_CONFIRMED,&snap)!=MX_STORE_OK);
        trial.cut=0;mx_status state=mxn_mount(&ts,&snap,0);
        assert(state==MX_STORE_OK || state==MX_STORE_EMPTY || state==MX_STORE_CORRUPT);
        if(state==MX_STORE_OK)assert(snap.info.crc==prior.info.crc ||
            (snap.info.crc==newcrc && cut==operations));
        else ++unavailable;
    }
    assert(unavailable);
    /* Source substitution cannot commit a mixed archive. */
    trial=initial;mxn_storage ts=test_persist_storage(&trial);
    backup_changing change={first,second,0};mx_source changing={backup_changing_read,&change,old.size};
    assert(mxn_replace(&ts,&changing,MXN_RESTORE_CONFIRMED,&snap)!=MX_STORE_OK);
    assert(mxn_mount(&ts,&snap,0)!=MX_STORE_OK);
    trial=initial;trial.fail_read=1;
    assert(mxn_replace(&ts,&next,MXN_RESTORE_CONFIRMED,&snap)==MX_STORE_IO && !trial.ops);

    /* Re-sealed commit with bad physical aliases/overlap is rejected. */
    trial=nor;ts=test_persist_storage(&trial);
    mxp_put32(trial.data+20+4*3,prior.physical[2]);
    mxp_put32(trial.data+MXN_HCRC,~mx_crc_update(UINT32_MAX,trial.data,MXN_HCRC));
    assert(mxn_mount(&ts,&snap,0)==MX_STORE_CORRUPT);
    trial=nor;ts=test_persist_storage(&trial);
    mxp_put32(trial.data+20+4*2,MXN_META_BYTES-MX_STORE_SECTOR);
    mxp_put32(trial.data+MXN_HCRC,~mx_crc_update(UINT32_MAX,trial.data,MXN_HCRC));
    assert(mxn_mount(&ts,&snap,0)==MX_STORE_CORRUPT);

    /* Corrupt payload rejects mount and stage, no fallback/auto-erase. */
    assert(mxn_mount(&store,&snap,0)==MX_STORE_OK);
    nor.data[snap.physical[2]+20]^=1;
    before=nor.ops;
    assert(mxn_mount(&store,&snap,0)==MX_STORE_CORRUPT);
    assert(mxn_stage(&store,&info,&stage,banks)==MXA_BAD && !stage.valid && nor.ops==before);
    /* Explicit confirmed backup restore replaces damaged state. */
    assert(mxn_replace(&store,&src,MXN_RESTORE_CONFIRMED,&snap)==MX_STORE_OK);
    assert(mxn_stage(&store,&info,&stage,banks)==MXA_OK && !mxb_stage_ready(&stage,&info));
    assert(matrix_rebind_restore(banks,8));
    assert(mxb_stage_ready(&stage,&info) && mxp_restore(stage.live.b,MXP_BYTES)==MXP_OK);
    assert(trk[0].p[P_MX_A_PATH]==MX_PATH_ORBIT);

    /* Create metadata-only variation on the new bank set. */
    fixture_bank(2,matrix_factory_fm,sizeof matrix_factory_fm);
    trk[0].p[P_E4]=22;assert(mxp_capture(&live,"META ONLY"));
    archive_output meta={malloc(65536),65536,0,0};assert(meta.data);
    assert(mxb_export(&live,&stored,&sounds,&motions,&device,archive_write,&meta)==MXA_OK);
    test_bytes third={meta.data,meta.size};mx_source metadata=bytes_source(&third);
    test_layout_persistence(&src,&next,&metadata);
    free(meta.data);
    memcpy(matrix_banks,saved,sizeof saved);memcpy(matrix_bank_sizes,sizes,sizeof sizes);
    memcpy(matrix_bank_crcs,crcs,sizeof crcs);assert(mxp_restore(original.b,MXP_BYTES)==MXP_OK);
    free(old.data);free(newer.data);
    printf("MXB1/MXD1 and MXN1: %u interrupted writes, %u unavailable states, no mixed commits, source substitution and deliberate reload PASS\n",3u*operations,unavailable);
}

/* A retained middle extent can fragment a completely full pool. A
 * complete external restore may repack; no reserved scratch sectors. */
static void test_persist_fragmentation(void)
{
    static test_nor nor;nor_init(&nor);
    mxn_storage storage=test_persist_storage(&nor);
    storage.region_bytes=MXN_META_BYTES+6*MX_STORE_SECTOR;
    mxn_reader current={.s=&storage},next={.s=&storage};
    current.info.sizes[0]=sizeof matrix_factory_additive;
    current.info.crcs[0]=~mx_crc_update(UINT32_MAX,matrix_factory_additive,sizeof matrix_factory_additive);
    current.physical[0]=MXN_META_BYTES+2*MX_STORE_SECTOR;
    memcpy(nor.data+current.physical[0],matrix_factory_additive,sizeof matrix_factory_additive);
    next.info.sizes[0]=current.info.sizes[0];next.info.crcs[0]=current.info.crcs[0];
    next.info.sizes[1]=13840;next.info.crcs[1]=123;
    next.info.offsets[1]=sizeof matrix_factory_additive;
    /* Plan only: second bank bytes are not read unless program starts.
       Full restore always calls mxb_open first, tested separately. */
    test_bytes bytes={matrix_factory_additive,sizeof matrix_factory_additive};
    mx_source src=bytes_source(&bytes);unsigned keep;
    assert(mxn_plan(&src,&current,&next,MXN_IMPORT,&keep)==MX_STORE_FULL && !nor.ops);
    memset(next.physical,0,sizeof next.physical);
    assert(mxn_plan(&src,&current,&next,MXN_RESTORE_CONFIRMED,&keep)==MX_STORE_OK);
    assert(!keep && next.physical[0]==MXN_META_BYTES &&
           next.physical[1]==MXN_META_BYTES+2*MX_STORE_SECTOR && !nor.ops);
    puts("MXN1 fragmented full pool planning: external restore repack without scratch or mutation PASS");
}
/* Produce large, valid MTR1 fixtures by repeating existing original
 * bandlimited node data. This tests storage size, not audio character. */
static uint8_t *large_bank(unsigned axis,const uint8_t *base,uint32_t *length)
{
    uint32_t n=axis*axis*MX_LEVELS*MX_TABLE_SAMPLES*2u;
    uint8_t *p=malloc(MX_HEADER_BYTES+n);assert(p);
    memcpy(p,base,MX_HEADER_BYTES);p[4]=p[5]=(uint8_t)axis;mxp_put32(p+8,n);
    uint32_t base_n=mx_read32(base+8);
    for(uint32_t i=0;i<n;++i)p[MX_HEADER_BYTES+i]=base[MX_HEADER_BYTES+i%base_n];
    uint32_t crc=mx_crc_update(UINT32_MAX,p,12);
    mxp_put32(p+12,~mx_crc_update(crc,p+MX_HEADER_BYTES,n));
    *length=MX_HEADER_BYTES+n;return p;
}
/* Exercise the real partial-import stream and single-copy planner, with
 * bank bytes sourced from both mapped NOR and an independent archive. */
static void test_usb_ui_selection(void)
{
    mxu_ui_selection s={0};
    assert(s.kind==MXU_BACKUP && !mxu_ui_turn(&s,1,1,6) && !mxu_ui_turn(&s,2,1,6));
    assert(mxu_ui_turn(&s,0,1,6) && s.kind==MXU_SOUND);
    assert(mxu_ui_turn(&s,1,31,6) && mxu_ui_slot(&s)==31);
    assert(!mxu_ui_turn(&s,1,1,6));
    assert(mxu_ui_turn(&s,2,5,6) && mxu_ui_track(&s,6)==5 && mxu_ui_track(&s,4)==3);
    assert(mxu_ui_turn(&s,0,1,6) && s.kind==MXU_COLLECTION);
    assert(!mxu_ui_turn(&s,1,1,6) && !mxu_ui_turn(&s,2,1,6));
    assert(mxu_ui_turn(&s,0,1,6) && s.kind==MXU_PERFORMANCE);
    assert(!mxu_ui_turn(&s,1,1,6) && !mxu_ui_turn(&s,2,1,6));
    assert(mxu_ui_turn(&s,0,1,6) && s.kind==MXU_BANK);
    assert(mxu_ui_turn(&s,1,7,6) && mxu_ui_slot(&s)==7);
    assert(!mxu_ui_turn(&s,2,-1,6));
    assert(mxu_ui_turn(&s,0,1,6) && s.kind==MXU_MOTION);
    assert(mxu_ui_turn(&s,1,7,6) && mxu_ui_lane(&s)==0 && mxu_ui_slot(&s)==7);
    assert(mxu_ui_turn(&s,1,1,6) && mxu_ui_lane(&s)==1 && mxu_ui_slot(&s)==0);
    assert(mxu_ui_turn(&s,1,1000,6) && mxu_ui_lane(&s)==1 && mxu_ui_slot(&s)==7);
    assert(!mxu_ui_turn(&s,0,1,6) && !mxu_ui_turn(&s,1,1,6));
    assert(mxu_ui_turn(&s,2,-1,4) && mxu_ui_track(&s,4)==2);
    assert(mxu_ui_turn(&s,0,-4,6) && s.kind==MXU_SOUND && mxu_ui_slot(&s)==31);
    assert(mxu_ui_turn(&s,0,3,6) && s.kind==MXU_BANK && mxu_ui_slot(&s)==7);
    assert(mxu_ui_turn(&s,0,1,6) && s.kind==MXU_MOTION && mxu_ui_lane(&s)==1 && mxu_ui_slot(&s)==7);
    assert(mxu_ui_turn(&s,0,-1000,6) && s.kind==MXU_BACKUP);
    assert(!mxu_ui_turn(&s,0,-1,6));
    puts("MATRIX USB UI: all six types, independent slots, A/B motion range, track selector and bounds PASS");
}
static void test_partial_imports(void)
{
    mx_performance original;assert(mxp_capture(&original,"ORIGINAL"));
    mx_bank views[8];uint32_t sizes[8],crcs[8];
    memcpy(views,matrix_banks,sizeof views);memcpy(sizes,matrix_bank_sizes,sizeof sizes);
    memcpy(crcs,matrix_bank_crcs,sizeof crcs);
    memset(matrix_banks,0,sizeof matrix_banks);memset(matrix_bank_sizes,0,sizeof matrix_bank_sizes);
    memset(matrix_bank_crcs,0,sizeof matrix_bank_crcs);
    fixture_bank(0,matrix_factory_additive,sizeof matrix_factory_additive);
    fixture_bank(1,matrix_factory_fm,sizeof matrix_factory_fm);
    fixture_bank(2,matrix_factory_formant,sizeof matrix_factory_formant);
    for(unsigned i=0;i<NTRK;++i){trk[i].p[P_E0]=0;trk[i].p[P_E1]=1;}
    trk[0].p[P_E0]=2;trk[0].p[P_MX_A_PATH]=MX_PATH_ORBIT;
    mx_sound sound;mx_performance performance;mx_motion_preset motion;
    assert(mxs_capture(&sound,&trk[0],"IMPORT SOUND"));
    assert(mxp_capture(&performance,"IMPORT PROJECT"));
    assert(mxm_capture(&motion,&trk[0],0,"IMPORT MOVE"));
    archive_output files[3];
    for(unsigned i=0;i<3;++i) {
        files[i]=(archive_output){malloc(65536),65536,0,0};assert(files[i].data);
        if(i==2)assert(mxa_export(MXA_PERFORMANCE,&performance,1,archive_write,&files[i])==MXA_OK);
        else assert(mxa_export(i+1,&sound,1,archive_write,&files[i])==MXA_OK);
    }
    /* Target has two existing banks and a deliberately silent referenced
     * slot 2; the imported missing bank must go to slot 3 instead. */
    memset(&matrix_banks[2],0,sizeof matrix_banks[2]);matrix_bank_sizes[2]=matrix_bank_crcs[2]=0;
    trk[0].p[P_E0]=2;trk[0].p[P_MX_A_PATH]=MX_PATH_OFF;
    static mxb_state base,stage,got;memset(&base,0,sizeof base);
    assert(mxp_capture(&base.live,"DESTINATION"));mxd_init(&base.device);mxd_seal(&base.device);
    assert(mxps_save(&base.projects,2,&base.live));
    assert(mxs_capture(&sound,&trk[1],"KEEP SOUND") && mxs_save(&base.sounds,31,&sound));
    assert(mxm_save(&base.motions,7,&trk[0],0,"KEEP MOTION"));
    static mxb_stream stream;
    assert(mxb_prepare(&base.live,&base.projects,&base.sounds,&base.motions,&base.device,&stream)==MXA_OK);
    static test_nor nor;nor_init(&nor);mxn_storage store=test_persist_storage(&nor);
    mxn_reader prior,next;mx_source full=mxb_stream_source(&stream);
    assert(mxn_replace(&store,&full,MXN_IMPORT,&prior)==MX_STORE_INVALID && !nor.ops);
    assert(mxn_replace(&store,&full,MXN_IMPORT_INIT,&prior)==MX_STORE_OK);
    uint32_t initial_ops=nor.ops;
    assert(mxn_replace(&store,&full,MXN_IMPORT_INIT,&next)==MX_STORE_INVALID && nor.ops==initial_ops);
    matrix_blob banks[8];mxb_info confirmed;
    assert(mxn_stage(&store,&confirmed,&got,banks)==MXA_OK && matrix_rebind_restore(banks,8));
    uint32_t length;uint8_t *bank_data=large_bank(3,matrix_factory_fm,&length);
    test_bytes bank_bytes={bank_data,length},motion_bytes={motion.b,MXM_BYTES};
    for(unsigned kind=MXU_SOUND;kind<=MXU_MOTION;++kind) {
        stage=base;unsigned bank_slot=99;
        test_bytes bytes=kind<=MXU_PERFORMANCE?(test_bytes){files[kind-1].data,files[kind-1].size}:
            kind==MXU_BANK?bank_bytes:motion_bytes;
        mx_source input=bytes_source(&bytes);
        uint32_t ops=nor.ops;
        assert(mxi_stage(&input,kind,0,4,1,&stage,&stream,&bank_slot)==MXA_OK);
        full=mxb_stream_source(&stream);
        assert(mxb_open(&full,&confirmed,0)==MXA_OK);
        assert(nor.ops==ops);
        if(kind==MXU_SOUND) {
            assert(confirmed.sizes[3] && !confirmed.sizes[2]);
            assert(stage.sounds.used==((1u<<31)|(1u<<4)));
            assert(stage.sounds.record[4].b[MXS_PARAM]==3);
            assert(stage.live.b[MXP_TRACK+mxp_index(P_E0)]==3);
            /* The USB waveform changes after confirmation: no erase. */
            files[0].data[files[0].size-10]^=1;
            assert(mxn_replace_checked(&store,&full,MXN_IMPORT,&next,&confirmed)!=MX_STORE_OK && nor.ops==ops);
            files[0].data[files[0].size-10]^=1;
        } else if(kind==MXU_COLLECTION)assert(stage.sounds.used==1u && !memcmp(&stage.live,&base.live,sizeof base.live));
        else if(kind==MXU_PERFORMANCE)assert(!memcmp(stage.live.b+MXP_NAME,performance.b+MXP_NAME,MXP_NAME_LEN));
        else if(kind==MXU_BANK)assert(bank_slot==4 && confirmed.sizes[4]==length);
        else assert(mxm_used(&stage.motions,4) && mxm_used(&stage.motions,7));
        assert(!memcmp(&stage.projects,&base.projects,sizeof base.projects));
        assert(!memcmp(&stage.device,&base.device,sizeof base.device));
        assert(mxn_replace_checked(&store,&full,MXN_IMPORT,&next,&confirmed)==MX_STORE_OK);
        for(unsigned i=0;i<8;++i)if(prior.info.sizes[i])assert(next.physical[i]==prior.physical[i]);
        assert(mxn_stage(&store,&confirmed,&got,banks)==MXA_OK && matrix_rebind_restore(banks,8));
        assert(!memcmp(got.live.b,stage.live.b,MXP_BYTES));
        assert(got.sounds.used==stage.sounds.used);
        base=got;prior=next;
    }
    /* A raw bank already resident must reuse its identity, not consume a slot. */
    mx_source input=bytes_source(&bank_bytes);unsigned slot=99;stage=base;
    assert(mxi_stage(&input,MXU_BANK,0,0,0,&stage,&stream,&slot)==MXA_OK && slot==4);
    bank_data[20]^=1;stage=base;assert(mxi_stage(&input,MXU_BANK,0,0,0,&stage,&stream,&slot)!=MXA_OK);bank_data[20]^=1;
    for(unsigned i=0;i<3;++i)free(files[i].data);free(bank_data);
    memcpy(matrix_banks,views,sizeof views);memcpy(matrix_bank_sizes,sizes,sizeof sizes);
    memcpy(matrix_bank_crcs,crcs,sizeof crcs);assert(mxp_restore(original.b,MXP_BYTES)==MXP_OK);
    puts("MATRIX USB partial imports: MXS/MXC/MXP/MXT/MXM, real mixed source, protected silence, retained extents, commit and source substitution PASS");
}
static void test_bank_removal(void)
{
    mx_performance original;assert(mxp_capture(&original,"ORIGINAL"));
    mx_bank saved[8];uint32_t sizes[8],crcs[8];
    memcpy(saved,matrix_banks,sizeof saved);memcpy(sizes,matrix_bank_sizes,sizeof sizes);
    memcpy(crcs,matrix_bank_crcs,sizeof crcs);
    memset(matrix_banks,0,sizeof matrix_banks);memset(matrix_bank_sizes,0,sizeof matrix_bank_sizes);
    memset(matrix_bank_crcs,0,sizeof matrix_bank_crcs);
    fixture_bank(0,matrix_factory_additive,sizeof matrix_factory_additive);
    fixture_bank(1,matrix_factory_fm,sizeof matrix_factory_fm);
    fixture_bank(2,matrix_factory_formant,sizeof matrix_factory_formant);
    fixture_bank(3,matrix_factory_additive,sizeof matrix_factory_additive); /* alias */
    uint32_t len;uint8_t *large=large_bank(3,matrix_factory_additive,&len);
    fixture_bank(4,large,len);
    static mxb_state base,stage;memset(&base,0,sizeof base);
    for(unsigned i=0;i<NTRK;++i)trk[i].p[P_E0]=trk[i].p[P_E1]=0;
    trk[0].p[P_E0]=1;mx_sound sound;
    assert(mxs_capture(&sound,&trk[0],"KEEP SOUND") && mxs_save(&base.sounds,7,&sound));
    trk[0].p[P_E0]=2;mx_performance project;
    assert(mxp_capture(&project,"KEEP PROJECT") && mxps_save(&base.projects,2,&project));
    trk[0].p[P_E0]=0;assert(mxp_capture(&base.live,"REMOVE TEST"));mxd_init(&base.device);mxd_seal(&base.device);
    static mxb_stream stream;
    for(unsigned i=0;i<3;++i)
        assert(mxi_remove_prepare(i,&base.live,&base.projects,&base.sounds,&base.motions,&base.device,&stream)==MXA_BAD);
    assert(mxi_remove_prepare(5,&base.live,&base.projects,&base.sounds,&base.motions,&base.device,&stream)==MXA_BAD);
    assert(mxb_prepare(&base.live,&base.projects,&base.sounds,&base.motions,&base.device,&stream)==MXA_OK);
    mx_source src=mxb_stream_source(&stream);
    static layout_nor f;memset(&f,0,sizeof f);memset(f.data,255,sizeof f.data);
    mxn_storage store={&f,layout_read,layout_erase,layout_program,layout_map,MXL_END-MXL_BEGIN};
    mxn_reader old,next;assert(mxn_replace(&store,&src,MXN_REMOVE,&old)==MX_STORE_INVALID && !f.writes);
    assert(mxn_replace(&store,&src,MXN_RESTORE_CONFIRMED,&old)==MX_STORE_OK);
    assert(old.physical[0]==old.physical[3]);uint32_t released=old.physical[4];
    mxb_info info;matrix_blob banks[8];
    assert(mxn_stage(&store,&info,&stage,banks)==MXA_OK && matrix_rebind_restore(banks,8));
    uint32_t pool=mxi_pool_used();unsigned writes=f.writes,bw=f.bank_writes;
    assert(mxn_replace(&store,&src,MXN_REMOVE,&next)==MX_STORE_INVALID && f.writes==writes);
    /* Refuse a valid prospective archive that drops TWO slots, before erase. */
    uint32_t ss[8],cc[8];memcpy(ss,matrix_bank_sizes,sizeof ss);memcpy(cc,matrix_bank_crcs,sizeof cc);
    ss[3]=ss[4]=cc[3]=cc[4]=0;
    assert(mxb_prepare_with(&base.live,&base.projects,&base.sounds,&base.motions,&base.device,
                           &stream,ss,cc,0,0)==MXA_OK);
    src=mxb_stream_source(&stream);
    assert(mxn_replace(&store,&src,MXN_REMOVE,&next)==MX_STORE_INVALID && f.writes==writes);
    for(unsigned slot=3;slot<=4;++slot) {
        assert(mxi_remove_prepare(slot,&base.live,&base.projects,&base.sounds,&base.motions,&base.device,&stream)==MXA_OK);
        src=mxb_stream_source(&stream);assert(mxb_open(&src,&info,0)==MXA_OK);
        /* Interrupted metadata erase never touches any waveform sector. */
        static layout_nor trial;trial=f;trial.fail_write=trial.writes+2u;
        mxn_storage ts={&trial,layout_read,layout_erase,layout_program,layout_map,MXL_END-MXL_BEGIN};
        mxn_reader interrupted;
        assert(mxn_replace_checked(&ts,&src,MXN_REMOVE,&interrupted,&info)!=MX_STORE_OK);
        assert(trial.bank_writes==bw && !memcmp(trial.data+MXL_BEGIN+MXL_META_BYTES,
               f.data+MXL_BEGIN+MXL_META_BYTES,MXL_BANK_BYTES));
        assert(mxn_mount(&ts,&interrupted,0)!=MX_STORE_OK);
        assert(mxn_replace_checked(&store,&src,MXN_REMOVE,&next,&info)==MX_STORE_OK && f.bank_writes==bw);
        assert(!next.info.sizes[slot]);
        for(unsigned i=0;i<8;++i)if(next.info.sizes[i])assert(old.physical[i]==next.physical[i]);
        assert(mxn_stage(&store,&info,&stage,banks)==MXA_OK && matrix_rebind_restore(banks,8));
        assert(!memcmp(stage.live.b,base.live.b,MXP_BYTES) && stage.sounds.used==base.sounds.used &&
               !memcmp(stage.projects.record[2].b,base.projects.record[2].b,MXP_BYTES));
        assert(mxi_pool_used()==(slot==3?pool:pool-mxn_round(len)));
        old=next;
    }
    /* Use the reclaimed physical hole for a different independent bank. */
    uint32_t newlen;uint8_t *replacement=large_bank(3,matrix_factory_formant,&newlen);
    test_bytes bytes={replacement,newlen};mx_source file=bytes_source(&bytes);unsigned slot=99;
    assert(mxi_stage(&file,MXU_BANK,0,0,0,&stage,&stream,&slot)==MXA_OK && slot==3);
    src=mxb_stream_source(&stream);assert(mxb_open(&src,&info,0)==MXA_OK);
    assert(mxn_replace_checked(&store,&src,MXN_IMPORT,&next,&info)==MX_STORE_OK && next.physical[slot]==released);
    for(unsigned i=0;i<3;++i)assert(next.physical[i]==old.physical[i]);
    assert(mxn_stage(&store,&info,&stage,banks)==MXA_OK && matrix_rebind_restore(banks,8));
    assert(mxi_pool_used()==pool);
    memcpy(matrix_banks,saved,sizeof saved);memcpy(matrix_bank_sizes,sizes,sizeof sizes);
    memcpy(matrix_bank_crcs,crcs,sizeof crcs);assert(mxp_restore(original.b,MXP_BYTES)==MXP_OK);
    free(large);free(replacement);
    puts("MXN1 removal: live/sound/project protection, alias accounting, exact one-slot metadata-only commit and reuse of released extent PASS");
}
static void test_single_copy_capacity(void)
{
    mx_performance original,live;assert(mxp_capture(&original,"ORIGINAL"));
    mx_bank saved[8];uint32_t sizes[8],crcs[8];
    memcpy(saved,matrix_banks,sizeof saved);memcpy(sizes,matrix_bank_sizes,sizeof sizes);
    memcpy(crcs,matrix_bank_crcs,sizeof crcs);
    memset(matrix_banks,0,sizeof matrix_banks);memset(matrix_bank_sizes,0,sizeof matrix_bank_sizes);
    memset(matrix_bank_crcs,0,sizeof matrix_bank_crcs);
    const unsigned axes[]={8,8,6,2,2};const uint8_t *bases[]={
        matrix_factory_additive,matrix_factory_fm,matrix_factory_formant,matrix_factory_additive,matrix_factory_formant
    };
    uint8_t *allocated[5];uint32_t n;
    for(unsigned i=0;i<5;++i) {allocated[i]=large_bank(axes[i],bases[i],&n);fixture_bank(i,allocated[i],n);}
    for(unsigned i=0;i<NTRK;++i) {trk[i].p[P_E0]=0;trk[i].p[P_E1]=1;}
    assert(mxp_capture(&live,"FULL SIZE"));
    static mxp_slots projects;static mxs_directory sounds;static mxm_directory motions;
    memset(&projects,0,sizeof projects);memset(&sounds,0,sizeof sounds);memset(&motions,0,sizeof motions);
    for(unsigned i=0;i<MXP_SLOTS;++i)assert(mxps_save(&projects,i,&live));
    mx_sound sound;assert(mxs_capture(&sound,&trk[0],"FULL"));
    for(unsigned i=0;i<MXS_SLOTS;++i)assert(mxs_save(&sounds,i,&sound));
    for(unsigned i=0;i<MXM_SLOTS;++i)assert(mxm_save(&motions,i,&trk[0],0,"FULL"));
    mx_device device;mxd_init(&device);
    static mxb_stream stream;assert(mxb_prepare(&live,&projects,&sounds,&motions,&device,&stream)==MXA_OK);
    mx_source source=mxb_stream_source(&stream);
    static layout_nor f;memset(&f,0,sizeof f);memset(f.data,255,sizeof f.data);
    mxn_storage store={&f,layout_read,layout_erase,layout_program,layout_map,MXL_END-MXL_BEGIN};
    mxn_reader snap;
    assert(mxn_replace(&store,&source,MXN_RESTORE_CONFIRMED,&snap)==MX_STORE_OK);
    assert(snap.physical[4]+mxn_round(snap.info.sizes[4])==store.region_bytes);
    /* One more unique 2x2 exceeds the pool and must not erase anything. */
    fixture_bank(5,matrix_factory_fm,sizeof matrix_factory_fm);
    assert(mxb_prepare(&live,&projects,&sounds,&motions,&device,&stream)==MXA_OK);
    source=mxb_stream_source(&stream);unsigned writes=f.writes;
    assert(mxn_replace(&store,&source,MXN_RESTORE_CONFIRMED,&snap)==MX_STORE_FULL && f.writes==writes);
    /* At 100% bank-pool capacity: save from a RAM metadata + mapped bank
       stream, without a temporary MXB buffer and with no bank write. */
    static mxb_state stage;mxb_info info;matrix_blob banks[8];
    assert(mxn_stage(&store,&info,&stage,banks)==MXA_OK);
    memset(matrix_banks,0,sizeof matrix_banks);memset(matrix_bank_sizes,0,sizeof matrix_bank_sizes);
    memset(matrix_bank_crcs,0,sizeof matrix_bank_crcs);
    for(unsigned i=0;i<8;++i)if(banks[i].bytes)fixture_bank(i,banks[i].bytes,banks[i].length);
    trk[0].p[P_E4]=29;assert(mxp_capture(&live,"FULL POOL SAVE"));
    assert(mxb_prepare(&live,&projects,&sounds,&motions,&device,&stream)==MXA_OK);
    source=mxb_stream_source(&stream);unsigned bw=f.bank_writes;
    assert(mxn_replace(&store,&source,MXN_SAVE_METADATA,&snap)==MX_STORE_OK && f.bank_writes==bw);
    assert(mxn_stage(&store,&info,&stage,banks)==MXA_OK && !memcmp(stage.live.b,live.b,MXP_BYTES));
    memcpy(matrix_banks,saved,sizeof saved);memcpy(matrix_bank_sizes,sizes,sizeof sizes);
    memcpy(matrix_bank_crcs,crcs,sizeof crcs);assert(mxp_restore(original.b,MXP_BYTES)==MXP_OK);
    for(unsigned i=0;i<5;++i)free(allocated[i]);
    puts("MXN1 full capacity: two 8x8, one 6x6, two 2x2, all metadata slots, zero bank writes on save, overload rejected before erase PASS");
}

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
    /* Quiesced identical-content rebind (only production save coordinator
     * may call it online): reject invalid or missing banks atomically. */
    matrix_blob same[MATRIX_BANK_SLOTS]={{0}};
    uint8_t *copy=malloc(matrix_bank_sizes[0]);
    assert(copy);
    memcpy(copy,mxa_resident(0),matrix_bank_sizes[0]);
    for(unsigned i=0;i<MATRIX_BANK_SLOTS;++i)
        same[i]=(matrix_blob){mxa_resident(i),matrix_bank_sizes[i]};
    const uint8_t *old=mxa_resident(0);
    same[0].bytes=copy;
    copy[20]^=1;
    assert(!matrix_rebind_same(same,MATRIX_BANK_SLOTS) && mxa_resident(0)==old);
    copy[20]^=1;
    same[1]=(matrix_blob){0};
    assert(!matrix_rebind_same(same,MATRIX_BANK_SLOTS) && mxa_resident(0)==old);
    same[1]=(matrix_blob){mxa_resident(1),matrix_bank_sizes[1]};
    assert(matrix_rebind_same(same,MATRIX_BANK_SLOTS) && mxa_resident(0)==copy);
    same[0].bytes=old;
    assert(matrix_rebind_same(same,MATRIX_BANK_SLOTS) && mxa_resident(0)==old);
    free(copy);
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
        assert(strcmp(PAGES[i].title,"PHRASES"));
        if(!strcmp(PAGES[i].title,"USB STORAGE"))
            assert(PAGES[i].fam==FAM_SAVE && PAGES[i].graph==GR_MXB);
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
    test_portable_archives();
    test_backup_persistence();
    test_usb_ui_selection();
    test_partial_imports();
    test_bank_removal();
    test_single_copy_capacity();
    test_persist_fragmentation();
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
