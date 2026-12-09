/* Loop filter adapted from libvpx vp9_loopfilter.c (BSD-3, (c) The WebM project authors) */
#include <stdint.h>
#include <string.h>
#include "lf.h"
void vpx_lpf_horizontal_16_c(
    uint8_t *s, int pitch, const uint8_t *blimit, const uint8_t *limit, const uint8_t *thresh);
void vpx_lpf_horizontal_16_dual_c(
    uint8_t *s, int pitch, const uint8_t *blimit, const uint8_t *limit, const uint8_t *thresh);
void vpx_lpf_horizontal_8_c(
    uint8_t *s, int pitch, const uint8_t *blimit, const uint8_t *limit, const uint8_t *thresh);
void vpx_lpf_horizontal_8_dual_c(uint8_t *s,
                                 int pitch,
                                 const uint8_t *b0,
                                 const uint8_t *l0,
                                 const uint8_t *t0,
                                 const uint8_t *b1,
                                 const uint8_t *l1,
                                 const uint8_t *t1);
void vpx_lpf_horizontal_4_c(
    uint8_t *s, int pitch, const uint8_t *blimit, const uint8_t *limit, const uint8_t *thresh);
void vpx_lpf_horizontal_4_dual_c(uint8_t *s,
                                 int pitch,
                                 const uint8_t *b0,
                                 const uint8_t *l0,
                                 const uint8_t *t0,
                                 const uint8_t *b1,
                                 const uint8_t *l1,
                                 const uint8_t *t1);
void vpx_lpf_vertical_16_c(
    uint8_t *s, int pitch, const uint8_t *blimit, const uint8_t *limit, const uint8_t *thresh);
void vpx_lpf_vertical_16_dual_c(
    uint8_t *s, int pitch, const uint8_t *blimit, const uint8_t *limit, const uint8_t *thresh);
void vpx_lpf_vertical_8_c(
    uint8_t *s, int pitch, const uint8_t *blimit, const uint8_t *limit, const uint8_t *thresh);
void vpx_lpf_vertical_8_dual_c(uint8_t *s,
                               int pitch,
                               const uint8_t *b0,
                               const uint8_t *l0,
                               const uint8_t *t0,
                               const uint8_t *b1,
                               const uint8_t *l1,
                               const uint8_t *t1);
void vpx_lpf_vertical_4_c(
    uint8_t *s, int pitch, const uint8_t *blimit, const uint8_t *limit, const uint8_t *thresh);
void vpx_lpf_vertical_4_dual_c(uint8_t *s,
                               int pitch,
                               const uint8_t *b0,
                               const uint8_t *l0,
                               const uint8_t *t0,
                               const uint8_t *b1,
                               const uint8_t *l1,
                               const uint8_t *t1);
#define vpx_lpf_horizontal_16 vpx_lpf_horizontal_16_c
#define vpx_lpf_horizontal_16_dual vpx_lpf_horizontal_16_dual_c
#define vpx_lpf_horizontal_8 vpx_lpf_horizontal_8_c
#define vpx_lpf_horizontal_8_dual vpx_lpf_horizontal_8_dual_c
#define vpx_lpf_horizontal_4 vpx_lpf_horizontal_4_c
#define vpx_lpf_horizontal_4_dual vpx_lpf_horizontal_4_dual_c
#define vpx_lpf_vertical_16 vpx_lpf_vertical_16_c
#define vpx_lpf_vertical_16_dual vpx_lpf_vertical_16_dual_c
#define vpx_lpf_vertical_8 vpx_lpf_vertical_8_c
#define vpx_lpf_vertical_8_dual vpx_lpf_vertical_8_dual_c
#define vpx_lpf_vertical_4 vpx_lpf_vertical_4_c
#define vpx_lpf_vertical_4_dual vpx_lpf_vertical_4_dual_c
enum
{
    TX_4X4,
    TX_8X8,
    TX_16X16,
    TX_32X32,
    TX_SIZES
};
typedef int TX_SIZE;
typedef int BLOCK_SIZE;
enum
{
    BLOCK_4X4,
    BLOCK_4X8,
    BLOCK_8X4,
    BLOCK_8X8,
    BLOCK_8X16,
    BLOCK_16X8,
    BLOCK_16X16,
    BLOCK_16X32,
    BLOCK_32X16,
    BLOCK_32X32,
    BLOCK_32X64,
    BLOCK_64X32,
    BLOCK_64X64,
    BLOCK_SIZES
};
#define MI_BLOCK_SIZE 8
typedef LfCm VP9_COMMON;
typedef struct
{
    uint8_t mblim[1], lim[1], hev_thr[1];
} loop_filter_thresh;
static loop_filter_thresh lf_thr_table[64];
static const uint8_t UV_TX420[13][4] = {{0, 0, 0, 0},
                                        {0, 0, 0, 0},
                                        {0, 0, 0, 0},
                                        {0, 0, 0, 0},
                                        {0, 0, 0, 0},
                                        {0, 0, 0, 0},
                                        {0, 1, 1, 1},
                                        {0, 1, 1, 1},
                                        {0, 1, 1, 1},
                                        {0, 1, 2, 2},
                                        {0, 1, 2, 2},
                                        {0, 1, 2, 2},
                                        {0, 1, 2, 3}};
