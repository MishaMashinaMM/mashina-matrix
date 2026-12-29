/* SPDX-License-Identifier: GPL-3.0-only
 * Startup-only read observer. The factory bank binding is unchanged.
 * No MXN1 publication, no owner marker, no physical write callbacks.
 */
#include "matrix_probe.h"
#include "fm1_matrix_probe.h"
static mxq_result matrix_probe_result;
static mpr_diag matrix_probe_diag;
#if MASHINA_MATRIX_PERSIST_PREVIEW
static unsigned matrix_resident_loaded;
#endif
#if MASHINA_MATRIX_WRITE_PROBE
#include "fm1_matrix_write_probe.h"
static unsigned matrix_write_status;
static unsigned matrix_write_reason;
static int matrix_write_mutate(void *ctx,unsigned op,unsigned page)
{
    (void)ctx;
    fm1_wdt_feed();
    int result=mpw_mutate(op,page,&matrix_probe_diag);
    if(result)matrix_write_reason=matrix_probe_diag.reason;
    return result;
}
static const char *matrix_write_text(void)
{
    switch(matrix_write_status) {
    case MXW_REFUSED:return "WRITE TEST REFUSED";
    case MXW_CANCELLED:return "WRITE TEST CANCELLED";
    case MXW_GUARD_IO:return "GUARD READ FAILED";
    case MXW_ERASE:return "SECTOR ERASE FAILED";
    case MXW_ERASE_CHECK:return "ERASE VERIFY FAILED";
    case MXW_PROGRAM:return "PAGE PROGRAM FAILED";
    case MXW_PATTERN_CHECK:return "PATTERN VERIFY FAILED";
    case MXW_FINAL_ERASE:return "FINAL ERASE FAILED";
    case MXW_FINAL_CHECK:return "FINAL VERIFY FAILED";
    case MXW_GUARD_CHANGED:return "GUARD SAMPLES CHANGED";
    case MXW_PASS:return "WRITE TEST PASS";
    case MXW_RESET:return "WRITE TEST RESET";
    default:return "WRITE TEST NOT RUN";
    }
}
#endif
static int matrix_probe_id(void *ctx,uint32_t *id)
{
    (void)ctx;fm1_wdt_feed();return mpr_jedec(id,&matrix_probe_diag);
}
static int matrix_probe_raw(void *ctx,uint32_t p,uint8_t *dst,uint32_t n)
{
    (void)ctx;fm1_wdt_feed();return mpr_read(p,dst,n,&matrix_probe_diag);
}
static int matrix_probe_map(void *ctx,uint32_t p,uint8_t *dst,uint32_t n)
{
    (void)ctx;
    if(!n || p<MXL_BEGIN || p>=MXL_END || n>MXL_END-p)return -1;
    fm1_wdt_feed();memcpy(dst,fm1_xip_ptr(p),n);return 0;
}
static int matrix_probe_plain(void *ctx)
{
    (void)ctx;fm1_wdt_feed();return mpr_plain(&matrix_probe_diag);
}
static int matrix_probe_store_read(void *ctx,uint32_t off,uint8_t *dst,uint32_t n)
{
    uint32_t p;
    return mxl_translate(MXL_READ,off,n,&p)?matrix_probe_map(ctx,p,dst,n):-1;
}
/* Caller has disabled IRQs and proven core 1 is held (boot) or
 * temporarily parked in RAM (runtime). Do not reset a live parked core. */
static void matrix_probe_quiet(void)
{
    const mxq_io io={0,matrix_probe_id,matrix_probe_raw,matrix_probe_map,matrix_probe_plain};
    uint8_t descriptor[MXQ_DESCRIPTOR_BYTES];
    memcpy(descriptor,fm1_xip_ptr(0x4000u),sizeof descriptor);
    mxq_run(descriptor,&io,&matrix_probe_result);
    if(matrix_probe_result.status==MXQ_MATCH) {
        const mxn_storage store={.read=matrix_probe_store_read,.region_bytes=MXL_END-MXL_BEGIN};
        mxn_reader reader;
        matrix_probe_result.store=(int8_t)mxn_mount(&store,&reader,0);
    }
    fm1_wdt_feed();
}
static void matrix_probe_boot(void)
{
    fm1_irq_off();
    fm1_core1_stop();
    matrix_probe_quiet();
}
static const char *matrix_probe_status(void)
{
    switch(matrix_probe_result.status) {
    case MXQ_DESCRIPTOR:return "PACKAGE CHECK FAILED";
    case MXQ_JEDEC_IO:return "CHIP READ FAILED";
    case MXQ_UNKNOWN_CHIP:return "CHIP NOT SUPPORTED";
    case MXQ_RAW_IO:return "RAW READ FAILED";
    case MXQ_MAP_IO:return "MAP READ FAILED";
    case MXQ_PLAIN_IO:return "PLAIN SETUP FAILED";
    case MXQ_MISMATCH:return "RAW / XIP DIFFER";
    case MXQ_MATCH:return "RAW / XIP MATCH";
    default:return "SKIPPED (RECOVERY BOOT)";
    }
}

static const char *matrix_probe_detail(void)
{
    switch(matrix_probe_diag.reason) {
    case MPR_CACHE_WAIT:return "DETAIL: CACHE TIMEOUT";
    case MPR_SFC_WAIT:return "DETAIL: SFC BUSY";
    case MPR_CONTINUOUS:return "DETAIL: SFC MODE 6/7";
    case MPR_TX_ID:return "DETAIL: JEDEC TX TIMEOUT";
    case MPR_RX_ID0:return "DETAIL: ID BYTE 1 TIMEOUT";
    case MPR_RX_ID1:return "DETAIL: ID BYTE 2 TIMEOUT";
    case MPR_RX_ID2:return "DETAIL: ID BYTE 3 TIMEOUT";
    case MPR_READ_CMD:return "DETAIL: READ CMD TIMEOUT";
    case MPR_READ_ADDR:return "DETAIL: READ ADDR TIMEOUT";
    case MPR_READ_DUMMY:return "DETAIL: DUMMY TIMEOUT";
    case MPR_READ_DATA:return "DETAIL: DATA TIMEOUT";
    case MPR_INVALID:return "DETAIL: INVALID RANGE";
    default:return "DETAIL: TRANSFER COMPLETE";
    }
}

#if MASHINA_MATRIX_WRITE_PROBE
static void matrix_write_run(void)
{
    /* Refuse even a damaged MATRIX header, not just a successfully mounted
     * store. Explicit confirmation only permits testing foreign/empty data. */
    if(!mxw_eligible(&matrix_probe_result)) {
        matrix_write_status=MXW_REFUSED;return;
    }
    const mxw_io io={0,matrix_write_mutate,matrix_probe_raw,matrix_probe_map};
    matrix_write_status=mxw_run(&io,&matrix_probe_result,1);
}
#endif
