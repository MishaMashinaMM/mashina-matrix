/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef MATRIX_UI_DIRTY_H
#define MATRIX_UI_DIRTY_H
#include <stdint.h>

/* Cache the actual rendered RGB565 pixels of one region, not a global UI
 * state. The scratch canvas may have a larger stride than the region. */
static inline int ui_dirty16(uint32_t *cached,const uint16_t *pixels,
                            unsigned stride,unsigned w,unsigned h)
{
    uint32_t sig=2166136261u;
    for(unsigned y=0;y<h;y++)
        for(unsigned x=0;x<w;x++) {
            uint16_t p=pixels[y*stride+x];
            sig=(sig^(p&255u))*16777619u;
            sig=(sig^(p>>8))*16777619u;
        }
    int changed=*cached!=sig;
    *cached=sig;
    return changed;
}
#endif