void lf_init_thresholds(int sharp)
{
    for (int lvl = 0; lvl < 64; lvl++)
    {
        int b = lvl >> ((sharp > 0) + (sharp > 4));
        if (sharp > 0 && b > 9 - sharp)
            b = 9 - sharp;
        if (b < 1)
            b = 1;
        lf_thr_table[lvl].lim[0] = (uint8_t)b;
        lf_thr_table[lvl].mblim[0] = (uint8_t)(2 * (lvl + 2) + b);
        lf_thr_table[lvl].hev_thr[0] = (uint8_t)(lvl >> 4);
    }
}
static const uint8_t num_8x8_blocks_wide_lookup[13] = {1, 1, 1, 1, 1, 2, 2, 2, 4, 4, 4, 8, 8};
static const uint8_t num_8x8_blocks_high_lookup[13] = {1, 1, 1, 1, 2, 1, 2, 4, 2, 4, 8, 4, 8};
static const uint64_t left_64x64_txform_mask[TX_SIZES] = {
    0xffffffffffffffffULL,
    0xffffffffffffffffULL,
    0x5555555555555555ULL,
    0x1111111111111111ULL,
};
static const uint64_t above_64x64_txform_mask[TX_SIZES] = {
    0xffffffffffffffffULL,
    0xffffffffffffffffULL,
    0x00ff00ff00ff00ffULL,
    0x000000ff000000ffULL,
};
static const uint64_t left_prediction_mask[BLOCK_SIZES] = {
    0x0000000000000001ULL,
    0x0000000000000001ULL,
    0x0000000000000001ULL,
    0x0000000000000001ULL,
    0x0000000000000101ULL,
    0x0000000000000001ULL,
    0x0000000000000101ULL,
    0x0000000001010101ULL,
    0x0000000000000101ULL,
    0x0000000001010101ULL,
    0x0101010101010101ULL,
    0x0000000001010101ULL,
    0x0101010101010101ULL,
};
static const uint64_t above_prediction_mask[BLOCK_SIZES] = {
    0x0000000000000001ULL,
    0x0000000000000001ULL,
    0x0000000000000001ULL,
    0x0000000000000001ULL,
    0x0000000000000001ULL,
    0x0000000000000003ULL,
    0x0000000000000003ULL,
    0x0000000000000003ULL,
    0x000000000000000fULL,
    0x000000000000000fULL,
    0x000000000000000fULL,
    0x00000000000000ffULL,
    0x00000000000000ffULL,
};
static const uint64_t size_mask[BLOCK_SIZES] = {
    0x0000000000000001ULL,
    0x0000000000000001ULL,
    0x0000000000000001ULL,
    0x0000000000000001ULL,
    0x0000000000000101ULL,
    0x0000000000000003ULL,
    0x0000000000000303ULL,
    0x0000000003030303ULL,
    0x0000000000000f0fULL,
    0x000000000f0f0f0fULL,
    0x0f0f0f0f0f0f0f0fULL,
    0x00000000ffffffffULL,
    0xffffffffffffffffULL,
};
static const uint64_t left_border = 0x1111111111111111ULL;
static const uint64_t above_border = 0x000000ff000000ffULL;
static const uint16_t left_64x64_txform_mask_uv[TX_SIZES] = {
    0xffff,
    0xffff,
    0x5555,
    0x1111,
};
static const uint16_t above_64x64_txform_mask_uv[TX_SIZES] = {
    0xffff,
    0xffff,
    0x0f0f,
    0x000f,
};
static const uint16_t left_prediction_mask_uv[BLOCK_SIZES] = {
    0x0001,
    0x0001,
    0x0001,
    0x0001,
    0x0001,
    0x0001,
    0x0001,
    0x0011,
    0x0001,
    0x0011,
    0x1111,
    0x0011,
    0x1111,
};
static const uint16_t above_prediction_mask_uv[BLOCK_SIZES] = {
    0x0001,
    0x0001,
    0x0001,
    0x0001,
    0x0001,
    0x0001,
    0x0001,
    0x0001,
    0x0003,
    0x0003,
    0x0003,
    0x000f,
    0x000f,
};
static const uint16_t size_mask_uv[BLOCK_SIZES] = {
    0x0001,
    0x0001,
    0x0001,
    0x0001,
    0x0001,
    0x0001,
    0x0001,
    0x0011,
    0x0003,
    0x0033,
    0x3333,
    0x00ff,
    0xffff,
};
static const uint16_t left_border_uv = 0x1111;
static const uint16_t above_border_uv = 0x000f;
static void filter_selectively_vert_row2(int subsampling_factor,
                                         uint8_t *s,
                                         int pitch,
                                         unsigned int mask_16x16,
                                         unsigned int mask_8x8,
                                         unsigned int mask_4x4,
                                         unsigned int mask_4x4_int,
                                         const loop_filter_thresh *lfthr,
                                         const uint8_t *lfl)
{
    const int dual_mask_cutoff = subsampling_factor ? 0xff : 0xffff;
    const int lfl_forward = subsampling_factor ? 4 : 8;
    const unsigned int dual_one = 1 | (1 << lfl_forward);
    unsigned int mask;
    uint8_t *ss[2];
    ss[0] = s;
    for (mask = (mask_16x16 | mask_8x8 | mask_4x4 | mask_4x4_int) & dual_mask_cutoff; mask;
         mask = (mask & ~dual_one) >> 1)
    {
        if (mask & dual_one)
        {
            const loop_filter_thresh *lfis[2];
            lfis[0] = lfthr + *lfl;
            lfis[1] = lfthr + *(lfl + lfl_forward);
            ss[1] = ss[0] + 8 * pitch;
            if (mask_16x16 & dual_one)
            {
                if ((mask_16x16 & dual_one) == dual_one)
                {
                    vpx_lpf_vertical_16_dual(
                        ss[0], pitch, lfis[0]->mblim, lfis[0]->lim, lfis[0]->hev_thr);
                }
                else
                {
                    const loop_filter_thresh *lfi = lfis[!(mask_16x16 & 1)];
                    vpx_lpf_vertical_16(
                        ss[!(mask_16x16 & 1)], pitch, lfi->mblim, lfi->lim, lfi->hev_thr);
                }
            }
            if (mask_8x8 & dual_one)
            {
                if ((mask_8x8 & dual_one) == dual_one)
                {
                    vpx_lpf_vertical_8_dual(ss[0],
                                            pitch,
                                            lfis[0]->mblim,
                                            lfis[0]->lim,
                                            lfis[0]->hev_thr,
                                            lfis[1]->mblim,
                                            lfis[1]->lim,
                                            lfis[1]->hev_thr);
                }
                else
                {
                    const loop_filter_thresh *lfi = lfis[!(mask_8x8 & 1)];
                    vpx_lpf_vertical_8(
                        ss[!(mask_8x8 & 1)], pitch, lfi->mblim, lfi->lim, lfi->hev_thr);
                }
            }
            if (mask_4x4 & dual_one)
            {
                if ((mask_4x4 & dual_one) == dual_one)
                {
                    vpx_lpf_vertical_4_dual(ss[0],
                                            pitch,
                                            lfis[0]->mblim,
                                            lfis[0]->lim,
                                            lfis[0]->hev_thr,
                                            lfis[1]->mblim,
                                            lfis[1]->lim,
                                            lfis[1]->hev_thr);
                }
                else
                {
                    const loop_filter_thresh *lfi = lfis[!(mask_4x4 & 1)];
                    vpx_lpf_vertical_4(
                        ss[!(mask_4x4 & 1)], pitch, lfi->mblim, lfi->lim, lfi->hev_thr);
                }
            }
            if (mask_4x4_int & dual_one)
            {
                if ((mask_4x4_int & dual_one) == dual_one)
                {
                    vpx_lpf_vertical_4_dual(ss[0] + 4,
                                            pitch,
                                            lfis[0]->mblim,
                                            lfis[0]->lim,
                                            lfis[0]->hev_thr,
                                            lfis[1]->mblim,
                                            lfis[1]->lim,
                                            lfis[1]->hev_thr);
                }
                else
                {
                    const loop_filter_thresh *lfi = lfis[!(mask_4x4_int & 1)];
                    vpx_lpf_vertical_4(
                        ss[!(mask_4x4_int & 1)] + 4, pitch, lfi->mblim, lfi->lim, lfi->hev_thr);
                }
            }
        }
        ss[0] += 8;
        lfl += 1;
        mask_16x16 >>= 1;
        mask_8x8 >>= 1;
        mask_4x4 >>= 1;
        mask_4x4_int >>= 1;
    }
}
static void filter_selectively_horiz(uint8_t *s,
                                     int pitch,
                                     unsigned int mask_16x16,
                                     unsigned int mask_8x8,
                                     unsigned int mask_4x4,
                                     unsigned int mask_4x4_int,
                                     const loop_filter_thresh *lfthr,
                                     const uint8_t *lfl)
{
    unsigned int mask;
    int count;
    for (mask = mask_16x16 | mask_8x8 | mask_4x4 | mask_4x4_int; mask; mask >>= count)
    {
        count = 1;
        if (mask & 1)
        {
            const loop_filter_thresh *lfi = lfthr + *lfl;
            if (mask_16x16 & 1)
            {
                if ((mask_16x16 & 3) == 3)
                {
                    vpx_lpf_horizontal_16_dual(s, pitch, lfi->mblim, lfi->lim, lfi->hev_thr);
                    count = 2;
                }
                else
                {
                    vpx_lpf_horizontal_16(s, pitch, lfi->mblim, lfi->lim, lfi->hev_thr);
                }
            }
            else if (mask_8x8 & 1)
            {
                if ((mask_8x8 & 3) == 3)
                {
                    const loop_filter_thresh *lfin = lfthr + *(lfl + 1);
                    vpx_lpf_horizontal_8_dual(s,
                                              pitch,
                                              lfi->mblim,
                                              lfi->lim,
                                              lfi->hev_thr,
                                              lfin->mblim,
                                              lfin->lim,
                                              lfin->hev_thr);
                    if ((mask_4x4_int & 3) == 3)
                    {
                        vpx_lpf_horizontal_4_dual(s + 4 * pitch,
                                                  pitch,
                                                  lfi->mblim,
                                                  lfi->lim,
                                                  lfi->hev_thr,
                                                  lfin->mblim,
                                                  lfin->lim,
                                                  lfin->hev_thr);
                    }
                    else
                    {
                        if (mask_4x4_int & 1)
                            vpx_lpf_horizontal_4(
                                s + 4 * pitch, pitch, lfi->mblim, lfi->lim, lfi->hev_thr);
                        else if (mask_4x4_int & 2)
                            vpx_lpf_horizontal_4(
                                s + 8 + 4 * pitch, pitch, lfin->mblim, lfin->lim, lfin->hev_thr);
                    }
                    count = 2;
                }
                else
                {
                    vpx_lpf_horizontal_8(s, pitch, lfi->mblim, lfi->lim, lfi->hev_thr);
                    if (mask_4x4_int & 1)
                        vpx_lpf_horizontal_4(
                            s + 4 * pitch, pitch, lfi->mblim, lfi->lim, lfi->hev_thr);
                }
            }
            else if (mask_4x4 & 1)
            {
                if ((mask_4x4 & 3) == 3)
                {
                    const loop_filter_thresh *lfin = lfthr + *(lfl + 1);
                    vpx_lpf_horizontal_4_dual(s,
                                              pitch,
                                              lfi->mblim,
                                              lfi->lim,
                                              lfi->hev_thr,
                                              lfin->mblim,
                                              lfin->lim,
                                              lfin->hev_thr);
                    if ((mask_4x4_int & 3) == 3)
                    {
                        vpx_lpf_horizontal_4_dual(s + 4 * pitch,
                                                  pitch,
                                                  lfi->mblim,
                                                  lfi->lim,
                                                  lfi->hev_thr,
                                                  lfin->mblim,
                                                  lfin->lim,
                                                  lfin->hev_thr);
                    }
                    else
                    {
                        if (mask_4x4_int & 1)
                            vpx_lpf_horizontal_4(
                                s + 4 * pitch, pitch, lfi->mblim, lfi->lim, lfi->hev_thr);
                        else if (mask_4x4_int & 2)
                            vpx_lpf_horizontal_4(
                                s + 8 + 4 * pitch, pitch, lfin->mblim, lfin->lim, lfin->hev_thr);
                    }
                    count = 2;
                }
                else
                {
                    vpx_lpf_horizontal_4(s, pitch, lfi->mblim, lfi->lim, lfi->hev_thr);
                    if (mask_4x4_int & 1)
                        vpx_lpf_horizontal_4(
                            s + 4 * pitch, pitch, lfi->mblim, lfi->lim, lfi->hev_thr);
                }
            }
            else
            {
                vpx_lpf_horizontal_4(s + 4 * pitch, pitch, lfi->mblim, lfi->lim, lfi->hev_thr);
            }
        }
        s += 8 * count;
        lfl += count;
        mask_16x16 >>= count;
        mask_8x8 >>= count;
        mask_4x4 >>= count;
        mask_4x4_int >>= count;
    }
}
static void
build_masks(const LfMi *mi, const int shift_y, const int shift_uv, LOOP_FILTER_MASK *lfm)
{
    const BLOCK_SIZE block_size = mi->sb_type;
    const TX_SIZE tx_size_y = mi->tx_size;
    const TX_SIZE tx_size_uv = UV_TX420[block_size][tx_size_y];
    const int filter_level = mi->level;
    uint64_t *const left_y = &lfm->left_y[tx_size_y];
    uint64_t *const above_y = &lfm->above_y[tx_size_y];
    uint64_t *const int_4x4_y = &lfm->int_4x4_y;
    uint16_t *const left_uv = &lfm->left_uv[tx_size_uv];
    uint16_t *const above_uv = &lfm->above_uv[tx_size_uv];
    uint16_t *const int_4x4_uv = &lfm->int_4x4_uv;
    int i;
    if (!filter_level)
    {
        return;
    }
    else
    {
        const int w = num_8x8_blocks_wide_lookup[block_size];
        const int h = num_8x8_blocks_high_lookup[block_size];
        int index = shift_y;
        for (i = 0; i < h; i++)
        {
            memset(&lfm->lfl_y[index], filter_level, w);
            index += 8;
        }
    }
    *above_y |= above_prediction_mask[block_size] << shift_y;
    *above_uv |= above_prediction_mask_uv[block_size] << shift_uv;
    *left_y |= left_prediction_mask[block_size] << shift_y;
    *left_uv |= left_prediction_mask_uv[block_size] << shift_uv;
    if (mi->skip_inter)
        return;
    *above_y |= (size_mask[block_size] & above_64x64_txform_mask[tx_size_y]) << shift_y;
    *above_uv |= (size_mask_uv[block_size] & above_64x64_txform_mask_uv[tx_size_uv]) << shift_uv;
    *left_y |= (size_mask[block_size] & left_64x64_txform_mask[tx_size_y]) << shift_y;
    *left_uv |= (size_mask_uv[block_size] & left_64x64_txform_mask_uv[tx_size_uv]) << shift_uv;
    if (tx_size_y == TX_4X4)
        *int_4x4_y |= size_mask[block_size] << shift_y;
    if (tx_size_uv == TX_4X4)
        *int_4x4_uv |= (size_mask_uv[block_size] & 0xffff) << shift_uv;
}
static void build_y_mask(const LfMi *mi, const int shift_y, LOOP_FILTER_MASK *lfm)
{
    const BLOCK_SIZE block_size = mi->sb_type;
    const TX_SIZE tx_size_y = mi->tx_size;
    const int filter_level = mi->level;
    uint64_t *const left_y = &lfm->left_y[tx_size_y];
    uint64_t *const above_y = &lfm->above_y[tx_size_y];
    uint64_t *const int_4x4_y = &lfm->int_4x4_y;
    int i;
    if (!filter_level)
    {
        return;
    }
    else
    {
        const int w = num_8x8_blocks_wide_lookup[block_size];
        const int h = num_8x8_blocks_high_lookup[block_size];
        int index = shift_y;
        for (i = 0; i < h; i++)
        {
            memset(&lfm->lfl_y[index], filter_level, w);
            index += 8;
        }
    }
    *above_y |= above_prediction_mask[block_size] << shift_y;
    *left_y |= left_prediction_mask[block_size] << shift_y;
    if (mi->skip_inter)
        return;
    *above_y |= (size_mask[block_size] & above_64x64_txform_mask[tx_size_y]) << shift_y;
    *left_y |= (size_mask[block_size] & left_64x64_txform_mask[tx_size_y]) << shift_y;
    if (tx_size_y == TX_4X4)
        *int_4x4_y |= size_mask[block_size] << shift_y;
}
static void
lf_adjust_mask(const VP9_COMMON *cm, const int mi_row, const int mi_col, LOOP_FILTER_MASK *lfm)
{
    int i;
    lfm->left_y[TX_16X16] |= lfm->left_y[TX_32X32];
    lfm->above_y[TX_16X16] |= lfm->above_y[TX_32X32];
    lfm->left_uv[TX_16X16] |= lfm->left_uv[TX_32X32];
    lfm->above_uv[TX_16X16] |= lfm->above_uv[TX_32X32];
    lfm->left_y[TX_8X8] |= lfm->left_y[TX_4X4] & left_border;
    lfm->left_y[TX_4X4] &= ~left_border;
    lfm->above_y[TX_8X8] |= lfm->above_y[TX_4X4] & above_border;
    lfm->above_y[TX_4X4] &= ~above_border;
    lfm->left_uv[TX_8X8] |= lfm->left_uv[TX_4X4] & left_border_uv;
    lfm->left_uv[TX_4X4] &= ~left_border_uv;
    lfm->above_uv[TX_8X8] |= lfm->above_uv[TX_4X4] & above_border_uv;
    lfm->above_uv[TX_4X4] &= ~above_border_uv;
    if (mi_row + MI_BLOCK_SIZE > cm->mi_rows)
    {
        const uint64_t rows = cm->mi_rows - mi_row;
        const uint64_t mask_y = (((uint64_t)1 << (rows << 3)) - 1);
        const uint16_t mask_uv = (((uint16_t)1 << (((rows + 1) >> 1) << 2)) - 1);
        for (i = 0; i < TX_32X32; i++)
        {
            lfm->left_y[i] &= mask_y;
            lfm->above_y[i] &= mask_y;
            lfm->left_uv[i] &= mask_uv;
            lfm->above_uv[i] &= mask_uv;
        }
        lfm->int_4x4_y &= mask_y;
        lfm->int_4x4_uv &= mask_uv;
        if (rows == 1)
        {
            lfm->above_uv[TX_8X8] |= lfm->above_uv[TX_16X16];
            lfm->above_uv[TX_16X16] = 0;
        }
        if (rows == 5)
        {
            lfm->above_uv[TX_8X8] |= lfm->above_uv[TX_16X16] & 0xff00;
            lfm->above_uv[TX_16X16] &= ~(lfm->above_uv[TX_16X16] & 0xff00);
        }
    }
    if (mi_col + MI_BLOCK_SIZE > cm->mi_cols)
    {
        const uint64_t columns = cm->mi_cols - mi_col;
        const uint64_t mask_y = (((1 << columns) - 1)) * 0x0101010101010101ULL;
        const uint16_t mask_uv = ((1 << ((columns + 1) >> 1)) - 1) * 0x1111;
        const uint16_t mask_uv_int = ((1 << (columns >> 1)) - 1) * 0x1111;
        for (i = 0; i < TX_32X32; i++)
        {
            lfm->left_y[i] &= mask_y;
            lfm->above_y[i] &= mask_y;
            lfm->left_uv[i] &= mask_uv;
            lfm->above_uv[i] &= mask_uv;
        }
        lfm->int_4x4_y &= mask_y;
        lfm->int_4x4_uv &= mask_uv_int;
        if (columns == 1)
        {
            lfm->left_uv[TX_8X8] |= lfm->left_uv[TX_16X16];
            lfm->left_uv[TX_16X16] = 0;
        }
        if (columns == 5)
        {
            lfm->left_uv[TX_8X8] |= (lfm->left_uv[TX_16X16] & 0xcccc);
            lfm->left_uv[TX_16X16] &= ~(lfm->left_uv[TX_16X16] & 0xcccc);
        }
    }
    if (mi_col == 0)
    {
        for (i = 0; i < TX_32X32; i++)
        {
            lfm->left_y[i] &= 0xfefefefefefefefeULL;
            lfm->left_uv[i] &= 0xeeee;
        }
    }
}
static void lf_setup_mask(const VP9_COMMON *cm,
                          const int mi_row,
                          const int mi_col,
                          const LfMi *mi8x8,
                          const int mode_info_stride,
                          LOOP_FILTER_MASK *lfm)
{
    int idx_32, idx_16, idx_8;
    const LfMi *mip = mi8x8;
    const LfMi *mip2 = mi8x8;
    const int offset_32[] = {4, (mode_info_stride << 2) - 4, 4, -(mode_info_stride << 2) - 4};
    const int offset_16[] = {2, (mode_info_stride << 1) - 2, 2, -(mode_info_stride << 1) - 2};
    const int offset[] = {1, mode_info_stride - 1, 1, -mode_info_stride - 1};
    const int shift_32_y[] = {0, 4, 32, 36};
    const int shift_16_y[] = {0, 2, 16, 18};
    const int shift_8_y[] = {0, 1, 8, 9};
    const int shift_32_uv[] = {0, 2, 8, 10};
    const int shift_16_uv[] = {0, 1, 4, 5};
    const int max_rows =
        (mi_row + MI_BLOCK_SIZE > cm->mi_rows ? cm->mi_rows - mi_row : MI_BLOCK_SIZE);
    const int max_cols =
        (mi_col + MI_BLOCK_SIZE > cm->mi_cols ? cm->mi_cols - mi_col : MI_BLOCK_SIZE);
    memset(lfm, 0, sizeof(*lfm));
    switch (mip[0].sb_type)
    {
    case BLOCK_64X64:
        build_masks(&mip[0], 0, 0, lfm);
        break;
    case BLOCK_64X32:
        build_masks(&mip[0], 0, 0, lfm);
        mip2 = mip + mode_info_stride * 4;
        if (4 >= max_rows)
            break;
        build_masks(&mip2[0], 32, 8, lfm);
        break;
    case BLOCK_32X64:
        build_masks(&mip[0], 0, 0, lfm);
        mip2 = mip + 4;
        if (4 >= max_cols)
            break;
        build_masks(&mip2[0], 4, 2, lfm);
        break;
    default:
        for (idx_32 = 0; idx_32 < 4; mip += offset_32[idx_32], ++idx_32)
        {
            const int shift_y_32 = shift_32_y[idx_32];
            const int shift_uv_32 = shift_32_uv[idx_32];
            const int mi_32_col_offset = ((idx_32 & 1) << 2);
            const int mi_32_row_offset = ((idx_32 >> 1) << 2);
            if (mi_32_col_offset >= max_cols || mi_32_row_offset >= max_rows)
                continue;
            switch (mip[0].sb_type)
            {
            case BLOCK_32X32:
                build_masks(&mip[0], shift_y_32, shift_uv_32, lfm);
                break;
            case BLOCK_32X16:
                build_masks(&mip[0], shift_y_32, shift_uv_32, lfm);
                if (mi_32_row_offset + 2 >= max_rows)
                    continue;
                mip2 = mip + mode_info_stride * 2;
                build_masks(&mip2[0], shift_y_32 + 16, shift_uv_32 + 4, lfm);
                break;
            case BLOCK_16X32:
                build_masks(&mip[0], shift_y_32, shift_uv_32, lfm);
                if (mi_32_col_offset + 2 >= max_cols)
                    continue;
                mip2 = mip + 2;
                build_masks(&mip2[0], shift_y_32 + 2, shift_uv_32 + 1, lfm);
                break;
            default:
                for (idx_16 = 0; idx_16 < 4; mip += offset_16[idx_16], ++idx_16)
                {
                    const int shift_y_16 = shift_y_32 + shift_16_y[idx_16];
                    const int shift_uv_16 = shift_uv_32 + shift_16_uv[idx_16];
                    const int mi_16_col_offset = mi_32_col_offset + ((idx_16 & 1) << 1);
                    const int mi_16_row_offset = mi_32_row_offset + ((idx_16 >> 1) << 1);
                    if (mi_16_col_offset >= max_cols || mi_16_row_offset >= max_rows)
                        continue;
                    switch (mip[0].sb_type)
                    {
                    case BLOCK_16X16:
                        build_masks(&mip[0], shift_y_16, shift_uv_16, lfm);
                        break;
                    case BLOCK_16X8:
                        build_masks(&mip[0], shift_y_16, shift_uv_16, lfm);
                        if (mi_16_row_offset + 1 >= max_rows)
                            continue;
                        mip2 = mip + mode_info_stride;
                        build_y_mask(&mip2[0], shift_y_16 + 8, lfm);
                        break;
                    case BLOCK_8X16:
                        build_masks(&mip[0], shift_y_16, shift_uv_16, lfm);
                        if (mi_16_col_offset + 1 >= max_cols)
                            continue;
                        mip2 = mip + 1;
                        build_y_mask(&mip2[0], shift_y_16 + 1, lfm);
                        break;
                    default:
                    {
                        const int shift_y_8_0 = shift_y_16 + shift_8_y[0];
                        build_masks(&mip[0], shift_y_8_0, shift_uv_16, lfm);
                        mip += offset[0];
                        for (idx_8 = 1; idx_8 < 4; mip += offset[idx_8], ++idx_8)
                        {
                            const int shift_y_8 = shift_y_16 + shift_8_y[idx_8];
                            const int mi_8_col_offset = mi_16_col_offset + ((idx_8 & 1));
                            const int mi_8_row_offset = mi_16_row_offset + ((idx_8 >> 1));
                            if (mi_8_col_offset >= max_cols || mi_8_row_offset >= max_rows)
                                continue;
                            build_y_mask(&mip[0], shift_y_8, lfm);
                        }
                        break;
                    }
                    }
                }
                break;
            }
        }
        break;
    }
}
/* rows r0..r1-1 (mi rows within the SB, r0 even) of the V pass and H pass; buf points at pixel row
 * r0*8 of the SB */
