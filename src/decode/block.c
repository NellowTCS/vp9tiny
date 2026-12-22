#include "block.h"

#include "ctx.h"
#include "decode_tables.h"
#include "mv.h"
#include "tables.h"
#include "tokens.h"
#ifdef VP9_RECON
#include "recon/recon.h"
#endif

static int read_mode(Tile *t, int a, int l, int bs)
{
    const vp9_header *h = t->h;
    if (h->key || h->intra_only)
        return read_tree(&t->b, INTRA_TREE, &KF_Y_MODE_PROB[(a * 10 + l) * 9]);
    /* inter frame intra-coded block: context is the block size group only */
    return read_tree(&t->b, INTRA_TREE, t->p->y_mode[BS_GROUP[bs]]);
}

void decode_block(Tile *t, uint32_t mr, uint32_t mc, int bs)
{
    const vp9_header *h = t->h;
    int w4 = W4[bs], h4 = H4[bs];
    int bw8 = w4 / 2 > 1 ? w4 / 2 : 1, bh8 = h4 / 2 > 1 ? h4 / 2 : 1;
    int mrl = (int)(mr & 7), mcl = (int)mc, i;
    int has_above = mr > 0, has_left = mc > 0;
    int seg = 0;
    if (h->seg_enabled)
    {
        int inter_frame0 = !h->intra_only && !h->key;
        if (!h->seg_update_map)
            seg = 0; /* last frame's map; zero after error-resilient reset */
        else if (inter_frame0 && h->seg_temporal)
        {
            int pctx = (has_above ? t->band.seg_pred[mcl] : 0) + (has_left ? t->left.seg_pred[mrl] : 0);
            int predicted = bool_read(&t->b, h->seg_pred_prob[pctx]);
            /* predicted segment id comes from the previous frame's map, which an
               error-resilient frame resets to zero (non-error-resilient streams
               need that map, not yet retained) */
            seg = predicted ? 0 : read_tree(&t->b, SEG_TREE, h->seg_tree);
            for (int x = 0; x < bw8; x++)
                t->band.seg_pred[mcl + x] = (uint8_t)predicted;
            for (int y = 0; y < bh8; y++)
                t->left.seg_pred[(mrl + y) & 7] = (uint8_t)predicted;
        }
        else
            seg = read_tree(&t->b, SEG_TREE, h->seg_tree);
    }
    int skip;
    if (h->seg_skip[seg] && h->seg_enabled)
        skip = 1;
    else
    {
        int c = (has_above ? t->band.skip[mcl] : 0) + (has_left ? t->left.skip[mrl] : 0);
        skip = bool_read(&t->b, t->p->skip[c]);
    }

    int inter_frame = !h->intra_only && !h->key;
    int is_inter = 0;
    if (inter_frame)
    {
        if (h->seg_enabled && (h->seg_feat[seg] & 4))
            is_inter = h->seg_data[seg][2] != INTRA_FRAME;
        else
            is_inter = bool_read(&t->b, t->p->is_inter[get_intra_inter_context(t, mr, mc)]);
    }
    int maxtx = MAXTX[bs], tx;
    if (t->tx_mode == 4 && bs >= 3 && (!skip || !is_inter))
    {
        int a = (has_above && !t->band.skip[mcl]) ? t->band.tx[mcl] : maxtx;
        int l = (has_left && !t->left.skip[mrl]) ? t->left.tx[mrl] : maxtx;
        int a2 = !has_above ? l : a, l2 = !has_left ? a : l;
        int ctx = (a2 + l2) > maxtx;
        uint8_t pr[3] = {0, 0, 0};
        if (maxtx == 1)
            pr[0] = t->p->tx8[ctx][0];
        else if (maxtx == 2)
        {
            pr[0] = t->p->tx16[ctx][0];
            pr[1] = t->p->tx16[ctx][1];
        }
        else
        {
            pr[0] = t->p->tx32[ctx][0];
            pr[1] = t->p->tx32[ctx][1];
            pr[2] = t->p->tx32[ctx][2];
        }
        tx = bool_read(&t->b, pr[0]);
        if (tx && maxtx >= 2)
        {
            tx += bool_read(&t->b, pr[1]);
            if (tx != 1 && maxtx >= 3)
                tx += bool_read(&t->b, pr[2]);
        }
    }
    else
        tx = maxtx < TXMODE_MAX[t->tx_mode] ? maxtx : TXMODE_MAX[t->tx_mode];

    int ref[2] = {0, 0};
    int interp = SWITCHABLE_FILTERS;
    MV mv[2] = {{0, 0}, {0, 0}};
    int ymode = DC_PRED;
    int bmi[4] = {DC_PRED, DC_PRED, DC_PRED, DC_PRED};
    int uvmode = DC_PRED;
    if (is_inter)
    {
        int fixed = LAST_FRAME, var[2] = {GOLDEN_FRAME, ALTREF_FRAME};
        int compound = 0;
        compound_refs(h, &fixed, var);
        if (h->seg_enabled && (h->seg_feat[seg] & 4))
            ref[0] = h->seg_data[seg][2];
        else
        {
            if (h->refmode == COMPOUND_REFERENCE)
                compound = 1;
            else if (h->refmode == REFERENCE_MODE_SELECT)
                compound = bool_read(&t->b, t->p->comp_mode[get_reference_mode_context(t, mr, mc, fixed)]);
            if (compound)
            {
                int idx = ref_sign_bias(h, fixed);
                int bit = bool_read(&t->b, t->p->comp_ref[get_comp_ref_context(t, mr, mc, fixed, var)]);
                ref[idx] = fixed;
                ref[!idx] = var[bit];
            }
            else
            {
                int bit0 = bool_read(&t->b, t->p->single_ref[get_single_ref_p1_context(t, mr, mc)][0]);
                if (bit0)
                {
                    int bit1 = bool_read(&t->b, t->p->single_ref[get_single_ref_p2_context(t, mr, mc)][1]);
                    ref[0] = bit1 ? ALTREF_FRAME : GOLDEN_FRAME;
                }
                else
                    ref[0] = LAST_FRAME;
            }
        }

        int mode_ctx = get_mode_context(t, mr, mc, bs);
        if (h->seg_skip[seg] && h->seg_enabled)
            ymode = ZEROMV;
        else if (bs >= 3)
            ymode = read_tree(&t->b, INTER_MODE_TREE, t->p->inter_mode[mode_ctx]) + NEARESTMV;

        if (h->interpolation_filter == SWITCHABLE)
            interp = read_tree(&t->b, INTERP_FILTER_TREE,
                               t->p->interp_filter[get_interp_context(t, mr, mc)]);
        else
            interp = h->interpolation_filter;

        if (!(h->seg_skip[seg] && h->seg_enabled) && bs >= 3)
        {
            for (int ri = 0; ri <= compound; ri++)
            {
                MV list[2];
                int count = find_mv_refs(t, mr, mc, bs, ref[ri], ymode, list);
                if (ymode == NEARESTMV)
                    mv[ri] = list[0];
                else if (ymode == NEARMV)
                    mv[ri] = list[count - 1];
                else if (ymode == ZEROMV)
                    mv[ri].row = mv[ri].col = 0;
                else
                {
                    MV refmv = list[0];
                    lower_mv_precision(&refmv, h->allow_high_precision_mv);
#ifdef VP9_TRACE
                    fprintf(stderr, "RMV %d %d ref=%d mv=%d,%d n=%d\n",
                            (int)(mr + t->mi_row0), (int)(mc + t->mi_col0), ref[ri], refmv.row,
                            refmv.col, count);
#endif
                    mv[ri] = read_mv(&t->b, t->p, &refmv, h->allow_high_precision_mv);
                }
            }
        }
        else if (!(h->seg_skip[seg] && h->seg_enabled))
        {
            /* sub-8x8: one mode per 4x4 sub block, MV refs from earlier sub blocks */
            MV bmi_mv[4][2], best_sub[2] = {{0, 0}, {0, 0}}, best_ref[2] = {{0, 0}, {0, 0}};
            int got_new = 0;
            memset(bmi_mv, 0, sizeof(bmi_mv));
            for (int idy = 0; idy < 2; idy += h4)
                for (int idx = 0; idx < 2; idx += w4)
                {
                    int j = idy * 2 + idx;
                    int sm = read_tree(&t->b, INTER_MODE_TREE, t->p->inter_mode[mode_ctx]) + NEARESTMV;
                    for (int ri = 0; ri <= compound; ri++)
                    {
                        if (sm == NEARESTMV || sm == NEARMV)
                            best_sub[ri] = append_sub8x8_mvs(t, mr, mc, bs, ref[ri], ri, sm, j, bmi_mv);
                        else if (sm == NEWMV && !got_new)
                        {
                            MV list[2];
                            find_mv_refs(t, mr, mc, bs, ref[ri], NEWMV, list);
                            lower_mv_precision(&list[0], h->allow_high_precision_mv);
                            best_ref[ri] = list[0];
                        }
                    }
                    if (sm == NEWMV)
                        got_new = 1;
                    for (int ri = 0; ri <= compound; ri++)
                    {
                        if (sm == NEARESTMV || sm == NEARMV)
                            bmi_mv[j][ri] = best_sub[ri];
                        else if (sm == ZEROMV)
                            bmi_mv[j][ri].row = bmi_mv[j][ri].col = 0;
                        else
                            bmi_mv[j][ri] = read_mv(&t->b, t->p, &best_ref[ri],
                                                    h->allow_high_precision_mv);
                    }
                    if (h4 == 2)
                    {
                        bmi_mv[j + 2][0] = bmi_mv[j][0];
                        bmi_mv[j + 2][1] = bmi_mv[j][1];
                    }
                    if (w4 == 2)
                    {
                        bmi_mv[j + 1][0] = bmi_mv[j][0];
                        bmi_mv[j + 1][1] = bmi_mv[j][1];
                    }
                    ymode = sm;
                }
            mv[0] = bmi_mv[3][0];
            mv[1] = bmi_mv[3][1];
        }
        else
            ymode = ZEROMV;
    }
    else
    {
        if (bs >= 3)
        {
            int m = read_mode(t, t->band.mode[2 * mcl], t->left.mode[2 * mrl], bs);
            bmi[0] = bmi[1] = bmi[2] = bmi[3] = m;
        }
        else
        {
            int aa0 = t->band.mode[2 * mcl], aa1 = t->band.mode[2 * mcl + 1], ll0 = t->left.mode[2 * mrl],
                ll1 = t->left.mode[2 * mrl + 1];
            if (bs == 0)
            {
                bmi[0] = read_mode(t, aa0, ll0, bs);
                bmi[1] = read_mode(t, aa1, bmi[0], bs);
                bmi[2] = read_mode(t, bmi[0], ll1, bs);
                bmi[3] = read_mode(t, bmi[1], bmi[2], bs);
            }
            else if (bs == 1)
            {
                int m0 = read_mode(t, aa0, ll0, bs), m1 = read_mode(t, aa1, m0, bs);
                bmi[0] = bmi[2] = m0;
                bmi[1] = bmi[3] = m1;
            }
            else
            {
                int m0 = read_mode(t, aa0, ll0, bs), m2 = read_mode(t, m0, ll1, bs);
                bmi[0] = bmi[1] = m0;
                bmi[2] = bmi[3] = m2;
            }
        }
        ymode = bmi[3];
        if (h->key || h->intra_only)
            uvmode = read_tree(&t->b, INTRA_TREE, &KF_UV_MODE_PROB[ymode * 9]);
        else
            uvmode = read_tree(&t->b, INTRA_TREE, t->p->uv_mode[ymode]);
    }
    (void)uvmode;
#ifdef VP9_TRACE
    fprintf(stderr,
            "MI %d %d bs=%d inter=%d ref=%d,%d mode=%d mv0=%d,%d mv1=%d,%d interp=%d skip=%d tx=%d seg=%d\n",
            (int)(mr + t->mi_row0), (int)(mc + t->mi_col0), bs, is_inter, ref[0],
            is_inter ? ref[1] : -1, ymode, mv[0].row, mv[0].col, mv[1].row, mv[1].col, interp,
            skip, tx, seg);
#endif
    t->st.blocks++;
#ifdef VP9_RECON
    if (t->lean)
        for (int y = 0; y < bh8; y++)
            for (int x = 0; x < bw8; x++)
            {
                int ry = (int)(mr & 7) + y, rx = (int)(mc & 7) + x;
                if (ry < 8 && rx < 8 && mr + y < h->mi_rows && mc + x < h->mi_cols)
                {
                    LfMi *m = &t->sbmi[ry * 8 + rx];
                    m->sb_type = (uint8_t)bs;
                    m->tx_size = (uint8_t)tx;
                    m->skip_inter = (uint8_t)((skip ? 1 : 0) | (is_inter ? 2 : 0));
                    m->level = (uint8_t)t->lf_lvl[seg];
                }
            }
    if (t->rc && t->rc->mi)
        for (int y = 0; y < bh8; y++)
            for (int x = 0; x < bw8; x++)
                if (mr + y < h->mi_rows && mc + x < h->mi_cols)
                {
                    vp9_mi *m = &t->rc->mi[(mr + y) * t->rc->mi_stride + mc + x];
                    m->bs = (uint8_t)bs;
                    m->tx = (uint8_t)tx;
                    m->skip = (uint8_t)skip;
                    m->ref0 = (uint8_t)ref[0];
                    m->mode = (uint8_t)ymode;
                    m->seg = (uint8_t)seg;
                }
#endif
    for (i = 0; i < bw8; i++)
    {
        t->band.skip[mcl + i] = (uint8_t)skip;
        t->band.tx[mcl + i] = (uint8_t)tx;
        t->band.mode[2 * (mcl + i)] = (uint8_t)bmi[2];
        t->band.mode[2 * (mcl + i) + 1] = (uint8_t)bmi[3];
        t->band.ref0[mcl + i] = (uint8_t)ref[0];
        t->band.ref1[mcl + i] = (uint8_t)ref[1];
        t->band.isinter[mcl + i] = (uint8_t)is_inter;
        t->band.pred_mode[mcl + i] = (uint8_t)ymode;
        t->band.interp[mcl + i] = (uint8_t)interp;
        t->band.mv0_row[mcl + i] = mv[0].row;
        t->band.mv0_col[mcl + i] = mv[0].col;
        t->band.mv1_row[mcl + i] = mv[1].row;
        t->band.mv1_col[mcl + i] = mv[1].col;
    }
    for (i = 0; i < bh8; i++)
    {
        int r = (mrl + i) & 7;
        t->left.skip[r] = (uint8_t)skip;
        t->left.tx[r] = (uint8_t)tx;
        t->left.mode[2 * r] = (uint8_t)bmi[1];
        t->left.mode[2 * r + 1] = (uint8_t)bmi[3];
        t->left.ref0[r] = (uint8_t)ref[0];
        t->left.ref1[r] = (uint8_t)ref[1];
        t->left.isinter[r] = (uint8_t)is_inter;
        t->left.pred_mode[r] = (uint8_t)ymode;
        t->left.interp[r] = (uint8_t)interp;
        t->left.mv0_row[r] = mv[0].row;
        t->left.mv0_col[r] = mv[0].col;
        t->left.mv1_row[r] = mv[1].row;
        t->left.mv1_col[r] = mv[1].col;
    }
    int edge_c = (int)h->mi_cols - (int)mc - bw8, edge_r = (int)h->mi_rows - (int)mr - bh8;
    for (int pl = 0; pl < 3; pl++)
    {
        int ss = pl > 0;
        int n4w = (bw8 * 2) >> ss, n4h = (bh8 * 2) >> ss, utx;
        if (pl == 0)
            utx = tx;
        else if (bs < 3)
            utx = 0;
        else
        {
            int a = w4 >> 1 > 1 ? w4 >> 1 : 1, b = h4 >> 1 > 1 ? h4 >> 1 : 1, u = a < b ? a : b;
            int m = u == 1 ? 0 : u == 2 ? 1 : u == 4 ? 2 : 3;
            utx = tx < m ? tx : m;
        }
        int mw = edge_c < 0 ? n4w + edge_c * (2 >> ss) : n4w,
            mh = edge_r < 0 ? n4h + edge_r * (2 >> ss) : n4h;
        int step = 1 << utx, x0 = (mcl * 2) >> ss, y0 = (mrl * 2) >> ss;
        if (skip)
        {
            for (i = 0; i < n4w; i++)
                t->band.nz[pl][x0 + i] = 0;
            for (i = 0; i < n4h; i++)
                t->left.nz[pl][(y0 + i) & 15] = 0;
        }
        for (int row = 0; row < mh; row += step)
            for (int col = 0; col < mw; col += step)
            {
#ifdef VP9_RECON
                if (!is_inter && (t->rc || t->lean) && (t->pass < 0 || t->pass == pl))
                    recon_predict(t, pl, utx, row, col, n4w, mr, mc, bs, bmi, ymode, uvmode,
                                  has_above, has_left, edge_c < 0, edge_r < 0);
#endif
                if (skip)
                    continue;
                /* inter blocks and UV/lossless/32x32 always use DCT_DCT */
                int ttype = 0;
                if (!is_inter && pl == 0 && !h->lossless && utx < 3)
                    ttype = utx == 0 ? MODE2TX[bmi[(row & 1) * 2 + (col & 1)]] : MODE2TX[ymode];
                uint32_t eob = tokens(
                    t, pl, utx, ttype, x0 + col, (y0 + row) & 15, mw - col > 0 ? mw - col : 0, seg, is_inter);
                t->st.eob_sum += eob;
                if (eob)
                    t->st.nz_blocks++;
#ifdef VP9_RECON
                if (eob && !is_inter && (t->rc || t->lean) && (t->pass < 0 || t->pass == pl))
                    recon_residual(t, pl, utx, ttype, row, col, mr, mc, eob, seg);
                else
#endif
                    if (eob)
                    for (int zi = 0; zi < (16 << (utx << 1)); zi++)
                        t->coef[zi] = 0;
            }
    }
}
