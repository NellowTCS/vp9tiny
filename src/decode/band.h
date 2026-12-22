#ifndef VP9TINY_BAND_H
#define VP9TINY_BAND_H

#include <stdint.h>
#include <string.h>

#ifndef VP9_BAND_MI
#define VP9_BAND_MI 64
#endif

typedef struct
{
    uint8_t part[VP9_BAND_MI + 8];
    uint8_t skip[VP9_BAND_MI + 8];
    uint8_t tx[VP9_BAND_MI + 8];
    uint8_t seg_pred[VP9_BAND_MI + 8];
    uint8_t ref0[VP9_BAND_MI + 8];
    uint8_t ref1[VP9_BAND_MI + 8];
    uint8_t isinter[VP9_BAND_MI + 8];
    uint8_t pred_mode[VP9_BAND_MI + 8];
    uint8_t interp[VP9_BAND_MI + 8];
    uint8_t mode[2 * VP9_BAND_MI + 16];
    uint8_t nz[3][2 * VP9_BAND_MI + 16];
    int16_t mv0_row[VP9_BAND_MI + 8];
    int16_t mv0_col[VP9_BAND_MI + 8];
    int16_t mv1_row[VP9_BAND_MI + 8];
    int16_t mv1_col[VP9_BAND_MI + 8];
} RowBandCtx;

static inline void rowband_zero(RowBandCtx *c) { memset(c, 0, sizeof(*c)); }

typedef struct
{
    uint8_t part[8], skip[8], tx[8], seg_pred[8];
    uint8_t ref0[8], ref1[8], isinter[8], pred_mode[8], interp[8];
    uint8_t mode[16], nz[3][16];
    int16_t mv0_row[8], mv0_col[8], mv1_row[8], mv1_col[8];
} LeftCtx;

static inline void leftctx_zero(LeftCtx *c) { memset(c, 0, sizeof(*c)); }

#endif
