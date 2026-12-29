/* SPDX-License-Identifier: GPL-3.0-only
 * MXA1 portable MXS/MXC/MXP containers. No physical storage, audio
 * mutation or allocation. Callers own quiescence, stable replayable
 * sources and transactional publication of complete output files.
 * All integer fields are little endian; no persisted C structs.
 */
enum { MXA_SOUND=1, MXA_COLLECTION=2, MXA_PERFORMANCE=3 };
enum { MXA_HEADER=80, MXA_TABLE=16, MXA_MAX_BANKS=MATRIX_BANK_SLOTS };
enum { MXA_BAD=0, MXA_OK=1, MXA_IO=-1, MXA_FULL=-2 };
typedef int (*mxa_write_fn)(void *,uint32_t,const uint8_t *,uint32_t);
typedef struct {
    uint32_t size, sizes[MXA_MAX_BANKS], crcs[MXA_MAX_BANKS], offsets[MXA_MAX_BANKS];
    uint8_t kind, count, banks;
} mxa_info;
typedef struct {
    uint32_t sizes[MXA_MAX_BANKS], crcs[MXA_MAX_BANKS];
    uint8_t slot[MXA_MAX_BANKS], incoming[MXA_MAX_BANKS]; /* incoming: id+1, 0 retain */
} mxa_plan;
typedef struct {
    const mx_source *src; uint32_t off,size;
    uint32_t expected, running, next;
    uint8_t checked;
} mxa_slice;

static uint32_t mxa_record_size(unsigned kind)
{
    return kind==MXA_PERFORMANCE?MXP_BYTES:MXS_BYTES;
}
static int mxa_kind_ok(unsigned kind,unsigned count)
{
    return (kind==MXA_SOUND || kind==MXA_PERFORMANCE)?count==1:
        kind==MXA_COLLECTION && count>=1 && count<=MXS_SLOTS;
}
static int mxa_slice_read(void *ctx,uint32_t off,uint8_t *dst,uint32_t n)
{
    mxa_slice *r=ctx;
    if(off>r->size || n>r->size-off) return -1;
    if(r->checked) {
        if(!off) {r->running=UINT32_MAX;r->next=0;}
        if(off!=r->next) return -1;
    }
    if(r->src->read(r->src->ctx,r->off+off,dst,n)) return -1;
    if(r->checked) {
        r->running=mx_crc_update(r->running,dst,n); r->next+=n;
        if(r->next==r->size && ~r->running!=r->expected) return -1;
    }
    return 0;
}
static int mxa_read(const mx_source *s,uint32_t off,uint8_t *dst,uint32_t n)
{
    return off>s->size || n>s->size-off || s->read(s->ctx,off,dst,n)?MXA_IO:MXA_OK;
}
static int mxa_crc(const mx_source *s,uint32_t off,uint32_t length,uint32_t *out)
{
    uint8_t buf[256]; uint32_t crc=UINT32_MAX;
    while(length) {
        uint32_t n=length>sizeof buf?sizeof buf:length;
        if(mxa_read(s,off,buf,n)!=MXA_OK) return MXA_IO;
        crc=mx_crc_update(crc,buf,n); off+=n; length-=n;
    }
    *out=~crc; return MXA_OK;
}
static int mxa_record_valid(unsigned kind,const uint8_t *p,const uint32_t *sizes,const uint32_t *crcs)
{
    return kind==MXA_PERFORMANCE?mxp_validate_with(p,MXP_BYTES,sizes,crcs)==MXP_OK:
        mxs_validate_with(p,MXS_BYTES,sizes,crcs)==MXP_OK;
}
static unsigned mxa_required(unsigned kind,const uint8_t *p)
{
    if(kind!=MXA_PERFORMANCE) return (1u<<p[MXS_PARAM])|(1u<<p[MXS_PARAM+1]);
    unsigned mask=0, a=mxp_index(P_E0),b=mxp_index(P_E1);
    for(unsigned k=0;k<NTRK;++k) {
        const uint8_t *t=p+MXP_TRACK+k*MXP_TRACK_BYTES;
        mask|=1u<<t[a]|1u<<t[b];
    }
    return mask;
}
/* Change only local bank IDs; performance dependency directory follows
 * the remap. Validated inputs only, destination IDs are less than eight. */
