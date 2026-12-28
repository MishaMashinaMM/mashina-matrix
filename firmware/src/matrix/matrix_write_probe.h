/* SPDX-License-Identifier: GPL-3.0-only
 * Private one-sector verification protocol. No resident storage interface.
 */
#ifndef MATRIX_WRITE_PROBE_H
#define MATRIX_WRITE_PROBE_H
#include "matrix_probe.h"
#include "matrix_store.h"
#define MXW_AT (MXL_END-MXL_SECTOR)
_Static_assert(MXW_AT>=MXL_BEGIN+MXL_META_BYTES && MXW_AT+MXL_SECTOR==MXL_END,
               "one test sector in bank pool");
enum { MXW_NOT_RUN,MXW_REFUSED,MXW_CANCELLED,MXW_GUARD_IO,MXW_ERASE,
       MXW_ERASE_CHECK,MXW_PROGRAM,MXW_PATTERN_CHECK,MXW_FINAL_ERASE,
       MXW_FINAL_CHECK,MXW_GUARD_CHANGED,MXW_PASS,MXW_RESET };
typedef struct {
    void *ctx;
    int (*mutate)(void *,unsigned,unsigned); /* erase=0, program=1; page index only */
    int (*raw)(void *,uint32_t,uint8_t *,uint32_t);
    int (*mapped)(void *,uint32_t,uint8_t *,uint32_t);
} mxw_io;
/* Require a post-warning release, then an uninterrupted PLAY-only hold.
 * The caller bounds the whole confirmation window and validates panel IDs. */
typedef struct {uint32_t start;uint8_t released,holding;} mxw_consent;
static inline int mxw_confirm(mxw_consent *c,uint32_t buttons,uint32_t notes,
                              uint32_t play,uint32_t now)
{
    if(!buttons && !notes) {c->released=1;c->holding=0;return 0;}
    if(!c->released || buttons!=play || notes) {c->holding=0;return 0;}
    if(!c->holding) {c->start=now;c->holding=1;return 0;}
    return (uint32_t)(now-c->start)>=48000000u; /* 2 s / 24 MHz */
}
static inline int mxw_eligible(const mxq_result *r)
{
    /* Empty or non-MATRIX contents: never test over a mounted store, I/O
     * error, unknown chip, skipped/recovery or incomplete comparison. */
    return r && r->status==MXQ_MATCH && r->jedec==MXL_OLD_JEDEC &&
        r->checked==2u*MXQ_SAMPLE*((MXL_END-MXL_BEGIN)/MXL_SECTOR) &&
        (r->store==MX_STORE_EMPTY || r->store==MX_STORE_CORRUPT);
}
static inline __attribute__((always_inline)) uint8_t mxw_pattern(uint32_t i)
{
    return (uint8_t)(i ^ (i>>4) ^ (i>>8) ^ 0xA5u);
}
static inline int mxw_guard(const mxw_io *io,uint32_t *hash)
{
    uint8_t raw[MXQ_SAMPLE],mapped[MXQ_SAMPLE];uint32_t h=2166136261u;
    for(uint32_t p=MXL_BEGIN;p<MXW_AT;p+=MXL_SECTOR)
        for(unsigned e=0;e<2;++e) {
            uint32_t at=p+(e?MXL_SECTOR-MXQ_SAMPLE:0);
            if(io->raw(io->ctx,at,raw,sizeof raw) ||
               io->mapped(io->ctx,at,mapped,sizeof mapped) ||
               memcmp(raw,mapped,sizeof raw))return -1;
            for(unsigned i=0;i<sizeof raw;++i)h=(h^raw[i])*16777619u;
        }
    *hash=h;return 0;
}
static inline int mxw_verify(const mxw_io *io,unsigned programmed)
{
    uint8_t raw[MXQ_SAMPLE],mapped[MXQ_SAMPLE];
    for(uint32_t off=0;off<MXL_SECTOR;off+=MXQ_SAMPLE) {
        if(io->raw(io->ctx,MXW_AT+off,raw,sizeof raw) ||
           io->mapped(io->ctx,MXW_AT+off,mapped,sizeof mapped))return -1;
        for(unsigned i=0;i<sizeof raw;++i) {
            uint8_t want=programmed?mxw_pattern(off+i):0xffu;
            if(raw[i]!=want || mapped[i]!=want)return -1;
        }
    }
    return 0;
}
static inline unsigned mxw_run(const mxw_io *io,const mxq_result *probe,unsigned confirmed)
{
    uint32_t before,after;uint8_t magic[4];
    if(!confirmed)return MXW_CANCELLED;
    if(!mxw_eligible(probe) || !io || !io->mutate || !io->raw || !io->mapped)return MXW_REFUSED;
    if(io->raw(io->ctx,MXL_BEGIN,magic,sizeof magic))return MXW_GUARD_IO;
    if(!memcmp(magic,"MXN1",4))return MXW_REFUSED;
    if(mxw_guard(io,&before))return MXW_GUARD_IO;
    if(io->mutate(io->ctx,0,0))return MXW_ERASE;
    if(mxw_verify(io,0))return MXW_ERASE_CHECK;
    for(unsigned p=0;p<MXL_SECTOR/MXL_PAGE;++p)
        if(io->mutate(io->ctx,1,p))return MXW_PROGRAM;
    if(mxw_verify(io,1))return MXW_PATTERN_CHECK;
    if(io->mutate(io->ctx,0,0))return MXW_FINAL_ERASE;
    if(mxw_verify(io,0))return MXW_FINAL_CHECK;
    if(mxw_guard(io,&after))return MXW_GUARD_IO;
    return before==after?MXW_PASS:MXW_GUARD_CHANGED;
}
#endif
