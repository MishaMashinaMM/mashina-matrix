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
#include "matrix/matrix_layout.h"
#define MPR_RAM __attribute__((section(".ram_text"),noinline,used))
#define MPR_INLINE static inline __attribute__((always_inline))
#define MPR_REG(a) (*(volatile uint32_t *)(a))
#define MPR_SFC MPR_REG(0x40200u)
#define MPR_ENC (*(volatile uint8_t *)0x40300u)
#define MPR_ENC_HIGH MPR_REG(0x40308u)
#define MPR_ENC_LOW MPR_REG(0x4030Cu)
#define MPR_SPI MPR_REG(0x11C00u)
#define MPR_BUF MPR_REG(0x11C08u)
#define MPR_MUX MPR_REG(0x5101Cu)
#define MPR_OUT MPR_REG(0x500C0u)
#define MPR_DIR MPR_REG(0x500C8u)
#define MPR_CACHE MPR_REG(0x1EEE008u)
typedef struct {uint32_t sfc,spi,mux,dir,out;} mpr_saved;
MPR_INLINE void mpr_sync(void){__asm__ volatile("csync" ::: "memory");}
MPR_INLINE int mpr_idle(void)
{
    for(uint32_t i=0;i<1000000u;++i)if((MPR_CACHE&0x4000u) && !(MPR_SFC&0x80000000u))return 1;
    return 0;
}
MPR_INLINE void mpr_cs(unsigned high)
{
    if(high)MPR_OUT|=1u;else MPR_OUT&=~1u;
    for(volatile unsigned i=0;i<10u;++i);
}
MPR_INLINE int mpr_enter(mpr_saved *s)
{
    if(!mpr_idle())return 0;
    s->sfc=MPR_SFC;s->spi=MPR_SPI;s->mux=MPR_MUX;s->dir=MPR_DIR;s->out=MPR_OUT;
    uint32_t mode=(s->sfc>>8)&15u;
    if(!(s->mux&0x20u) || mode==6u || mode==7u)return 0;
    mpr_sync();MPR_SFC=0;MPR_OUT|=1u;MPR_DIR&=~1u;
    MPR_MUX=s->mux&~0x20u;MPR_SPI=0;MPR_SPI=0x1029u;
    mpr_sync();return 1;
}
MPR_INLINE void mpr_exit(const mpr_saved *s)
{
    mpr_cs(1);MPR_SPI=s->spi;MPR_MUX=s->mux;
    MPR_OUT=(MPR_OUT&~1u)|(s->out&1u);MPR_DIR=(MPR_DIR&~1u)|(s->dir&1u);
    mpr_sync();MPR_SFC=s->sfc;mpr_sync();
}
MPR_INLINE int mpr_byte(uint8_t value,unsigned rx,uint8_t *out)
{
    MPR_SPI|=8u;
    if(rx)MPR_SPI|=0x1000u;else MPR_SPI&=~0x1000u;
    MPR_BUF=value;mpr_sync();
    unsigned good=0;
    for(uint32_t i=0;i<1000000u;++i)if(MPR_SPI&0x8000u){good=1;break;}
    MPR_SPI|=0x4000u;
    if(good && rx)*out=(uint8_t)MPR_BUF;
    MPR_SPI&=~8u;return (int)good;
}
MPR_INLINE int mpr_tx(uint8_t b){return mpr_byte(b,0,0);}
MPR_INLINE int mpr_rx(uint8_t *p){return mpr_byte(0xffu,1,p);}
static MPR_RAM int mpr_jedec_ram(uint32_t *out)
{
    mpr_saved s;uint8_t a=0,b=0,c=0;
    if(!out || !mpr_enter(&s))return -1;
    mpr_cs(0);
    int good=mpr_tx(0x9fu) && mpr_rx(&a) && mpr_rx(&b) && mpr_rx(&c);
    mpr_exit(&s);
    if(!good)return -1;
    *out=(uint32_t)a<<16|(uint32_t)b<<8|c;return 0;
}
static MPR_RAM int mpr_read_ram(uint32_t off,uint8_t *dst,uint32_t n)
{
    /* Limit the physical bus transaction even if caller had a bug. */
    if(!dst || !n || n>32u || off<MXL_BEGIN || off>=MXL_END || n>MXL_END-off)return -1;
    mpr_saved s;
    if(!mpr_enter(&s))return -1;
    mpr_cs(0);
    int good=mpr_tx(0x0bu) && mpr_tx((uint8_t)(off>>16)) &&
        mpr_tx((uint8_t)(off>>8)) && mpr_tx((uint8_t)off) && mpr_tx(0xffu);
    for(uint32_t i=0;i<n && good;++i)good=mpr_rx(dst+i);
    mpr_exit(&s);return good?0:-1;
}
/* Established plain-window controller setup, NOT a NOR command. No code
 * address below VM becomes plain. Invalidate candidate cache lines only.
 * Executed from RAM before audio and IRQ start. Bounds are write-only
 * controller registers, so this change is session-local, not restored. */
static MPR_RAM int mpr_plain_ram(void)
{
    if(!mpr_idle())return -1;
    MPR_ENC&=(uint8_t)~2u;
    MPR_ENC_LOW=FM1_XIP(MXL_VM_BEGIN);
    MPR_ENC_HIGH=0x07ffffffu;
    MPR_ENC|=2u;mpr_sync();
    for(uint32_t a=FM1_XIP(MXL_BEGIN);a<FM1_XIP(MXL_END);a+=32u) {
        if(!mpr_idle())return -1;
        __asm__ volatile("flushinv [%0]" :: "r"(a) : "memory");
        mpr_sync();
    }
    return mpr_idle()?0:-1;
}
/* Far call via volatile pointer, XIP->RAM outside direct call reach. */
static inline void *mpr_far(void *p){void *volatile q=p;return q;}
static int mpr_jedec(uint32_t *out){return ((__typeof__(&mpr_jedec_ram))mpr_far((void *)&mpr_jedec_ram))(out);}
static int mpr_read(uint32_t at,uint8_t *dst,uint32_t n){return ((__typeof__(&mpr_read_ram))mpr_far((void *)&mpr_read_ram))(at,dst,n);}
static int mpr_plain(void){return ((__typeof__(&mpr_plain_ram))mpr_far((void *)&mpr_plain_ram))();}
