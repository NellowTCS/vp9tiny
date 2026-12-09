#ifndef LF_H
#define LF_H
#include <stdint.h>
typedef struct
{
    int mi_rows, mi_cols;
} LfCm;
typedef struct
{
    uint8_t sb_type, tx_size, skip_inter, level;
} LfMi;
typedef struct
{
    uint64_t left_y[4], above_y[4], int_4x4_y;
    uint16_t left_uv[4], above_uv[4], int_4x4_uv;
    uint8_t lfl_y[64];
} LOOP_FILTER_MASK;
void lf_init_thresholds(int sharp);
void lf_build_sb(const LfCm *cm, int mi_row, int mi_col, const LfMi *sb, LOOP_FILTER_MASK *lfm);
void lf_plane_ss00_rows(
    const LfCm *cm, uint8_t *buf, int stride, int mi_row, LOOP_FILTER_MASK *lfm, int r0, int r1);
void lf_plane_ss00(const LfCm *cm, uint8_t *buf, int stride, int mi_row, LOOP_FILTER_MASK *lfm);
void lf_plane_ss11(const LfCm *cm, uint8_t *buf, int stride, int mi_row, LOOP_FILTER_MASK *lfm);
#endif
