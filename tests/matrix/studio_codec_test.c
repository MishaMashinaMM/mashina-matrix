/* SPDX-License-Identifier: GPL-3.0-only */
#include "matrix.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
int main(int argc,char **argv) {
    assert(argc>1);
    for(int i=1;i<argc;i++){
        FILE *f=fopen(argv[i],"rb");assert(f);
        assert(fseek(f,0,SEEK_END)==0);long n=ftell(f);assert(n>=16 && n<=16+MX_MAX_PAYLOAD);rewind(f);
        uint8_t *p=malloc((size_t)n);assert(p && fread(p,1,(size_t)n,f)==(size_t)n);fclose(f);
        mx_bank bank;assert(mx_bank_open(&bank,p,(size_t)n));
        mx_block b;assert(mx_block_prepare(&b,&bank,16384,16384,0x00800000));
        mx_osc o={0};int16_t out[128];mx_osc_render(&o,&b,out,128);free(p);
    }
    puts("Browser-generated MXT accepted by native firmware MTR1 decoder and oscillator PASS");
}
