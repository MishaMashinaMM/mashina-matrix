/* SPDX-License-Identifier: GPL-3.0-only */
#include "matrix/matrix_store.h"
#include "matrix/matrix_usb.h"
#include "matrix/matrix_usb_backup.h"
#include "nor_fixture.h"
#include <stdio.h>
#include <stdlib.h>
static test_nor nor, saved, previous;
static uint8_t banks[3][MX_HEADER_BYTES+MX_MAX_PAYLOAD];
static test_bytes bank[3];
static void read_test(unsigned i,const char *path)
{
    FILE *f=fopen(path,"rb");assert(f);
    size_t n=fread(banks[i],1,sizeof banks[i],f);
    assert(n && fgetc(f)==EOF && !ferror(f));fclose(f);
    bank[i]=(test_bytes){banks[i],(uint32_t)n};
}
static void equal_bank(const mx_storage *s,const mx_snapshot *snap,unsigned slot,int i)
{
    uint32_t n=999;
    const uint8_t *p=mx_store_view(s,snap,slot,&n);
    if (i<0) { assert(!p && !n);return; }
    assert(p && n==bank[i].size && !memcmp(p,bank[i].p,n));
    mx_bank b;assert(mx_bank_open(&b,p,n));
}
typedef struct {
    uint8_t sec[512];test_bytes *b;
    unsigned reads,fail,broken;
} fat_fixture;
static void put(uint8_t *p,uint32_t v,unsigned n)
{
    for(unsigned i=0;i<n;++i){p[i]=(uint8_t)v;v>>=8;}
}
static void dir(uint8_t *p,const char *name,unsigned attr,uint32_t clu,uint32_t size)
{
    memcpy(p,name,11);p[11]=(uint8_t)attr;put(p+20,clu>>16,2);
    put(p+26,clu,2);put(p+28,size,4);
}
/* Synthetic superfloppy with actual FAT32 BPB and deliberately fragmented
 * files; sectors beyond used file data are generated rather than allocated. */
