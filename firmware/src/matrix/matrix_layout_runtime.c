/* SPDX-License-Identifier: GPL-3.0-only
 * Actual target RAM reservation, measured by link audit. Dormant until a
 * separately verified coordinator exists; not an automatic boot restore. */
#include "matrix_layout.h"
_Static_assert(MXL_SECTOR==MX_STORE_SECTOR && MXL_PAGE==MX_STORE_PAGE,"NOR geometry");
_Static_assert(MXL_META_BYTES==MXN_META_BYTES && MXL_END-MXL_BEGIN==MXN_MAX_REGION,"persistent partition geometry");
#if MASHINA_MATRIX_PERSIST_PREVIEW
#include "../usb_storage_fat.h"
#endif
typedef struct {
#if MASHINA_MATRIX_PERSIST_PREVIEW
    union {
        mxb_state state;
        sqfat_named_t catalog[sizeof(mxb_state)/sizeof(sqfat_named_t)];
    };
#else
    mxb_state state;
#endif
    mxb_info info;
    matrix_blob banks[MXA_MAX_BANKS];
    mxb_stream stream;
} mx_restore_workspace;
/* KEEP in .bss even in the read-only preview. It is cleared with .bss. */
static mx_restore_workspace matrix_restore_workspace
    __attribute__((used,section(".matrix_workspace"),aligned(4)));
/* Wire maxima are derived from the actual codecs, kept for the audit.
 * No scheduling or write capabilities are linked by this measurement. */
static const uint32_t matrix_layout_wire[5]
    __attribute__((used,section(".matrix_layout_wire"),aligned(4))) = {
    MXB_HEADER+MXP_BYTES*(1+MXP_SLOTS)+MXS_BYTES*MXS_SLOTS+MXM_BYTES*MXM_SLOTS+MXD_BYTES+4,
    MX_HEADER_BYTES, MX_LEVELS*MX_TABLE_SAMPLES*2u,
    sizeof(mx_restore_workspace), MXA_MAX_BANKS
};
