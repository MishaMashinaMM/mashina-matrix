/* SPDX-License-Identifier: GPL-3.0-only
 * Startup-only read observer. The factory bank binding is unchanged.
 * No MXN1 publication, no owner marker, no physical write callbacks.
 */
#include "matrix_probe.h"
#include "fm1_matrix_probe.h"
static mxq_result matrix_probe_result;
static mpr_diag matrix_probe_diag;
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
static void matrix_probe_boot(void)
{
    /* cstart already holds core 1 and disables normal interrupt sources.
     * Also explicitly hold/disable here; main starts audio/USB/IRQ later. */
    fm1_irq_off();
    fm1_core1_stop();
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
