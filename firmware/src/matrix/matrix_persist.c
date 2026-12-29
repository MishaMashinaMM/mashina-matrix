/* SPDX-License-Identifier: GPL-3.0-only
 * MXN1 single-copy destructive persistence. Metadata and physical bank
 * extents are separate; MXB1 remains the portable virtual archive.
 * No physical driver, format-on-mount, automatic rollback or writes at boot.
 * The coordinator must own the region and stop both cores/audio for writes.
 */
enum { MXN_HEADER=64, MXN_HCRC=60, MXN_META_AT=MX_STORE_PAGE,
       MXN_META_BYTES=4*MX_STORE_SECTOR, MXN_MAX_REGION=72*MX_STORE_SECTOR,
       MXN_MAX_BANK_SECTORS=(MXN_MAX_REGION-MXN_META_BYTES)/MX_STORE_SECTOR };
typedef struct {
    void *ctx;mx_read_fn read;
    int (*erase)(void *,uint32_t);
    int (*program)(void *,uint32_t,const uint8_t *,uint32_t);
    const uint8_t *(*map)(void *,uint32_t,uint32_t);
    uint32_t region_bytes;
} mxn_storage;
typedef struct {
    const mxn_storage *s;
    mxb_info info;
    uint32_t meta,physical[MXA_MAX_BANKS];
} mxn_reader;
enum { MXN_RESTORE_CONFIRMED=1, MXN_SAVE_METADATA=2, MXN_IMPORT=3, MXN_IMPORT_INIT=4, MXN_REMOVE=5 };
_Static_assert(MXN_META_AT+MXB_HEADER+MXP_BYTES*(1+MXP_SLOTS)+MXS_BYTES*MXS_SLOTS+
               MXM_BYTES*MXM_SLOTS+MXD_BYTES<=MXN_META_BYTES,"metadata partition");
static int mxn_geometry(const mxn_storage *s)
{
    return s && s->read && s->region_bytes>=MXN_META_BYTES+MX_STORE_SECTOR &&
           s->region_bytes<=MXN_MAX_REGION && !(s->region_bytes%MX_STORE_SECTOR);
}
static uint32_t mxn_round(uint32_t n)
{
    return (n+MX_STORE_SECTOR-1u)&~(MX_STORE_SECTOR-1u);
}
/* Each unique bank has an independently erasable extent. Aliases share
 * exactly one extent; reject all overlaps, noncanonical archive offsets
 * and addresses outside the bank pool. No trusting metadata before mount.
 */
static int mxn_extents(mxn_reader *r,const uint8_t hdr[MXB_HEADER])
{
    mxb_info *a=&r->info;
    if(memcmp(hdr,"MXB1",4) || mx_read32(hdr+4)!=a->size ||
       (hdr[8]&~((1u<<MXP_SLOTS)-1u)) || hdr[10] || hdr[11]) return 0;
    a->projects=hdr[8];a->motions=hdr[9];a->sounds=mx_read32(hdr+12);
    if(r->meta!=mxb_metadata_bytes(a->projects,a->sounds,a->motions) ||
       a->size<r->meta+4 || a->size>MXB_MAX_BYTES) return 0;
    uint32_t cursor=r->meta;
    for(unsigned i=0;i<MXA_MAX_BANKS;++i) {
        const uint8_t *b=hdr+MXB_BANKS+i*MXB_ROW;
        uint32_t n=mx_read32(b),crc=mx_read32(b+4),off=mx_read32(b+8),p=r->physical[i];
        if(!n) {if(crc||off||p)return 0;continue;}
        if(n<MX_HEADER_BYTES || n>MX_HEADER_BYTES+MX_MAX_PAYLOAD ||
           p<MXN_META_BYTES || p%MX_STORE_SECTOR || p>=r->s->region_bytes ||
           mxn_round(n)>r->s->region_bytes-p) return 0;
        unsigned j;
        for(j=0;j<i;++j) if(n==a->sizes[j] && crc==a->crcs[j]) break;
        if(j<i) {
            if(off!=a->offsets[j] || p!=r->physical[j]) return 0;
        } else {
            if(off!=cursor || n>a->size-4-cursor) return 0;
            cursor+=n;
            for(j=0;j<i;++j) if(a->sizes[j] &&
                p<r->physical[j]+mxn_round(a->sizes[j]) &&
                r->physical[j]<p+mxn_round(n)) return 0;
        }
        a->sizes[i]=n;a->crcs[i]=crc;a->offsets[i]=off;
    }
    return cursor==a->size-4;
}
/* Virtual MXB source: header/metadata from the compact metadata area,
 * bank payloads from independent extents and the final CRC from commit.
 * A read may cross segment boundaries. Valid only until next mutation. */
