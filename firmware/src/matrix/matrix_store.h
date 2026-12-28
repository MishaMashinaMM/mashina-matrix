/* SPDX-License-Identifier: GPL-3.0-only
 * MATRIX resident bank store: portable NOR abstraction, no device addresses.
 */
#ifndef MASHINA_MATRIX_STORE_H
#define MASHINA_MATRIX_STORE_H
#include "matrix.h"
#define MX_STORE_SLOTS 8u
#define MX_STORE_SECTOR 4096u
#define MX_STORE_PAGE 256u
/* All offsets are RELATIVE to an exclusively reserved region; the caller
 * must enforce physical flash bounds and stop audio/other flash access
 * before mutations. No automatic hardware format or address selection. */
typedef struct {
    void *ctx;
    mx_read_fn read;
    int (*erase)(void *, uint32_t);
    int (*program)(void *, uint32_t, const uint8_t *, uint32_t);
    const uint8_t *(*map)(void *, uint32_t, uint32_t);
    uint32_t arena_bytes; /* region = two equal, sector-aligned arenas */
} mx_storage;
typedef struct { uint32_t off, size, crc; } mx_record;
typedef struct {
    mx_record slots[MX_STORE_SLOTS];
    uint32_t generation;
    uint8_t arena;
} mx_snapshot;
typedef enum {
    MX_STORE_OK=1, MX_STORE_EMPTY=0, MX_STORE_IO=-1, MX_STORE_INVALID=-2,
    MX_STORE_FULL=-3, MX_STORE_CORRUPT=-4
} mx_status;
/* Read-only recovery. EMPTY means no committed copy and at least one
 * erased header; arena indicates the candidate available for a first write.
 * CORRUPT/IO must never trigger an automatic erase. */
mx_status mx_store_mount(const mx_storage *s, mx_snapshot *snap);
/* Full set replacement (NULL reader and zero size = empty slot).
 * All sources validated BEFORE any erasure. Import retains other slots;
 * a zero source deletes a slot. A successful commit returns a fresh mount.
 * The old memory-mapped views must no longer be used during any mutation. */
mx_status mx_store_replace(const mx_storage *s, const mx_source set[MX_STORE_SLOTS],
                           mx_snapshot *out);
mx_status mx_store_import(const mx_storage *s, unsigned slot, mx_source source,
                          mx_snapshot *out);
/* Map only a validated snapshot, before audio starts. This is not a
 * lifetime pin: discard views before another transaction. */
const uint8_t *mx_store_view(const mx_storage *s, const mx_snapshot *snap,
                             unsigned slot, uint32_t *size);
#endif
