/* SPDX-License-Identifier: GPL-3.0-only
 * MXB1 complete musical working-state backup and MXD1 device preferences.
 * No hardware addresses or writes; all state is caller-owned. */
enum { MXD_SCOPE=8,MXD_SLEEP,MXD_MONO,MXD_SCALE_LED,MXD_LOWCUT,MXD_LOAD,
       MXD_LEVELER,MXD_MIDIOUT,MXD_BPMLOCK,MXD_SERIAL,MXD_USB,MXD_HOLD,
       MXD_ACCEL,MXD_LATCH,MXD_FAVORITES=24,MXD_LEARN=28,
       MXD_CRC=MXD_LEARN+3*ML_N,MXD_BYTES=MXD_CRC+4 };
typedef struct { uint8_t b[MXD_BYTES]; } mx_device;
_Static_assert(MXD_BYTES==128 && ML_N==32,"MXD1 record size");
static void mxd_seal(mx_device *d)
{
    mxp_put32(d->b+MXD_CRC,~mx_crc_update(UINT32_MAX,d->b,MXD_CRC));
}
static void mxd_init(mx_device *d)
{
    memset(d,0,sizeof *d);memcpy(d->b,"MXD1",4);mxp_put32(d->b+4,MXD_BYTES);
    mxd_seal(d);
}
static int mxd_validate(const mx_device *d)
{
    if(!d) return 0;
    const uint8_t *b=d->b;
    static const uint8_t maxima[]={1,4,1,1,2,2,2,3,1,4,5,3,1,1};
    if(memcmp(b,"MXD1",4) || mx_read32(b+4)!=MXD_BYTES || b[22] || b[23] ||
       mx_read32(b+MXD_CRC)!=~mx_crc_update(UINT32_MAX,b,MXD_CRC)) return 0;
    for(unsigned i=0;i<sizeof maxima;++i) if(b[MXD_SCOPE+i]>maxima[i]) return 0;
    for(unsigned i=0;i<ML_N;++i) {
        const uint8_t *r=b+MXD_LEARN+3*i;
        if(!r[0]) {if(r[1]||r[2]) return 0;continue;}
        if(!(r[0]&128u) || !ml_free_cc(r[0]&127u) || r[1]>=NTRK || r[2]>=MXP_TPARAM) return 0;
        for(unsigned j=0;j<i;++j) {
            const uint8_t *q=b+MXD_LEARN+3*j;
            if(q[0] && q[1]==r[1] && q[2]==r[2]) return 0;
        }
    }
    return 1;
}

enum { MXB_HEADER=128, MXB_BANKS=16, MXB_ROW=12,
       MXB_MAX_BYTES=MXB_HEADER+MXP_BYTES*(1+MXP_SLOTS)+MXS_BYTES*MXS_SLOTS+
                     MXM_BYTES*MXM_SLOTS+MXD_BYTES+MXA_MAX_BANKS*(MX_HEADER_BYTES+MX_MAX_PAYLOAD)+4 };
typedef struct {
    mx_performance live;
    mxp_slots projects;
    mxs_directory sounds;
    mxm_directory motions;
    mx_device device;
    uint8_t valid; /* only set after complete validation; not serialized */
} mxb_state;
typedef struct {
    uint32_t size,sizes[MXA_MAX_BANKS],crcs[MXA_MAX_BANKS],offsets[MXA_MAX_BANKS],crc;
    uint32_t sounds;uint8_t projects,motions;
} mxb_info;
_Static_assert(MXB_BANKS+MXA_MAX_BANKS*MXB_ROW<=MXB_HEADER,"MXB directory");
static unsigned mxb_pop(uint32_t mask)
{
    unsigned n=0;while(mask) {n+=mask&1u;mask>>=1;}return n;
}
static int mxb_zero(const uint8_t *p,unsigned n)
{
    while(n--) if(*p++) return 0;return 1;
}
static uint32_t mxb_metadata_bytes(unsigned projects,uint32_t sounds,unsigned motions)
{
    return MXB_HEADER+MXP_BYTES*(1u+mxb_pop(projects))+
           MXS_BYTES*mxb_pop(sounds)+MXM_BYTES*mxb_pop(motions)+MXD_BYTES;
}
/* Readable scatter/gather archive with no waveform-sized allocation.
 * Caller holds metadata and bank views stable until all readers finish.
 * Do not copy/move the plan: spans point into its own header/trailer. */
