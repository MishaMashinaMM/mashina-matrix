/* SPDX-License-Identifier: GPL-3.0-only
 * Portable VERIFY-ONLY storage diagnostic. No write callbacks or authorization.
 */
#ifndef MATRIX_PROBE_H
#define MATRIX_PROBE_H
#include "matrix_layout.h"
#ifndef MATRIX_FREESTANDING
#include <string.h>
#endif
#define MXQ_TAG "MATRIX-RO-PROBE-4C7B"
#define MXQ_DESCRIPTOR_BYTES 256u
#define MXQ_SAMPLE 32u
enum { MXQ_SKIPPED,MXQ_DESCRIPTOR,MXQ_JEDEC_IO,MXQ_UNKNOWN_CHIP,
       MXQ_RAW_IO,MXQ_MAP_IO,MXQ_PLAIN_IO,MXQ_MISMATCH,MXQ_MATCH };
typedef struct {
    void *ctx;
    int (*jedec)(void *,uint32_t *);
    int (*raw)(void *,uint32_t,uint8_t *,uint32_t);
    int (*mapped)(void *,uint32_t,uint8_t *,uint32_t);
    int (*plain)(void *);
} mxq_io;
typedef struct {
    uint32_t jedec,checked;
    uint8_t status,plain_changed;
    int8_t store; /* optional read-only MXN mount result; zero if not attempted/blank */
} mxq_result;
static inline uint32_t mxq_u32(const uint8_t *p)
{
    return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
static inline unsigned mxq_crc16(const uint8_t *p,unsigned n)
{
    unsigned crc=0;
    while(n--) {
        crc^=(unsigned)*p++<<8;
        for(unsigned i=0;i<8;++i)crc=((crc<<1)^((crc&0x8000u)?0x1021u:0u))&0xffffu;
    }
    return crc;
}
static inline int mxq_entry(const uint8_t *p,const char *name,uint32_t off,uint32_t size,unsigned flags)
{
    unsigned i=0;
    while(name[i] && i<15) {if(p[16+i]!=(uint8_t)name[i])return 0;++i;}
    return !name[i] && !p[16+i] && (p[0]|(unsigned)p[1]<<8)==mxq_crc16(p+2,30) &&
        mxq_u32(p+4)==off && mxq_u32(p+8)==size && p[12]==flags;
}
/* The offline package audit checks the entire application and nested SDK
 * configuration. Here verify actual mapped directory rows + private preview
 * tag before touching the SPI pins. Tag is NOT a storage ownership marker. */
static inline int mxq_descriptor(const uint8_t *p)
{
    static const uint8_t tag[32]=MXQ_TAG;
    if(!p || memcmp(p+224,tag,sizeof tag))return 0;
    uint32_t end=mxq_u32(p+8),tool=mxq_u32(p+64+8);
    const uint32_t binary=0x8EA90u,tool_at=0x120u+binary;
    if(end<tool_at || end>MXL_VM_BEGIN-0x4000u-64u || !tool || tool!=end-tool_at)return 0;
    return mxq_entry(p,"app_area_head",0x02000120u,end,0x83) &&
        mxq_entry(p+32,"app.bin",0x120u,binary,0x82) &&
        mxq_entry(p+64,"cfg_tool.bin",tool_at,tool,0x82) &&
        mxq_entry(p+96,"VM",MXL_VM_BEGIN,MXL_VM_END-MXL_VM_BEGIN,0x12) &&
        mxq_entry(p+128,"PRCT",0,MXL_VM_BEGIN,0x92) &&
        mxq_entry(p+160,"BTIF",MXL_VM_END,MXL_SECTOR,0x92) &&
        mxq_entry(p+192,"USR",0xEA000u,0x12000u,0x92);
}
/* Sample both ends of EVERY candidate sector. No reads outside region,
 * no user bytes returned to UI, no blanket claim of full capacity proof.
 * Compare first using current map; only a mismatch requests plain-window
 * setup. I/O failure never triggers a mapping change. */
static inline unsigned mxq_compare(const mxq_io *io,mxq_result *r)
{
    uint8_t raw[MXQ_SAMPLE],mapped[MXQ_SAMPLE];unsigned mismatch=0;
    r->checked=0;
    for(uint32_t p=MXL_BEGIN;p<MXL_END;p+=MXL_SECTOR) {
        for(unsigned edge=0;edge<2;++edge) {
            uint32_t at=p+(edge?MXL_SECTOR-MXQ_SAMPLE:0);
            if(io->raw(io->ctx,at,raw,sizeof raw))return MXQ_RAW_IO;
            if(io->mapped(io->ctx,at,mapped,sizeof mapped))return MXQ_MAP_IO;
            mismatch|=memcmp(raw,mapped,sizeof raw)!=0;r->checked+=sizeof raw;
        }
    }
    return mismatch?MXQ_MISMATCH:MXQ_MATCH;
}
static inline void mxq_run(const uint8_t *descriptor,const mxq_io *io,mxq_result *r)
{
    memset(r,0,sizeof *r);
    if(!io || !io->jedec || !io->raw || !io->mapped || !io->plain || !mxq_descriptor(descriptor)) {
        r->status=MXQ_DESCRIPTOR;return;
    }
    if(io->jedec(io->ctx,&r->jedec)) {r->status=MXQ_JEDEC_IO;return;}
    if(!mxl_geometry(r->jedec,MXL_CAPACITY,MXL_VM_BEGIN,MXL_VM_BEGIN,MXL_VM_END-MXL_VM_BEGIN)) {
        r->status=MXQ_UNKNOWN_CHIP;return;
    }
    r->status=(uint8_t)mxq_compare(io,r);
    if(r->status==MXQ_MISMATCH) {
        r->plain_changed=1;
        if(io->plain(io->ctx)) {r->status=MXQ_PLAIN_IO;return;}
        r->status=(uint8_t)mxq_compare(io,r);
    }
}
#endif
