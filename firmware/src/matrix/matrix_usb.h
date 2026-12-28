/* SPDX-License-Identifier: GPL-3.0-only
 * Read-only FAT32 adapter. No USB role changes or hardware flash writes.
 * Uses the same sector reader as MASHINA's full backup loader.
 */
#ifndef MASHINA_MATRIX_USB_H
#define MASHINA_MATRIX_USB_H
#include <string.h>
#include "../usb_storage_fat.h"
#include "matrix_store.h"

static int mx_usb_catalog(sqfat_t *fat,sqfat_named_t *entries,uint32_t cap,uint32_t *count)
{
    uint32_t folder=0;
    *count=0;
    int rc=sf_scan_query(fat,fat->root,0,0,count,&folder,"MATRIX",6,"MATRIX     ",".MTX");
    if (rc || !folder) return rc?rc:-1;
    return sf_scan_query(fat,folder,entries,cap,count,0,"MATRIX",6,"MATRIX     ",".MTX");
}

/* Exact chain length also rules out cycles, early EOC and out-of-range
 * clusters; the format and file length are independently checked later.
 * Recheck EOF on each read pass in case the storage changes mid-import. */
static int mx_usb_reader(void *ctx,uint32_t off,uint8_t *out,uint32_t n)
{
    sqfat_file_t *file=ctx;
    if (!off) {
        uint32_t cs=file->fat->spc*512u;
        uint32_t need=(file->size-1u)/cs+1u,c=file->first;
        for (uint32_t i=0;i<need;++i) {
            if (!sf_cluster(file->fat,c)) return -1;
            c=sf_next(file->fat,c);
        }
        if (c<0x0ffffff8u) return -1;
    }
    if (sf_file(file,off,out,n)) return -1;
    return file->pos==file->size && sf_next(file->fat,file->cluster)<0x0ffffff8u ? -1:0;
}
static mx_status mx_usb_source(sqfat_t *fat,const sqfat_named_t *entry,
                                sqfat_file_t *file,mx_source *source)
{
    if (!fat || !entry || !file || !source || !fat->spc ||
        !sf_cluster(fat,entry->cluster) || entry->size<MX_HEADER_BYTES ||
        entry->size>MX_HEADER_BYTES+MX_MAX_PAYLOAD) return MX_STORE_INVALID;
    *file=(sqfat_file_t){.fat=fat,.first=entry->cluster,.size=entry->size};
    *source=(mx_source){mx_usb_reader,file,entry->size};
    return MX_STORE_OK;
}
static mx_status mx_usb_import(sqfat_t *fat,const sqfat_named_t *entry,
                                const mx_storage *store,unsigned slot,mx_snapshot *out)
{
    sqfat_file_t file;
    mx_source source;
    mx_status rc=mx_usb_source(fat,entry,&file,&source);
    return rc==MX_STORE_OK?mx_store_import(store,slot,source,out):rc;
}
/* Optional complete eight-slot selection, atomically replacing the resident
 * set. NULL entry = empty slot; individual import above preserves others.
 * Each FAT reader is independent; they share only the cached sector. */
static mx_status mx_usb_replace(sqfat_t *fat,const sqfat_named_t *entries[MX_STORE_SLOTS],
                                 const mx_storage *store,mx_snapshot *out)
{
    if (!entries) return MX_STORE_INVALID;
    mx_source sources[MX_STORE_SLOTS]={{0}};
    sqfat_file_t files[MX_STORE_SLOTS];
    for (unsigned i=0;i<MX_STORE_SLOTS;++i) {
        if (!entries[i]) continue;
        mx_status rc=mx_usb_source(fat,entries[i],&files[i],&sources[i]);
        if (rc!=MX_STORE_OK) return rc;
    }
    return mx_store_replace(store,sources,out);
}
#endif
