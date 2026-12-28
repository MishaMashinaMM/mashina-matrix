/* SPDX-License-Identifier: GPL-3.0-only
 * MATRIX read-only NOR probe. Based on fm1_flash.h's established SFC/SPI
 * sequence (Copyright 2026 Leo Kuroshita). Intentionally separate from
 * the writable HAL: only JEDEC 0x9f and fast-read 0x0b command entry points.
 * Core 1 held and normal IRQ sources off at startup; RAM code, no calls,
 * no ROM, no generic command callback and no status/erase/program opcode.
 */
#pragma once
#include <stdint.h>
#include "fm1_xip.h"
#include "fm1_time.h"
#include "matrix/matrix_layout.h"
#define MPR_RAM __attribute__((section(".ram_text"),noinline,used))
#define MPR_INLINE static inline __attribute__((always_inline))
#define MPR_REG(a) (*(volatile uint32_t *)(a))
#define MPR_SFC MPR_REG(0x40200u)
#define MPR_ENC (*(volatile uint8_t *)0x40300u)
#define MPR_ENC_HIGH MPR_REG(0x40308u)
#define MPR_ENC_LOW MPR_REG(0x4030Cu)
#define MPR_SPI MPR_REG(0x11C00u)
#define MPR_BAUD MPR_REG(0x11C04u)
#define MPR_BUF MPR_REG(0x11C08u)
#define MPR_MUX MPR_REG(0x5101Cu)
#define MPR_OUT MPR_REG(0x500C0u)
#define MPR_DIR MPR_REG(0x500C8u)
#define MPR_CACHE MPR_REG(0x1EEE008u)
typedef struct {uint32_t sfc,spi,baud,mux,dir,out;} mpr_saved;
enum { MPR_OK,MPR_CACHE_WAIT,MPR_SFC_WAIT,MPR_CONTINUOUS,MPR_TX_ID,
       MPR_RX_ID0,MPR_RX_ID1,MPR_RX_ID2,MPR_READ_CMD,MPR_READ_ADDR,
       MPR_READ_DUMMY,MPR_READ_DATA,MPR_INVALID };
typedef struct {uint32_t sfc,cache,mux,spi,baud;unsigned reason;} mpr_diag;
MPR_INLINE void mpr_sync(void){__asm__ volatile("csync" ::: "memory");}
/* Timer4 is initialized in cstart (24 MHz). Iteration bound still applies
 * if the timer stalls. Separate waits follow the established fm1_flash
 * sequence: drain cache, csync, then wait for SFC, rather than requiring
 * both independent status bits at the same instant. */