static int mxn_read(void *ctx,uint32_t off,uint8_t *dst,uint32_t n)
{
    mxn_reader *r=ctx;const mxb_info *a=&r->info;
    if(off>a->size || n>a->size-off) return -1;
    while(n) {
        uint32_t k,p;
        if(off<r->meta) {k=r->meta-off;p=MXN_META_AT+off;}
        else if(off>=a->size-4) {
            uint8_t crc[4];mxp_put32(crc,a->crc);
            k=a->size-off;if(k>n)k=n;
            memcpy(dst,crc+off-(a->size-4),k);return 0;
        } else {
            unsigned i;
            for(i=0;i<MXA_MAX_BANKS;++i) if(a->sizes[i] && off>=a->offsets[i] &&
                off-a->offsets[i]<a->sizes[i]) break;
            if(i==MXA_MAX_BANKS) return -1;
            uint32_t skip=off-a->offsets[i];
            k=a->sizes[i]-skip;p=r->physical[i]+skip;
        }
        if(k>n)k=n;
        if(r->s->read(r->s->ctx,p,dst,k)) return -1;
        off+=k;dst+=k;n-=k;
    }
    return 0;
}
static mx_source mxn_source(mxn_reader *r)
{
    return (mx_source){mxn_read,r,r->info.size};
}
static mx_status mxn_validate_reader(mxn_reader *r,mxb_state *stage)
{
    mx_source source=mxn_source(r);mxb_info checked;
    int rc=mxb_open(&source,&checked,stage);
    if(rc!=MXA_OK) return rc==MXA_IO?MX_STORE_IO:MX_STORE_CORRUPT;
    if(checked.crc!=r->info.crc) {if(stage)stage->valid=0;return MX_STORE_CORRUPT;}
    return MX_STORE_OK;
}
/* Read-only mount. Corrupt/uncommitted data is never implicitly erased.
 * A missing commit with stale bank bytes is EMPTY, not recoverable state. */