enum { MXB_SPANS=4+MXP_SLOTS+MXS_SLOTS+MXM_SLOTS+MXA_MAX_BANKS };
typedef struct {
    const uint8_t *p;uint32_t size,at;
} mxb_span;
typedef struct {
    uint8_t hdr[MXB_HEADER],tail[4];
    mxb_span span[MXB_SPANS];
    uint32_t size,crc;unsigned count;
    const mx_source *external;
} mxb_stream;
static void mxb_add(mxb_stream *s,const uint8_t *p,uint32_t n)
{
    s->span[s->count++]=(mxb_span){p,n,0};
    s->size+=n;s->crc=mx_crc_update(s->crc,p,n);
}
static int mxb_stream_read(void *ctx,uint32_t off,uint8_t *dst,uint32_t n)
{
    const mxb_stream *s=ctx;
    if(off>s->size || n>s->size-off)return -1;
    for(unsigned i=0;n && i<s->count;++i) {
        const mxb_span *a=&s->span[i];
        if(off>=a->size) {off-=a->size;continue;}
        uint32_t k=a->size-off;if(k>n)k=n;
        if(a->p)memcpy(dst,a->p+off,k);
        else if(!s->external || mxa_read(s->external,a->at+off,dst,k)!=MXA_OK)return -1;
        dst+=k;n-=k;off=0;
    }
    return n?-1:0;
}
static mx_source mxb_stream_source(mxb_stream *s)
{
    return (mx_source){mxb_stream_read,s,s->size};
}
/* Incoming banks are referenced by offsets in a single independent file.
 * Resident banks stay in place; a partial import must never repack them. */