void lf_plane_ss00_rows(const VP9_COMMON *cm,
                        uint8_t *buf,
                        int stride,
                        int mi_row,
                        LOOP_FILTER_MASK *lfm,
                        int r0,
                        int r1)
{
    struct
    {
        uint8_t *buf;
        int stride;
    } dsts = {buf, stride}, *dst = &dsts;
    uint8_t *const dst0 = dst->buf;
    int r;
    uint64_t mask_16x16 = lfm->left_y[TX_16X16] >> (r0 * 8);
    uint64_t mask_8x8 = lfm->left_y[TX_8X8] >> (r0 * 8);
    uint64_t mask_4x4 = lfm->left_y[TX_4X4] >> (r0 * 8);
    uint64_t mask_4x4_int = lfm->int_4x4_y >> (r0 * 8);
    for (r = r0; r < r1 && mi_row + r < cm->mi_rows; r += 2)
    {
        filter_selectively_vert_row2(0,
                                     dst->buf,
                                     dst->stride,
                                     (unsigned int)mask_16x16,
                                     (unsigned int)mask_8x8,
                                     (unsigned int)mask_4x4,
                                     (unsigned int)mask_4x4_int,
                                     lf_thr_table,
                                     &lfm->lfl_y[r << 3]);
        dst->buf += 16 * dst->stride;
        mask_16x16 >>= 16;
        mask_8x8 >>= 16;
        mask_4x4 >>= 16;
        mask_4x4_int >>= 16;
    }
    dst->buf = dst0;
    mask_16x16 = lfm->above_y[TX_16X16] >> (r0 * 8);
    mask_8x8 = lfm->above_y[TX_8X8] >> (r0 * 8);
    mask_4x4 = lfm->above_y[TX_4X4] >> (r0 * 8);
    mask_4x4_int = lfm->int_4x4_y >> (r0 * 8);
    for (r = r0; r < r1 && mi_row + r < cm->mi_rows; r++)
    {
        unsigned int mask_16x16_r;
        unsigned int mask_8x8_r;
        unsigned int mask_4x4_r;
        if (mi_row + r == 0)
        {
            mask_16x16_r = 0;
            mask_8x8_r = 0;
            mask_4x4_r = 0;
        }
        else
        {
            mask_16x16_r = mask_16x16 & 0xff;
            mask_8x8_r = mask_8x8 & 0xff;
            mask_4x4_r = mask_4x4 & 0xff;
        }
        filter_selectively_horiz(dst->buf,
                                 dst->stride,
                                 mask_16x16_r,
                                 mask_8x8_r,
                                 mask_4x4_r,
                                 mask_4x4_int & 0xff,
                                 lf_thr_table,
                                 &lfm->lfl_y[r << 3]);
        dst->buf += 8 * dst->stride;
        mask_16x16 >>= 8;
        mask_8x8 >>= 8;
        mask_4x4 >>= 8;
        mask_4x4_int >>= 8;
    }
}
void lf_plane_ss00(
    const VP9_COMMON *cm, uint8_t *buf, int stride, int mi_row, LOOP_FILTER_MASK *lfm)
{
    lf_plane_ss00_rows(cm, buf, stride, mi_row, lfm, 0, MI_BLOCK_SIZE);
}
void lf_plane_ss11(
    const VP9_COMMON *cm, uint8_t *buf, int stride, int mi_row, LOOP_FILTER_MASK *lfm)
{
    struct
    {
        uint8_t *buf;
        int stride;
    } dsts = {buf, stride}, *dst = &dsts;
    uint8_t *const dst0 = dst->buf;
    int r, c;
    uint8_t lfl_uv[16];
    uint16_t mask_16x16 = lfm->left_uv[TX_16X16];
    uint16_t mask_8x8 = lfm->left_uv[TX_8X8];
    uint16_t mask_4x4 = lfm->left_uv[TX_4X4];
    uint16_t mask_4x4_int = lfm->int_4x4_uv;
    memset(lfl_uv, 0, sizeof(lfl_uv));
    for (r = 0; r < MI_BLOCK_SIZE && mi_row + r < cm->mi_rows; r += 4)
    {
        for (c = 0; c < (MI_BLOCK_SIZE >> 1); c++)
        {
            lfl_uv[(r << 1) + c] = lfm->lfl_y[(r << 3) + (c << 1)];
            lfl_uv[((r + 2) << 1) + c] = lfm->lfl_y[((r + 2) << 3) + (c << 1)];
        }
        filter_selectively_vert_row2(1,
                                     dst->buf,
                                     dst->stride,
                                     (unsigned int)mask_16x16,
                                     (unsigned int)mask_8x8,
                                     (unsigned int)mask_4x4,
                                     (unsigned int)mask_4x4_int,
                                     lf_thr_table,
                                     &lfl_uv[r << 1]);
        dst->buf += 16 * dst->stride;
        mask_16x16 >>= 8;
        mask_8x8 >>= 8;
        mask_4x4 >>= 8;
        mask_4x4_int >>= 8;
    }
    dst->buf = dst0;
    mask_16x16 = lfm->above_uv[TX_16X16];
    mask_8x8 = lfm->above_uv[TX_8X8];
    mask_4x4 = lfm->above_uv[TX_4X4];
    mask_4x4_int = lfm->int_4x4_uv;
    for (r = 0; r < MI_BLOCK_SIZE && mi_row + r < cm->mi_rows; r += 2)
    {
        const int skip_border_4x4_r = mi_row + r == cm->mi_rows - 1;
        const unsigned int mask_4x4_int_r = skip_border_4x4_r ? 0 : (mask_4x4_int & 0xf);
        unsigned int mask_16x16_r;
        unsigned int mask_8x8_r;
        unsigned int mask_4x4_r;
        if (mi_row + r == 0)
        {
            mask_16x16_r = 0;
            mask_8x8_r = 0;
            mask_4x4_r = 0;
        }
        else
        {
            mask_16x16_r = mask_16x16 & 0xf;
            mask_8x8_r = mask_8x8 & 0xf;
            mask_4x4_r = mask_4x4 & 0xf;
        }
        filter_selectively_horiz(dst->buf,
                                 dst->stride,
                                 mask_16x16_r,
                                 mask_8x8_r,
                                 mask_4x4_r,
                                 mask_4x4_int_r,
                                 lf_thr_table,
                                 &lfl_uv[r << 1]);
        dst->buf += 8 * dst->stride;
        mask_16x16 >>= 4;
        mask_8x8 >>= 4;
        mask_4x4 >>= 4;
        mask_4x4_int >>= 4;
    }
}

void lf_build_sb(const LfCm *cm,
                 int mi_row,
                 int mi_col,
                 const LfMi *sb /* 8x8 grid, stride 8 */,
                 LOOP_FILTER_MASK *lfm)
{
    lf_setup_mask(cm, mi_row, mi_col, sb, 8, lfm);
    lf_adjust_mask(cm, mi_row, mi_col, lfm);
}
