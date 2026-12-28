/* SPDX-License-Identifier: GPL-3.0-only */
#include "matrix_store.h"
#ifndef MATRIX_FREESTANDING
#include <string.h>
#endif

#define MXR_HEADER 128u
#define MXR_CRC 124u
#define MXR_RECORDS 16u

static uint32_t mxr_get(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}
static void mxr_put(uint8_t *p,uint32_t v)
{
    for (unsigned i=0;i<4;++i) { p[i]=(uint8_t)v; v>>=8; }
}
static int mxr_geometry(const mx_storage *s)
{
    return s && s->read && s->arena_bytes >= 2u*MX_STORE_SECTOR &&
           !(s->arena_bytes%MX_STORE_SECTOR) && s->arena_bytes <= UINT32_MAX/2u;
}
typedef struct { const mx_storage *s; uint32_t base, size; } mxr_reader;
static int mxr_read(void *ctx,uint32_t off,uint8_t *dst,uint32_t n)
{
    mxr_reader *r=ctx;
    if (off>r->size || n>r->size-off) return -1;
    return r->s->read(r->s->ctx,r->base+off,dst,n);
}
static int mxr_check(const mx_storage *s,unsigned arena,const mx_record *record)
{
    mxr_reader r={s,arena*s->arena_bytes+record->off,record->size};
    mx_source src={mxr_read,&r,record->size};
    uint32_t crc=0;
    int rc=mx_bank_verify(&src,&crc);
    return rc==1 ? crc==record->crc : rc;
}

/* 1 committed + all banks validated, 0 erased header,
 * -1 read error, -2 malformed or incomplete generation. */