static void mxa_remap(unsigned kind,uint8_t *p,const uint8_t *map)
{
    if(kind!=MXA_PERFORMANCE) {
        p[MXS_PARAM]=map[p[MXS_PARAM]]; p[MXS_PARAM+1]=map[p[MXS_PARAM+1]];
        mxp_put32(p+MXS_CRC,~mx_crc_update(UINT32_MAX,p,MXS_CRC));
        return;
    }
    unsigned used=mxa_required(kind,p), a=mxp_index(P_E0),b=mxp_index(P_E1);
    uint8_t deps[8*8]; memcpy(deps,p+MXP_BANKS,sizeof deps);
    memset(p+MXP_BANKS,0,sizeof deps);
    for(unsigned k=0;k<MXA_MAX_BANKS;++k)
        if(used&(1u<<k)) memcpy(p+MXP_BANKS+8*map[k],deps+8*k,8);
    for(unsigned k=0;k<NTRK;++k) {
        uint8_t *t=p+MXP_TRACK+k*MXP_TRACK_BYTES;
        t[a]=map[t[a]]; t[b]=map[t[b]];
    }
    mxp_put32(p+MXP_CRC,~mx_crc_update(UINT32_MAX,p,MXP_CRC));
}
static const uint8_t *mxa_resident(unsigned slot)
{
    return matrix_banks[slot].payload?matrix_banks[slot].payload-MX_HEADER_BYTES:0;
}
/* CRC is an integrity identifier, not proof of byte equality. On a
 * candidate match compare the complete immutable content, including header. */
static int mxa_same_resident(unsigned a,unsigned b)
{
    uint32_t n=matrix_bank_sizes[a];
    return n==matrix_bank_sizes[b] && matrix_bank_crcs[a]==matrix_bank_crcs[b] &&
           (!n || !memcmp(mxa_resident(a),mxa_resident(b),n));
}
static int mxa_emit(mxa_write_fn write,void *ctx,uint32_t *off,uint32_t *crc,
                    const uint8_t *p,uint32_t n)
{
    /* Limit individual output writes, independent of bank dimensions. */
    while(n) {
        uint32_t part=n>256?256:n;
        if(write(ctx,*off,p,part)) return MXA_IO;
        *crc=mx_crc_update(*crc,p,part); *off+=part; p+=part; n-=part;
    }
    return MXA_OK;
}
/* Export validates all records before writing anything. A failed write
 * leaves an incomplete temporary file, never a published backup. */
static int mxa_export(unsigned kind,const void *records,unsigned count,
                      mxa_write_fn write,void *ctx)
{
    if(!records || !write || !mxa_kind_ok(kind,count) || !matrix_banks_bound) return MXA_BAD;
    uint32_t rs=mxa_record_size(kind),used=0;
    const uint8_t *r=records;
    for(unsigned k=0;k<count;++k) {
        const uint8_t *p=r+k*rs;
        if(!mxa_record_valid(kind,p,matrix_bank_sizes,matrix_bank_crcs)) return MXA_BAD;
        used|=mxa_required(kind,p);
    }
    uint8_t hdr[MXA_HEADER]={0},ids[MXA_MAX_BANKS]={0},representative[MXA_MAX_BANKS]={0};
    uint32_t size=MXA_HEADER+count*rs+4; unsigned nb=0;
    for(unsigned i=0;i<MXA_MAX_BANKS;++i) if(used&(1u<<i)) {
        unsigned j;
        for(j=0;j<nb;++j) if(mxa_same_resident(i,representative[j])) break;
        if(j==nb) {
            /* Refuse ambiguous equal identities with different contents. */
            for(unsigned k=0;k<nb;++k)
                if(matrix_bank_sizes[representative[k]]==matrix_bank_sizes[i] &&
                   matrix_bank_crcs[representative[k]]==matrix_bank_crcs[i]) return MXA_BAD;
            representative[nb++]=(uint8_t)i;
            mxp_put32(hdr+MXA_TABLE+8*j,matrix_bank_sizes[i]);
            mxp_put32(hdr+MXA_TABLE+8*j+4,matrix_bank_crcs[i]);
            size+=matrix_bank_sizes[i];
        }
        ids[i]=(uint8_t)j;
    }
    memcpy(hdr,"MXA1",4); mxp_put32(hdr+4,size);
    hdr[8]=(uint8_t)kind; hdr[9]=(uint8_t)count; hdr[10]=(uint8_t)nb;
    uint32_t off=0,crc=UINT32_MAX;
    if(mxa_emit(write,ctx,&off,&crc,hdr,sizeof hdr)!=MXA_OK) return MXA_IO;
    uint8_t buf[MXP_BYTES];
    for(unsigned k=0;k<count;++k) {
        memcpy(buf,r+k*rs,rs); mxa_remap(kind,buf,ids);
        if(mxa_emit(write,ctx,&off,&crc,buf,rs)!=MXA_OK) return MXA_IO;
    }
    for(unsigned k=0;k<nb;++k) {
        unsigned i=representative[k];
        if(mxa_emit(write,ctx,&off,&crc,mxa_resident(i),matrix_bank_sizes[i])!=MXA_OK) return MXA_IO;
    }
    mxp_put32(buf,~crc);
    return off+4==size && !write(ctx,off,buf,4)?MXA_OK:MXA_IO;
}
/* Read-only, bounded RAM validation: exact length, canonical directory,
 * nested record/range/CRC checks, MTR1 verification, all dependency IDs
 * present and no orphan banks. No firmware state changed on failure. */
