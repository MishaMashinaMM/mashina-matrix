/* SPDX-License-Identifier: GPL-3.0-only
 * Private MATRIX persistent preview. Reuses 4C8 status/handoff protocol.
 * No arbitrary opcode, external flash pointer, unprotect or chip erase.
 */
#pragma once
#include "fm1_matrix_write_probe.h"
#include "matrix/matrix_flash_gate.h"
/* Ordinary RAM only. Copy data before disabling XIP. */
static uint8_t mps_page[MXL_PAGE];
static volatile unsigned mps_mode;
static MPR_RAM int mps_mutate_ram(unsigned op,uint32_t off,uint32_t n,mpr_diag *d)
{
    if(!d || !mfg_range(mps_mode,op,off,n))return -1;
    uint32_t at=MXL_BEGIN+off;
    mpr_saved s;
    if(!mpr_enter(&s,d))return -1;
    unsigned err=mpw_ready();
    if(err) {mpr_snapshot(d,err);mpr_exit(&s);return -1;}
    mpr_cs(0);int ok=mpr_tx(0x06u);mpr_cs(1);
    uint8_t status=0;
    if(!ok || !mpw_status(0x05u,&status))mpw_fail_stop();
    if((status&0x7fu)!=2u) {
        if(status&3u)mpw_fail_stop();
        mpr_snapshot(d,MPW_WEL);mpr_exit(&s);return -1;
    }
    mpr_cs(0);ok=mpr_tx(op==MXL_PROGRAM?0x02u:0x20u) && mpw_address(at);
    if(op==MXL_PROGRAM)for(unsigned i=0;i<n && ok;++i)ok=mpr_tx(mps_page[i]);
    mpr_cs(1);
    uint32_t start=FM1_T4_CNT;unsigned done=0;
    for(unsigned i=0;i<30000u;++i) {
        if(!mpw_status(0x05u,&status))break;
        if(!(status&1u)) {done=!(status&2u);break;}
        if((uint32_t)(FM1_T4_CNT-start)>=72000000u)break;
        uint32_t t=FM1_T4_CNT;
        for(unsigned j=0;j<100000u && (uint32_t)(FM1_T4_CNT-t)<2400u;++j);
    }
    if(!done)mpw_fail_stop();
    mpr_snapshot(d,ok?MPR_OK:MPW_TRANSFER);mpr_exit(&s);
    if(!ok)return -1;
    for(uint32_t a=FM1_XIP(at)&~31u;a<FM1_XIP(at+n);a+=32u) {
        if(!mpr_cache_idle(d))return -1;
        __asm__ volatile("flushinv [%0]" :: "r"(a) : "memory");mpr_sync();
    }
    return mpr_cache_idle(d)?0:-1;
}
static int mps_mutate(unsigned op,uint32_t off,uint32_t n,mpr_diag *d)
{
    return ((__typeof__(&mps_mutate_ram))mpr_far((void *)&mps_mutate_ram))(op,off,n,d);
}
