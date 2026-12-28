/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Misha Mashina
 * MASHINA MATRIX: independent, fixed-point wavetable oscillator core.
 */
#ifndef MASHINA_MATRIX_H
#define MASHINA_MATRIX_H
#include <stddef.h>
#include <stdint.h>

#define MX_TABLE_BITS 7u
#define MX_TABLE_SAMPLES (1u << MX_TABLE_BITS)
#define MX_LEVELS 6u
#define MX_MAX_AXIS 8u
#define MX_ONE 32768u
#define MX_HEADER_BYTES 16u
#define MX_MAX_PAYLOAD (MX_MAX_AXIS * MX_MAX_AXIS * MX_LEVELS * MX_TABLE_SAMPLES * 2u)

/* A validated, immutable view. Bytes are owned by the caller and must remain
 * readable for the lifetime of every prepared oscillator block. */
typedef struct {
    const uint8_t *payload;
    uint8_t width, height;
} mx_bank;

typedef struct {
    const mx_bank *bank;
    const uint8_t *frame[4], *next_frame[4];
    uint16_t fx, fy, band_mix;
    uint32_t step;
    uint8_t level;
    uint8_t audible;
} mx_block;

typedef struct { uint32_t phase; } mx_osc;

/* Two independently phased oscillators. The two prepared blocks may
 * reference different matrices, coordinates and pitch increments. */
typedef struct { mx_osc osc[2]; } mx_voice;

/* MTR1: validated little-endian, CRC32-checked, bandlimited PCM16 frames.
 * Returns 1 on success, 0 on failure; clears output on failure. */
int mx_bank_open(mx_bank *bank, const void *bytes, size_t length);

/* Replayable source: 0 on successful read, nonzero on I/O failure.
 * A read at offset zero starts a new pass. */
typedef int (*mx_read_fn)(void *ctx, uint32_t off, uint8_t *dst, uint32_t n);
typedef struct { mx_read_fn read; void *ctx; uint32_t size; } mx_source;
/* Validation in bounded RAM: 1 valid, 0 malformed, -1 read error.
 * crc, when non-null, identifies the validated MTR1 content. */
int mx_bank_verify(const mx_source *source, uint32_t *crc);
uint32_t mx_crc_update(uint32_t crc, const uint8_t *p, size_t n);

/* Prepare once per voice/control block; x,y are Q15 [0,32768].
 * phase_step is an unsigned Q0.32 cycles per output sample.
 * Returns 1 if audible, 0 for invalid bank or pitch above supported band. */
int mx_block_prepare(mx_block *block, const mx_bank *bank,
                     uint16_t x, uint16_t y, uint32_t phase_step);
/* Morph coordinates of an already prepared block; the bank stays fixed. */
void mx_block_seek(mx_block *block, uint16_t x, uint16_t y);
int16_t mx_osc_tick(mx_osc *osc, const mx_block *block);
void mx_osc_render(mx_osc *osc, const mx_block *block,
                   int16_t *out, size_t count);
/* Q15 crossfade, 0=oscillator A, 32768=oscillator B. Both phases advance,
 * including when muted by the crossfade. No filters or envelopes here: the
 * parent firmware owns those. */
void mx_voice_render(mx_voice *voice, const mx_block *a, const mx_block *b,
                     uint16_t mix, int16_t *out, size_t count);
#endif
