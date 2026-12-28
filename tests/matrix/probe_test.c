/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <stdio.h>
#include "matrix/matrix_probe.h"
typedef struct {
    uint32_t id;unsigned id_error,raw_error,map_error,plain_error,plain_calls,raw_calls,map_calls;
    unsigned mismatched,stuck;
} fixture;
static int id(void *ctx,uint32_t *out)
{
    fixture *f=ctx;*out=f->id;return f->id_error?-1:0;
}
static void bytes(uint32_t off,uint8_t *p,uint32_t n)
{
    for(unsigned i=0;i<n;++i)p[i]=(uint8_t)((off+i)^((off+i)>>12));
}
static void bounds(uint32_t off,uint32_t n)
{
    assert(n==MXQ_SAMPLE && off>=MXL_BEGIN && off+n<=MXL_END);
    assert(off%MXL_SECTOR==0 || off%MXL_SECTOR==MXL_SECTOR-MXQ_SAMPLE);
}
static int raw(void *ctx,uint32_t off,uint8_t *p,uint32_t n)
{
    fixture *f=ctx;bounds(off,n);
    if(++f->raw_calls==f->raw_error)return -1;
    bytes(off,p,n);return 0;
}
static int mapped(void *ctx,uint32_t off,uint8_t *p,uint32_t n)
{
    fixture *f=ctx;bounds(off,n);
    if(++f->map_calls==f->map_error)return -1;
    bytes(off,p,n);if(f->mismatched)p[0]^=0x55;return 0;
}
static int plain(void *ctx)
{
    fixture *f=ctx;++f->plain_calls;
    if(f->plain_error)return -1;
    if(!f->stuck)f->mismatched=0;
    return 0;
}
static void put32(uint8_t *p,uint32_t x)
{
    for(unsigned i=0;i<4;++i)p[i]=(uint8_t)(x>>(8*i));
}
static void seal(uint8_t *p)
{
    unsigned crc=mxq_crc16(p+2,30);p[0]=(uint8_t)crc;p[1]=(uint8_t)(crc>>8);
}
int main(int argc,char **argv)
{
    assert(argc==2);FILE *file=fopen(argv[1],"rb");assert(file);
    uint8_t descriptor[MXQ_DESCRIPTOR_BYTES],bad[MXQ_DESCRIPTOR_BYTES];
    assert(fread(descriptor,1,sizeof descriptor,file)==sizeof descriptor);
    fclose(file);assert(mxq_descriptor(descriptor));
    fixture f={.id=MXL_OLD_JEDEC};mxq_io io={&f,id,raw,mapped,plain};mxq_result r;
    const unsigned samples=2*(MXL_END-MXL_BEGIN)/MXL_SECTOR;
    mxq_run(descriptor,&io,&r);
    assert(r.status==MXQ_MATCH && r.checked==samples*MXQ_SAMPLE &&
           f.raw_calls==samples && f.map_calls==samples && !f.plain_calls && !r.plain_changed);
    f=(fixture){.id=MXL_NEW_JEDEC,.mismatched=1};mxq_run(descriptor,&io,&r);
    assert(r.status==MXQ_MATCH && r.plain_changed && f.plain_calls==1 && f.raw_calls==2*samples);
    f=(fixture){.id=MXL_OLD_JEDEC,.mismatched=1,.stuck=1};mxq_run(descriptor,&io,&r);
    assert(r.status==MXQ_MISMATCH && f.plain_calls==1);
    f=(fixture){.id=MXL_OLD_JEDEC,.mismatched=1,.plain_error=1};mxq_run(descriptor,&io,&r);
    assert(r.status==MXQ_PLAIN_IO && f.plain_calls==1 && f.raw_calls==samples);
    /* I/O failure after first mismatch must not change the mapping. */
    f=(fixture){.id=MXL_OLD_JEDEC,.mismatched=1,.raw_error=3};mxq_run(descriptor,&io,&r);
    assert(r.status==MXQ_RAW_IO && !f.plain_calls && r.checked==2*MXQ_SAMPLE);
    f=(fixture){.id=MXL_OLD_JEDEC,.map_error=2};mxq_run(descriptor,&io,&r);
    assert(r.status==MXQ_MAP_IO && !f.plain_calls);
    f=(fixture){.id=0xffffff};mxq_run(descriptor,&io,&r);
    assert(r.status==MXQ_UNKNOWN_CHIP && !f.raw_calls && !f.plain_calls);
    f=(fixture){.id=MXL_OLD_JEDEC,.id_error=1};mxq_run(descriptor,&io,&r);
    assert(r.status==MXQ_JEDEC_IO && !f.raw_calls && !f.plain_calls);
    /* Tampered but self-consistently CRC-resealed descriptor is not trusted. */
    for(unsigned i=0;i<7;++i) {
        memcpy(bad,descriptor,sizeof bad);put32(bad+32*i+4,0x1234);seal(bad+32*i);
        f=(fixture){.id=MXL_OLD_JEDEC};mxq_run(bad,&io,&r);
        assert(r.status==MXQ_DESCRIPTOR && !r.jedec && !f.raw_calls && !f.plain_calls);
    }
    memcpy(bad,descriptor,sizeof bad);bad[224]^=1;mxq_run(bad,&io,&r);
    assert(r.status==MXQ_DESCRIPTOR && !r.jedec);
    memcpy(bad,descriptor,sizeof bad);bad[32]^=1;
    mxq_run(bad,&io,&r);assert(r.status==MXQ_DESCRIPTOR && !r.jedec);
    puts("MATRIX read-only probe: real packer descriptor, 144 sample addresses, both known IDs, failures and one-shot plain setup PASS");
    return 0;
}
