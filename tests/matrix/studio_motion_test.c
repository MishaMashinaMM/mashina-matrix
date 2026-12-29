/* SPDX-License-Identifier: GPL-3.0-only
 * Compare browser-authored presets and motion offsets against real firmware.
 */
#include "matrix_host.h"
#include <assert.h>
int main(int argc,char **argv)
{
    assert(argc==2);
    FILE *f=fopen(argv[1],"rb");assert(f);
    for(unsigned path=0;path<7;path++)for(unsigned variant=0;variant<4;variant++){
        mx_motion_preset r,c;track_t t={0};
        assert(fread(r.b,1,MXM_BYTES,f)==MXM_BYTES && mxm_validate(r.b,MXM_BYTES));
        assert(mxm_apply(&t,1,&r));
        int16_t *p=t.p+P_MX_B_PATH;
        assert(p[MXM_PATH]==path && p[MXM_MODE]==variant%2);
        char name[13]={0};memcpy(name,r.b+MXM_NAME,12);
        assert(mxm_capture(&c,&t,1,name) && !memcmp(c.b,r.b,MXM_BYTES));
        for(unsigned i=0;i<9;i++){
            uint8_t row[12];assert(fread(row,1,sizeof row,f)==sizeof row);
            int32_t out[2];mx_motion_offset(p,mx_read32(row),out);
            assert(out[0]==(int32_t)mx_read32(row+4) && out[1]==(int32_t)mx_read32(row+8));
        }
    }
    assert(fgetc(f)==EOF);fclose(f);
    puts("Studio MXM1 accepted by native firmware codec; 252 XY offset pairs match exactly PASS");
    return 0;
}