static mx_status mxn_mount(const mxn_storage *s,mxn_reader *r,mxb_state *stage)
{
    if(stage)stage->valid=0;
    if(!r || !mxn_geometry(s)) return MX_STORE_INVALID;
    memset(r,0,sizeof *r);r->s=s;
    uint8_t h[MXN_HEADER],hdr[MXB_HEADER];
    if(s->read(s->ctx,0,h,sizeof h)) return MX_STORE_IO;
    unsigned erased=1;
    for(unsigned i=0;i<sizeof h;++i)erased&=h[i]==255u;
    if(erased)return MX_STORE_EMPTY;
    if(memcmp(h,"MXN1",4) || mx_read32(h+4)!=s->region_bytes ||
       !mxb_zero(h+52,8) || mx_read32(h+MXN_HCRC)!=~mx_crc_update(UINT32_MAX,h,MXN_HCRC)) return MX_STORE_CORRUPT;
    r->meta=mx_read32(h+8);r->info.size=mx_read32(h+12);r->info.crc=mx_read32(h+16);
    if(r->meta<MXB_HEADER || r->meta>MXN_META_BYTES-MXN_META_AT) return MX_STORE_CORRUPT;
    for(unsigned i=0;i<MXA_MAX_BANKS;++i)r->physical[i]=mx_read32(h+20+4*i);
    if(s->read(s->ctx,MXN_META_AT,hdr,sizeof hdr)) return MX_STORE_IO;
    if(!mxn_extents(r,hdr)) return MX_STORE_CORRUPT;
    return mxn_validate_reader(r,stage);
}
static int mxn_equal(const mx_source *src,uint32_t at,const mxn_storage *s,uint32_t p,uint32_t n)
{
    uint8_t a[MX_STORE_PAGE],b[MX_STORE_PAGE];
    while(n) {
        uint32_t k=n>sizeof a?sizeof a:n;
        if(src->read(src->ctx,at,a,k) || s->read(s->ctx,p,b,k))return -1;
        if(memcmp(a,b,k))return 0;
        at+=k;p+=k;n-=k;
    }
    return 1;
}
static void mxn_mark(uint8_t *used,uint32_t p,uint32_t n)
{
    for(unsigned i=(p-MXN_META_BYTES)/MX_STORE_SECTOR,k=mxn_round(n)/MX_STORE_SECTOR;k;--k)
        used[i++]=1;
}
static uint32_t mxn_alloc(uint8_t *used,unsigned sectors,uint32_t n)
{
    unsigned need=mxn_round(n)/MX_STORE_SECTOR,run=0;
    for(unsigned i=0;i<sectors;++i) {
        run=used[i]?0:run+1;
        if(run==need) {
            uint32_t p=MXN_META_BYTES+(i+1-need)*MX_STORE_SECTOR;
            mxn_mark(used,p,n);return p;
        }
    }
    return 0;
}
static int mxn_duplicate(const mxb_info *a,unsigned i)
{
    for(unsigned j=0;j<i;++j)if(a->sizes[j] && a->offsets[j]==a->offsets[i])return (int)j;
    return -1;
}
/* Preserve matching bank extents (even if logical slot changes). If
 * fragmentation prevents allocation, confirmed external restore may
 * repack everything destructively; metadata-only save may never do so. */
