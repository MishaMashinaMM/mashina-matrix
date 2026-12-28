/* SPDX-License-Identifier: GPL-3.0-only
 * MXJ1 unified dual-arena state journal: an entire MXB1 generation
 * (metadata AND all banks) commits together. Portable NOR abstraction
 * only. No hardware adapter, addresses, automatic erase or live rebind.
 * Caller must own the whole region and quiesce audio/other flash access. */
enum { MXJ_HEADER=64,MXJ_CRC=60 };
typedef struct {
    uint32_t generation,size,crc;
    uint8_t arena;
} mxj_snapshot;

static int mxj_source(const mx_storage *s,const mxj_snapshot *snap,
                      mxr_reader *reader,mx_source *out)
{
    if(!mxr_geometry(s) || !snap || !reader || !out || !snap->generation ||
       snap->arena>1u || !snap->size || snap->size>s->arena_bytes-MX_STORE_SECTOR) return 0;
    *reader=(mxr_reader){s,snap->arena*s->arena_bytes+MX_STORE_SECTOR,snap->size};
    *out=(mx_source){mxr_read,reader,snap->size};
    return 1;
}
/* 1 committed, 0 erased commit sector, -1 IO, -2 invalid/uncommitted. */
static int mxj_scan(const mx_storage *s,unsigned arena,mxj_snapshot *snap)
{
    uint8_t hdr[MXJ_HEADER];
    *snap=(mxj_snapshot){.arena=(uint8_t)arena};
    if(s->read(s->ctx,arena*s->arena_bytes,hdr,sizeof hdr)) return -1;
    unsigned erased=1;
    for(unsigned i=0;i<sizeof hdr;++i) erased&=hdr[i]==255u;
    if(erased) return 0;
    if(memcmp(hdr,"MXJ1",4) || mx_read32(hdr+4)!=s->arena_bytes ||
       !mx_read32(hdr+8) || !mxb_zero(hdr+20,MXJ_CRC-20) ||
       mx_read32(hdr+MXJ_CRC)!=~mx_crc_update(UINT32_MAX,hdr,MXJ_CRC)) return -2;
    mxj_snapshot candidate={.generation=mx_read32(hdr+8),.size=mx_read32(hdr+12),
                            .crc=mx_read32(hdr+16),.arena=(uint8_t)arena};
    mxr_reader reader;mx_source src;mxb_info info;
    if(!mxj_source(s,&candidate,&reader,&src)) return -2;
    int rc=mxb_open(&src,&info,0);
    if(rc!=MXA_OK) return rc==MXA_IO?-1:-2;
    if(info.crc!=candidate.crc) return -2;
    *snap=candidate;return 1;
}
static mx_status mxj_mount(const mx_storage *s,mxj_snapshot *out)
{
    if(!out) return MX_STORE_INVALID;
    *out=(mxj_snapshot){0};
    if(!mxr_geometry(s)) return MX_STORE_INVALID;
    mxj_snapshot a,b;int ra=mxj_scan(s,0,&a),rb=mxj_scan(s,1,&b);
    if(ra==-1 || rb==-1) return MX_STORE_IO;
    if(ra==1 && rb==1 && a.generation==b.generation) return MX_STORE_CORRUPT;
    if(ra==1 && (rb!=1 || a.generation>b.generation)) {*out=a;return MX_STORE_OK;}
    if(rb==1) {*out=b;return MX_STORE_OK;}
    if(ra==0 || rb==0) {out->arena=(uint8_t)(ra!=0);return MX_STORE_EMPTY;}
    return MX_STORE_CORRUPT;
}
/* Full validation and capacity check precede the first erase. Verify the
 * readback backup and expected identity before committing its header.
 * Source read changes or failed writes leave the previous generation intact.
 * Header-program failure may mean commit already completed: remount, do not
 * assume rollback or publish staged state on an error return. */