static int mxa_open(const mx_source *s,mxa_info *out)
{
    if(!out) return MXA_BAD;
    memset(out,0,sizeof *out);
    if(!s || !s->read || s->size<MXA_HEADER+MXS_BYTES+4 ||
       s->size>MXA_HEADER+MXS_SLOTS*MXS_BYTES+MXA_MAX_BANKS*(MX_HEADER_BYTES+MX_MAX_PAYLOAD)+4)
        return MXA_BAD;
    mxa_info a={0};
    uint8_t hdr[MXA_HEADER],buf[MXP_BYTES];
    if(mxa_read(s,0,hdr,sizeof hdr)!=MXA_OK) return MXA_IO;
    if(memcmp(hdr,"MXA1",4) || mx_read32(hdr+4)!=s->size ||
       !mxa_kind_ok(hdr[8],hdr[9]) || !hdr[10] || hdr[10]>MXA_MAX_BANKS ||
       hdr[11] || mx_read32(hdr+12)) return MXA_BAD;
    a.kind=hdr[8]; a.count=hdr[9]; a.banks=hdr[10]; a.size=s->size;
    uint32_t rs=mxa_record_size(a.kind),off=MXA_HEADER+rs*a.count;
    for(unsigned i=0;i<MXA_MAX_BANKS;++i) {
        uint32_t n=mx_read32(hdr+MXA_TABLE+8*i), crc=mx_read32(hdr+MXA_TABLE+8*i+4);
        if(i>=a.banks) {if(n || crc) return MXA_BAD; continue;}
        if((!n && crc) || (n && (n<MX_HEADER_BYTES || n>MX_HEADER_BYTES+MX_MAX_PAYLOAD)) ||
           off>s->size-4 || n>s->size-4-off) return MXA_BAD;
        for(unsigned j=0;j<i;++j) if(n==a.sizes[j] && crc==a.crcs[j]) return MXA_BAD;
        a.sizes[i]=n; a.crcs[i]=crc; a.offsets[i]=off; off+=n;
    }
    if(off!=s->size-4) return MXA_BAD;
    unsigned used=0;
    for(unsigned k=0;k<a.count;++k) {
        if(mxa_read(s,MXA_HEADER+k*rs,buf,rs)!=MXA_OK) return MXA_IO;
        if(!mxa_record_valid(a.kind,buf,a.sizes,a.crcs)) return MXA_BAD;
        used|=mxa_required(a.kind,buf);
    }
    if(used!=(1u<<a.banks)-1u) return MXA_BAD;
    for(unsigned i=0;i<a.banks;++i) if(a.sizes[i]) {
        uint32_t crc;
        mxa_slice slice={s,a.offsets[i],a.sizes[i]};
        mx_source src={mxa_slice_read,&slice,slice.size};
        int rc=mx_bank_verify(&src,0);
        if(rc!=1) return rc<0?MXA_IO:MXA_BAD;
        if(mxa_crc(s,slice.off,slice.size,&crc)!=MXA_OK) return MXA_IO;
        if(crc!=a.crcs[i]) return MXA_BAD;
    }
    uint32_t crc;
    if(mxa_crc(s,0,s->size-4,&crc)!=MXA_OK || mxa_read(s,s->size-4,buf,4)!=MXA_OK) return MXA_IO;
    if(crc!=mx_read32(buf)) return MXA_BAD;
    *out=a; return MXA_OK;
}
/* Build the protected-empty mask from actual state and saved slots.
 * Caller snapshots live controls and directories while quiesced. A stale
 * bank dependency blocks the import instead of silently altering a sound. */
