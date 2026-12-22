#include "mv.h"

#include "decode_tables.h"

/* libvpx vp9_entropymode.c / vp9_entropymv.c trees */
const int8_t INTER_MODE_TREE[6] = {-2, 2, 0, 4, -1, -3}; /* ZEROMV,NEARESTMV,NEARMV,NEWMV */
const int8_t INTERP_FILTER_TREE[4] = {0, 2, -1, -2};     /* EIGHTTAP,SMOOTH,SHARP */
static const int8_t MV_JOINT_TREE[6] = {0, 2, -1, 4, -2, -3};
static const int8_t MV_CLASS_TREE[20] = {-0, 2, -1, 4, 6, 8, -2, -3, 10, 12,
                                        -4, -5, -6, 14, 16, 18, -7, -8, -9, -10};
static const int8_t MV_FP_TREE[6] = {0, 2, -1, 4, -2, -3};

const uint8_t BS_GROUP[13] = {0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 3};

/* libvpx mv_ref_blocks: {row, col} offsets in MI units for each block size */
static const int8_t MV_REF_BLOCKS[13][8][2] = {
    {{-1, 0}, {0, -1}, {-1, -1}, {-2, 0}, {0, -2}, {-2, -1}, {-1, -2}, {-2, -2}},
    {{-1, 0}, {0, -1}, {-1, -1}, {-2, 0}, {0, -2}, {-2, -1}, {-1, -2}, {-2, -2}},
    {{-1, 0}, {0, -1}, {-1, -1}, {-2, 0}, {0, -2}, {-2, -1}, {-1, -2}, {-2, -2}},
    {{-1, 0}, {0, -1}, {-1, -1}, {-2, 0}, {0, -2}, {-2, -1}, {-1, -2}, {-2, -2}},
    {{-1, 0}, {0, -1}, {-1, 1}, {-1, -1}, {0, -2}, {-2, 0}, {-2, -1}, {-1, -2}},
    {{-1, 0}, {0, -1}, {-1, 1}, {-1, -1}, {-2, 0}, {0, -2}, {-1, -2}, {-2, -1}},
    {{-1, 0}, {0, -1}, {-1, 1}, {1, -1}, {-1, -1}, {-3, 0}, {0, -3}, {-3, -3}},
    {{0, -1}, {-1, 0}, {2, -1}, {-1, -1}, {-1, 1}, {0, -3}, {-3, 0}, {-3, -3}},
    {{-1, 0}, {0, -1}, {-1, 2}, {-1, -1}, {1, -1}, {-3, 0}, {0, -3}, {-3, -3}},
    {{-1, 1}, {1, -1}, {-1, 2}, {2, -1}, {-1, -1}, {-3, 0}, {0, -3}, {-3, -3}},
    {{0, -1}, {-1, 0}, {4, -1}, {-1, 2}, {-1, -1}, {0, -3}, {-3, 0}, {2, -1}},
    {{-1, 0}, {0, -1}, {-1, 4}, {2, -1}, {-1, -1}, {-3, 0}, {0, -3}, {-1, 2}},
    {{-1, 3}, {3, -1}, {-1, 4}, {4, -1}, {-1, -1}, {-1, 0}, {0, -1}, {-1, 6}},
};

/* libvpx mvref_common: flatten neighbour modes, then map to INTER_MODE_CONTEXTS */
static const int8_t MODE2COUNTER[14] = {9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 0, 0, 3, 1};
static const int8_t COUNTER2CTX[19] = {2, 3, 4, 1, 3, 9, 0, 9, 9, 5, 5, 9, 5, 9, 9, 9, 9, 9, 6};

int ref_sign_bias(const vp9_header *h, int rf)
{
    return rf > INTRA_FRAME ? h->ref_frame_sign_bias[rf - LAST_FRAME] : 0;
}

/* libvpx vp9_setup_compound_reference_mode() */
void compound_refs(const vp9_header *h, int *fixed, int var[2])
{
    if (h->ref_frame_sign_bias[0] == h->ref_frame_sign_bias[1])
    {
        *fixed = ALTREF_FRAME;
        var[0] = LAST_FRAME;
        var[1] = GOLDEN_FRAME;
    }
    else if (h->ref_frame_sign_bias[0] == h->ref_frame_sign_bias[2])
    {
        *fixed = GOLDEN_FRAME;
        var[0] = LAST_FRAME;
        var[1] = ALTREF_FRAME;
    }
    else
    {
        *fixed = LAST_FRAME;
        var[0] = GOLDEN_FRAME;
        var[1] = ALTREF_FRAME;
    }
}