static int mxb_add_external(mxb_stream *s,uint32_t at,uint32_t n,uint32_t expected)
{
    uint8_t b[256];uint32_t crc=UINT32_MAX;
    for(uint32_t off=0;off<n;) {
        uint32_t k=n-off;if(k>sizeof b)k=sizeof b;
        if(mxa_read(s->external,at+off,b,k)!=MXA_OK)return MXA_IO;
        crc=mx_crc_update(crc,b,k);s->crc=mx_crc_update(s->crc,b,k);off+=k;
    }
    if(~crc!=expected)return MXA_BAD;
    s->span[s->count++]=(mxb_span){0,n,at};s->size+=n;
    return MXA_OK;
}
static int mxb_prepare_with(const mx_performance *live,const mxp_slots *projects,
                      const mxs_directory *sounds,const mxm_directory *motions,
                      const mx_device *device,mxb_stream *stream,
                      const uint32_t *sizes,const uint32_t *crcs,
                      const mx_source *external,const uint32_t *incoming)
{
    if(!stream)return MXA_BAD;
    memset(stream,0,sizeof *stream);stream->external=external;
    if(!live || !projects || !sounds || !motions || !device ||
       !matrix_banks_bound || (projects->used&~((1u<<MXP_SLOTS)-1u)) ||
       mxp_validate_with(live->b,MXP_BYTES,sizes,crcs)!=MXP_OK || !mxd_validate(device)) return MXA_BAD;
    unsigned mm=0;
    for(unsigned i=0;i<MXP_SLOTS;++i) if(mxps_used(projects,i) &&
        mxp_validate_with(projects->record[i].b,MXP_BYTES,sizes,crcs)!=MXP_OK) return MXA_BAD;
    for(unsigned i=0;i<MXS_SLOTS;++i) if(mxs_used(sounds,i) &&
        mxs_validate_with(sounds->record[i].b,MXS_BYTES,sizes,crcs)!=MXP_OK) return MXA_BAD;
    for(unsigned i=0;i<MXM_SLOTS;++i) {
        if(mxm_used(motions,i)) mm|=1u<<i;
        else if(!mxb_zero(motions->record[i].b,MXM_BYTES)) return MXA_BAD;
    }
    uint8_t *hdr=stream->hdr;uint32_t off=mxb_metadata_bytes(projects->used,sounds->used,mm);
    unsigned unique=0;
    for(unsigned i=0;i<MXA_MAX_BANKS;++i) if(sizes[i]) {
        int ext=incoming && incoming[i]!=UINT32_MAX;
        if(ext ? !external : (!mxa_resident(i) || sizes[i]!=matrix_bank_sizes[i] || crcs[i]!=matrix_bank_crcs[i]))return MXA_BAD;
        uint8_t *r=hdr+MXB_BANKS+i*MXB_ROW;
        unsigned j;
        for(j=0;j<i;++j) if(sizes[i]==sizes[j] && crcs[i]==crcs[j]) {
            /* Planner deduplicates incoming banks against resident bytes.
             * Any remaining incoming duplicate is ambiguous and rejected. */
            if(ext || (incoming && incoming[j]!=UINT32_MAX) || !mxa_same_resident(i,j))return MXA_BAD;
            break;
        }
        mxp_put32(r,sizes[i]);mxp_put32(r+4,crcs[i]);
        mxp_put32(r+8,j<i?mx_read32(hdr+MXB_BANKS+j*MXB_ROW+8):off);
        if(j==i) {unique|=1u<<i;off+=sizes[i];}
    }
    memcpy(hdr,"MXB1",4);mxp_put32(hdr+4,off+4);
    hdr[8]=projects->used;hdr[9]=(uint8_t)mm;mxp_put32(hdr+12,sounds->used);
    uint32_t total=off+4;stream->crc=UINT32_MAX;
    mxb_add(stream,hdr,MXB_HEADER);mxb_add(stream,live->b,MXP_BYTES);
    mxb_add(stream,device->b,MXD_BYTES);
    for(unsigned i=0;i<MXP_SLOTS;++i)if(mxps_used(projects,i))
        mxb_add(stream,projects->record[i].b,MXP_BYTES);
    for(unsigned i=0;i<MXS_SLOTS;++i)if(mxs_used(sounds,i))
        mxb_add(stream,sounds->record[i].b,MXS_BYTES);
    for(unsigned i=0;i<MXM_SLOTS;++i)if(mm&(1u<<i))
        mxb_add(stream,motions->record[i].b,MXM_BYTES);
    for(unsigned i=0;i<MXA_MAX_BANKS;++i)if(unique&(1u<<i)) {
        if(incoming && incoming[i]!=UINT32_MAX) {
            int rc=mxb_add_external(stream,incoming[i],sizes[i],crcs[i]);
            if(rc!=MXA_OK)return rc;
        } else mxb_add(stream,mxa_resident(i),sizes[i]);
    }
    mxp_put32(stream->tail,~stream->crc);
    mxb_add(stream,stream->tail,4);
    return stream->size==total?MXA_OK:MXA_BAD;
}
static int mxb_prepare(const mx_performance *live,const mxp_slots *projects,
                      const mxs_directory *sounds,const mxm_directory *motions,
                      const mx_device *device,mxb_stream *stream)
{
    return mxb_prepare_with(live,projects,sounds,motions,device,stream,
                            matrix_bank_sizes,matrix_bank_crcs,0,0);
}
/* USB export and internal save share exactly one stream representation. */
static int mxb_export(const mx_performance *live,const mxp_slots *projects,
                      const mxs_directory *sounds,const mxm_directory *motions,
                      const mx_device *device,mxa_write_fn write,void *ctx)
{
    if(!write)return MXA_BAD;
    mxb_stream stream;
    int rc=mxb_prepare(live,projects,sounds,motions,device,&stream);
    if(rc!=MXA_OK)return rc;
    for(unsigned i=0,off=0;i<stream.count;++i) {
        const mxb_span *a=&stream.span[i];
        for(uint32_t j=0;j<a->size;) {
            uint32_t n=a->size-j;if(n>MX_STORE_PAGE)n=MX_STORE_PAGE;
            if(write(ctx,off,a->p+j,n))return MXA_IO;
            off+=n;j+=n;
        }
    }
    return MXA_OK;
}
/* Validation without a RAM-sized bank buffer. Optional staging is invalid
 * until the last CRC succeeds. Never apply partial staging to live state. */
