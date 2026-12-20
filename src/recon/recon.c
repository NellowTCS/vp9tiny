/* Reconstruction glue
   Prediction/transform kernels come from libvpx's vpx_dsp C code (bit-exact).
*/

#include "recon.h"

#include "tables.h"

typedef void (*pred_fn)(uint8_t *dst, ptrdiff_t stride, const uint8_t *above, const uint8_t *left);
#define DECL_PRED(n)                                                                               \
    void vpx_##n##_predictor_4x4_c(uint8_t *, ptrdiff_t, const uint8_t *, const uint8_t *);        \
    void vpx_##n##_predictor_8x8_c(uint8_t *, ptrdiff_t, const uint8_t *, const uint8_t *);        \
    void vpx_##n##_predictor_16x16_c(uint8_t *, ptrdiff_t, const uint8_t *, const uint8_t *);      \
    void vpx_##n##_predictor_32x32_c(uint8_t *, ptrdiff_t, const uint8_t *, const uint8_t *);
DECL_PRED(v)
DECL_PRED(h)
DECL_PRED(d45)
DECL_PRED(d135)
DECL_PRED(d117) DECL_PRED(d153) DECL_PRED(d207) DECL_PRED(d63) DECL_PRED(tm) DECL_PRED(dc)
    DECL_PRED(dc_top) DECL_PRED(dc_left) DECL_PRED(dc_128)
#define ROW(n)                                                                                     \
    {                                                                                              \
        vpx_##n##_predictor_4x4_c, vpx_##n##_predictor_8x8_c, vpx_##n##_predictor_16x16_c,         \
            vpx_##n##_predictor_32x32_c                                                            \
    }
        static const pred_fn PRED[10][4] = {{0, 0, 0, 0},
                                            ROW(v),
                                            ROW(h),
                                            ROW(d45),
                                            ROW(d135),
                                            ROW(d117),
                                            ROW(d153),
                                            ROW(d207),
                                            ROW(d63),
                                            ROW(tm)};
static const pred_fn DCPRED[2][2][4] = {{ROW(dc_128), ROW(dc_top)},
                                        {ROW(dc_left), ROW(dc)}}; /* [have_left][have_top] */
void vp9_iht4x4_add(int tx_type, const int16_t *input, uint8_t *dest, int stride, int eob);
void vp9_iht8x8_add(int tx_type, const int16_t *input, uint8_t *dest, int stride, int eob);
void vp9_iht16x16_add(int tx_type, const int16_t *input, uint8_t *dest, int stride, int eob);
void vp9_idct32x32_add(const int16_t *input, uint8_t *dest, int stride, int eob);
void vp9_iwht4x4_add(const int16_t *input, uint8_t *dest, int stride, int eob);

enum
{
    NEED_LEFT = 2,
    NEED_ABOVE = 4,
    NEED_AR = 8
};
static const uint8_t EXTEND_MODES[10] = {NEED_ABOVE | NEED_LEFT,
                                         NEED_ABOVE,
                                         NEED_LEFT,
                                         NEED_AR,
                                         NEED_LEFT | NEED_ABOVE,
                                         NEED_LEFT | NEED_ABOVE,
                                         NEED_LEFT | NEED_ABOVE,
                                         NEED_LEFT,
                                         NEED_AR,
                                         NEED_LEFT | NEED_ABOVE};

static inline uint8_t get_px(Tile *t, int pl, int x, int y)
{
    if (!t->lean)
        return t->rc->pl[pl][y * t->rc->stride[pl] + x];
    int xr = x - t->sbx, yr = y - t->sby;
    if (yr >= 0 && xr >= 0)
        return t->win[yr * t->wstride + xr];
    if (yr < 0 && xr >= 0)
        return t->above_line[x - t->above_x0];
    if (xr < 0 && yr >= 0)
        return t->left_line[yr];
    return t->corner;
}

static inline uint8_t *dst_ptr(Tile *t, int pl, int x, int y)
{
    return t->lean ? t->win + (y - t->sby) * t->wstride + (x - t->sbx)
                   : t->rc->pl[pl] + y * t->rc->stride[pl] + x;
}

static inline int dst_stride(Tile *t, int pl)
{
    return t->lean ? t->wstride : t->rc->stride[pl];
}