/* Neighbour MI at (mr+dr, mc+dc), tile-local */
int mi_ref_at(const Tile *t, int mr, int mc, int dr, int dc, MiRef *m)
{
    int r = mr + dr, c = mc + dc;
    if (r < 0 || c < 0 || r >= (int)t->h->mi_rows || c >= (int)t->h->mi_cols)
        return 0;
    int rr = r & 7;
    memset(m, 0, sizeof(*m));
    if (dr <= -1)
    {
        m->inter = t->band.isinter[c];
        m->ref0 = t->band.ref0[c];
        m->ref1 = t->band.ref1[c];
        m->mode = t->band.pred_mode[c];
        m->interp = t->band.interp[c];
        m->mv[0].row = t->band.mv0_row[c];
        m->mv[0].col = t->band.mv0_col[c];
        m->mv[1].row = t->band.mv1_row[c];
        m->mv[1].col = t->band.mv1_col[c];
    }
    else if (dc <= -1)
    {
        m->inter = t->left.isinter[rr];
        m->ref0 = t->left.ref0[rr];
        m->ref1 = t->left.ref1[rr];
        m->mode = t->left.pred_mode[rr];
        m->interp = t->left.interp[rr];
        m->mv[0].row = t->left.mv0_row[rr];
        m->mv[0].col = t->left.mv0_col[rr];
        m->mv[1].row = t->left.mv1_row[rr];
        m->mv[1].col = t->left.mv1_col[rr];
    }
    else
        return 0;
    return 1;
}

static inline int mv_equal(const MV *a, const MV *b)
{
    return a->row == b->row && a->col == b->col;
}

static inline int use_mv_hp(const MV *ref)
{
    return ref->row > -64 && ref->row < 64 && ref->col > -64 && ref->col < 64;
}

void lower_mv_precision(MV *mv, int allow_hp)
{
    if (!(allow_hp && use_mv_hp(mv)))
    {
        if (mv->row & 1)
            mv->row += mv->row > 0 ? -1 : 1;
        if (mv->col & 1)
            mv->col += mv->col > 0 ? -1 : 1;
    }
}

static void clamp_mv_range(MV *mv, int minc, int maxc, int minr, int maxr)
{
    if (mv->col < minc)
        mv->col = (int16_t)minc;
    if (mv->col > maxc)
        mv->col = (int16_t)maxc;
    if (mv->row < minr)
        mv->row = (int16_t)minr;
    if (mv->row > maxr)
        mv->row = (int16_t)maxr;
}

/* libvpx clamp_mv_ref: edges are relative to the block's top-left MI */
static void clamp_mv_ref(MV *mv, int mi_col, int mi_row, int bw, int bh, int mi_cols, int mi_rows)
{
    int left = -((int)mi_col * 8) * 8 - MV_BORDER;
    int right = (((int)mi_cols - bw - (int)mi_col) * 8) * 8 + MV_BORDER;
    int top = -((int)mi_row * 8) * 8 - MV_BORDER;
    int bottom = (((int)mi_rows - bh - (int)mi_row) * 8) * 8 + MV_BORDER;
    clamp_mv_range(mv, left, right, top, bottom);
}

/* Inter mode entropy context: libvpx get_mode_context(). */
int get_mode_context(const Tile *t, int mr, int mc, int bs)
{
    int counter = 0;
    for (int i = 0; i < 2; i++)
    {
        MiRef m;
        if (mi_ref_at(t, mr, mc, MV_REF_BLOCKS[bs][i][0], MV_REF_BLOCKS[bs][i][1], &m))
            counter += MODE2COUNTER[m.mode];
    }
    return COUNTER2CTX[counter];
}

/* libvpx find_mv_refs_idx(): builds the 2-entry nearest/near list.
   Returns the number of valid entries (1 or 2). */
int find_mv_refs(const Tile *t, int mr, int mc, int bs, int ref_frame, int mode, MV list[2])
{
    const int8_t (*pos)[2] = MV_REF_BLOCKS[bs];
    int count = 0, different = 0;
    list[0].row = list[0].col = 0;
    list[1].row = list[1].col = 0;

#define ADD_MV_REF(mv)                                                        \
    do                                                                        \
    {                                                                         \
        if (count)                                                            \
        {                                                                     \
            if (!mv_equal(&(mv), &list[0]))                                   \
            {                                                                 \
                list[count] = (mv);                                           \
                goto done;                                                    \
            }                                                                 \
        }                                                                     \
        else                                                                  \
            list[count++] = (mv);                                             \
    } while (0)

    for (int i = 0; i < 8; i++)
    {
        MiRef c;
        if (!mi_ref_at(t, mr, mc, pos[i][0], pos[i][1], &c))
            continue;
#ifdef VP9_TRACE
        fprintf(stderr, "CAND %d %d ref=%d i=%d pos=%d,%d inter=%d r=%d,%d mv=%d,%d / %d,%d\n", mr, mc,
                ref_frame, i, pos[i][0], pos[i][1], c.inter, c.ref0, c.ref1, c.mv[0].row,
                c.mv[0].col, c.mv[1].row, c.mv[1].col);
#endif
        different = 1;
        if (c.ref0 == ref_frame)
            ADD_MV_REF(c.mv[0]);
        else if (c.ref1 == ref_frame)
            ADD_MV_REF(c.mv[1]);
    }
    if (different)
    {
        for (int i = 0; i < 8; i++)
        {
            MiRef c;
            if (!mi_ref_at(t, mr, mc, pos[i][0], pos[i][1], &c) || !c.inter)
                continue;
            if (c.ref0 != ref_frame)
            {
                MV mv = c.mv[0];
                if (ref_sign_bias(t->h, c.ref0) != ref_sign_bias(t->h, ref_frame))
                {
                    mv.row = (int16_t)-mv.row;
                    mv.col = (int16_t)-mv.col;
                }
                ADD_MV_REF(mv);
            }
            if (c.ref1 > INTRA_FRAME && c.ref1 != ref_frame && !mv_equal(&c.mv[1], &c.mv[0]))
            {
                MV mv = c.mv[1];
                if (ref_sign_bias(t->h, c.ref1) != ref_sign_bias(t->h, ref_frame))
                {
                    mv.row = (int16_t)-mv.row;
                    mv.col = (int16_t)-mv.col;
                }
                ADD_MV_REF(mv);
            }
        }
    }
done:
#undef ADD_MV_REF
    /* libvpx dec_find_mv_refs: only NEARMV keeps both candidates */
    int n = mode == NEARMV ? 2 : 1;
    int ac = mc + (int)t->mi_col0, ar = mr + (int)t->mi_row0;
    int bw = W4[bs] > 1 ? W4[bs] / 2 : 1, bh = H4[bs] > 1 ? H4[bs] / 2 : 1;
    for (int i = 0; i < n; i++)
        clamp_mv_ref(&list[i], ac, ar, bw, bh, (int)t->frame_mi_cols, (int)t->frame_mi_rows);
    return n;
}

