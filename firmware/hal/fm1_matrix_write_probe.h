/* SPDX-License-Identifier: GPL-3.0-only
 * Opt-in old-chip single-sector diagnostic; NOT the production writer.
 * Reuses the physically verified SPI handoff; status/WEL checks follow the
 * pinned MASHINA LOADER. No chip erase, status writes, unprotect, caller data
 * or arbitrary address. Called only before audio, USB and core 1 startup.
 */
#pragma once
#include "fm1_matrix_probe.h"
#include "matrix/matrix_write_probe.h"
enum { MPW_STATUS=20, MPW_PROTECTED, MPW_WEL, MPW_TRANSFER, MPW_CACHE };
MPR_INLINE int mpw_status(unsigned cmd,uint8_t *v)
{
    mpr_cs(0);int ok=mpr_tx((uint8_t)cmd) && mpr_rx(v);mpr_cs(1);return ok;
}
/* After WREN, never resume XIP if busy state/WEL is uncertain. Boot watchdog
 * is already armed; a reset is safer than fetching app code from busy NOR.
 * Keep CS high and do not issue any subsequent mutating command. */
MPR_INLINE void mpw_fail_stop(void)
{
    mpr_cs(1);
    for(;;) __asm__ volatile("nop" ::: "memory");
}
MPR_INLINE int mpw_ready(void)
{
    uint8_t a=0,b=0;
    if(!mpw_status(0x05u,&a) || !mpw_status(0x35u,&b))return MPW_STATUS;
    return (a&0x7fu)||(b&0x40u)?MPW_PROTECTED:0;
}
MPR_INLINE int mpw_address(uint32_t a)
{
    return mpr_tx((uint8_t)(a>>16)) && mpr_tx((uint8_t)(a>>8)) && mpr_tx((uint8_t)a);
}
#if MASHINA_MATRIX_WRITE_PROBE
static MPR_RAM int mpw_mutate_ram(unsigned op,unsigned page,mpr_diag *d)
{
    /* Independent hard range gate in RAM. No physical address arguments. */
    if(!d || op>1u || (!op && page) || page>=MXL_SECTOR/MXL_PAGE)return -1;
    uint32_t at=MXW_AT+(page<<8);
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
    mpr_cs(0);
    ok=mpr_tx(op?0x02u:0x20u) && mpw_address(at);
    if(op)for(unsigned i=0;i<MXL_PAGE && ok;++i)ok=mpr_tx(mxw_pattern((page<<8)+i));
    mpr_cs(1);
    /* Poll after any attempted erase/program, even if a byte transfer
     * failed. No XIP restore unless both WIP and WEL are clear. */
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
    /* Flush only the chosen sector, with the XIP map restored. */
    for(uint32_t a=FM1_XIP(MXW_AT);a<FM1_XIP(MXW_AT+MXL_SECTOR);a+=32u) {
        if(!mpr_cache_idle(d))return -1;
        __asm__ volatile("flushinv [%0]" :: "r"(a) : "memory");mpr_sync();
    }
    return mpr_cache_idle(d)?0:-1;
}
static int mpw_mutate(unsigned op,unsigned page,mpr_diag *d)
{
    return ((__typeof__(&mpw_mutate_ram))mpr_far((void *)&mpw_mutate_ram))(op,page,d);
}

#endif