static int mxa_reference_mask(const mx_performance *live,const mxp_slots *projects,
                               const mxs_directory *sounds,unsigned *out)
{
    if(!live || !projects || !sounds || !out || (projects->used&~((1u<<MXP_SLOTS)-1u))) return MXA_BAD;
    if(mxp_validate(live->b,MXP_BYTES)!=MXP_OK) return MXA_BAD;
    unsigned used=mxa_required(MXA_PERFORMANCE,live->b);
    for(unsigned i=0;i<MXP_SLOTS;++i) if(mxps_used(projects,i)) {
        const uint8_t *b=projects->record[i].b;
        if(mxp_validate(b,MXP_BYTES)!=MXP_OK) return MXA_BAD;
        used|=mxa_required(MXA_PERFORMANCE,b);
    }
    for(unsigned i=0;i<MXS_SLOTS;++i) if(mxs_used(sounds,i)) {
        const uint8_t *b=sounds->record[i].b;
        if(mxs_validate(b,MXS_BYTES)!=MXP_OK) return MXA_BAD;
        used|=mxa_required(MXA_SOUND,b);
    }
    *out=used;return MXA_OK;
}
static int mxa_protected_empty(const mx_performance *live,const mxp_slots *projects,
                               const mxs_directory *sounds,unsigned *out)
{
    unsigned used=0,empty=0;
    if(!out || mxa_reference_mask(live,projects,sounds,&used)!=MXA_OK)return MXA_BAD;
    for(unsigned i=0;i<MXA_MAX_BANKS;++i) if(!matrix_bank_sizes[i]) empty|=1u<<i;
    *out=used&empty;return MXA_OK;
}
/* Stable source and resident snapshot required from validation through
 * planning and staging. Reuse exact resident contents; never overwrite
 * populated slots or protected empty slots (existing presets may use
 * them as silence). Reserve any imported silence BEFORE allocating data.
 * arena_bytes=0: logical-only check; otherwise enforce the NOR geometry. */
