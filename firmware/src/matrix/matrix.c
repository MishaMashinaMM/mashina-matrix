/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Misha Mashina
 */
#include "matrix.h"

static uint32_t read32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t matrix_crc32_update(uint32_t crc, const uint8_t *p, size_t n)
{
    while (n--) {
        crc ^= *p++;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return crc;
}

int mx_bank_open(mx_bank *bank, const void *bytes, size_t length)
{
    if (!bank) return 0;
    *bank = (mx_bank){0};
    if (!bytes || length < MX_HEADER_BYTES) return 0;
    const uint8_t *p = bytes;
    if (p[0] != 'M' || p[1] != 'T' || p[2] != 'R' || p[3] != '1' ||
        p[4] < 2 || p[4] > MX_MAX_AXIS || p[5] < 2 || p[5] > MX_MAX_AXIS ||
        p[6] != MX_TABLE_BITS || p[7] != MX_LEVELS) return 0;
    uint32_t expected = (uint32_t)p[4] * p[5] * MX_LEVELS * MX_TABLE_SAMPLES * 2u;
    if (read32(p + 8) != expected || length != MX_HEADER_BYTES + expected) return 0;
    uint32_t crc = matrix_crc32_update(UINT32_MAX, p, 12);
    crc = ~matrix_crc32_update(crc, p + MX_HEADER_BYTES, expected);
    if (crc != read32(p + 12)) return 0;
    bank->width = p[4];
    bank->height = p[5];
    bank->payload = p + MX_HEADER_BYTES;
    return 1;
}

static const uint8_t *frame(const mx_bank *bank, unsigned level,
                            unsigned x, unsigned y)
{
    unsigned index = (level * bank->height + y) * bank->width + x;
    return bank->payload + index * MX_TABLE_SAMPLES * 2u;
}

int mx_block_prepare(mx_block *block, const mx_bank *bank,
                     uint16_t x, uint16_t y, uint32_t phase_step)
{
    if (!block) return 0;
    *block = (mx_block){.step = phase_step};
    if (!bank || !bank->payload || bank->width < 2 || bank->width > MX_MAX_AXIS ||
        bank->height < 2 || bank->height > MX_MAX_AXIS) return 0;
    /* Harmonic limit of each mip is 32,16,8,4,2,1.
     * Require highest generated partial <= 0.4 cycles/sample.
     * Constant ratios avoid division per rendered sample. */
    unsigned level = 0;
    const uint32_t max_step = 0x66666666u;
    if (phase_step > max_step) return 0;
    while (level + 1 < MX_LEVELS &&
           phase_step > (max_step >> (MX_LEVELS - 1u - level))) ++level;
    uint32_t px = (uint32_t)(x > MX_ONE ? MX_ONE : x) * (bank->width - 1u);
    uint32_t py = (uint32_t)(y > MX_ONE ? MX_ONE : y) * (bank->height - 1u);
    unsigned ix = px >> 15, iy = py >> 15;
    unsigned nx = ix + (ix + 1u < bank->width);
    unsigned ny = iy + (iy + 1u < bank->height);
    block->frame[0] = frame(bank, level, ix, iy);
    block->frame[1] = frame(bank, level, nx, iy);
    block->frame[2] = frame(bank, level, ix, ny);
    block->frame[3] = frame(bank, level, nx, ny);
    block->fx = (uint16_t)(px & 32767u);
    block->fy = (uint16_t)(py & 32767u);
    block->level = (uint8_t)level;
    block->audible = 1;
    return 1;
}

static inline int32_t pcm16(const uint8_t *p, unsigned i)
{
    unsigned v = (unsigned)p[2u*i] | ((unsigned)p[2u*i+1u] << 8);
    return (int32_t)(v ^ 32768u) - 32768;
}

/* |difference| <= 65535, f <= 32767. The product fits signed int32.
 * Division by constant has defined behavior for negative values. */
static inline int32_t lerp(int32_t a, int32_t b, unsigned f)
{
    return a + ((b - a) * (int32_t)f) / 32768;
}

static inline int32_t table_tick(const uint8_t *p, unsigned i, unsigned f)
{
    unsigned next = (i + 1u) & (MX_TABLE_SAMPLES - 1u);
    return lerp(pcm16(p, i), pcm16(p, next), f);
}

int16_t mx_osc_tick(mx_osc *osc, const mx_block *block)
{
    uint32_t phase = osc->phase;
    osc->phase = phase + block->step;
    if (!block->audible) return 0;
    unsigned i = phase >> (32u - MX_TABLE_BITS);
    unsigned f = (phase >> (32u - MX_TABLE_BITS - 15u)) & 32767u;
    int32_t a = table_tick(block->frame[0], i, f);
    int32_t b = block->fx ? table_tick(block->frame[1], i, f) : a;
    int32_t top = lerp(a, b, block->fx);
    if (!block->fy) return (int16_t)top;
    int32_t c = table_tick(block->frame[2], i, f);
    int32_t d = block->fx ? table_tick(block->frame[3], i, f) : c;
    return (int16_t)lerp(top, lerp(c, d, block->fx), block->fy);
}

void mx_osc_render(mx_osc *osc, const mx_block *block, int16_t *out, size_t count)
{
    for (size_t i = 0; i < count; ++i) out[i] = mx_osc_tick(osc, block);
}

void mx_voice_render(mx_voice *voice, const mx_block *a, const mx_block *b,
                     uint16_t mix, int16_t *out, size_t count)
{
    if (mix == 0) {
        mx_osc_render(&voice->osc[0], a, out, count);
        voice->osc[1].phase += b->step * (uint32_t)count;
        return;
    }
    if (mix >= MX_ONE) {
        mx_osc_render(&voice->osc[1], b, out, count);
        voice->osc[0].phase += a->step * (uint32_t)count;
        return;
    }
    for (size_t i = 0; i < count; ++i) {
        int32_t u = mx_osc_tick(&voice->osc[0], a);
        int32_t v = mx_osc_tick(&voice->osc[1], b);
        out[i] = (int16_t)lerp(u, v, mix);
    }
}