/* libvpx append_sub8x8_mvs_for_idx(): sub-block MV candidate for one ref. */
MV append_sub8x8_mvs(const Tile *t, int mr, int mc, int bs, int ref_frame, int ref,
                     int b_mode, int block, const MV bmi_mv[4][2])
{
    MV list[2] = {{0, 0}, {0, 0}}, zero = {0, 0};
    int count = find_mv_refs(t, mr, mc, bs, ref_frame, b_mode, list);
    if (block == 0)
        return list[count - 1];
    if (block == 1 || block == 2)
    {
        if (b_mode == NEARESTMV)
            return bmi_mv[0][ref];
        for (int n = 0; n < 2; n++)
            if (!mv_equal(&bmi_mv[0][ref], &list[n]))
                return list[n];
        return zero;
    }
    if (b_mode == NEARESTMV)
        return bmi_mv[2][ref];
    if (!mv_equal(&bmi_mv[2][ref], &bmi_mv[1][ref]))
        return bmi_mv[1][ref];
    if (!mv_equal(&bmi_mv[2][ref], &bmi_mv[0][ref]))
        return bmi_mv[0][ref];
    for (int n = 0; n < 2; n++)
        if (!mv_equal(&bmi_mv[2][ref], &list[n]))
            return list[n];
    return zero;
}

static int read_mv_component(Bool *b, const Probs *p, int comp, int usehp)
{
    int sign = bool_read(b, p->mv_sign[comp]);
    int cls = read_tree(b, MV_CLASS_TREE, p->mv_class[comp]);
    int mag, d, fr, hp;
    if (cls == MV_CLASS_0)
    {
        d = bool_read(b, p->mv_class0_bit[comp]);
        mag = 0;
    }
    else
    {
        int n = cls; /* mv_class + CLASS0_BITS - 1 */
        d = 0;
        for (int i = 0; i < n; i++)
            d |= bool_read(b, p->mv_bits[comp][i]) << i;
        mag = 2 << (cls + 2); /* CLASS0_SIZE << (mv_class + 2) */
    }
    fr = read_tree(b, MV_FP_TREE, cls == MV_CLASS_0 ? p->mv_class0_fr[comp][d] : p->mv_fr[comp]);
    hp = usehp ? bool_read(b, cls == MV_CLASS_0 ? p->mv_class0_hp[comp] : p->mv_hp[comp]) : 1;
    mag += ((d << 3) | (fr << 1) | hp) + 1;
    return sign ? -mag : mag;
}

MV read_mv(Bool *b, const Probs *p, const MV *ref, int allow_hp)
{
    MV mv, diff = {0, 0};
    int j = read_tree(b, MV_JOINT_TREE, p->mv_joint);
    int usehp = allow_hp && use_mv_hp(ref);
    if (j == MV_JOINT_HZVNZ || j == MV_JOINT_HNZVNZ)
        diff.row = (int16_t)read_mv_component(b, p, 0, usehp);
    if (j == MV_JOINT_HNZVZ || j == MV_JOINT_HNZVNZ)
        diff.col = (int16_t)read_mv_component(b, p, 1, usehp);
    mv.row = (int16_t)(ref->row + diff.row);
    mv.col = (int16_t)(ref->col + diff.col);
#ifdef VP9_TRACE
    fprintf(stderr, "MVDBG ref=%d,%d usehp=%d joint=%d -> %d,%d\n", ref->row, ref->col, usehp, j,
            mv.row, mv.col);
#endif
    return mv;
}