static int mxb_open(const mx_source *s,mxb_info *out,mxb_state *stage)
{
    if(!out) return MXA_BAD;
    memset(out,0,sizeof *out);
    if(stage) memset(stage,0,sizeof *stage);
    if(!s || !s->read || s->size<mxb_metadata_bytes(0,0,0)+4 || s->size>MXB_MAX_BYTES) return MXA_BAD;
    uint8_t hdr[MXB_HEADER],buf[MXP_BYTES];mxb_info a={0};
    if(mxa_read(s,0,hdr,sizeof hdr)!=MXA_OK) return MXA_IO;
    if(memcmp(hdr,"MXB1",4) || mx_read32(hdr+4)!=s->size ||
       (hdr[8]&~((1u<<MXP_SLOTS)-1u)) || hdr[10] || hdr[11] ||
       !mxb_zero(hdr+MXB_BANKS+MXA_MAX_BANKS*MXB_ROW,MXB_HEADER-MXB_BANKS-MXA_MAX_BANKS*MXB_ROW)) return MXA_BAD;
    a.size=s->size;a.projects=hdr[8];a.motions=hdr[9];a.sounds=mx_read32(hdr+12);
    uint32_t off=mxb_metadata_bytes(a.projects,a.sounds,a.motions);
    if(off>s->size-4) return MXA_BAD;
    unsigned unique=0;
    for(unsigned i=0;i<MXA_MAX_BANKS;++i) {
        const uint8_t *r=hdr+MXB_BANKS+i*MXB_ROW;
        uint32_t n=mx_read32(r),crc=mx_read32(r+4),pos=mx_read32(r+8);
        if(!n) {if(crc || pos) return MXA_BAD;continue;}
        if(n<MX_HEADER_BYTES || n>MX_HEADER_BYTES+MX_MAX_PAYLOAD) return MXA_BAD;
        unsigned j;
        for(j=0;j<i;++j) if(n==a.sizes[j] && crc==a.crcs[j]) break;
        if(j<i) {if(pos!=a.offsets[j]) return MXA_BAD;}
        else {
            if(pos!=off || n>s->size-4-off) return MXA_BAD;
            unique|=1u<<i;off+=n;
        }
        a.sizes[i]=n;a.crcs[i]=crc;a.offsets[i]=pos;
    }
    if(off!=s->size-4) return MXA_BAD;
    off=MXB_HEADER;
    if(mxa_read(s,off,buf,MXP_BYTES)!=MXA_OK) return MXA_IO;
    if(!mxa_record_valid(MXA_PERFORMANCE,buf,a.sizes,a.crcs)) return MXA_BAD;
    if(stage) memcpy(stage->live.b,buf,MXP_BYTES);
    off+=MXP_BYTES;
    mx_device device;
    if(mxa_read(s,off,device.b,MXD_BYTES)!=MXA_OK) return MXA_IO;
    if(!mxd_validate(&device)) return MXA_BAD;
    if(stage) stage->device=device;
    off+=MXD_BYTES;
    for(unsigned i=0;i<MXP_SLOTS;++i) if(a.projects&(1u<<i)) {
        if(mxa_read(s,off,buf,MXP_BYTES)!=MXA_OK) return MXA_IO;
        if(!mxa_record_valid(MXA_PERFORMANCE,buf,a.sizes,a.crcs)) return MXA_BAD;
        if(stage) memcpy(stage->projects.record[i].b,buf,MXP_BYTES);
        off+=MXP_BYTES;
    }
    for(unsigned i=0;i<MXS_SLOTS;++i) if(a.sounds&(1u<<i)) {
        if(mxa_read(s,off,buf,MXS_BYTES)!=MXA_OK) return MXA_IO;
        if(!mxa_record_valid(MXA_SOUND,buf,a.sizes,a.crcs)) return MXA_BAD;
        if(stage) memcpy(stage->sounds.record[i].b,buf,MXS_BYTES);
        off+=MXS_BYTES;
    }
    for(unsigned i=0;i<MXM_SLOTS;++i) if(a.motions&(1u<<i)) {
        if(mxa_read(s,off,buf,MXM_BYTES)!=MXA_OK) return MXA_IO;
        if(!mxm_validate(buf,MXM_BYTES)) return MXA_BAD;
        if(stage) memcpy(stage->motions.record[i].b,buf,MXM_BYTES);
        off+=MXM_BYTES;
    }
    for(unsigned i=0;i<MXA_MAX_BANKS;++i) if(unique&(1u<<i)) {
        mxa_slice slice={.src=s,.off=a.offsets[i],.size=a.sizes[i]};
        mx_source src={mxa_slice_read,&slice,slice.size};uint32_t crc;
        int rc=mx_bank_verify(&src,0);
        if(rc!=1) return rc<0?MXA_IO:MXA_BAD;
        if(mxa_crc(s,slice.off,slice.size,&crc)!=MXA_OK) return MXA_IO;
        if(crc!=a.crcs[i]) return MXA_BAD;
    }
    if(mxa_crc(s,0,s->size-4,&a.crc)!=MXA_OK || mxa_read(s,s->size-4,buf,4)!=MXA_OK) return MXA_IO;
    if(a.crc!=mx_read32(buf)) return MXA_BAD;
    if(stage) {stage->projects.used=a.projects;stage->sounds.used=a.sounds;stage->valid=1;}
    *out=a;return MXA_OK;
}
/* Verify restored references and staged metadata against the currently
 * rebound bank set. The caller then publishes all metadata with both
 * cores/audio stopped, not from a USB callback. */
