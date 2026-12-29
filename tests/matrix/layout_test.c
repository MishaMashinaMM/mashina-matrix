/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <stdio.h>
#include "matrix/matrix_layout.h"
#include "matrix/matrix_flash_gate.h"
int main(void)
{
    assert(mxl_geometry(MXL_OLD_JEDEC,MXL_CAPACITY,MXL_VM_BEGIN,MXL_VM_BEGIN,MXL_VM_END-MXL_VM_BEGIN));
    assert(mxl_geometry(MXL_NEW_JEDEC,MXL_CAPACITY,MXL_VM_BEGIN,MXL_VM_BEGIN,MXL_VM_END-MXL_VM_BEGIN));
    assert(!mxl_geometry(0xffffff,MXL_CAPACITY,MXL_VM_BEGIN,MXL_VM_BEGIN,MXL_VM_END-MXL_VM_BEGIN));
    assert(!mxl_geometry(MXL_OLD_JEDEC,MXL_CAPACITY/2,MXL_VM_BEGIN,MXL_VM_BEGIN,MXL_VM_END-MXL_VM_BEGIN));
    assert(!mxl_geometry(MXL_NEW_JEDEC,2*MXL_CAPACITY,MXL_VM_BEGIN,MXL_VM_BEGIN,MXL_VM_END-MXL_VM_BEGIN));
    assert(!mxl_geometry(MXL_OLD_JEDEC,MXL_CAPACITY,MXL_VM_BEGIN+1,MXL_VM_BEGIN,MXL_VM_END-MXL_VM_BEGIN));
    assert(!mxl_geometry(MXL_OLD_JEDEC,MXL_CAPACITY,MXL_VM_BEGIN,MXL_VM_BEGIN+MXL_SECTOR,MXL_VM_END-MXL_VM_BEGIN));
    assert(!mxl_geometry(MXL_OLD_JEDEC,MXL_CAPACITY,MXL_VM_BEGIN,MXL_VM_BEGIN,0xffffffff));
    uint32_t p=0;
    for(uint32_t off=0;off<MXL_END-MXL_BEGIN;off+=MXL_SECTOR) {
        assert(mxl_translate(MXL_ERASE,off,MXL_SECTOR,&p)&&p==MXL_BEGIN+off);
        assert(!mxl_translate(MXL_ERASE,off+1,MXL_SECTOR,&p));
        for(uint32_t i=0;i<MXL_SECTOR;i+=MXL_PAGE) {
            assert(mxl_translate(MXL_PROGRAM,off+i,MXL_PAGE,&p)&&p==MXL_BEGIN+off+i);
            assert(!mxl_translate(MXL_PROGRAM,off+i+1,MXL_PAGE,&p));
        }
    }
    assert(!mxl_translate(MXL_ERASE,MXL_END-MXL_BEGIN,MXL_SECTOR,&p));
    assert(!mxl_translate(MXL_READ,0xffffffff,1,&p));
    assert(!mxl_translate(MXL_MAP,1,0xffffffff,&p));
    assert(!mxl_translate(MXL_PROGRAM,0,0,&p));
    assert(!mxl_translate(MXL_PROGRAM,0,MXL_PAGE+1,&p));
    assert(!mxl_translate(255,0,1,&p));
    assert(!mxl_translate(MXL_READ,0,1,0));
    assert(mxl_translate(MXL_MAP,0,MXL_END-MXL_BEGIN,&p)&&p==MXL_BEGIN);
    assert(mxl_translate(MXL_READ,MXL_END-MXL_BEGIN-1,1,&p)&&p==MXL_END-1);
    for(uint32_t off=0;off<MXL_END-MXL_BEGIN;off+=MXL_SECTOR) {
        assert(mfg_range(MFG_INIT,MXL_ERASE,off,MXL_SECTOR));
        assert(mfg_range(MFG_RESTORE,MXL_ERASE,off,MXL_SECTOR));
        assert(!mfg_range(MFG_RESTORE,MXL_ERASE,off+1,MXL_SECTOR));
        assert(!mfg_range(MFG_INIT,MXL_ERASE,off+1,MXL_SECTOR));
        assert(mfg_range(MFG_METADATA,MXL_ERASE,off,MXL_SECTOR)==(off<MXL_META_BYTES));
        assert(!mfg_range(MFG_CLOSED,MXL_ERASE,off,MXL_SECTOR));
        for(uint32_t p=off;p<off+MXL_SECTOR;p+=MXL_PAGE) {
            assert(mfg_range(MFG_INIT,MXL_PROGRAM,p,MXL_PAGE));
            assert(mfg_range(MFG_RESTORE,MXL_PROGRAM,p,MXL_PAGE));
            assert(!mfg_range(MFG_RESTORE,MXL_PROGRAM,p+1,MXL_PAGE));
            assert(mfg_range(MFG_METADATA,MXL_PROGRAM,p,MXL_PAGE)==(p<MXL_META_BYTES));
            assert(!mfg_range(MFG_INIT,MXL_PROGRAM,p+1,MXL_PAGE));
            assert(mfg_range(MFG_INIT,MXL_PROGRAM,p+1,MXL_PAGE-1));
            assert(!mfg_range(MFG_CLOSED,MXL_PROGRAM,p,1));
        }
    }
    assert(!mfg_range(MFG_INIT,MXL_PROGRAM,UINT32_MAX,1));
    assert(!mfg_range(MFG_INIT,MXL_PROGRAM,0,0));
    assert(!mfg_range(MFG_INIT,MXL_PROGRAM,MXL_END-MXL_BEGIN,1));
    assert(!mfg_range(MFG_METADATA,MXL_PROGRAM,MXL_META_BYTES,1));
    assert(!mfg_range(MFG_RESTORE,MXL_PROGRAM,MXL_END-MXL_BEGIN,1));
    assert(!mfg_range(MFG_INIT,MXL_MAP,0,1));
    assert(!mfg_range(99,MXL_ERASE,0,MXL_SECTOR));
    puts("MATRIX persistence gates: initialization and metadata-only boundaries PASS");
    puts("MATRIX candidate geometry: both chip IDs, every sector/page, overflow and excluded ranges PASS");
    return 0;
}