static int mxr_scan(const mx_storage *s,unsigned arena,mx_snapshot *snap)
{
    uint8_t hdr[MXR_HEADER];
    *snap=(mx_snapshot){.arena=(uint8_t)arena};
    if (s->read(s->ctx,arena*s->arena_bytes,hdr,sizeof hdr)) return -1;
    unsigned erased=1;
    for (unsigned i=0;i<sizeof hdr;++i) erased &= hdr[i]==255;
    if (erased) return 0;
    if (memcmp(hdr,"MXR1",4) || mxr_get(hdr+4)!=s->arena_bytes ||
        !mxr_get(hdr+8) || mxr_get(hdr+12)!=MX_STORE_SLOTS ||
        mxr_get(hdr+MXR_CRC)!=~mx_crc_update(UINT32_MAX,hdr,MXR_CRC)) return -2;
    for (unsigned i=MXR_RECORDS+12u*MX_STORE_SLOTS;i<MXR_CRC;++i)
        if (hdr[i]) return -2;
    uint32_t cursor=MX_STORE_SECTOR;
    for (unsigned i=0;i<MX_STORE_SLOTS;++i) {
        const uint8_t *p=hdr+MXR_RECORDS+12u*i;
        mx_record rec={mxr_get(p),mxr_get(p+4),mxr_get(p+8)};
        if (!rec.size) { if (rec.off || rec.crc) return -2; continue; }
        if (rec.off!=cursor || rec.size>s->arena_bytes-cursor ||
            rec.size%16u) return -2;
        int rc=mxr_check(s,arena,&rec);
        if (rc!=1) return rc<0?-1:-2;
        snap->slots[i]=rec;
        cursor+=rec.size;
    }
    snap->generation=mxr_get(hdr+8);
    return 1;
}
mx_status mx_store_mount(const mx_storage *s,mx_snapshot *out)
{
    if (!out) return MX_STORE_INVALID;
    *out=(mx_snapshot){0};
    if (!mxr_geometry(s)) return MX_STORE_INVALID;
    mx_snapshot a,b;
    int ra=mxr_scan(s,0,&a),rb=mxr_scan(s,1,&b);
    if (ra==-1 || rb==-1) return MX_STORE_IO;
    if (ra==1 && rb==1 && a.generation==b.generation) return MX_STORE_CORRUPT;
    if (ra==1 && (rb!=1 || a.generation>b.generation)) { *out=a; return MX_STORE_OK; }
    if (rb==1) { *out=b; return MX_STORE_OK; }
    if (ra==0 || rb==0) { out->arena=(uint8_t)(ra!=0); return MX_STORE_EMPTY; }
    return MX_STORE_CORRUPT;
}
static mx_status mxr_write(const mx_storage *s,const mx_snapshot *current,
                           const mx_source set[MX_STORE_SLOTS],mx_snapshot *out)
{
    if (!s->erase || !s->program || !set || !out ||
        current->generation==UINT32_MAX) return MX_STORE_INVALID;
    mx_snapshot next={.arena=(uint8_t)(current->generation?1u-current->arena:current->arena),
                      .generation=current->generation+1u};
    uint32_t cursor=MX_STORE_SECTOR;
    for (unsigned i=0;i<MX_STORE_SLOTS;++i) {
        if (!set[i].size && !set[i].read) continue;
        uint32_t crc=0;
        int rc=mx_bank_verify(&set[i],&crc);
        if (rc!=1) return rc<0?MX_STORE_IO:MX_STORE_INVALID;
        if (set[i].size>s->arena_bytes-cursor) return MX_STORE_FULL;
        next.slots[i]=(mx_record){cursor,set[i].size,crc};
        cursor+=set[i].size;
    }
    uint32_t base=next.arena*s->arena_bytes;
    /* Header sector first, invalidating only the inactive copy.
     * Erase exactly the sectors needed by the new generation. */
    for (uint32_t off=0;off<cursor;off+=MX_STORE_SECTOR)
        if (s->erase(s->ctx,base+off)) return MX_STORE_IO;
    uint8_t buf[MX_STORE_PAGE];
    for (unsigned i=0;i<MX_STORE_SLOTS;++i) {
        mx_record rec=next.slots[i];
        for (uint32_t off=0;off<rec.size;) {
            uint32_t n=MX_STORE_PAGE-(rec.off+off)%MX_STORE_PAGE;
            if (n>rec.size-off) n=rec.size-off;
            if (set[i].read(set[i].ctx,off,buf,n) ||
                s->program(s->ctx,base+rec.off+off,buf,n)) return MX_STORE_IO;
            off+=n;
        }
        if (rec.size) {
            int rc=mxr_check(s,next.arena,&rec);
            if (rc!=1) return rc<0?MX_STORE_IO:MX_STORE_INVALID;
        }
    }
    /* Nothing points to the new payload until this final page is valid.
     * Header CRC covers generation, lengths, locations and content CRCs. */
    memset(buf,0,MXR_HEADER);
    memcpy(buf,"MXR1",4);
    mxr_put(buf+4,s->arena_bytes);
    mxr_put(buf+8,next.generation);
    mxr_put(buf+12,MX_STORE_SLOTS);
    for (unsigned i=0;i<MX_STORE_SLOTS;++i) {
        uint8_t *p=buf+MXR_RECORDS+12u*i;
        mxr_put(p,next.slots[i].off);
        mxr_put(p+4,next.slots[i].size);
        mxr_put(p+8,next.slots[i].crc);
    }
    mxr_put(buf+MXR_CRC,~mx_crc_update(UINT32_MAX,buf,MXR_CRC));
    if (s->program(s->ctx,base,buf,MXR_HEADER)) return MX_STORE_IO;
    mx_status rc=mx_store_mount(s,out);
    return rc==MX_STORE_OK && out->generation==next.generation && out->arena==next.arena ?
           MX_STORE_OK : rc==MX_STORE_IO?MX_STORE_IO:MX_STORE_CORRUPT;
}
mx_status mx_store_replace(const mx_storage *s,const mx_source set[MX_STORE_SLOTS],mx_snapshot *out)
{
    mx_snapshot current;
    if (!out || !set) return MX_STORE_INVALID;
    mx_status rc=mx_store_mount(s,&current);
    if (rc<0) return rc;
    return mxr_write(s,&current,set,out);
}
mx_status mx_store_import(const mx_storage *s,unsigned slot,mx_source source,mx_snapshot *out)
{
    if (slot>=MX_STORE_SLOTS || !out) return MX_STORE_INVALID;
    mx_snapshot current;
    mx_status rc=mx_store_mount(s,&current);
    if (rc<0) return rc;
    mxr_reader readers[MX_STORE_SLOTS];
    mx_source set[MX_STORE_SLOTS]={{0}};
    for (unsigned i=0;i<MX_STORE_SLOTS;++i) {
        mx_record rec=current.slots[i];
        if (rec.size) {
            readers[i]=(mxr_reader){s,current.arena*s->arena_bytes+rec.off,rec.size};
            set[i]=(mx_source){mxr_read,&readers[i],rec.size};
        }
    }
    set[slot]=source;
    return mxr_write(s,&current,set,out);
}
const uint8_t *mx_store_view(const mx_storage *s,const mx_snapshot *snap,unsigned slot,uint32_t *size)
{
    if (size) *size=0;
    if (!mxr_geometry(s) || !s->map || !snap || !snap->generation ||
        snap->arena>1 || slot>=MX_STORE_SLOTS) return 0;
    mx_record rec=snap->slots[slot];
    if (!rec.size || rec.off<MX_STORE_SECTOR || rec.off>s->arena_bytes ||
        rec.size>s->arena_bytes-rec.off) return 0;
    const uint8_t *p=s->map(s->ctx,snap->arena*s->arena_bytes+rec.off,rec.size);
    if (p && size) *size=rec.size;
    return p;
}
