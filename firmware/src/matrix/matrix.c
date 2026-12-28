/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Misha Mashina
 */
#include "matrix.h"

static uint32_t mx_read32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

uint32_t mx_crc_update(uint32_t crc, const uint8_t *p, size_t n)
{
    while (n--) {
        crc ^= *p++;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return crc;
}

static int mx_header_valid(const uint8_t *p, size_t length)
{
    if (p[0] != 'M' || p[1] != 'T' || p[2] != 'R' || p[3] != '1' ||
        p[4] < 2 || p[4] > MX_MAX_AXIS || p[5] < 2 || p[5] > MX_MAX_AXIS ||
        p[6] != MX_TABLE_BITS || p[7] != MX_LEVELS) return 0;
    uint32_t expected = (uint32_t)p[4] * p[5] * MX_LEVELS * MX_TABLE_SAMPLES * 2u;
    return mx_read32(p + 8) == expected && length == MX_HEADER_BYTES + expected;
}

int mx_bank_verify(const mx_source *source, uint32_t *result)
{
    uint8_t buf[256];
    if (!source || !source->read || source->size < MX_HEADER_BYTES ||
        source->size > MX_HEADER_BYTES + MX_MAX_PAYLOAD) return 0;
    if (source->read(source->ctx, 0, buf, MX_HEADER_BYTES)) return -1;
    if (!mx_header_valid(buf, source->size)) return 0;
    uint32_t expected = mx_read32(buf + 12);
    uint32_t crc = mx_crc_update(UINT32_MAX, buf, 12);
    for (uint32_t off = MX_HEADER_BYTES; off < source->size;) {
        uint32_t n = source->size - off;
        if (n > sizeof buf) n = sizeof buf;
        if (source->read(source->ctx, off, buf, n)) return -1;
        crc = mx_crc_update(crc, buf, n);
        off += n;
    }
    if (~crc != expected) return 0;
    if (result) *result = expected;
    return 1;
}

int mx_bank_open(mx_bank *bank, const void *bytes, size_t length)
{
    if (!bank) return 0;
    *bank = (mx_bank){0};
    if (!bytes || length < MX_HEADER_BYTES) return 0;
    const uint8_t *p = bytes;
    if (!mx_header_valid(p, length)) return 0;
    uint32_t crc = mx_crc_update(UINT32_MAX, p, 12);
    crc = ~mx_crc_update(crc, p + MX_HEADER_BYTES, length - MX_HEADER_BYTES);
    if (crc != mx_read32(p + 12)) return 0;
    bank->width = p[4];
    bank->height = p[5];
    bank->payload = p + MX_HEADER_BYTES;
    return 1;
}

static const uint8_t *mx_frame(const mx_bank *bank, unsigned level,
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
    block->bank = bank;
    block->level = (uint8_t)level;
    block->audible = 1;
    /* Transition to the next, more restricted band just BEFORE the
     * current band's safe limit. Never introduce unsafe harmonics. */
    if (level + 1 < MX_LEVELS) {
        uint32_t limit = max_step >> (MX_LEVELS - 1u - level);
        uint32_t width = limit >> 3;
        uint32_t start = limit - width;
        if (phase_step > start)
            block->band_mix = (uint16_t)(((uint64_t)(phase_step - start) * MX_ONE) / width);
    }
    mx_block_seek(block, x, y);
    return 1;
}

/* Change the morph location without repeating pitch-band selection. The
 * validated bank used to prepare the block must remain immutable. */
void mx_block_seek(mx_block *block, uint16_t x, uint16_t y)
{
    if (!block || !block->audible || !block->bank) return;
    const mx_bank *bank = block->bank;
    uint32_t px = (uint32_t)(x > MX_ONE ? MX_ONE : x) * (bank->width - 1u);
    uint32_t py = (uint32_t)(y > MX_ONE ? MX_ONE : y) * (bank->height - 1u);
    unsigned ix = px >> 15, iy = py >> 15;
    unsigned nx = ix + (ix + 1u < bank->width);
    unsigned ny = iy + (iy + 1u < bank->height);
    block->frame[0] = mx_frame(bank, block->level, ix, iy);
    block->frame[1] = mx_frame(bank, block->level, nx, iy);
    block->frame[2] = mx_frame(bank, block->level, ix, ny);
    block->frame[3] = mx_frame(bank, block->level, nx, ny);
    if (block->band_mix) {
        unsigned next = block->level + 1u;
        block->next_frame[0] = mx_frame(bank, next, ix, iy);
        block->next_frame[1] = mx_frame(bank, next, nx, iy);
        block->next_frame[2] = mx_frame(bank, next, ix, ny);
        block->next_frame[3] = mx_frame(bank, next, nx, ny);
    }
    block->fx = (uint16_t)(px & 32767u);
    block->fy = (uint16_t)(py & 32767u);
}

static inline int32_t mx_pcm16(const uint8_t *p, unsigned i)
{
    unsigned v = (unsigned)p[2u*i] | ((unsigned)p[2u*i+1u] << 8);
    return (int32_t)(v ^ 32768u) - 32768;
}

/* |difference| <= 65535, f <= 32768. The product fits signed int32.
 * Division by constant has defined behavior for negative values. */
static inline int32_t mx_lerp(int32_t a, int32_t b, unsigned f)
{
    return a + ((b - a) * (int32_t)f) / 32768;
}

static inline int32_t mx_table_tick(const uint8_t *p, unsigned i, unsigned f)
{
    unsigned next = (i + 1u) & (MX_TABLE_SAMPLES - 1u);
    return mx_lerp(mx_pcm16(p, i), mx_pcm16(p, next), f);
}

static inline int32_t mx_spatial_sample(const uint8_t *const frame[4],
                                          unsigned i, unsigned f,
                                          const mx_block *block)
{
    int32_t a = mx_table_tick(frame[0], i, f);
    int32_t b = block->fx ? mx_table_tick(frame[1], i, f) : a;
    int32_t top = mx_lerp(a, b, block->fx);
    if (!block->fy) return top;
    int32_t c = mx_table_tick(frame[2], i, f);
    int32_t d = block->fx ? mx_table_tick(frame[3], i, f) : c;
    return mx_lerp(top, mx_lerp(c, d, block->fx), block->fy);
}

static inline int32_t mx_sample_at(const mx_block *block, uint32_t phase)
{
    if (!block->audible) return 0;
    unsigned i = phase >> (32u - MX_TABLE_BITS);
    unsigned f = (phase >> (32u - MX_TABLE_BITS - 15u)) & 32767u;
    if (block->band_mix == MX_ONE)
        return mx_spatial_sample(block->next_frame, i, f, block);
    int32_t a = mx_spatial_sample(block->frame, i, f, block);
    return block->band_mix ?
        mx_lerp(a, mx_spatial_sample(block->next_frame, i, f, block), block->band_mix) : a;
}

int16_t mx_osc_tick(mx_osc *osc, const mx_block *block)
{
    uint32_t phase = osc->phase;
    osc->phase = phase + block->step;
    return (int16_t)mx_sample_at(block, phase);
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
        out[i] = (int16_t)mx_lerp(u, v, mix);
    }
}
