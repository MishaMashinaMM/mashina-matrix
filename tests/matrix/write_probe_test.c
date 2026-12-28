/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "matrix/matrix_write_probe.h"
static uint8_t nor[MXL_CAPACITY];
static unsigned writes,fail_at,bad_map,guard_change;
static int raw(void *ctx,uint32_t p,uint8_t *d,uint32_t n)
{
    (void)ctx;assert(p>=MXL_BEGIN && p+n<=MXL_END);memcpy(d,nor+p,n);return 0;
}
static int mapped(void *ctx,uint32_t p,uint8_t *d,uint32_t n)
{
    raw(ctx,p,d,n);
    if(bad_map && writes && p>=MXW_AT)d[0]^=1;
    return 0;
}
static int mutate(void *ctx,unsigned op,unsigned page)
{
    (void)ctx;assert(op<=1 && page<16 && (op||!page));
    if(++writes==fail_at)return -1;
    if(!op)memset(nor+MXW_AT,255,MXL_SECTOR);
    else for(unsigned i=0;i<MXL_PAGE;++i)nor[MXW_AT+page*MXL_PAGE+i]&=mxw_pattern(page*MXL_PAGE+i);
    if(guard_change && writes==18)nor[MXW_AT-1]^=1;
    return 0;
}
static void init(void)
{
    memset(nor,0x37,sizeof nor);writes=fail_at=bad_map=guard_change=0;
}
int main(void)
{
    const mxw_io io={0,mutate,raw,mapped};
    mxq_result p={.status=MXQ_MATCH,.jedec=MXL_OLD_JEDEC,.checked=4608,.store=MX_STORE_CORRUPT};
    init();assert(mxw_run(&io,&p,0)==MXW_CANCELLED && !writes);
    p.jedec=MXL_NEW_JEDEC;assert(mxw_run(&io,&p,1)==MXW_REFUSED && !writes);p.jedec=MXL_OLD_JEDEC;
    p.checked--;assert(mxw_run(&io,&p,1)==MXW_REFUSED && !writes);p.checked++;
    p.store=MX_STORE_OK;assert(mxw_run(&io,&p,1)==MXW_REFUSED && !writes);
    p.store=MX_STORE_IO;assert(mxw_run(&io,&p,1)==MXW_REFUSED && !writes);p.store=MX_STORE_EMPTY;
    p.status=MXQ_SKIPPED;assert(mxw_run(&io,&p,1)==MXW_REFUSED && !writes);p.status=MXQ_MATCH;
    assert(mxw_run(&io,&p,1)==MXW_PASS && writes==18);
    for(unsigned i=0;i<sizeof nor;++i)assert(nor[i]==(i>=MXW_AT && i<MXL_END?255:0x37));
    for(unsigned f=1;f<=18;++f) {
        init();fail_at=f;assert(mxw_run(&io,&p,1)!=MXW_PASS && writes==f);
        for(unsigned i=0;i<sizeof nor;++i)if(i<MXW_AT||i>=MXL_END)assert(nor[i]==0x37);
    }
    init();memcpy(nor+MXL_BEGIN,"MXN1",4);assert(mxw_run(&io,&p,1)==MXW_REFUSED && !writes);
    init();bad_map=1;assert(mxw_run(&io,&p,1)==MXW_ERASE_CHECK && writes==1);
    init();guard_change=1;assert(mxw_run(&io,&p,1)==MXW_GUARD_CHANGED && writes==18);
    mxw_consent c={0};unsigned play=4;
    assert(!mxw_confirm(&c,play,0,play,0));assert(!mxw_confirm(&c,play,0,play,48000001));
    assert(!mxw_confirm(&c,0,0,play,48000002));assert(!mxw_confirm(&c,play,0,play,0xfffffff0));
    assert(!mxw_confirm(&c,play,0,play,47999983));assert(mxw_confirm(&c,play,0,play,47999984));
    assert(!mxw_confirm(&c,play,1,play,47999985));assert(!mxw_confirm(&c,play,0,play,47999986));
    puts("MATRIX single-sector write test: consent, old-chip gate, 18 operations, fault stops, mapping and guard samples PASS");
}
