/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <stdio.h>
#include "ui_dirty.h"

static uint16_t pixels[240*150];
static uint32_t cache[12];
static unsigned dirty_cells(void)
{
    unsigned mask=0;
    for(unsigned i=0;i<12;i++)
        if(ui_dirty16(cache+i,pixels+16*240+12+18*i,240,18,24))
            mask|=1u<<i;
    return mask;
}
int main(void)
{
    assert(dirty_cells()==0xfff);
    assert(dirty_cells()==0);
    pixels[22*240+12+18*3]=0xabcd; /* edit one character */
    assert(dirty_cells()==(1u<<3));
    assert(dirty_cells()==0);
    pixels[36*240+12+18*3]=0xf800; /* old cursor */
    assert(dirty_cells()==(1u<<3));
    pixels[36*240+12+18*3]=0;
    pixels[36*240+12+18*4]=0xf800; /* new cursor */
    assert(dirty_cells()==((1u<<3)|(1u<<4)));
    pixels[50*240+20]=0xffff; /* hint, outside name row */
    assert(dirty_cells()==0);
    puts("MATRIX naming region redraw PASS");
    return 0;
}
