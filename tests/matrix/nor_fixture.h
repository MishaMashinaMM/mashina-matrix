/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef MATRIX_NOR_FIXTURE_H
#define MATRIX_NOR_FIXTURE_H
#include <assert.h>
#include <string.h>
#define NOR_ARENA (128u*1024u)
typedef struct {
    uint8_t data[2*NOR_ARENA];
    unsigned ops,cut; /* one-based operation index for interrupted write */
    unsigned reads,fail_read;
    int partial; /* 0 no bytes, 1 prefix, 2 full mutation before failure */
} test_nor;
static int nor_read(void *ctx,uint32_t off,uint8_t *dst,uint32_t n)
{
    test_nor *nor=ctx;
    assert(off<=sizeof nor->data && n<=sizeof nor->data-off);
    if (++nor->reads==nor->fail_read) return -1;
    memcpy(dst,nor->data+off,n);return 0;
}
static const uint8_t *nor_map(void *ctx,uint32_t off,uint32_t n)
{
    test_nor *nor=ctx;
    assert(off<=sizeof nor->data && n<=sizeof nor->data-off);
    return nor->data+off;
}
static int nor_erase(void *ctx,uint32_t off)
{
    test_nor *nor=ctx;
    assert(!(off%MX_STORE_SECTOR) && off<=sizeof nor->data-MX_STORE_SECTOR);
    unsigned fail=++nor->ops==nor->cut;
    uint32_t n=!fail||nor->partial==2?MX_STORE_SECTOR:nor->partial?MX_STORE_SECTOR/2:0;
    memset(nor->data+off,255,n);return fail?-1:0;
}
static int nor_program(void *ctx,uint32_t off,const uint8_t *src,uint32_t n)
{
    test_nor *nor=ctx;
    assert(n && off<=sizeof nor->data && n<=sizeof nor->data-off &&
           n<=MX_STORE_PAGE-off%MX_STORE_PAGE);
    unsigned fail=++nor->ops==nor->cut;
    uint32_t len=!fail||nor->partial==2?n:nor->partial?n/2:0;
    for (uint32_t i=0;i<len;++i) {
        assert((nor->data[off+i]&src[i])==src[i]);
        nor->data[off+i]&=src[i];
    }
    return fail?-1:0;
}
static mx_storage nor_storage(test_nor *nor)
{
    return (mx_storage){nor,nor_read,nor_erase,nor_program,nor_map,NOR_ARENA};
}
static void nor_init(test_nor *nor)
{
    memset(nor,0,sizeof *nor);memset(nor->data,255,sizeof nor->data);
}
typedef struct { const uint8_t *p; uint32_t size; } test_bytes;
static int bytes_read(void *ctx,uint32_t off,uint8_t *dst,uint32_t n)
{
    test_bytes *b=ctx;
    if (off>b->size || n>b->size-off) return -1;
    memcpy(dst,b->p+off,n);return 0;
}
static mx_source bytes_source(test_bytes *b) { return (mx_source){bytes_read,b,b->size}; }
#endif