static int mxb_stage_ready(const mxb_state *s,const mxb_info *a)
{
    if(!s || !a || !s->valid || s->projects.used!=a->projects ||
       s->sounds.used!=a->sounds || !mxd_validate(&s->device) ||
       !matrix_banks_bound || mxp_validate(s->live.b,MXP_BYTES)!=MXP_OK) return 0;
    for(unsigned i=0;i<MXA_MAX_BANKS;++i)
        if(matrix_bank_sizes[i]!=a->sizes[i] || matrix_bank_crcs[i]!=a->crcs[i]) return 0;
    for(unsigned i=0;i<MXP_SLOTS;++i) if(mxps_used(&s->projects,i) &&
       mxp_validate(s->projects.record[i].b,MXP_BYTES)!=MXP_OK) return 0;
    for(unsigned i=0;i<MXS_SLOTS;++i) if(mxs_used(&s->sounds,i) &&
       mxs_validate(s->sounds.record[i].b,MXS_BYTES)!=MXP_OK) return 0;
    for(unsigned i=0;i<MXM_SLOTS;++i)
        if(a->motions&(1u<<i)) {
            if(!mxm_used(&s->motions,i)) return 0;
        } else if(!mxb_zero(s->motions.record[i].b,MXM_BYTES)) return 0;
    return 1;
}