void recon_predict(Tile *t,
                   int pl,
                   int tx,
                   int row,
                   int col,
                   int n4w,
                   uint32_t mr,
                   uint32_t mc,
                   int bs,
                   const int *bmi,
                   int ymode,
                   int uvmode,
                   int has_above,
                   int has_left,
                   int right_ext,
                   int bottom_ext)
{
    int ss = pl > 0;
    int px = (int)((mc * 8) >> ss) + col * 4, py = (int)((mr * 8) >> ss) + row * 4;
    if (t->lean && (py < t->y0 || py >= t->y1))
        return;
    uint8_t *dst = dst_ptr(t, pl, px, py);
    int stride = dst_stride(t, pl);
    int mode = pl ? uvmode : (bs < 3 ? bmi[(row & 1) * 2 + (col & 1)] : ymode);
    int have_top = row > 0 || has_above, have_left = col > 0 || has_left,
        have_right = (col + (1 << tx)) < n4w;
    int fw = (int)(((t->h->mi_cols * 8)) >> ss), fh = (int)((t->h->mi_rows * 8) >> ss);
    int bsz = 4 << tx, i;
    uint8_t left_col[32], above_data[64 + 16], *above_row = above_data + 16;
    int need = EXTEND_MODES[mode];
#define ABV(j) get_px(t, pl, px + (j), py - 1)
    if (need & NEED_LEFT)
    {
        if (have_left)
        {
            if (bottom_ext && py + bsz > fh)
            {
                int ext = fh - py;
                for (i = 0; i < ext; i++)
                    left_col[i] = get_px(t, pl, px - 1, py + i);
                for (; i < bsz; i++)
                    left_col[i] = get_px(t, pl, px - 1, py + ext - 1);
            }
            else
                for (i = 0; i < bsz; i++)
                    left_col[i] = get_px(t, pl, px - 1, py + i);
        }
        else
            memset(left_col, 129, (size_t)bsz);
    }
    if (need & NEED_ABOVE)
    {
        if (have_top)
        {
            if (right_ext)
            {
                if (px + bsz <= fw)
                    for (i = 0; i < bsz; i++)
                        above_row[i] = ABV(i);
                else if (px <= fw)
                {
                    int r = fw - px;
                    for (i = 0; i < r; i++)
                        above_row[i] = ABV(i);
                    memset(above_row + r, above_row[r - 1], (size_t)(px + bsz - fw));
                }
            }
            else
                for (i = 0; i < bsz; i++)
                    above_row[i] = ABV(i);
            above_row[-1] = have_left ? ABV(-1) : 129;
        }
        else
        {
            memset(above_row, 127, (size_t)bsz);
            above_row[-1] = 127;
        }
    }
    if (need & NEED_AR)
    {
        if (have_top)
        {
            if (right_ext)
            {
                if (px + 2 * bsz <= fw)
                {
                    if (have_right && bsz == 4)
                        for (i = 0; i < 2 * bsz; i++)
                            above_row[i] = ABV(i);
                    else
                    {
                        for (i = 0; i < bsz; i++)
                            above_row[i] = ABV(i);
                        memset(above_row + bsz, above_row[bsz - 1], (size_t)bsz);
                    }
                }
                else if (px + bsz <= fw)
                {
                    int r = fw - px;
                    if (have_right && bsz == 4)
                    {
                        for (i = 0; i < r; i++)
                            above_row[i] = ABV(i);
                        memset(above_row + r, above_row[r - 1], (size_t)(px + 2 * bsz - fw));
                    }
                    else
                    {
                        for (i = 0; i < bsz; i++)
                            above_row[i] = ABV(i);
                        memset(above_row + bsz, above_row[bsz - 1], (size_t)bsz);
                    }
                }
                else if (px <= fw)
                {
                    int r = fw - px;
                    for (i = 0; i < r; i++)
                        above_row[i] = ABV(i);
                    memset(above_row + r, above_row[r - 1], (size_t)(px + 2 * bsz - fw));
                }
                above_row[-1] = have_left ? ABV(-1) : 129;
            }
            else
            {
                for (i = 0; i < bsz; i++)
                    above_row[i] = ABV(i);
                if (bsz == 4 && have_right)
                    for (i = 0; i < bsz; i++)
                        above_row[bsz + i] = ABV(bsz + i);
                else
                    memset(above_row + bsz, above_row[bsz - 1], (size_t)bsz);
                above_row[-1] = have_left ? ABV(-1) : 129;
            }
        }
        else
        {
            memset(above_row, 127, (size_t)(bsz * 2));
            above_row[-1] = 127;
        }
    }
#undef ABV
    if (mode == 0)
        DCPRED[have_left][have_top][tx](dst, stride, above_row, left_col);
    else
        PRED[mode][tx](dst, stride, above_row, left_col);
}

void recon_residual(Tile *t,
                    int pl,
                    int tx,
                    int ttype,
                    int row,
                    int col,
                    uint32_t mr,
                    uint32_t mc,
                    uint32_t eob,
                    int seg)
{
    int ss = pl > 0;
    int px = (int)((mc * 8) >> ss) + col * 4, py = (int)((mr * 8) >> ss) + row * 4;
    if (t->lean && (py < t->y0 || py >= t->y1))
    {
        memset(t->coef, 0, sizeof(int16_t) * (size_t)(16 << (tx << 1)));
        return;
    }
    uint8_t *dst = dst_ptr(t, pl, px, py);
    int stride = dst_stride(t, pl);
    {
        int n2 = 16 << (tx << 1), shift = tx == 3, dcq = t->dq[seg][pl > 0][0],
            acq = t->dq[seg][pl > 0][1];
        for (int i = 0; i < n2; i++)
        {
            int l = t->coef[i];
            if (l)
            {
                int m = ((l < 0 ? -l : l) * (i ? acq : dcq)) >> shift;
                t->coef[i] = (int16_t)(l < 0 ? -m : m);
            }
        }
    }
    if (t->h->lossless)
        vp9_iwht4x4_add(t->coef, dst, stride, (int)eob);
    else
        switch (tx)
        {
        case 0:
            vp9_iht4x4_add(ttype, t->coef, dst, stride, (int)eob);
            break;
        case 1:
            vp9_iht8x8_add(ttype, t->coef, dst, stride, (int)eob);
            break;
        case 2:
            vp9_iht16x16_add(ttype, t->coef, dst, stride, (int)eob);
            break;
        default:
            vp9_idct32x32_add(t->coef, dst, stride, (int)eob);
            break;
        }
    memset(t->coef, 0, sizeof(int16_t) * (size_t)(16 << (tx << 1)));
}