static mx_status mxn_plan(const mx_source *src,const mxn_reader *current,
                          mxn_reader *next,unsigned mode,unsigned *keep)
{
    const mxb_info *a=&next->info;
    unsigned sectors=(next->s->region_bytes-MXN_META_BYTES)/MX_STORE_SECTOR;
    uint8_t used[MXN_MAX_BANK_SECTORS]={0};
    uint32_t required=0;
    *keep=0;
    for(unsigned i=0;i<MXA_MAX_BANKS;++i)if(a->sizes[i] && mxn_duplicate(a,i)<0)
        required+=mxn_round(a->sizes[i]);
    if(required>next->s->region_bytes-MXN_META_BYTES)return MX_STORE_FULL;
    if(mode==MXN_SAVE_METADATA) {
        if(!current)return MX_STORE_INVALID;
        for(unsigned i=0;i<MXA_MAX_BANKS;++i)
            if(a->sizes[i]!=current->info.sizes[i] || a->crcs[i]!=current->info.crcs[i])return MX_STORE_INVALID;
    }
    if(mode==MXN_REMOVE) {
        if(!current)return MX_STORE_INVALID;
        unsigned removed=0,retained=0;
        for(unsigned i=0;i<MXA_MAX_BANKS;++i) {
            if(current->info.sizes[i] && !a->sizes[i]) {++removed;continue;}
            if(a->sizes[i]!=current->info.sizes[i] || a->crcs[i]!=current->info.crcs[i])
                return MX_STORE_INVALID;
            retained+=a->sizes[i]!=0;
        }
        if(removed!=1 || !retained)return MX_STORE_INVALID;
    }
    if(mode==MXN_IMPORT && current)for(unsigned i=0;i<MXA_MAX_BANKS;++i)
        if(current->info.sizes[i] &&
           (a->sizes[i]!=current->info.sizes[i] || a->crcs[i]!=current->info.crcs[i]))
            return MX_STORE_INVALID;
    if(current)for(unsigned i=0;i<MXA_MAX_BANKS;++i)if(a->sizes[i] && mxn_duplicate(a,i)<0) {
        for(unsigned j=0;j<MXA_MAX_BANKS;++j)if(a->sizes[i]==current->info.sizes[j] &&
            a->crcs[i]==current->info.crcs[j]) {
            int eq=mxn_equal(src,a->offsets[i],next->s,current->physical[j],a->sizes[i]);
            if(eq<0)return MX_STORE_IO;
            if(!eq)continue;
            next->physical[i]=current->physical[j];mxn_mark(used,next->physical[i],a->sizes[i]);
            *keep|=1u<<i;break;
        }
        if((mode==MXN_SAVE_METADATA || mode==MXN_REMOVE ||
            (mode==MXN_IMPORT && current->info.sizes[i])) && !(*keep&(1u<<i)))return MX_STORE_INVALID;
    }
    for(unsigned i=0;i<MXA_MAX_BANKS;++i)if(a->sizes[i] && mxn_duplicate(a,i)<0 && !next->physical[i]) {
        next->physical[i]=mxn_alloc(used,sectors,a->sizes[i]);
        if(!next->physical[i]) {
            if(mode!=MXN_RESTORE_CONFIRMED)return MX_STORE_FULL;
            /* External source owns ALL bank bytes, so repack is allowed. */
            memset(next->physical,0,sizeof next->physical);memset(used,0,sizeof used);*keep=0;
            for(unsigned j=0;j<MXA_MAX_BANKS;++j)if(a->sizes[j] && mxn_duplicate(a,j)<0) {
                next->physical[j]=mxn_alloc(used,sectors,a->sizes[j]);
                if(!next->physical[j])return MX_STORE_FULL;
            }
            break;
        }
    }
    for(unsigned i=0;i<MXA_MAX_BANKS;++i)if(a->sizes[i]) {
        int j=mxn_duplicate(a,i);
        if(j>=0)next->physical[i]=next->physical[j];
    }
    if(mode==MXN_REMOVE)for(unsigned i=0;i<MXA_MAX_BANKS;++i)
        if(a->sizes[i] && next->physical[i]!=current->physical[i])return MX_STORE_INVALID;
    return MX_STORE_OK;
}
static int mxn_copy(const mxn_storage *s,const mx_source *src,uint32_t at,uint32_t p,uint32_t n)
{
    uint8_t buf[MX_STORE_PAGE];
    while(n) {
        uint32_t k=MX_STORE_PAGE-p%MX_STORE_PAGE;if(k>n)k=n;
        if(src->read(src->ctx,at,buf,k) || s->program(s->ctx,p,buf,k))return 0;
        n-=k;at+=k;p+=k;
    }
    return 1;
}
/* RESTORE: explicitly confirmed, external immutable MXB (not a view of
 * this region). Can replace foreign/corrupt data, never on mount alone.
 * SAVE: source metadata in stable RAM/USB, bank bytes may refer to current
 * mapped bank extents; exact bank set checked and zero bank writes.
 * Both validate full source and capacity BEFORE erase. No rollback:
 * invalidate the sole commit first, write/verify, then publish header.
 * Any failure: remount; never publish stale views or half-written state. */
