/* SPDX-License-Identifier: GPL-3.0-only */
#include "matrix.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *load(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    assert(f);
    assert(fseek(f, 0, SEEK_END) == 0);
    long length = ftell(f);
    assert(length > 0 && length <= (long)(MX_HEADER_BYTES + MX_MAX_PAYLOAD));
    rewind(f);
    uint8_t *p = malloc((size_t)length + 1u);
    assert(p);
    assert(fread(p, 1, (size_t)length, f) == (size_t)length);
    fclose(f);
    *n = (size_t)length;
    p[*n] = 0;
    return p;
}

static int16_t at(const mx_bank *bank, unsigned x, unsigned y, uint32_t phase)
{
    mx_block b;
    mx_osc o = {.phase = phase};
    assert(mx_block_prepare(&b, bank, (uint16_t)x, (uint16_t)y, 0x00800000u));
    return mx_osc_tick(&o, &b);
}

int main(int argc, char **argv)
{
    assert(argc >= 2);
    for (int f = 1; f < argc; f++) {
        size_t n;
        uint8_t *bytes = load(argv[f], &n);
        mx_bank bank;
        assert(mx_bank_open(&bank, bytes, n));
        uint8_t saved = bytes[n-1];
        bytes[n-1] ^= 1;
        assert(!mx_bank_open(&bank, bytes, n) && bank.payload == NULL);
        bytes[n-1] = saved;
        assert(!mx_bank_open(&bank, bytes, n-1));
        assert(!mx_bank_open(&bank, bytes, n+1));
        saved = bytes[4];
        bytes[4] = 255;
        assert(!mx_bank_open(&bank, bytes, n));
        bytes[4] = saved;
        assert(mx_bank_open(&bank, bytes, n));
        const uint8_t *first = bank.payload;
        assert(at(&bank, 0, 0, 0) == (int16_t)((uint16_t)first[0] | (uint16_t)first[1]<<8));
        assert(at(&bank, MX_ONE, MX_ONE, 0x12345678u) == at(&bank, 65535, 65535, 0x12345678u));
        int differences = 0;
        for (unsigned i=0; i<128; ++i) {
            uint32_t p = i << 25;
            int a = at(&bank, 0, 0, p), b = at(&bank, MX_ONE, MX_ONE, p);
            if (a != b) differences++;
        }
        assert(differences > 20);
        /* Midpoint of first cell: interpolation against the same 4 corner
         * samples (2x2 fixture gives exact endpoints and weights). */
        if(bank.width == 2 && bank.height == 2) {
            for(unsigned i=0; i<128; ++i) {
                uint32_t p=i<<25;
                int a=at(&bank,0,0,p), b=at(&bank,MX_ONE,0,p);
                int c=at(&bank,0,MX_ONE,p), d=at(&bank,MX_ONE,MX_ONE,p);
                int mid=at(&bank,MX_ONE/2,MX_ONE/2,p);
                assert(abs(mid-(a+b+c+d)/4)<=2);
            }
        }
        mx_block block;
        const uint32_t step = 0x00800000u;
        assert(mx_block_prepare(&block, &bank, 11234, 22345, step));
        assert(block.level==0);
        mx_osc osc={0};
        int16_t out[1024];
        mx_osc_render(&osc, &block, out, 1024);
        assert(osc.phase == step*1024u);
        assert(memcmp(out, out+512, 512*sizeof(int16_t))==0);
        mx_osc second={.phase=0x80000000u};
        assert(mx_osc_tick(&second,&block)==out[256]);
        for(unsigned level=0;level<MX_LEVELS;++level) {
            uint32_t threshold=0x66666666u>>(MX_LEVELS-1u-level);
            assert(mx_block_prepare(&block,&bank,42,42,threshold));
            assert(block.level==level);
        }
        /* At each boundary, the previous pitch band has fully morphed
         * into the following one, so an unchanged phase is continuous. */
        for(unsigned level=0;level+1<MX_LEVELS;++level) {
            uint32_t threshold=0x66666666u>>(MX_LEVELS-1u-level);
            mx_block before,after;
            assert(mx_block_prepare(&before,&bank,4001,13123,threshold));
            assert(mx_block_prepare(&after,&bank,4001,13123,threshold+1u));
            assert(before.band_mix==MX_ONE && after.band_mix==0);
            for(unsigned j=0;j<128;++j){
                mx_osc pa={.phase=j<<25},pb=pa;
                assert(mx_osc_tick(&pa,&before)==mx_osc_tick(&pb,&after));
            }
        }
        /* Seeking must be identical to preparing a new block. */
        mx_block seek,prepared;
        assert(mx_block_prepare(&seek,&bank,0,0,step));
        mx_block_seek(&seek,12763,27722);
        assert(mx_block_prepare(&prepared,&bank,12763,27722,step));
        mx_osc qa={0},qb={0};
        for(unsigned j=0;j<257;++j)
            assert(mx_osc_tick(&qa,&seek)==mx_osc_tick(&qb,&prepared));
        assert(!mx_block_prepare(&block,&bank,0,0,0x66666667u));
        assert(mx_osc_tick(&osc,&block)==0);
        /* Two independent voice phases and detuned steps. Exactly compare
         * the mix against individually rendered oscillators. */
        mx_block a,b;
        assert(mx_block_prepare(&a,&bank,4000,2000,step));
        assert(mx_block_prepare(&b,&bank,20000,32000,step+10001u));
        mx_voice dual={0}, silent_b={0}, silent_a={0};
        int16_t da[128], db[128], both[128];
        mx_voice_render(&silent_b,&a,&b,0,da,128);
        mx_voice_render(&silent_a,&a,&b,MX_ONE,db,128);
        mx_voice_render(&dual,&a,&b,MX_ONE/2,both,128);
        assert(dual.osc[0].phase==silent_a.osc[0].phase);
        assert(dual.osc[1].phase==silent_b.osc[1].phase);
        for(unsigned j=0;j<128;++j) assert(abs(both[j]-(da[j]+db[j])/2)<=1);
        free(bytes);
        printf("%s: format, morph, oscillator phase, pitch bands and corruption PASS\n",argv[f]);
    }
    return 0;
}
