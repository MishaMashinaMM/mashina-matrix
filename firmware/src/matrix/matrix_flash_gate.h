/* SPDX-License-Identifier: GPL-3.0-only
 * Independent bounds and operation mode gate for the private persistence preview.
 */
#ifndef MATRIX_FLASH_GATE_H
#define MATRIX_FLASH_GATE_H
#include "matrix_layout.h"
enum { MFG_CLOSED,MFG_INIT,MFG_METADATA,MFG_RESTORE };
static inline __attribute__((always_inline)) int mfg_range(unsigned mode,unsigned op,uint32_t off,uint32_t n)
{
    uint32_t end=(mode==MFG_INIT || mode==MFG_RESTORE)?MXL_END-MXL_BEGIN:
                 mode==MFG_METADATA?MXL_META_BYTES:0;
    if(!n || off>=end || n>end-off)return 0;
    if(op==MXL_ERASE)return n==MXL_SECTOR && !(off&(MXL_SECTOR-1));
    if(op==MXL_PROGRAM)return n<=MXL_PAGE-(off&(MXL_PAGE-1));
    return 0;
}
#endif
