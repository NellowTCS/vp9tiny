#ifndef VP9TINY_INTERNAL_TYPES_H
#define VP9TINY_INTERNAL_TYPES_H

#include "vp9tiny.h"
#include "bits/bits.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#ifdef VP9_TRACE
#include <stdio.h>
#endif

/* VP9 enums shared by the frame and decode modules (values are normative) */
enum { INTRA_FRAME = 0, LAST_FRAME = 1, GOLDEN_FRAME = 2, ALTREF_FRAME = 3 };
enum { SINGLE_REFERENCE = 0, COMPOUND_REFERENCE = 1, REFERENCE_MODE_SELECT = 2 };
enum { EIGHTTAP = 0, EIGHTTAP_SMOOTH = 1, EIGHTTAP_SHARP = 2, BILINEAR = 3, SWITCHABLE = 4 };
#define SWITCHABLE_FILTERS 3

#ifdef VP9_RECON
#include "lf.h"
#endif

/* Band width in MI units (compile-time). */
#ifndef VP9_BAND_MI
#ifdef LEAN_MAXW
#define VP9_BAND_MI (LEAN_MAXW / 8)
#else
#define VP9_BAND_MI 64
#endif
#endif

#include "decode/band.h"

/* probabilities for the current frame */
typedef struct
{
    /* coef: [tx][plane_type][ref_type][band][ctx][3] */
    uint8_t coef[4][2][2][6][6][3];
    uint8_t skip[3];
    uint8_t tx8[2][1], tx16[2][2], tx32[2][3];
    /* inter (profile 0) */
    uint8_t inter_mode[7][3];
    uint8_t interp_filter[4][2];
    uint8_t is_inter[4];
    uint8_t comp_mode[5];
    uint8_t single_ref[5][2];
    uint8_t comp_ref[5];
    uint8_t y_mode[4][9];
    uint8_t uv_mode[10][9];
    uint8_t partition[16][3];
    /* mv (nmv_context) */
    uint8_t mv_joint[3];
    uint8_t mv_sign[2];
    uint8_t mv_class[2][10];
    uint8_t mv_class0_bit[2];
    uint8_t mv_bits[2][10];
    uint8_t mv_class0_fr[2][2][3];
    uint8_t mv_fr[2][3];
    uint8_t mv_class0_hp[2];
    uint8_t mv_hp[2];
} Probs;

typedef struct { int16_t row, col; } MV;


typedef struct
{
    Bool b;
    const vp9_header *h;
    const Probs *p;
    int tx_mode;
    uint32_t mi_col0, mi_row0; /* tile/band origin in frame MI units */
    uint32_t frame_mi_cols, frame_mi_rows;
    RowBandCtx band; /* above-row context for one band (O(S) RAM) */
    LeftCtx left;    /* left-column context for current SB row */
    int16_t coef[1024];
    vp9_stats st; /* token levels (signed); context derived from them, no separate token cache */
#ifdef VP9_RECON
    vp9_recon *rc;
    int16_t dq[8][2][2];
    int pass; /* -1: all planes (frame-buffer mode); 0..2: only this plane (lean mode) */
    uint8_t *win;
    int wstride, sbx,
        sby; /* lean: current plane window (SB origin pointer) and SB origin in plane coords */
    uint8_t *above_line, *left_line, corner; /* lean: unfiltered edge lines for current plane */
    int lean, y0, y1, above_x0; /* lean: active plane-row range [y0,y1) for recon; above_line is
                                   indexed x-above_x0 */
    LfMi sbmi[64];
    int lf_lvl[8];
#endif
} Tile;

#endif
