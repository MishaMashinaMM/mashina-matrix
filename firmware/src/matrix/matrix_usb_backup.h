/* SPDX-License-Identifier: GPL-3.0-only
 * Random access to a validated FAT32 file, in one sector of RAM.
 * The cursor rewinds on backward seeks. Exact chain length rules out cycles.
 */
#ifndef MATRIX_USB_BACKUP_H
#define MATRIX_USB_BACKUP_H
#include "../usb_storage_fat.h"
typedef struct {
    sqfat_t *fat;
    uint32_t first,size,cluster,index;
} mxusb_file;
static int mxusb_open(mxusb_file *v,sqfat_t *f,const sqfat_named_t *e,uint32_t limit)
{
    if(!v || !f || !e || !e->size || e->size>limit || !f->spc)return -1;
    uint32_t need=(e->size-1)/(f->spc*512u)+1,c=e->cluster;
    for(uint32_t i=0;i<need;++i) {
        if(!sf_cluster(f,c))return -1;
        c=sf_next(f,c);
    }
    if(c<0x0ffffff8u)return -1;
    *v=(mxusb_file){f,e->cluster,e->size,e->cluster,0};
    return 0;
}
static int mxusb_read(void *ctx,uint32_t off,uint8_t *dst,uint32_t n)
{
    mxusb_file *v=ctx;sqfat_t *f=v->fat;uint32_t cs=f->spc*512u;
    if(off>v->size || n>v->size-off)return -1;
    if(off/cs<v->index) {v->index=0;v->cluster=v->first;}
    while(n) {
        while(v->index<off/cs) {
            v->cluster=sf_next(f,v->cluster);++v->index;
            if(!sf_cluster(f,v->cluster))return -1;
        }
        if(!sf_cluster(f,v->cluster) || sf_read(f,sf_lba(f,v->cluster)+(off%cs)/512u))return -1;
        uint32_t z=512u-off%512u;if(z>n)z=n;
        memcpy(dst,f->sec+off%512u,z);off+=z;dst+=z;n-=z;
    }
    return off==v->size && sf_next(f,v->cluster)<0x0ffffff8u?-1:0;
}
#endif