#define FAT_SECTORS 512u
#define FAT_DATA (1u+FAT_SECTORS)
#define FAT_TOTAL (FAT_DATA+65525u)
static int disk_read(void *ctx,uint32_t lba)
{
    fat_fixture *d=ctx;
    if (++d->reads==d->fail) return -1;
    uint8_t *p=d->sec;memset(p,0,512);
    unsigned count=(d->b->size+511)/512;
    if (!lba) {
        put(p+11,512,2);p[13]=1;put(p+14,1,2);p[16]=1;
        put(p+32,FAT_TOTAL,4);put(p+36,FAT_SECTORS,4);put(p+44,2,4);
        p[510]=0x55;p[511]=0xaa;
    } else if(lba>=1 && lba<FAT_DATA) {
        unsigned base=(lba-1)*128;
        for(unsigned i=0;i<128;++i) {
            unsigned c=base+i,v=0;
            if(c==2 || c==3 || c==4)v=0x0fffffff;
            if(c>=5 && (c&1) && (c-5)/2<count) {
                unsigned ix=(c-5)/2;v=ix+1==count?0x0fffffff:c+2;
                if(ix==count-1 && d->broken==1)v=5;
                if(ix==0 && d->broken==2)v=0x0fffffff;
                if(ix==0 && d->broken==3)v=0x0ffffff7;
            }
            put(p+i*4,v,4);
        }
    } else if(lba>=FAT_DATA && lba<FAT_TOTAL) {
        unsigned c=lba-FAT_DATA+2;
        if(c==2) {
            dir(p,"MASHINA    ",16,4,0);dir(p+32,"MATRIX     ",16,3,0);
        } else if(c==3) {
            dir(p,"WAVES   MXT",32,5,d->b->size);
            dir(p+32,"OTHER   MFB",32,5,d->b->size);
        } else if(c==4) dir(p,"BACK    MFB",32,5,d->b->size);
        else if(c>=5 && (c&1) && (c-5)/2<count) {
            unsigned off=(c-5)/2*512,n=d->b->size-off;
            memcpy(p,d->b->p+off,n<512?n:512);
        }
    } else return -1;
    return 0;
}
typedef struct {test_bytes *a,*b;unsigned passes;} changing_source;
static int changing_read(void *ctx,uint32_t off,uint8_t *dst,uint32_t n)
{
    changing_source *c=ctx;
    if(!off)++c->passes;
    return bytes_read(c->passes==1?c->a:c->b,off,dst,n);
}
int main(int argc,char **argv)
{
    assert(argc==4);
    for(unsigned i=0;i<3;++i)read_test(i,argv[i+1]);
    nor_init(&nor);mx_storage store=nor_storage(&nor);
    mx_snapshot snap;
    assert(mx_store_mount(&store,&snap)==MX_STORE_EMPTY && !nor.ops);
    assert(mx_store_import(&store,0,bytes_source(&bank[0]),&snap)==MX_STORE_OK);
    assert(snap.generation==1);equal_bank(&store,&snap,0,0);
    saved=nor; /* original committed generation */
    unsigned first_ops=nor.ops;
    for(unsigned cut=1;cut<=first_ops;++cut)for(int partial=0;partial<3;++partial) {
        nor_init(&nor);nor.cut=cut;nor.partial=partial;
        assert(mx_store_import(&store,0,bytes_source(&bank[0]),&snap)==MX_STORE_IO);
        nor.cut=0;
        mx_status rc=mx_store_mount(&store,&snap);
        assert(rc==MX_STORE_EMPTY || rc==MX_STORE_OK);
        assert(mx_store_import(&store,0,bytes_source(&bank[0]),&snap)==MX_STORE_OK);
        equal_bank(&store,&snap,0,0);
    }
    nor=saved;
    assert(mx_store_import(&store,2,bytes_source(&bank[1]),&snap)==MX_STORE_OK);
    assert(snap.generation==2 && snap.arena==1);
    equal_bank(&store,&snap,0,0);equal_bank(&store,&snap,2,1);
    unsigned ops=nor.ops-saved.ops;
    /* Every erase and page program, at three interruption positions.
     * Old arena never changes. Boot sees old or entirely verified new set. */
    for(unsigned cut=1;cut<=ops;++cut)for(int partial=0;partial<3;++partial) {
        nor=saved;nor.cut=nor.ops+cut;nor.partial=partial;
        assert(mx_store_import(&store,2,bytes_source(&bank[1]),&snap)==MX_STORE_IO);
        assert(!memcmp(nor.data,saved.data,NOR_ARENA));
        nor.cut=0;
        assert(mx_store_mount(&store,&snap)==MX_STORE_OK);
        equal_bank(&store,&snap,0,0);
        assert(snap.generation==1 || snap.generation==2);
        equal_bank(&store,&snap,2,snap.generation==2?1:-1);
    }
    nor=saved;
    /* Corrupt or truncated source, invalid slot, and over-capacity set must
     * not erase a byte. A changed but valid replay must not commit. */
    banks[1][20]^=1;unsigned before=nor.ops;
    assert(mx_store_import(&store,2,bytes_source(&bank[1]),&snap)==MX_STORE_INVALID);
    banks[1][20]^=1;
    mx_source short_src=bytes_source(&bank[1]);short_src.size--;
    assert(mx_store_import(&store,2,short_src,&snap)==MX_STORE_INVALID);
    assert(mx_store_import(&store,8,bytes_source(&bank[1]),&snap)==MX_STORE_INVALID);
    mx_source oversized[MX_STORE_SLOTS]={0};
    oversized[0]=oversized[1]=bytes_source(&bank[2]);
    assert(mx_store_replace(&store,oversized,&snap)==MX_STORE_FULL);
    assert(nor.ops==before);
    changing_source change={&bank[0],&bank[1],0};
    assert(mx_store_import(&store,2,(mx_source){changing_read,&change,bank[0].size},&snap)==MX_STORE_INVALID);
    assert(mx_store_mount(&store,&snap)==MX_STORE_OK && snap.generation==1);
    equal_bank(&store,&snap,0,0);
    /* Read failure must not be interpreted as a blank/corrupt arena. */
    nor.fail_read=nor.reads+1;before=nor.ops;
    assert(mx_store_import(&store,2,bytes_source(&bank[1]),&snap)==MX_STORE_IO);
    assert(nor.ops==before);nor.fail_read=0;
    /* Exact practical capacity: largest 8x8 plus a small bank fits. */
    assert(mx_store_import(&store,2,bytes_source(&bank[2]),&snap)==MX_STORE_OK);
    equal_bank(&store,&snap,2,2);previous=nor;
    assert(mx_store_import(&store,0,(mx_source){0},&snap)==MX_STORE_OK);
    equal_bank(&store,&snap,0,-1);
    assert(snap.generation==3);
    /* Corrupt newest payload -> retain known-good previous generation. */
    nor.data[snap.arena*NOR_ARENA+snap.slots[2].off+20]^=1;
    assert(mx_store_mount(&store,&snap)==MX_STORE_OK && snap.generation==2);
    equal_bank(&store,&snap,2,2);
    nor=previous;
    /* Unknown nonempty headers on both arenas are not formatted. */
    nor.data[0]=nor.data[NOR_ARENA]=0;
    before=nor.ops;
    assert(mx_store_import(&store,1,bytes_source(&bank[0]),&snap)==MX_STORE_CORRUPT);
    assert(nor.ops==before);
    /* FAT32 catalog keeps existing MASHINA .MFB lookup isolated. */
    nor=saved;
    fat_fixture disk={.b=&bank[1]};
    sqfat_t fat={.blocks=FAT_TOTAL,.sec=disk.sec,.read=disk_read,.ctx=&disk};
    assert(!sf_mount(&fat));
    sqfat_named_t entries[4];uint32_t count,folder;
    assert(!sf_named_folder(&fat,&folder) && folder==4);
    assert(!sf_named_dir(&fat,folder,entries,4,&count) && count==1 && !strcmp(entries[0].name,"BACK"));
    assert(!mx_usb_catalog(&fat,entries,4,&count) && count==1 && !strcmp(entries[0].name,"WAVES"));
    mxusb_file random;
    uint8_t check[777];
    assert(!mxusb_open(&random,&fat,entries,bank[1].size));
    assert(!mxusb_read(&random,900,check,sizeof check) && !memcmp(check,bank[1].p+900,sizeof check));
    assert(!mxusb_read(&random,11,check,sizeof check) && !memcmp(check,bank[1].p+11,sizeof check));
    assert(!mxusb_read(&random,bank[1].size-sizeof check,check,sizeof check) &&
        !memcmp(check,bank[1].p+bank[1].size-sizeof check,sizeof check));
    assert(mxusb_read(&random,bank[1].size,check,1));
    before=nor.ops;
    for(unsigned broken=1;broken<=3;++broken) {
        disk.broken=broken;
        assert(mxusb_open(&random,&fat,entries,bank[1].size));
        assert(mx_usb_import(&fat,entries,&store,4,&snap)==MX_STORE_IO);
        assert(nor.ops==before);
    }
    disk.broken=0;disk.fail=disk.reads+4;
    assert(mx_usb_import(&fat,entries,&store,4,&snap)==MX_STORE_IO);
    assert(nor.ops==before);disk.fail=0;
    assert(mx_usb_import(&fat,entries,&store,4,&snap)==MX_STORE_OK);
    /* Whole-set import validates every selected file before erasing.
     * Selecting the same file twice is allowed; two readers stay independent. */
    const sqfat_named_t *selection[MX_STORE_SLOTS]={entries,NULL,entries};
    sqfat_named_t invalid=entries[0];invalid.size--;
    selection[2]=&invalid;before=nor.ops;
    assert(mx_usb_replace(&fat,selection,&store,&snap)<0 && nor.ops==before);
    selection[2]=entries;
    assert(mx_usb_replace(&fat,selection,&store,&snap)==MX_STORE_OK);
    /* USB is gone: playback bank views only require the NOR region. */
    disk.fail=disk.reads+1;
    assert(mx_store_mount(&store,&snap)==MX_STORE_OK);
    equal_bank(&store,&snap,0,1);equal_bank(&store,&snap,2,1);equal_bank(&store,&snap,4,-1);
    printf("MATRIX store: %u interrupted NOR transactions, malformed sources, capacity, recovery, fragmented FAT32 import and USB-independent views PASS\n",(ops+first_ops)*3);
    return 0;
}
