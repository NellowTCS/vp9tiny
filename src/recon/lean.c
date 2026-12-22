#include "recon.h"

#include "decode/partition.h"

#ifndef LEAN_MAXW
#define LEAN_MAXW 64
#endif
#if LEAN_MAXW > 64
#define LPAD 8
#else
#define LPAD 0 /* single SB column: no left neighbour, no left pad */
#endif
static uint8_t g_win[40 * (64 + LPAD)]; /* window rows -8..31 (luma half SB) */
static uint8_t g_mid[64];               /* unfiltered luma SB row 31 */
static uint8_t g_midpost[8 * 64];       /* filtered luma rows 24..31 (LF carry to bottom half) */
#define PW(p) ((p) ? LEAN_MAXW / 2 : LEAN_MAXW)
#define POFF(p) ((p) == 0 ? 0 : (p) == 1 ? LEAN_MAXW : LEAN_MAXW + LEAN_MAXW / 2)
static uint8_t g_above[2 * LEAN_MAXW]; /* unfiltered row above the current SB row, all planes */
static uint8_t
    g_ctop[8 * 2 * LEAN_MAXW]; /* filtered bottom 8 rows of the previous SB row (LF carry) */
#define CTOP(p, r, x) g_ctop[8 * POFF(p) + (r) * PW(p) + (x)]
#if LEAN_MAXW > 64
static uint8_t g_cleft[8 * 128]; /* filtered right 8 columns of the left SB (LF carry) */
static uint8_t g_lleft[128];     /* unfiltered right column of the left SB */
#define CLEFT(p, y, cc)                                                                            \
    g_cleft[(p) == 0 ? (y) * 8 + (cc) : (p) == 1 ? 512 + (y) * 8 + (cc) : 768 + (y) * 8 + (cc)]