static mx_status mxn_replace_checked(const mxn_storage *s,const mx_source *src,unsigned mode,mxn_reader *out,const mxb_info *confirmed)
{
    if(!out || !mxn_geometry(s) || !s->erase || !s->program ||
       (mode!=MXN_RESTORE_CONFIRMED && mode!=MXN_SAVE_METADATA && mode!=MXN_IMPORT && mode!=MXN_IMPORT_INIT && mode!=MXN_REMOVE))return MX_STORE_INVALID;
    memset(out,0,sizeof *out);
    mxn_reader next={.s=s},current;
    int rc=mxb_open(src,&next.info,0);
    if(rc!=MXA_OK)return rc==MXA_IO?MX_STORE_IO:MX_STORE_INVALID;
    if(confirmed && (next.info.size!=confirmed->size || next.info.crc!=confirmed->crc))return MX_STORE_INVALID;
    next.meta=mxb_metadata_bytes(next.info.projects,next.info.sounds,next.info.motions);
    mx_status st=mxn_mount(s,&current,0);
    if(st==MX_STORE_IO || st==MX_STORE_INVALID)return st;
    /* A mixed-source import must never fall back to allocating over a
     * previously mapped but now invalid resident store. Factory-only
     * initial import has a separate mode and cannot replace a valid store. */
    if((mode==MXN_IMPORT || mode==MXN_REMOVE) && st!=MX_STORE_OK)return MX_STORE_INVALID;
    if(mode==MXN_IMPORT_INIT && st==MX_STORE_OK)return MX_STORE_INVALID;
    unsigned keep;
    st=mxn_plan(src,st==MX_STORE_OK?&current:0,&next,mode,&keep);
    if(st!=MX_STORE_OK)return st;
    uint8_t h[MXN_HEADER];
    /* Commit must actually be invalidated before touching other data. */
    if(s->erase(s->ctx,0) || s->read(s->ctx,0,h,sizeof h))return MX_STORE_IO;
    for(unsigned i=0;i<sizeof h;++i)if(h[i]!=255u)return MX_STORE_IO;
    for(uint32_t p=MX_STORE_SECTOR;p<MXN_META_AT+next.meta;p+=MX_STORE_SECTOR)
        if(s->erase(s->ctx,p))return MX_STORE_IO;
    for(unsigned i=0;i<MXA_MAX_BANKS;++i)if(next.info.sizes[i] &&
        mxn_duplicate(&next.info,i)<0 && !(keep&(1u<<i))) {
        uint32_t p=next.physical[i],n=next.info.sizes[i];
        for(uint32_t j=0;j<mxn_round(n);j+=MX_STORE_SECTOR)
            if(s->erase(s->ctx,p+j))return MX_STORE_IO;
        if(!mxn_copy(s,src,next.info.offsets[i],p,n))return MX_STORE_IO;
    }
    if(!mxn_copy(s,src,0,MXN_META_AT,next.meta))return MX_STORE_IO;
    st=mxn_validate_reader(&next,0);
    if(st!=MX_STORE_OK)return st;
    memset(h,0,sizeof h);memcpy(h,"MXN1",4);
    mxp_put32(h+4,s->region_bytes);mxp_put32(h+8,next.meta);
    mxp_put32(h+12,next.info.size);mxp_put32(h+16,next.info.crc);
    for(unsigned i=0;i<MXA_MAX_BANKS;++i)mxp_put32(h+20+4*i,next.physical[i]);
    mxp_put32(h+MXN_HCRC,~mx_crc_update(UINT32_MAX,h,MXN_HCRC));
    if(s->program(s->ctx,0,h,sizeof h))return MX_STORE_IO;
    st=mxn_mount(s,out,0);
    if(st!=MX_STORE_OK)return st==MX_STORE_IO?st:MX_STORE_CORRUPT;
    return out->info.crc==next.info.crc?MX_STORE_OK:MX_STORE_CORRUPT;
}
static mx_status mxn_replace(const mxn_storage *s,const mx_source *src,unsigned mode,mxn_reader *out)
{
    return mxn_replace_checked(s,src,mode,out,0);
}
static int mxn_stage(const mxn_storage *s,mxb_info *info,mxb_state *stage,matrix_blob banks[MXA_MAX_BANKS])
{
    if(!info || !stage || !banks)return MXA_BAD;
    stage->valid=0;memset(banks,0,sizeof(matrix_blob)*MXA_MAX_BANKS);
    if(!s || !s->map)return MXA_BAD;
    mxn_reader r;mx_status st=mxn_mount(s,&r,stage);
    if(st!=MX_STORE_OK)return st==MX_STORE_IO?MXA_IO:MXA_BAD;
    matrix_blob checked[MXA_MAX_BANKS]={{0}};
    for(unsigned i=0;i<MXA_MAX_BANKS;++i)if(r.info.sizes[i]) {
        const uint8_t *p=s->map(s->ctx,r.physical[i],r.info.sizes[i]);mx_bank b;
        if(!p || !mx_bank_open(&b,p,r.info.sizes[i]) ||
           ~mx_crc_update(UINT32_MAX,p,r.info.sizes[i])!=r.info.crcs[i]) {
            stage->valid=0;return MXA_BAD;
        }
        checked[i]=(matrix_blob){p,r.info.sizes[i]};
    }
    *info=r.info;memcpy(banks,checked,sizeof checked);return MXA_OK;
}