static int mxa_plan_import(const mx_source *s,const mxa_info *a,
                           unsigned protected_empty,uint32_t arena_bytes,mxa_plan *out)
{
    if(!out) return MXA_BAD;
    memset(out,0,sizeof *out);
    if(!s || !s->read || !a || !a->banks || a->banks>MXA_MAX_BANKS || a->size!=s->size ||
       (arena_bytes && (arena_bytes<2*MX_STORE_SECTOR || arena_bytes%MX_STORE_SECTOR))) return MXA_BAD;
    mxa_plan p={0}; unsigned assigned=0;
    memcpy(p.sizes,matrix_bank_sizes,sizeof p.sizes);
    memcpy(p.crcs,matrix_bank_crcs,sizeof p.crcs);
    for(unsigned i=0;i<a->banks;++i) if(!a->sizes[i]) {
        unsigned j;
        /* Prefer an already protected empty slot, preserving free capacity. */
        for(j=0;j<MXA_MAX_BANKS;++j) if(!p.sizes[j] && (protected_empty&(1u<<j))) break;
        if(j==MXA_MAX_BANKS) for(j=0;j<MXA_MAX_BANKS;++j) if(!p.sizes[j]) break;
        if(j==MXA_MAX_BANKS) return MXA_FULL;
        p.slot[i]=(uint8_t)j; assigned|=1u<<j;
    }
    uint8_t buf[256];
    for(unsigned i=0;i<a->banks;++i) if(a->sizes[i]) {
        unsigned j;
        for(j=0;j<MXA_MAX_BANKS;++j) if(matrix_bank_sizes[j]==a->sizes[i] && matrix_bank_crcs[j]==a->crcs[i]) {
            const uint8_t *r=mxa_resident(j); uint32_t off=0;
            if(!r) return MXA_BAD;
            while(off<a->sizes[i]) {
                uint32_t n=a->sizes[i]-off; if(n>sizeof buf)n=sizeof buf;
                if(mxa_read(s,a->offsets[i]+off,buf,n)!=MXA_OK) return MXA_IO;
                if(memcmp(r+off,buf,n)) return MXA_BAD; /* ambiguous CRC identity */
                off+=n;
            }
            break;
        }
        if(j==MXA_MAX_BANKS) {
            for(j=0;j<MXA_MAX_BANKS;++j) if(!p.sizes[j] && !((assigned|protected_empty)&(1u<<j))) break;
            if(j==MXA_MAX_BANKS) return MXA_FULL;
            p.sizes[j]=a->sizes[i]; p.crcs[j]=a->crcs[i]; p.incoming[j]=(uint8_t)(i+1);
        }
        p.slot[i]=(uint8_t)j; assigned|=1u<<j;
    }
    if(arena_bytes) {
        uint32_t total=MX_STORE_SECTOR;
        for(unsigned i=0;i<MXA_MAX_BANKS;++i) {
            if(p.sizes[i]>arena_bytes-total) return MXA_FULL;
            total+=p.sizes[i];
        }
    }
    *out=p;return MXA_OK;
}
/* Adapter building block for mx_store_replace. Every contiguous bank
 * pass (preflight and programming) must match the archive's full CRC.
 * The caller must keep the source stable until the transaction returns. */
static int mxa_bank_source(const mx_source *s,const mxa_info *a,const mxa_plan *p,
                           unsigned slot,mxa_slice *slice,mx_source *out)
{
    if(!s || !s->read || !a || !p || !slice || !out || slot>=MXA_MAX_BANKS ||
       !p->incoming[slot]) return MXA_BAD;
    unsigned i=p->incoming[slot]-1u;
    if(i>=a->banks || p->slot[i]!=slot || !a->sizes[i] ||
       p->sizes[slot]!=a->sizes[i] || p->crcs[slot]!=a->crcs[i] ||
       a->offsets[i]>s->size || a->sizes[i]>s->size-a->offsets[i]) return MXA_BAD;
    *slice=(mxa_slice){.src=s,.off=a->offsets[i],.size=a->sizes[i],
                       .expected=a->crcs[i],.checked=1};
    *out=(mx_source){mxa_slice_read,slice,slice->size};return MXA_OK;
}
/* Materialize just one checked, remapped record into a caller-owned
 * staging buffer. Never apply it until the planned bank set is committed
 * and rebound, with normal resident validation and quiesced recall. */
static int mxa_record(const mx_source *s,const mxa_info *a,const mxa_plan *p,
                      unsigned index,void *dst,uint32_t length)
{
    if(!s || !a || !p || !dst || index>=a->count || length!=mxa_record_size(a->kind)) return MXA_BAD;
    uint8_t buf[MXP_BYTES];
    if(mxa_read(s,MXA_HEADER+index*length,buf,length)!=MXA_OK) return MXA_IO;
    if(!mxa_record_valid(a->kind,buf,a->sizes,a->crcs)) return MXA_BAD;
    unsigned used=mxa_required(a->kind,buf);
    for(unsigned i=0;i<MXA_MAX_BANKS;++i) if(used&(1u<<i))
        if(i>=a->banks || p->slot[i]>=MXA_MAX_BANKS ||
           p->sizes[p->slot[i]]!=a->sizes[i] || p->crcs[p->slot[i]]!=a->crcs[i]) return MXA_BAD;
    mxa_remap(a->kind,buf,p->slot);
    if(!mxa_record_valid(a->kind,buf,p->sizes,p->crcs)) return MXA_BAD;
    memcpy(dst,buf,length); return MXA_OK;
}
