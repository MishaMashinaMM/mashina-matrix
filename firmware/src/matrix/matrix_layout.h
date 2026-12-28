/* SPDX-License-Identifier: GPL-3.0-only
 * MATRIX 4C5 candidate geometry, NOT a runtime flash authorization.
 * Physical coordinates are relative to the 1 MiB NOR, not XIP addresses.
 * Keep the application, conservative VM prefix, recovery staging, stock
 * VM backup, BTIF, USR, globals and key/MAC outside this candidate.
 * See docs/MATRIX-LAYOUT.md and tools/matrix_layout.py.
 */
#ifndef MASHINA_MATRIX_LAYOUT_H
#define MASHINA_MATRIX_LAYOUT_H
#include <stdint.h>
#define MXL_CAPACITY     0x100000u
#define MXL_SECTOR       0x1000u
#define MXL_PAGE         0x100u
#define MXL_VM_BEGIN     0x93000u
#define MXL_VM_END       0xE9000u
#define MXL_BEGIN        0x97000u
#define MXL_END          0xDF000u
#define MXL_ARENA        ((MXL_END-MXL_BEGIN)/2u)
#define MXL_PAYLOAD      (MXL_ARENA-MXL_SECTOR)
#define MXL_OLD_JEDEC    0x856014u
#define MXL_NEW_JEDEC    0xB36014u
_Static_assert(MXL_BEGIN>=MXL_VM_BEGIN+4u*MXL_SECTOR && MXL_END<=MXL_VM_END &&
               MXL_BEGIN<MXL_END && (MXL_BEGIN%MXL_SECTOR)==0 &&
               (MXL_ARENA%MXL_SECTOR)==0,"MATRIX candidate geometry");
_Static_assert(MXL_END<=0xE0000u,"preserve recovery staging");
enum { MXL_READ, MXL_ERASE, MXL_PROGRAM, MXL_MAP };
/* Check a measured descriptor and known chip/size against the candidate.
 * This is NOT proof of installed firmware identity or ownership. */
static inline int mxl_geometry(uint32_t jedec,uint32_t capacity,
                               uint32_t app_end,uint32_t vm_begin,uint32_t vm_size)
{
    return (jedec==MXL_OLD_JEDEC || jedec==MXL_NEW_JEDEC) &&
        capacity==MXL_CAPACITY && app_end==MXL_VM_BEGIN &&
        vm_begin==MXL_VM_BEGIN && vm_size==MXL_VM_END-MXL_VM_BEGIN;
}
/* Bounds and alignment only. No HAL calls. Future physical callbacks
 * must separately require ownership, authorization, stopped audio/cores
 * and adapter verification. Never translate a range across arenas for a
 * mutation; sector/page alignment makes crossing their boundary impossible. */
static inline int mxl_translate(unsigned kind,uint32_t off,uint32_t n,uint32_t *physical)
{
    if(!physical || !n || off>=MXL_END-MXL_BEGIN || n>MXL_END-MXL_BEGIN-off) return 0;
    switch(kind) {
    case MXL_READ: case MXL_MAP: break;
    case MXL_ERASE: if(n!=MXL_SECTOR || off%MXL_SECTOR) return 0;break;
    case MXL_PROGRAM: if(n>MXL_PAGE || n>MXL_PAGE-off%MXL_PAGE) return 0;break;
    default:return 0;
    }
    *physical=MXL_BEGIN+off;return 1;
}
#endif