static mx_status mxj_replace(const mx_storage *s,const mx_source *src,mxj_snapshot *out)
{
    if(!out || !src || !src->read || !mxr_geometry(s) || !s->erase || !s->program) return MX_STORE_INVALID;
    *out=(mxj_snapshot){0};
    mxb_info expected;int rc=mxb_open(src,&expected,0);
    if(rc!=MXA_OK) return rc==MXA_IO?MX_STORE_IO:MX_STORE_INVALID;
    if(src->size>s->arena_bytes-MX_STORE_SECTOR) return MX_STORE_FULL;
    mxj_snapshot current;
    mx_status status=mxj_mount(s,&current);
    if(status<0) return status;
    if(current.generation==UINT32_MAX) return MX_STORE_INVALID;
    mxj_snapshot next={.generation=current.generation+1u,.size=src->size,
        .crc=expected.crc,.arena=(uint8_t)(current.generation?1u-current.arena:current.arena)};
    uint32_t base=next.arena*s->arena_bytes,end=MX_STORE_SECTOR+next.size;
    for(uint32_t off=0;off<end;off+=MX_STORE_SECTOR)
        if(s->erase(s->ctx,base+off)) return MX_STORE_IO;
    uint8_t buf[MX_STORE_PAGE];
    for(uint32_t off=0;off<next.size;) {
        uint32_t n=next.size-off;if(n>sizeof buf)n=sizeof buf;
        if(src->read(src->ctx,off,buf,n) || s->program(s->ctx,base+MX_STORE_SECTOR+off,buf,n)) return MX_STORE_IO;
        off+=n;
    }
    mxr_reader reader;mx_source check;mxb_info actual;
    if(!mxj_source(s,&next,&reader,&check)) return MX_STORE_INVALID;
    rc=mxb_open(&check,&actual,0);
    if(rc!=MXA_OK) return rc==MXA_IO?MX_STORE_IO:MX_STORE_INVALID;
    if(actual.crc!=expected.crc) return MX_STORE_INVALID;
    memset(buf,0,MXJ_HEADER);memcpy(buf,"MXJ1",4);
    mxp_put32(buf+4,s->arena_bytes);mxp_put32(buf+8,next.generation);
    mxp_put32(buf+12,next.size);mxp_put32(buf+16,next.crc);
    mxp_put32(buf+MXJ_CRC,~mx_crc_update(UINT32_MAX,buf,MXJ_CRC));
    if(s->program(s->ctx,base,buf,MXJ_HEADER)) return MX_STORE_IO;
    status=mxj_mount(s,out);
    return status==MX_STORE_OK && out->generation==next.generation &&
        out->arena==next.arena && out->crc==next.crc?MX_STORE_OK:
        status==MX_STORE_IO?MX_STORE_IO:MX_STORE_CORRUPT;
}
/* Open a committed snapshot only when not mutating storage. Validate
 * entire generation and prepare immutable MTR1 views, including aliases.
 * Caller must discard these views before any later transaction. */
static int mxj_stage(const mx_storage *s,const mxj_snapshot *snap,mxb_info *info,
                     mxb_state *stage,matrix_blob banks[MXA_MAX_BANKS])
{
    if(!info || !stage || !banks) return MXA_BAD;
    stage->valid=0;memset(banks,0,sizeof(matrix_blob)*MXA_MAX_BANKS);
    mxr_reader reader;mx_source src;
    if(!s || !s->map || !mxj_source(s,snap,&reader,&src)) return MXA_BAD;
    uint8_t hdr[MXJ_HEADER];
    if(s->read(s->ctx,snap->arena*s->arena_bytes,hdr,sizeof hdr)) return MXA_IO;
    if(memcmp(hdr,"MXJ1",4) || mx_read32(hdr+4)!=s->arena_bytes ||
       mx_read32(hdr+8)!=snap->generation || mx_read32(hdr+12)!=snap->size ||
       mx_read32(hdr+16)!=snap->crc || !mxb_zero(hdr+20,MXJ_CRC-20) ||
       mx_read32(hdr+MXJ_CRC)!=~mx_crc_update(UINT32_MAX,hdr,MXJ_CRC)) return MXA_BAD;
    int rc=mxb_open(&src,info,stage);
    if(rc!=MXA_OK || info->crc!=snap->crc) {stage->valid=0;return rc==MXA_IO?MXA_IO:MXA_BAD;}
    matrix_blob checked[MXA_MAX_BANKS]={{0}};
    for(unsigned i=0;i<MXA_MAX_BANKS;++i) if(info->sizes[i]) {
        const uint8_t *p=s->map(s->ctx,reader.base+info->offsets[i],info->sizes[i]);
        mx_bank b;
        if(!p || !mx_bank_open(&b,p,info->sizes[i]) ||
           ~mx_crc_update(UINT32_MAX,p,info->sizes[i])!=info->crcs[i]) {stage->valid=0;return MXA_BAD;}
        checked[i]=(matrix_blob){p,info->sizes[i]};
    }
    memcpy(banks,checked,sizeof checked);return MXA_OK;
}