MPR_INLINE int mpr_wait(volatile uint32_t *reg,uint32_t mask,unsigned set)
{
    uint32_t start=FM1_T4_CNT;
    for(uint32_t i=0;i<3000000u;++i) {
        if(!!(*reg&mask)==!!set)return 1;
        if((uint32_t)(FM1_T4_CNT-start)>=240000u)break; /* 10 ms */
    }
    return 0;
}
MPR_INLINE void mpr_snapshot(mpr_diag *d,unsigned reason)
{
    d->sfc=MPR_SFC;d->cache=MPR_CACHE;d->mux=MPR_MUX;
    d->spi=MPR_SPI;d->baud=MPR_BAUD;d->reason=reason;
}
MPR_INLINE int mpr_cache_idle(mpr_diag *d)
{
    mpr_sync();
    if(!mpr_wait(&MPR_CACHE,0x4000u,1)) {mpr_snapshot(d,MPR_CACHE_WAIT);return 0;}
    return 1;
}
MPR_INLINE int mpr_sfc_idle(mpr_diag *d)
{
    mpr_sync();
    if(!mpr_wait(&MPR_SFC,0x80000000u,0)) {mpr_snapshot(d,MPR_SFC_WAIT);return 0;}
    return 1;
}
MPR_INLINE void mpr_cs(unsigned high)
{
    if(high)MPR_OUT|=1u;else MPR_OUT&=~1u;
    uint32_t start=FM1_T4_CNT;
    for(uint32_t i=0;i<1000u && (uint32_t)(FM1_T4_CNT-start)<48u;++i);
}
MPR_INLINE int mpr_enter(mpr_saved *s,mpr_diag *d)
{
    if(!mpr_cache_idle(d))return 0;
    if(!mpr_sfc_idle(d))return 0;
    s->sfc=MPR_SFC;s->spi=MPR_SPI;s->baud=MPR_BAUD;s->mux=MPR_MUX;
    s->dir=MPR_DIR;s->out=MPR_OUT;
    uint32_t mode=(s->sfc>>8)&15u;
    /* Match the established runtime sequence: continuous-read modes
     * remain rejected. Do not invent an extra initial mux-bit prerequisite:
     * the saved controller state is restored exactly for the read probe. */
    if(mode==6u || mode==7u) {mpr_snapshot(d,MPR_CONTINUOUS);return 0;}
    MPR_SFC=0;
    MPR_MUX=s->mux&~0x20u;
    MPR_OUT|=1u;MPR_DIR&=~1u;
    MPR_SPI=0;
    /* Explicit known SPI0 baud from the pinned loader's read driver,
     * not whatever value the SPL happened to leave. Restore afterward. */
    MPR_BAUD=5u;MPR_SPI=0x1029u;MPR_SPI|=0x4000u;
    mpr_sync();mpr_cs(1);return 1;
}
MPR_INLINE void mpr_exit(const mpr_saved *s)
{
    mpr_cs(1);MPR_SPI=0;MPR_BAUD=s->baud;MPR_SPI=s->spi;MPR_MUX=s->mux;
    MPR_OUT=(MPR_OUT&~1u)|(s->out&1u);MPR_DIR=(MPR_DIR&~1u)|(s->dir&1u);
    mpr_sync();MPR_SFC=s->sfc;mpr_sync();
}
MPR_INLINE int mpr_byte(uint8_t value,unsigned rx,uint8_t *out)
{
    MPR_SPI|=8u;
    if(rx)MPR_SPI|=0x1000u;else MPR_SPI&=~0x1000u;
    MPR_BUF=value;mpr_sync();
    int good=mpr_wait(&MPR_SPI,0x8000u,1);
    MPR_SPI|=0x4000u;
    if(good && rx)*out=(uint8_t)MPR_BUF;
    MPR_SPI&=~8u;return good;
}
MPR_INLINE int mpr_tx(uint8_t b){return mpr_byte(b,0,0);}
MPR_INLINE int mpr_rx(uint8_t *p){return mpr_byte(0xffu,1,p);}
static MPR_RAM int mpr_jedec_ram(uint32_t *out,mpr_diag *d)
{
    mpr_saved s;uint8_t a=0,b=0,c=0;unsigned reason=MPR_OK;
    if(!out || !d)return -1;
    if(!mpr_enter(&s,d))return -1;
    mpr_cs(0);
    if(!mpr_tx(0x9fu))reason=MPR_TX_ID;
    else if(!mpr_rx(&a))reason=MPR_RX_ID0;
    else if(!mpr_rx(&b))reason=MPR_RX_ID1;
    else if(!mpr_rx(&c))reason=MPR_RX_ID2;
    /* Capture failure BEFORE restoring registers. No generic bus writes. */
    mpr_snapshot(d,reason);mpr_exit(&s);
    if(reason!=MPR_OK)return -1;
    *out=(uint32_t)a<<16|(uint32_t)b<<8|c;return 0;
}
static MPR_RAM int mpr_read_ram(uint32_t off,uint8_t *dst,uint32_t n,mpr_diag *d)
{
    if(!d)return -1;
    if(!dst || !n || n>32u || off<MXL_BEGIN || off>=MXL_END || n>MXL_END-off) {
        mpr_snapshot(d,MPR_INVALID);return -1;
    }
    mpr_saved s;unsigned reason=MPR_OK;
    if(!mpr_enter(&s,d))return -1;
    mpr_cs(0);
    if(!mpr_tx(0x0bu))reason=MPR_READ_CMD;
    else if(!mpr_tx((uint8_t)(off>>16)) || !mpr_tx((uint8_t)(off>>8)) ||
            !mpr_tx((uint8_t)off))reason=MPR_READ_ADDR;
    else if(!mpr_tx(0xffu))reason=MPR_READ_DUMMY;
    for(uint32_t i=0;i<n && reason==MPR_OK;++i)if(!mpr_rx(dst+i))reason=MPR_READ_DATA;
    mpr_snapshot(d,reason);mpr_exit(&s);return reason==MPR_OK?0:-1;
}
/* Established plain-window controller setup, NOT a NOR command. No code
 * address below VM becomes plain. Invalidate candidate cache lines only.
 * Executed from RAM before audio and IRQ start. Bounds are write-only
 * controller registers, so this change is session-local, not restored. */
static MPR_RAM int mpr_plain_ram(mpr_diag *d)
{
    if(!d || !mpr_cache_idle(d) || !mpr_sfc_idle(d))return -1;
    MPR_ENC&=(uint8_t)~2u;
    MPR_ENC_LOW=FM1_XIP(MXL_VM_BEGIN);
    MPR_ENC_HIGH=0x07ffffffu;
    MPR_ENC|=2u;mpr_sync();
    for(uint32_t a=FM1_XIP(MXL_BEGIN);a<FM1_XIP(MXL_END);a+=32u) {
        if(!mpr_cache_idle(d))return -1;
        __asm__ volatile("flushinv [%0]" :: "r"(a) : "memory");
        mpr_sync();
    }
    if(!mpr_cache_idle(d))return -1;
    mpr_snapshot(d,MPR_OK);return 0;
}
/* Far call via volatile pointer, XIP->RAM outside direct call reach. */
static inline void *mpr_far(void *p){void *volatile q=p;return q;}
static int mpr_jedec(uint32_t *out,mpr_diag *d){return ((__typeof__(&mpr_jedec_ram))mpr_far((void *)&mpr_jedec_ram))(out,d);}
static int mpr_read(uint32_t at,uint8_t *dst,uint32_t n,mpr_diag *d){return ((__typeof__(&mpr_read_ram))mpr_far((void *)&mpr_read_ram))(at,dst,n,d);}
static int mpr_plain(mpr_diag *d){return ((__typeof__(&mpr_plain_ram))mpr_far((void *)&mpr_plain_ram))(d);}