#define LLEFT(p) (g_lleft + ((p) == 0 ? 0 : (p) == 1 ? 64 : 96))
#endif
typedef struct
{
    Bool b;
    uint8_t part[8], skip[8], tx[8], mode[16], nz[3][16];
    uint8_t l_part[8], l_skip[8], l_tx[8], l_mode[16], l_nz[3][16];
} Ckpt;
static void ck_save(Tile *t, Ckpt *k, int mc)
{
    k->b = t->b;
    for (int i = 0; i < 8; i++)
    {
        k->part[i] = t->band.part[mc + i];
        k->skip[i] = t->band.skip[mc + i];
        k->tx[i] = t->band.tx[mc + i];
        k->l_part[i] = t->left.part[i];
        k->l_skip[i] = t->left.skip[i];
        k->l_tx[i] = t->left.tx[i];
    }
    for (int i = 0; i < 16; i++)
    {
        k->mode[i] = t->band.mode[2 * mc + i];
        k->l_mode[i] = t->left.mode[i];
    }
    for (int p = 0; p < 3; p++)
        for (int i = 0; i < 16; i++)
        {
            k->nz[p][i] = t->band.nz[p][((mc * 2) >> (p > 0)) + i];
            k->l_nz[p][i] = t->left.nz[p][i];
        }
}
static void ck_restore(Tile *t, const Ckpt *k, int mc)
{
    t->b = k->b;
    for (int i = 0; i < 8; i++)
    {
        t->band.part[mc + i] = k->part[i];
        t->band.skip[mc + i] = k->skip[i];
        t->band.tx[mc + i] = k->tx[i];
        t->left.part[i] = k->l_part[i];
        t->left.skip[i] = k->l_skip[i];
        t->left.tx[i] = k->l_tx[i];
    }
    for (int i = 0; i < 16; i++)
    {
        t->band.mode[2 * mc + i] = k->mode[i];
        t->left.mode[i] = k->l_mode[i];
    }
    for (int p = 0; p < 3; p++)
        for (int i = 0; i < 16; i++)
        {
            t->band.nz[p][((mc * 2) >> (p > 0)) + i] = k->nz[p][i];
            t->left.nz[p][i] = k->l_nz[p][i];
        }
}
void lean_run(Tile *t, const vp9_header *h, vp9_sink sink, void *su)
{
    static LOOP_FILTER_MASK lfm;
    static Ckpt ck;
    LfCm cm = {(int)h->mi_rows, (int)h->mi_cols};
    int scale = 1 << (h->lf_level >> 5);
    for (int sg = 0; sg < 8; sg++)
    {
        int l = h->lf_level;
        if (h->seg_enabled && (h->seg_feat[sg] & 2))
        {
            int d = h->seg_data[sg][1];
            l = h->seg_abs ? d : h->lf_level + d;
            l = l < 0 ? 0 : l > 63 ? 63 : l;
        }
        if (h->lf_delta_enabled)
        {
            l += h->lf_ref[0] * scale;
            l = l < 0 ? 0 : l > 63 ? 63 : l;
        }
        t->lf_lvl[sg] = l;
    }
    if (h->lf_level)
        lf_init_thresholds(h->lf_sharp);
    t->lean = 1;
    int aw = (int)(h->mi_cols * 8), ah = (int)(h->mi_rows * 8);
    for (uint32_t mr = 0; mr < h->mi_rows; mr += 8)
    {
        for (int i = 0; i < 8; i++)
        {
            t->left.part[i] = t->left.skip[i] = t->left.tx[i] = 0;
            t->left.seg_pred[i] = 0;
            t->left.ref0[i] = t->left.ref1[i] = t->left.isinter[i] = 0;
            t->left.pred_mode[i] = SWITCHABLE_FILTERS;
            t->left.interp[i] = SWITCHABLE_FILTERS;
            t->left.mv0_row[i] = t->left.mv0_col[i] = 0;
            t->left.mv1_row[i] = t->left.mv1_col[i] = 0;
        }
        for (int i = 0; i < 16; i++)
            t->left.mode[i] = 0;
        for (int p2 = 0; p2 < 3; p2++)
            for (int i = 0; i < 16; i++)
                t->left.nz[p2][i] = 0;
        for (int i = 0; i < 3; i++)
            t->corner = 0;
        uint8_t corner_next[3] = {0, 0, 0}, corner_cur[3] = {0, 0, 0};
        for (uint32_t mc = 0; mc < h->mi_cols; mc += 8)
        {
            ck_save(t, &ck, (int)mc);
            for (int i = 0; i < 64; i++)
            {
                t->sbmi[i].sb_type = 0;
                t->sbmi[i].tx_size = 0;
                t->sbmi[i].skip_inter = 0;
                t->sbmi[i].level = 0;
            }
            int bot = (int)mr + 4 < (int)h->mi_rows; /* luma bottom half exists */
            uint8_t corner_bot = 0;
            for (int q = 0; q < 4; q++)
            { /* 0: Y rows 0-31, 1: Y rows 32-63, 2: U, 3: V */
                int p = q < 2 ? 0 : q - 1;
                if (q == 1 && !bot)
                    continue;
                int ss = p > 0, sbw = 64 >> ss, ws = sbw + LPAD, roff = (q == 1) ? 32 : 0;
                int sbx = (int)((mc * 8) >> ss), sby0 = (int)((mr * 8) >> ss), sby = sby0 + roff;
                uint8_t *org = g_win + 8 * ws + LPAD;
                if (q)
                    ck_restore(t, &ck, (int)mc);
                t->pass = p;
                t->win = org;
                t->wstride = ws;
                t->sbx = sbx;
                t->sby = sby;
                t->y0 = sby;
                t->y1 = sby + 32;
                if (roff)
                {
                    t->above_line = g_mid;
                    t->above_x0 = sbx;
                    t->corner = corner_bot;
                }
                else
                {
                    t->above_line = g_above + POFF(p);
                    t->above_x0 = 0;
                    t->corner = corner_cur[p];
                }
#if LEAN_MAXW > 64
                t->left_line = LLEFT(p) + roff;
                if (q == 0)
                    corner_bot = LLEFT(0)[31];
#else
                t->left_line = 0;
#endif
                decode_partition(t, mr, mc, 3);
                if (q == 0 && h->lf_level)
                    lf_build_sb(&cm, (int)mr, (int)mc, t->sbmi, &lfm);
                int xclip = (aw >> ss) - sbx;
                if (xclip > sbw)
                    xclip = sbw;
                int yclip = (ah >> ss) - sby;
                if (yclip > 32)
                    yclip = 32;
                if (q == 0)
                    for (int x = 0; x < 64; x++)
                        g_mid[x] = org[31 * ws + x]; /* unfiltered SB row 31 */
                if (roff || p || !bot)
                { /* pass holding SB row 63 / chroma row 31 (or last luma pass) */
                    corner_next[p] = (g_above + POFF(p))[sbx + sbw - 1];
                    for (int x = 0; x < sbw; x++)
                        (g_above + POFF(p))[sbx + x] = org[31 * ws + x];
                }
#if LEAN_MAXW > 64
                for (int y = 0; y < 32; y++)
                    LLEFT(p)
                [roff + y] = org[y * ws + sbw - 1];
#endif
                int ydone = yclip;
                if (h->lf_level)
                {
                    if (roff)
                        for (int r = 0; r < 8; r++)
                            for (int x = 0; x < sbw; x++)
                                org[(r - 8) * ws + x] = g_midpost[r * 64 + x];
                    else if (sby > 0)
                        for (int r = 0; r < 8; r++)
                            for (int x = 0; x < sbw; x++)
                                org[(r - 8) * ws + x] = CTOP(p, r, sbx + x);
#if LEAN_MAXW > 64
                    if (sbx > 0)
                        for (int y = 0; y < 32; y++)
                            for (int cc = 0; cc < 8; cc++)
                                org[y * ws + cc - 8] = CLEFT(p, roff + y, cc);
#endif
                    if (p == 0)
                        lf_plane_ss00_rows(&cm, org, ws, (int)mr, &lfm, roff ? 4 : 0, roff ? 8 : 4);
                    else
                        lf_plane_ss11(&cm, org, ws, (int)mr, &lfm);
                    if (q == 0 && bot)
                    {
                        for (int r = 0; r < 8; r++)
                            for (int x = 0; x < 64; x++)
                                g_midpost[r * 64 + x] = org[(24 + r) * ws + x];
                        if (ydone > 25)
                            ydone = 25;
                    }
                    if (roff || p)
                    {
                        for (int r = 0; r < 8; r++)
                            for (int x = 0; x < sbw; x++)
                                CTOP(p, r, sbx + x) = org[(24 + r) * ws + x];
#if LEAN_MAXW > 64
                        if (sbx > 0)
                            for (int r = 0; r < 8; r++)
                                for (int cc = 0; cc < 8; cc++)
                                    CTOP(p, r, sbx - 8 + cc) = org[(24 + r) * ws + cc - 8];
#endif
                    }
#if LEAN_MAXW > 64
                    for (int y = 0; y < 32; y++)
                        for (int cc = 0; cc < 8; cc++)
                            CLEFT(p, roff + y, cc) = org[y * ws + sbw - 8 + cc];
                    if (roff)
                        for (int r = 0; r < 8; r++)
                            for (int cc = 0; cc < 8; cc++)
                                CLEFT(0, 24 + r, cc) = org[(r - 8) * ws + sbw - 8 +
                                                           cc]; /* y=32 H edge changed rows 25..31
                                                                   of this SB's right cols */
                    if (sbx > 0 && yclip > 0)
                        sink(su, p, sbx - 7, sby, 7, yclip, org - 7, ws);
#endif
                    if (roff)
                    {
                        if (xclip > 0 && yclip > 0)
                            sink(su, p, sbx, sby - 7, xclip, 7 + yclip, org - 7 * ws, ws);
                        continue;
                    }
                    if (sby > 0 && xclip > 0)
                        sink(su, p, sbx, sby - 7, xclip, 7, org - 7 * ws, ws);
                }
                if (xclip > 0 && ydone > 0)
                    sink(su, p, sbx, sby, xclip, ydone, org, ws);
            }
            for (int p = 0; p < 3; p++)
                corner_cur[p] = corner_next[p];
        }
    }
}
