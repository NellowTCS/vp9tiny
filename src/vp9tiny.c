#include "vp9tiny.h"
#include "tables.h"
#include <string.h>
#ifdef VP9_RECON
#include "lf.h"
#endif

#ifdef LEAN_MAXW
#define MAXW_MI (LEAN_MAXW / 8)
#else
#define MAXW_MI 64 /* up to 512px wide */
#endif

/* uncompressed header bit reader */
typedef struct
{
    vp9_dev *d;
    uint32_t off, bit, len;
    int error;
} Rb;
static uint32_t rb_bit(Rb *r)
{
    if ((r->bit >> 3) >= r->len)
    {
        r->error = 1;
        return 0;
    }
    uint8_t b;
    r->d->read(r->d->ctx, r->off + (r->bit >> 3), &b, 1);
    uint32_t v = (b >> (7 - (r->bit & 7))) & 1;
    r->bit++;
    return v;
}
static uint32_t rb_lit(Rb *r, int n)
{
    uint32_t v = 0;
    while (n--)
        v = (v << 1) | rb_bit(r);
    return v;
}
static int rb_slit(Rb *r, int n)
{
    int v = (int)rb_lit(r, n);
    return rb_bit(r) ? -v : v;
}

/* bool decoder, 16-byte streaming window */
typedef struct
{
    vp9_dev *d;
    uint32_t value, range, pos, end;
    uint8_t cur, bits, win[16], wpos, wlen;
    uint32_t over;
} Bool;
static uint8_t bool_byte(Bool *b)
{
    if (b->wpos == b->wlen)
    {
        uint32_t n = b->end - b->pos;
        if (n > 16)
            n = 16;
        if (n == 0)
        {
            b->over++;
            return 0;
        }
        b->d->read(b->d->ctx, b->pos, b->win, n);
        b->pos += n;
        b->wpos = 0;
        b->wlen = (uint8_t)n;
    }
    return b->win[b->wpos++];
}
static inline uint32_t bool_bit(Bool *b)
{
    if (!b->bits)
    {
        b->cur = bool_byte(b);
        b->bits = 8;
    }
    b->bits--;
    return (b->cur >> b->bits) & 1;
}
static int bool_read(Bool *b, int p)
{
    uint32_t split = 1 + (((b->range - 1) * (uint32_t)p) >> 8);
    int r;
    if (b->value < split)
    {
        b->range = split;
        r = 0;
    }
    else
    {
        b->range -= split;
        b->value -= split;
        r = 1;
    }
    while (b->range < 128)
    {
        b->value = (b->value << 1) | bool_bit(b);
        b->range <<= 1;
    }
    return r;
}
static uint32_t bool_lit(Bool *b, int n)
{
    uint32_t v = 0;
    while (n--)
        v = (v << 1) | (uint32_t)bool_read(b, 128);
    return v;
}
static int bool_init(Bool *b, vp9_dev *d, uint32_t start, uint32_t size)
{
    b->d = d;
    b->range = 255;
    b->pos = start;
    b->end = start + size;
    b->cur = 0;
    b->bits = 0;
    b->wpos = b->wlen = 0;
    b->over = 0;
    b->value = bool_byte(b);
    return bool_read(b, 128) ? VP9_BAD_MARKER : VP9_OK;
}
static uint32_t bool_consumed(const Bool *b, uint32_t start)
{
    return b->pos - (uint32_t)(b->wlen - b->wpos) - start;
}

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
static const uint8_t INV_MAP[255] = {
    7,   20,  33,  46,  59,  72,  85,  98,  111, 124, 137, 150, 163, 176, 189, 202, 215, 228, 241,
    254, 1,   2,   3,   4,   5,   6,   8,   9,   10,  11,  12,  13,  14,  15,  16,  17,  18,  19,
    21,  22,  23,  24,  25,  26,  27,  28,  29,  30,  31,  32,  34,  35,  36,  37,  38,  39,  40,
    41,  42,  43,  44,  45,  47,  48,  49,  50,  51,  52,  53,  54,  55,  56,  57,  58,  60,  61,
    62,  63,  64,  65,  66,  67,  68,  69,  70,  71,  73,  74,  75,  76,  77,  78,  79,  80,  81,
    82,  83,  84,  86,  87,  88,  89,  90,  91,  92,  93,  94,  95,  96,  97,  99,  100, 101, 102,
    103, 104, 105, 106, 107, 108, 109, 110, 112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122,
    123, 125, 126, 127, 128, 129, 130, 131, 132, 133, 134, 135, 136, 138, 139, 140, 141, 142, 143,
    144, 145, 146, 147, 148, 149, 151, 152, 153, 154, 155, 156, 157, 158, 159, 160, 161, 162, 164,
    165, 166, 167, 168, 169, 170, 171, 172, 173, 174, 175, 177, 178, 179, 180, 181, 182, 183, 184,
    185, 186, 187, 188, 190, 191, 192, 193, 194, 195, 196, 197, 198, 199, 200, 201, 203, 204, 205,
    206, 207, 208, 209, 210, 211, 212, 213, 214, 216, 217, 218, 219, 220, 221, 222, 223, 224, 225,
    226, 227, 229, 230, 231, 232, 233, 234, 235, 236, 237, 238, 239, 240, 242, 243, 244, 245, 246,
    247, 248, 249, 250, 251, 252, 253, 253};
static int inv_recenter(int v, int m)
{
    return v > 2 * m ? v : (v & 1) ? m - ((v + 1) >> 1) : m + (v >> 1);
}
static uint8_t inv_remap(int v, int m)
{
    v = INV_MAP[v];
    m--;
    return (uint8_t)((m << 1) <= 255 ? 1 + inv_recenter(v, m) : 255 - inv_recenter(v, 255 - 1 - m));
}
static void diff_update(Bool *b, uint8_t *p)
{
    if (bool_read(b, 252))
    {
        int delp;
        if (!bool_lit(b, 1))
            delp = (int)bool_lit(b, 4);
        else if (!bool_lit(b, 1))
            delp = (int)bool_lit(b, 4) + 16;
        else if (!bool_lit(b, 1))
            delp = (int)bool_lit(b, 5) + 32;
        else
        {
            int v = (int)bool_lit(b, 7);
            delp = (v < 65 ? v : (v << 1) - 65 + (int)bool_lit(b, 1)) + 64;
        }
        if (delp > 254)
            delp = 254;
        *p = inv_remap(delp, *p);
    }
}

/* frame header */
static const uint8_t SEG_BITS[4] = {8, 6, 2, 0};
static const int SEG_MAX[4] = {255, 63, 3, 0};
static int parse_header(
    vp9_dev *d, uint32_t off, uint32_t len, const vp9_ref_state *refs, vp9_header *h)
{
    Rb r = {d, off, 0, len, 0};
    uint32_t i;
    *h = (vp9_header){0};
    if (rb_lit(&r, 2) != 2)
        return VP9_BAD_MARKER;
    int p = (int)rb_bit(&r);
    p |= (int)rb_bit(&r) << 1;
    if (p > 2)
        p += (int)rb_bit(&r);
    h->profile = p;
    if (p != 0)
        return VP9_UNSUPPORTED;
    if (rb_bit(&r))
    {
        h->show_existing = 1;
        h->show = 1;
        h->frame_to_show_map_idx = (uint8_t)rb_lit(&r, 3);
        if (!refs)
            return VP9_UNSUPPORTED;
        if (!refs->valid[h->frame_to_show_map_idx])
            return VP9_CORRUPT;
        h->show_existing_frame_id = refs->frame_id[h->frame_to_show_map_idx];
        h->w = refs->w[h->frame_to_show_map_idx];
        h->h = refs->h[h->frame_to_show_map_idx];
        h->render_w = h->w;
        h->render_h = h->h;
        h->mi_cols = (h->w + 7) >> 3;
        h->mi_rows = (h->h + 7) >> 3;
        h->hdr_bytes = (r.bit + 7) >> 3;
        return r.error ? VP9_CORRUPT : VP9_OK;
    }
    h->key = rb_bit(&r) == 0;
    h->show = (int)rb_bit(&r);
    h->err_res = (int)rb_bit(&r);
    if (h->key)
    {
        if (rb_lit(&r, 24) != 0x498342)
            return VP9_BAD_SYNC;
        if (p != 0)
            return VP9_UNSUPPORTED;
        if (rb_lit(&r, 3) == 7)
            return VP9_UNSUPPORTED;
        rb_bit(&r);
        h->w = rb_lit(&r, 16) + 1;
        h->h = rb_lit(&r, 16) + 1;
        h->refresh_frame_flags = 0xff;
        if (rb_bit(&r))
            rb_lit(&r, 32);
    }
    else
    {
        h->intra_only = h->show ? 0 : (int)rb_bit(&r);
        if (!h->err_res)
            h->reset_frame_context = (int)rb_lit(&r, 2);
        if (h->intra_only)
        {
            if (rb_lit(&r, 24) != 0x498342)
                return VP9_BAD_SYNC;
            if (p != 0)
                return VP9_UNSUPPORTED;
            h->refresh_frame_flags = (uint8_t)rb_lit(&r, 8);
            h->w = rb_lit(&r, 16) + 1;
            h->h = rb_lit(&r, 16) + 1;
            if (rb_bit(&r))
            {
                h->render_w = rb_lit(&r, 16) + 1;
                h->render_h = rb_lit(&r, 16) + 1;
            }
        }
        else
        {
            h->refresh_frame_flags = (uint8_t)rb_lit(&r, 8);
            for (i = 0; i < 3; i++)
            {
                h->ref_frame_idx[i] = (uint8_t)rb_lit(&r, 3);
                h->ref_frame_sign_bias[i] = (uint8_t)rb_bit(&r);
                if (!refs)
                    return VP9_UNSUPPORTED;
                if (!refs->valid[h->ref_frame_idx[i]])
                    return VP9_CORRUPT;
                h->ref_frame_id[i] = refs->frame_id[h->ref_frame_idx[i]];
            }
            int found_ref = 0;
            for (i = 0; i < 3; i++)
            {
                if (rb_bit(&r))
                {
                    uint8_t slot = h->ref_frame_idx[i];
                    h->w = refs->w[slot];
                    h->h = refs->h[slot];
                    found_ref = 1;
                    break;
                }
            }
            if (!found_ref)
            {
                h->w = rb_lit(&r, 16) + 1;
                h->h = rb_lit(&r, 16) + 1;
            }
            if (rb_bit(&r))
            {
                h->render_w = rb_lit(&r, 16) + 1;
                h->render_h = rb_lit(&r, 16) + 1;
            }
            h->allow_high_precision_mv = (int)rb_bit(&r);
            h->interpolation_filter = rb_bit(&r) ? 4 : (int)rb_lit(&r, 2);
            /* reference_mode: 0=SINGLE,1=COMPOUND,2=SELECT */
            h->refmode = 2;
            {
                int b1 = (int)rb_bit(&r);
                if (b1) {
                    int b2 = (int)rb_bit(&r);
                    h->refmode = b2 ? 2 : 1;
                } else {
                    h->refmode = 0;
                }
            }
        }
    }
    if (!h->render_w)
        h->render_w = h->w;
    if (!h->render_h)
        h->render_h = h->h;
    if (!h->err_res)
    {
        h->refresh_ctx = (int)rb_bit(&r);
        h->parallel = (int)rb_bit(&r);
    }
    else
        h->parallel = 1;
    h->ctx_idx = (int)rb_lit(&r, 2);
    h->lf_level = (int)rb_lit(&r, 6);
    h->lf_sharp = (int)rb_lit(&r, 3);
    h->lf_ref[0] = 1;
    h->lf_ref[1] = 0;
    h->lf_ref[2] = -1;
    h->lf_ref[3] = -1;
    h->lf_delta_enabled = (int)rb_bit(&r);
    if (h->lf_delta_enabled && rb_bit(&r))
    {
        for (i = 0; i < 4; i++)
            if (rb_bit(&r))
                h->lf_ref[i] = (int8_t)rb_slit(&r, 6);
        for (i = 0; i < 2; i++)
            if (rb_bit(&r))
                h->lf_mode[i] = (int8_t)rb_slit(&r, 6);
    }
    h->base_q = (int)rb_lit(&r, 8);
    for (i = 0; i < 3; i++)
        h->dq[i] = rb_bit(&r) ? rb_slit(&r, 4) : 0;
    h->lossless = h->base_q == 0 && !h->dq[0] && !h->dq[1] && !h->dq[2];
    h->seg_enabled = (int)rb_bit(&r);
    if (h->seg_enabled)
    {
        h->seg_update_map = (int)rb_bit(&r);
        if (h->seg_update_map)
        {
            for (i = 0; i < 7; i++)
                h->seg_tree[i] = rb_bit(&r) ? (uint8_t)rb_lit(&r, 8) : 255;
            if (rb_bit(&r))
                for (i = 0; i < 3; i++)
                    if (rb_bit(&r))
                        rb_lit(&r, 8);
        }
        if (rb_bit(&r))
        {
            h->seg_abs = (int)rb_bit(&r);
            for (int s = 0; s < 8; s++)
                for (int j = 0; j < 4; j++)
                    if (rb_bit(&r))
                    {
                        int v = (int)rb_lit(&r, SEG_BITS[j]);
                        if (v > SEG_MAX[j])
                            v = SEG_MAX[j];
                        if (j < 2 && rb_bit(&r))
                            v = -v;
                        h->seg_feat[s] |= (uint8_t)(1 << j);
                        h->seg_data[s][j] = (int16_t)v;
                        if (j == 3)
                            h->seg_skip[s] = 1;
                    }
        }
    }
    h->mi_cols = (h->w + 7) >> 3;
    h->mi_rows = (h->h + 7) >> 3;
    uint32_t sb = (h->mi_cols + 7) >> 3, minl = 0, maxl = 1;
    while ((64u << minl) < sb)
        minl++;
    while ((sb >> maxl) >= 4)
        maxl++;
    maxl--;
    h->log2_tc = minl;
    uint32_t ones = maxl > minl ? maxl - minl : 0;
    while (ones)
    {
        ones--;
        if (rb_bit(&r))
            h->log2_tc++;
        else
            break;
    }
    h->log2_tr = rb_bit(&r);
    if (h->log2_tr)
        h->log2_tr += rb_bit(&r);
    h->comp_size = rb_lit(&r, 16);
    h->hdr_bytes = (r.bit + 7) >> 3;
    if (h->hdr_bytes > len || h->comp_size > len - h->hdr_bytes)
        return VP9_CORRUPT;
    return r.error ? VP9_CORRUPT : VP9_OK;
}

/* block tables */
static const uint8_t W4[13] = {1, 1, 2, 2, 2, 4, 4, 4, 8, 8, 8, 16, 16};
static const uint8_t H4[13] = {1, 2, 1, 2, 4, 2, 4, 8, 4, 8, 16, 8, 16};
static const uint8_t MAXTX[13] = {0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 3};
static const uint8_t PCTX[13][2] = {{15, 15},
                                    {15, 14},
                                    {14, 15},
                                    {14, 14},
                                    {14, 12},
                                    {12, 14},
                                    {12, 12},
                                    {12, 8},
                                    {8, 12},
                                    {8, 8},
                                    {8, 0},
                                    {0, 8},
                                    {0, 0}};
static const uint8_t SUBSZ[4][4] = {{3, 6, 9, 12}, {2, 5, 8, 11}, {1, 4, 7, 10}, {0, 3, 6, 9}};
static const uint8_t MODE2TX[10] = {0, 1, 2, 0, 3, 1, 2, 2, 1, 3};
static const uint8_t TXMODE_MAX[5] = {0, 1, 2, 3, 3};
static const int8_t INTRA_TREE[18] = {
    0, 2, -9, 4, -1, 6, 8, 12, -2, 10, -4, -5, -3, 14, -8, 16, -6, -7};
static const int8_t SEG_TREE[14] = {2, 4, 6, 8, 10, 12, 0, -1, -2, -3, -4, -5, -6, -7};
/* inter trees (libvpx vp9_entropymode.h/c) */
static const int8_t INTER_MODE_TREE[6] = {0, 2, -0, 4, -1, -2}; /* ZEROMV,NEARESTMV,NEARMV,NEWMV */
static const int8_t PARTITION_TREE[6] = {-0, 2, -1, 4, -2, -3}; /* NONE,HORZ,VERT,SPLIT */
static const int8_t INTERP_FILTER_TREE[4] = {-0, 2, -2, -1}; /* EIGHTTAP,SMOOTH,SHARP */
static const int8_t MV_JOINT_TREE[6] = {-0, 2, -1, 4, -2, -3};
static const int8_t MV_CLASS_TREE[20] = {-0,2,-1,4,6,8,-2,-3,10,12,-4,-5,-6,14,16,18,-7,-8,-9,-10};
static const int8_t MV_FP_TREE[6] = {-0,2,-1,4,-2,-3};
static const int8_t MV_CLASS0_TREE[2] = {-0,-1};

/* inter mode constants (VP9 enums) */
enum { MV_JOINT_ZERO=0, MV_JOINT_HNZVZ=1, MV_JOINT_HZVNZ=2, MV_JOINT_HNZVNZ=3 };
enum { MV_CLASS_0=0, MV_CLASS_1, MV_CLASS_2, MV_CLASS_3, MV_CLASS_4, MV_CLASS_5, MV_CLASS_6, MV_CLASS_7, MV_CLASS_8, MV_CLASS_9, MV_CLASS_10 };
enum { INTRA_FRAME=0, LAST_FRAME=1, GOLDEN_FRAME=2, ALTREF_FRAME=3 };
enum { SINGLE_REFERENCE=0, COMPOUND_REFERENCE=1, REFERENCE_MODE_SELECT=2 };
enum { EIGHTTAP=0, EIGHTTAP_SMOOTH=1, EIGHTTAP_SHARP=2, BILINEAR=3, SWITCHABLE=4 };
enum { DC_PRED=0,V_PRED,H_PRED,D45_PRED,D135_PRED,D117_PRED,D153_PRED,D207_PRED,D63_PRED,TM_PRED,NEARESTMV,ZEROMV,NEARMV,NEWMV };
static const uint8_t MV_CLASS0_BITS[2] = {1,2};
static const int MV_CLASS0_SIZE = 2;
static const int MV_OFFSET_BITS = 10;

typedef struct { int16_t row, col; } MV;
static inline int is_inter_mode(int mode){ return mode >= NEARESTMV && mode <= NEWMV; }

static const uint8_t BAND4[16] = {0, 1, 1, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 5, 5, 5};
static const uint8_t BAND8[22] = {0, 1, 1, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 5};

static inline int clampq(int q)
{
    return q < 0 ? 0 : q > 255 ? 255 : q;
}
typedef struct
{
    Bool b;
    const vp9_header *h;
    const Probs *p;
    int tx_mode;
    uint8_t a_part[MAXW_MI + 8], a_skip[MAXW_MI + 8], a_tx[MAXW_MI + 8], a_mode[2 * MAXW_MI + 16],
        a_nz[3][2 * MAXW_MI + 16];
    uint8_t l_part[8], l_skip[8], l_tx[8], l_mode[16], l_nz[3][16];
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
#ifdef VP9_RECON
#define LEAN_PX 1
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
#include "recon.h"
#endif

static int read_tree(Bool *b, const int8_t *t, const uint8_t *probs)
{
    int i = 0;
    do
    {
        i = t[i + bool_read(b, probs[i >> 1])];
    } while (i > 0);
    return -i;
}

static int read_mv_component(Bool *b, const Probs *p, int comp, int usehp)
{
    int sign = bool_read(b, p->mv_sign[comp]);
    int cls = read_tree(b, MV_CLASS_TREE, p->mv_class[comp]);
    int mag;
    if (cls == MV_CLASS_0){
        int class0_bit = bool_read(b, p->mv_class0_bit[comp]);
        int fr = read_tree(b, MV_FP_TREE, p->mv_class0_fr[comp][class0_bit]);
        int hp = usehp ? bool_read(b, p->mv_class0_hp[comp]) : 1;
        mag = ((class0_bit << 3) | (fr << 1) | hp) + 1;
    } else {
        int d = 0;
        for (int i=0;i<cls+MV_CLASS0_BITS[0]-1;i++) /* class0_size log2 bits */
            d |= bool_read(b, p->mv_bits[comp][i]) << i;
        mag = MV_CLASS0_SIZE * (1 << (cls + 2));
        mag += d << 3;
        int fr = read_tree(b, MV_FP_TREE, p->mv_fr[comp]);
        int hp = usehp ? bool_read(b, p->mv_hp[comp]) : 1;
        mag += (fr << 1) | hp;
    }
    return sign ? -mag : mag;
}
static MV read_mv(Bool *b, const Probs *p, int allow_hp)
{
    MV mv;
    int j = read_tree(b, MV_JOINT_TREE, p->mv_joint);
    mv.row = mv.col = 0;
    if (j == MV_JOINT_HNZVZ || j == MV_JOINT_HNZVNZ) mv.col = (int16_t)read_mv_component(b,p,0,allow_hp);
    if (j == MV_JOINT_HZVNZ || j == MV_JOINT_HNZVNZ) mv.row = (int16_t)read_mv_component(b,p,1,allow_hp);
    return mv;
}

static int read_mode(Tile *t, int a, int l)
{
    return read_tree(&t->b, INTRA_TREE, &KF_Y_MODE_PROB[(a * 10 + l) * 9]);
}
static int lit_val(Tile *t, const uint8_t *pr, int n)
{
    int v = 0;
    for (int i = 0; i < n; i++)
        v = (v << 1) | bool_read(&t->b, pr[i]);
    return v;
}

static inline int lvl_class(int v)
{
    if (v < 0)
        v = -v;
    return v <= 2 ? v : v <= 4 ? 3 : v <= 10 ? 4 : 5;
}
static uint32_t tokens(Tile *t, int pl, int tx, int ttype, int ax, int ly, int wleft, int seg, int is_inter)
{
    (void)seg;
    static const uint8_t C6[14] = {
        254, 254, 254, 252, 249, 243, 230, 196, 177, 153, 140, 133, 130, 129};
    static const uint8_t C5[5] = {180, 157, 141, 134, 130}, C4[4] = {176, 155, 140, 135},
                         C3[3] = {173, 148, 140}, C2[2] = {165, 145}, C1[1] = {159};
    int n = 1 << tx, i;
    uint8_t a = 0, l = 0;
    for (i = 0; i < n; i++)
    {
        a |= t->a_nz[pl][ax + i];
        l |= t->l_nz[pl][(ly + i) & 15];
    }
    int ctx = (a != 0) + (l != 0);
    const uint16_t *scan, *nb;
    switch (tx * 4 + (ttype == 1 ? 1 : ttype == 2 ? 2 : 0))
    {
    case 1:
        scan = ROW_SCAN_4X4;
        nb = ROW_SCAN_4X4_NEIGHBORS;
        break;
    case 2:
        scan = COL_SCAN_4X4;
        nb = COL_SCAN_4X4_NEIGHBORS;
        break;
    case 0:
        scan = DEFAULT_SCAN_4X4;
        nb = DEFAULT_SCAN_4X4_NEIGHBORS;
        break;
    case 5:
        scan = ROW_SCAN_8X8;
        nb = ROW_SCAN_8X8_NEIGHBORS;
        break;
    case 6:
        scan = COL_SCAN_8X8;
        nb = COL_SCAN_8X8_NEIGHBORS;
        break;
    case 4:
        scan = DEFAULT_SCAN_8X8;
        nb = DEFAULT_SCAN_8X8_NEIGHBORS;
        break;
    case 9:
        scan = ROW_SCAN_16X16;
        nb = ROW_SCAN_16X16_NEIGHBORS;
        break;
    case 10:
        scan = COL_SCAN_16X16;
        nb = COL_SCAN_16X16_NEIGHBORS;
        break;
    case 8:
        scan = DEFAULT_SCAN_16X16;
        nb = DEFAULT_SCAN_16X16_NEIGHBORS;
        break;
    default:
        scan = DEFAULT_SCAN_32X32;
        nb = DEFAULT_SCAN_32X32_NEIGHBORS;
        break;
    }
    int max_eob = 16 << (tx << 1);
    int pt = (pl > 0); /* plane type: 0=Y,1=UV */
    int ref = is_inter ? 1 : 0;
    int c = 0;
#define BAND(c) (tx == 0 ? BAND4[c] : ((c) < 22 ? BAND8[c] : 5))
#define NBCTX(c) ((1 + lvl_class(t->coef[nb[2 * (c)]]) + lvl_class(t->coef[nb[2 * (c) + 1]])) >> 1)
    while (c < max_eob)
    {
        int band = BAND(c);
        const uint8_t *cp = &t->p->coef[tx][pt][ref][band][ctx][0];
        if (!bool_read(&t->b, cp[0]))
            break;
        while (!bool_read(&t->b, cp[1]))
        {
            c++;
            if (c >= max_eob)
                goto done;
            ctx = NBCTX(c);
            band = BAND(c);
            cp = &t->p->coef[tx][pt][ref][band][ctx][0];
        }
        int val;
        if (bool_read(&t->b, cp[2]))
        {
            const uint8_t *pa = &PARETO8_FULL[(cp[2] - 1) * 8];
            if (bool_read(&t->b, pa[0]))
            {
                if (bool_read(&t->b, pa[3]))
                {
                    if (bool_read(&t->b, pa[5]))
                    {
                        if (bool_read(&t->b, pa[7]))
                            val = 67 + lit_val(t, C6, 14);
                        else
                            val = 35 + lit_val(t, C5, 5);
                    }
                    else if (bool_read(&t->b, pa[6]))
                        val = 19 + lit_val(t, C4, 4);
                    else
                        val = 11 + lit_val(t, C3, 3);
                }
                else
                {
                    if (bool_read(&t->b, pa[4]))
                        val = 7 + lit_val(t, C2, 2);
                    else
                        val = 5 + lit_val(t, C1, 1);
                }
            }
            else if (bool_read(&t->b, pa[1]))
            {
                val = 3 + bool_read(&t->b, pa[2]);
            }
            else
            {
                val = 2;
            }
        }
        else
        {
            val = 1;
        }
        {
            int sign = bool_read(&t->b, 128);
            t->coef[scan[c]] = (int16_t)(sign ? -val : val);
        }
        c++;
        if (c < max_eob)
            ctx = NBCTX(c);
    }
done:;
    uint8_t nz = c > 0;
    for (i = 0; i < n; i++)
    {
        t->a_nz[pl][ax + i] = i < wleft ? nz : 0;
        t->l_nz[pl][(ly + i) & 15] = nz;
    }
    return (uint32_t)c;
}

static void decode_block(Tile *t, uint32_t mr, uint32_t mc, int bs)
{
    const vp9_header *h = t->h;
    int w4 = W4[bs], h4 = H4[bs];
    int bw8 = w4 / 2 > 1 ? w4 / 2 : 1, bh8 = h4 / 2 > 1 ? h4 / 2 : 1;
    int mrl = (int)(mr & 7), mcl = (int)mc, i;
    int has_above = mr > 0, has_left = mc > 0;
    int seg = 0;
    if (h->seg_enabled && h->seg_update_map)
        seg = read_tree(&t->b, SEG_TREE, h->seg_tree);
    int skip;
    if (h->seg_skip[seg] && h->seg_enabled)
        skip = 1;
    else
    {
        int c = (has_above ? t->a_skip[mcl] : 0) + (has_left ? t->l_skip[mrl] : 0);
        skip = bool_read(&t->b, t->p->skip[c]);
    }

    int is_inter = 0;
    int ref0 = 0, ref1 = 0, interp = 0;
    MV mv = {0,0};
    int ymode = DC_PRED;
    if (!h->intra_only && !h->key)
    {
        int inter_ctx = (has_above ? 1 : 0) + (has_left ? 1 : 0);
        is_inter = bool_read(&t->b, t->p->is_inter[inter_ctx]);
        if (is_inter)
        {
            int compound = 0;
            if (h->refmode == COMPOUND_REFERENCE) compound = 1;
            else if (h->refmode == REFERENCE_MODE_SELECT)
            {
                int comp_ctx = 0; /* TODO: derive from neighbor refs */
                compound = bool_read(&t->b, t->p->comp_mode[comp_ctx]);
            }
            if (compound)
            {
                /* compound: read comp ref (FIXED order assumed for now) */
                int rctx = 0;
                int bit = bool_read(&t->b, t->p->comp_ref[rctx]);
                ref0 = LAST_FRAME; /* TODO: honor ref_frame_sign_bias */
                ref1 = bit ? ALTREF_FRAME : GOLDEN_FRAME;
                (void)ref1;
            }
            else
            {
                int rctx0 = 0, rctx1 = 0;
                int bit0 = bool_read(&t->b, t->p->single_ref[rctx0][0]);
                ref0 = bit0 ? 0 : LAST_FRAME;
                if (!bit0)
                {
                    /* LAST_FRAME */
                }
                else
                {
                    int bit1 = bool_read(&t->b, t->p->single_ref[rctx1][1]);
                    ref0 = bit1 ? ALTREF_FRAME : GOLDEN_FRAME;
                }
            }

            interp = EIGHTTAP;
            if (h->interpolation_filter == SWITCHABLE)
                interp = read_tree(&t->b, INTERP_FILTER_TREE, t->p->interp_filter[0]); /* ctx 0 for now */
            else
                interp = h->interpolation_filter;

            /* inter mode: only full-block modes for bs >= 3; sub8x8 TODO */
            if (bs >= 3)
            {
                int mode_ctx = 0; /* TODO */
                ymode = read_tree(&t->b, INTER_MODE_TREE, t->p->inter_mode[mode_ctx]) + NEARESTMV;
                if (ymode == NEWMV)
                    mv = read_mv(&t->b, t->p, h->allow_high_precision_mv);
                /* NEARMV/NEARESTMV/ZEROMV: mv=0 for now (no refmv stack yet) */
            }
            else
            {
                /* sub-8x8: parse 4 sub modes (simplified) */
                for (int sb=0; sb<4; sb++)
                {
                    int mode_ctx = 0;
                    int sm = read_tree(&t->b, INTER_MODE_TREE, t->p->inter_mode[mode_ctx]) + NEARESTMV;
                    if (sm == NEWMV)
                    {
                        MV smv = read_mv(&t->b, t->p, h->allow_high_precision_mv);
                        if (sb==3) mv = smv;
                    }
                    (void)sm;
                }
                ymode = NEWMV;
            }
        }
        else
        {
            /* intra inside inter frame */
            ref0 = 0;
        }
    }
    int maxtx = MAXTX[bs], tx;
    if (t->tx_mode == 4 && bs >= 3)
    {
        int a = (has_above && !t->a_skip[mcl]) ? t->a_tx[mcl] : maxtx;
        int l = (has_left && !t->l_skip[mrl]) ? t->l_tx[mrl] : maxtx;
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
    int bmi[4];
    int uvmode = DC_PRED;
    if (!is_inter)
    {
        if (bs >= 3)
        {
            int m = read_mode(t, t->a_mode[2 * mcl], t->l_mode[2 * mrl]);
            bmi[0] = bmi[1] = bmi[2] = bmi[3] = m;
        }
        else
        {
            int aa0 = t->a_mode[2 * mcl], aa1 = t->a_mode[2 * mcl + 1], ll0 = t->l_mode[2 * mrl],
                ll1 = t->l_mode[2 * mrl + 1];
            if (bs == 0)
            {
                bmi[0] = read_mode(t, aa0, ll0);
                bmi[1] = read_mode(t, aa1, bmi[0]);
                bmi[2] = read_mode(t, bmi[0], ll1);
                bmi[3] = read_mode(t, bmi[1], bmi[2]);
            }
            else if (bs == 1)
            {
                int m0 = read_mode(t, aa0, ll0), m1 = read_mode(t, aa1, m0);
                bmi[0] = bmi[2] = m0;
                bmi[1] = bmi[3] = m1;
            }
            else
            {
                int m0 = read_mode(t, aa0, ll0), m2 = read_mode(t, m0, ll1);
                bmi[0] = bmi[1] = m0;
                bmi[2] = bmi[3] = m2;
            }
        }
        ymode = bmi[3];
        /* UV mode: keyframes use KF_UV_MODE_PROB; inter-frame intra uses frame y_mode probs context */
        if (h->key || h->intra_only)
            uvmode = read_tree(&t->b, INTRA_TREE, &KF_UV_MODE_PROB[ymode * 9]);
        else
            uvmode = read_tree(&t->b, INTRA_TREE, t->p->uv_mode[ymode]);
    }
    else
    {
        bmi[0]=bmi[1]=bmi[2]=bmi[3]=DC_PRED; /* not used for inter recon */
        /* inter blocks have no y/uv intra mode coded (except intra-in-inter handled above) */
    }
    (void)uvmode;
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
                    m->skip_inter = 0;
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
                    m->ref0 = (uint8_t)ref0;
                    m->mode = (uint8_t)ymode;
                    m->seg = (uint8_t)seg;
                }
#endif
    for (i = 0; i < bw8; i++)
    {
        t->a_skip[mcl + i] = (uint8_t)skip;
        t->a_tx[mcl + i] = (uint8_t)tx;
        t->a_mode[2 * (mcl + i)] = (uint8_t)bmi[2];
        t->a_mode[2 * (mcl + i) + 1] = (uint8_t)bmi[3];
    }
    for (i = 0; i < bh8; i++)
    {
        int r = (mrl + i) & 7;
        t->l_skip[r] = (uint8_t)skip;
        t->l_tx[r] = (uint8_t)tx;
        t->l_mode[2 * r] = (uint8_t)bmi[1];
        t->l_mode[2 * r + 1] = (uint8_t)bmi[3];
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
                t->a_nz[pl][x0 + i] = 0;
            for (i = 0; i < n4h; i++)
                t->l_nz[pl][(y0 + i) & 15] = 0;
        }
        for (int row = 0; row < mh; row += step)
            for (int col = 0; col < mw; col += step)
            {
#ifdef VP9_RECON
                if (!is_inter && (t->rc || t->lean) && (t->pass < 0 || t->pass == pl))
                    recon_predict(t,
                                  pl,
                                  utx,
                                  row,
                                  col,
                                  n4w,
                                  mr,
                                  mc,
                                  bs,
                                  bmi,
                                  ymode,
                                  uvmode,
                                  has_above,
                                  has_left,
                                  edge_c < 0,
                                  edge_r < 0);
#endif
                if (skip)
                    continue;
                int ttype = (pl > 0 || h->lossless || utx == 3) ? 0
                            : utx == 0 ? MODE2TX[bmi[(row & 1) * 2 + (col & 1)]]
                                       : MODE2TX[ymode];
                if (is_inter) ttype = 0; /* inter uses DCT_DCT */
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

static void decode_partition(Tile *t, uint32_t mr, uint32_t mc, int bsl)
{
    const vp9_header *h = t->h;
    if (mr >= h->mi_rows || mc >= h->mi_cols)
        return;
    uint32_t n8 = 1u << bsl, hbs = n8 >> 1;
    int has_rows = (mr + hbs) < h->mi_rows, has_cols = (mc + hbs) < h->mi_cols;
    int above = (t->a_part[mc] >> bsl) & 1, left = (t->l_part[mr & 7] >> bsl) & 1;
    const uint8_t *pr = h->key
                            ? &KF_PARTITION_PROBS[((left * 2 + above) + bsl * 4) * 3]
                            : &t->p->partition[(left * 2 + above) + bsl * 4][0];
    int part;
    if (has_rows && has_cols)
        part = !bool_read(&t->b, pr[0])   ? 0
               : !bool_read(&t->b, pr[1]) ? 1
               : !bool_read(&t->b, pr[2]) ? 2
                                          : 3;
    else if (!has_rows && has_cols)
        part = bool_read(&t->b, pr[1]) ? 3 : 1;
    else if (has_rows && !has_cols)
        part = bool_read(&t->b, pr[2]) ? 3 : 2;
    else
        part = 3;
    int sub = SUBSZ[part][bsl];
    if (!hbs)
        decode_block(t, mr, mc, sub);
    else
        switch (part)
        {
        case 0:
            decode_block(t, mr, mc, sub);
            break;
        case 1:
            decode_block(t, mr, mc, sub);
            if (has_rows)
                decode_block(t, mr + hbs, mc, sub);
            break;
        case 2:
            decode_block(t, mr, mc, sub);
            if (has_cols)
                decode_block(t, mr, mc + hbs, sub);
            break;
        default:
            decode_partition(t, mr, mc, bsl - 1);
            decode_partition(t, mr, mc + hbs, bsl - 1);
            decode_partition(t, mr + hbs, mc, bsl - 1);
            decode_partition(t, mr + hbs, mc + hbs, bsl - 1);
        }
    if (bsl == 0 || part != 3)
        for (uint32_t i = 0; i < n8; i++)
        {
            t->a_part[mc + i] = PCTX[sub][0];
            t->l_part[(((mr & 7) + i)) & 7] = PCTX[sub][1];
        }
}

static void read_mv_probs(Bool *b, Probs *p, int allow_hp)
{
    int i,j;
    for (i=0;i<3;i++) diff_update(b, &p->mv_joint[i]);
    for (i=0;i<2;i++){
        diff_update(b, &p->mv_sign[i]);
        for(j=0;j<10;j++) diff_update(b, &p->mv_class[i][j]);
        diff_update(b, &p->mv_class0_bit[i]);
        for(j=0;j<10;j++) diff_update(b, &p->mv_bits[i][j]);
        for(j=0;j<2;j++) for(int k=0;k<3;k++) diff_update(b,&p->mv_class0_fr[i][j][k]);
        for(j=0;j<3;j++) diff_update(b,&p->mv_fr[i][j]);
        if (allow_hp){ diff_update(b,&p->mv_class0_hp[i]); diff_update(b,&p->mv_hp[i]); }
    }
}

static int read_compressed(Bool *b, const vp9_header *h, Probs *p)
{
    int tx_mode = 0, i, j, k, m;
    if (!h->lossless)
    {
        tx_mode = (int)bool_lit(b, 2);
        if (tx_mode == 3)
            tx_mode += (int)bool_lit(b, 1);
    }
    if (tx_mode == 4)
    {
        for (i = 0; i < 2; i++)
            diff_update(b, &p->tx8[i][0]);
        for (i = 0; i < 2; i++)
            for (j = 0; j < 2; j++)
                diff_update(b, &p->tx16[i][j]);
        for (i = 0; i < 2; i++)
            for (j = 0; j < 3; j++)
                diff_update(b, &p->tx32[i][j]);
    }
    /* coef probs */
    for (int tx = 0; tx <= TXMODE_MAX[tx_mode]; tx++)
        if (bool_lit(b, 1))
            for (int pt = 0; pt < 2; pt++)
                for (int rt = 0; rt < 2; rt++)
                    for (int band = 0; band < 6; band++)
                        for (k = 0; k < (band == 0 ? 3 : 6); k++)
                            for (m = 0; m < 3; m++)
                                diff_update(b, &p->coef[tx][pt][rt][band][k][m]);
    for (k = 0; k < 3; k++)
        diff_update(b, &p->skip[k]);

    if (!h->key && !h->intra_only)
    {
        /* inter mode probs */
        for (i=0;i<7;i++) for(j=0;j<3;j++) diff_update(b, &p->inter_mode[i][j]);
        for (i=0;i<4;i++) for(j=0;j<2;j++) diff_update(b, &p->interp_filter[i][j]);
        for (i=0;i<4;i++) diff_update(b, &p->is_inter[i]);
        for (i=0;i<5;i++) diff_update(b, &p->comp_mode[i]);
        for (i=0;i<5;i++) for(j=0;j<2;j++) diff_update(b, &p->single_ref[i][j]);
        for (i=0;i<5;i++) diff_update(b, &p->comp_ref[i]);
        for (i=0;i<4;i++) for(j=0;j<9;j++) diff_update(b, &p->y_mode[i][j]);
        for (i=0;i<10;i++) for(j=0;j<9;j++) diff_update(b, &p->uv_mode[i][j]);
        for (i=0;i<16;i++) for(j=0;j<3;j++) diff_update(b, &p->partition[i][j]);
        read_mv_probs(b, p, h->allow_high_precision_mv);
    }
    else
    {
        /* key/intra-only partition probs are stored separately in kf tables in libvpx,
           but bitstream updates partition probs in compressed header for non-kf? 
           For keyframes, partition probs come from kf defaults and are not updated here.
           Our existing code uses KF_PARTITION_PROBS constant directly. */
        (void)0;
    }
    return tx_mode;
}
static void init_probs(Probs *p)
{
    memset(p, 0, sizeof(*p));
    /* coef defaults: libvpx order [tx][plane_type][ref_type][band][ctx][node] */
    const int bctx[6] = {3, 6, 6, 6, 6, 6};
    for (int tx = 0; tx < 4; tx++)
        for (int pt = 0; pt < 2; pt++)
        {
            int i = 0;
            for (int ref = 0; ref < 2; ref++)
                for (int band = 0; band < 6; band++)
                    for (int ctx = 0; ctx < bctx[band]; ctx++)
                        for (int n = 0; n < 3; n++)
                            p->coef[tx][pt][ref][band][ctx][n] =
                                DEFAULT_COEF_PROBS[(tx * 2 + pt) * 216 + i++];
        }
    p->skip[0] = 192; p->skip[1] = 128; p->skip[2] = 64;
    p->tx8[0][0] = 100; p->tx8[1][0] = 66;
    p->tx16[0][0] = 20; p->tx16[0][1] = 152; p->tx16[1][0] = 15; p->tx16[1][1] = 101;
    p->tx32[0][0] = 3; p->tx32[0][1] = 136; p->tx32[0][2] = 37;
    p->tx32[1][0] = 5; p->tx32[1][1] = 52; p->tx32[1][2] = 13;
    /* inter defaults */
    static const uint8_t inter_mode[7][3] = {{2,173,34},{7,145,85},{7,166,63},{7,94,66},{8,64,46},{17,81,31},{25,29,30}};
    memcpy(p->inter_mode, inter_mode, sizeof(inter_mode));
    static const uint8_t interp[4][2] = {{235,162},{36,255},{34,3},{149,144}};
    memcpy(p->interp_filter, interp, sizeof(interp));
    p->is_inter[0]=9; p->is_inter[1]=102; p->is_inter[2]=187; p->is_inter[3]=225;
    p->comp_mode[0]=239; p->comp_mode[1]=183; p->comp_mode[2]=119; p->comp_mode[3]=96; p->comp_mode[4]=41;
    static const uint8_t sref[5][2]={{33,16},{77,74},{142,142},{172,170},{238,247}};
    memcpy(p->single_ref,sref,sizeof(sref));
    p->comp_ref[0]=50; p->comp_ref[1]=126; p->comp_ref[2]=123; p->comp_ref[3]=221; p->comp_ref[4]=226;
    /* y/uv/partition inter defaults */
    static const uint8_t ydef[4][9]={{65,32,18,144,162,194,41,51,98},{132,68,18,165,217,196,45,40,78},{173,80,19,176,240,193,64,35,46},{221,135,38,194,248,121,96,85,29}};
    memcpy(p->y_mode,ydef,sizeof(ydef));
    static const uint8_t uvdef[10][9]={{120,7,76,176,208,192,28,128,63},{48,12,154,155,139,139,63,88,60},{67,25,137,35,129,135,68,131,46},{97,33,44,87,163,104,22,126,65},{92,66,37,106,167,121,39,104,71},{61,28,18,152,207,196,45,69,116},{107,66,32,73,152,100,20,131,101},{126,67,36,52,136,78,15,120,117},{82,55,38,42,115,66,17,119,110},{81,48,40,69,96,67,14,100,82}};
    memcpy(p->uv_mode,uvdef,sizeof(uvdef));
    /* inter partition defaults (used for non-kf; kf path overwrites with kf table) */
    static const uint8_t pdef[16][3]={{199,122,141},{147,63,159},{148,133,118},{121,104,114},{174,73,87},{92,41,83},{82,99,50},{53,39,39},{177,58,59},{68,26,63},{52,79,25},{17,14,12},{222,34,30},{72,16,44},{58,32,12},{10,7,6}};
    memcpy(p->partition,pdef,sizeof(pdef));
    /* mv defaults */
    p->mv_joint[0]=32; p->mv_joint[1]=64; p->mv_joint[2]=96;
    for(int c=0;c<2;c++){p->mv_sign[c]=128; p->mv_class0_bit[c]=c?208:216; p->mv_class0_hp[c]=160; p->mv_hp[c]=128;}
    static const uint8_t cls[2][10]={{224,144,192,168,192,176,192,198,198,245},{216,128,176,160,176,176,192,198,198,208}};
    static const uint8_t bitsd[10]={136,140,148,160,176,192,224,234,234,240};
    static const uint8_t frd[3]={64,96,64};
    for(int c=0;c<2;c++){memcpy(p->mv_class[c],cls[c],10);memcpy(p->mv_bits[c],bitsd,10);memcpy(p->mv_fr[c],frd,3);p->mv_class0_fr[c][0][0]=128;p->mv_class0_fr[c][0][1]=128;p->mv_class0_fr[c][0][2]=64;p->mv_class0_fr[c][1][0]=96;p->mv_class0_fr[c][1][1]=112;p->mv_class0_fr[c][1][2]=64;}
}

#ifdef VP9_RECON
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
    uint8_t a_part[8], a_skip[8], a_tx[8], a_mode[16], a_nz[3][16], l_part[8], l_skip[8], l_tx[8],
        l_mode[16], l_nz[3][16];
} Ckpt;
static void ck_save(Tile *t, Ckpt *k, int mc)
{
    k->b = t->b;
    for (int i = 0; i < 8; i++)
    {
        k->a_part[i] = t->a_part[mc + i];
        k->a_skip[i] = t->a_skip[mc + i];
        k->a_tx[i] = t->a_tx[mc + i];
        k->l_part[i] = t->l_part[i];
        k->l_skip[i] = t->l_skip[i];
        k->l_tx[i] = t->l_tx[i];
    }
    for (int i = 0; i < 16; i++)
    {
        k->a_mode[i] = t->a_mode[2 * mc + i];
        k->l_mode[i] = t->l_mode[i];
    }
    for (int p = 0; p < 3; p++)
        for (int i = 0; i < 16; i++)
        {
            k->a_nz[p][i] = t->a_nz[p][((mc * 2) >> (p > 0)) + i];
            k->l_nz[p][i] = t->l_nz[p][i];
        }
}
static void ck_restore(Tile *t, const Ckpt *k, int mc)
{
    t->b = k->b;
    for (int i = 0; i < 8; i++)
    {
        t->a_part[mc + i] = k->a_part[i];
        t->a_skip[mc + i] = k->a_skip[i];
        t->a_tx[mc + i] = k->a_tx[i];
        t->l_part[i] = k->l_part[i];
        t->l_skip[i] = k->l_skip[i];
        t->l_tx[i] = k->l_tx[i];
    }
    for (int i = 0; i < 16; i++)
    {
        t->a_mode[2 * mc + i] = k->a_mode[i];
        t->l_mode[i] = k->l_mode[i];
    }
    for (int p = 0; p < 3; p++)
        for (int i = 0; i < 16; i++)
        {
            t->a_nz[p][((mc * 2) >> (p > 0)) + i] = k->a_nz[p][i];
            t->l_nz[p][i] = k->l_nz[p][i];
        }
}
static void lean_run(Tile *t, const vp9_header *h, vp9_sink sink, void *su)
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
            t->l_part[i] = t->l_skip[i] = t->l_tx[i] = 0;
        for (int i = 0; i < 16; i++)
            t->l_mode[i] = 0;
        for (int p2 = 0; p2 < 3; p2++)
            for (int i = 0; i < 16; i++)
                t->l_nz[p2][i] = 0;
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
#endif

static uint32_t tile_mi_offset(uint32_t idx, uint32_t mi_size, int log2_tiles)
{
    uint32_t sb_count = (mi_size + 7) >> 3;
    uint32_t offset = ((idx * sb_count) >> log2_tiles) << 3;
    return offset < mi_size ? offset : mi_size;
}

typedef struct
{
    vp9_dev *d;
    const vp9_header *h;
    const Probs *probs;
    uint32_t frame_id, compressed_header_offset;
    uint32_t compressed_header_size;
    int tx_mode;
    vp9_stats stats;
    vp9_row_checkpoint_sink sink;
    void *sink_ctx;
    int error;
} IntraIndexContext;

static int scan_intra_tile(void *opaque, const vp9_tile_index_entry *tile)
{
    IntraIndexContext *ctx = opaque;
    vp9_header tile_header = *ctx->h;
    uint32_t mi_col_start =
        tile_mi_offset(tile->col, ctx->h->mi_cols, ctx->h->log2_tc);
    uint32_t mi_col_end =
        tile_mi_offset((uint32_t)tile->col + 1, ctx->h->mi_cols, ctx->h->log2_tc);
    uint32_t mi_row_start =
        tile_mi_offset(tile->row, ctx->h->mi_rows, ctx->h->log2_tr);
    uint32_t mi_row_end =
        tile_mi_offset((uint32_t)tile->row + 1, ctx->h->mi_rows, ctx->h->log2_tr);
    if (mi_col_end <= mi_col_start || mi_row_end <= mi_row_start)
    {
        ctx->error = VP9_CORRUPT;
        return 1;
    }

    tile_header.mi_cols = mi_col_end - mi_col_start;
    tile_header.mi_rows = mi_row_end - mi_row_start;
    if (tile_header.mi_cols > MAXW_MI)
    {
        ctx->error = VP9_TOO_WIDE;
        return 1;
    }

    Tile t = {0};
    t.h = &tile_header;
    t.p = ctx->probs;
    t.tx_mode = ctx->tx_mode;
#ifdef VP9_RECON
    t.pass = -1;
#endif
    if (bool_init(&t.b, ctx->d, tile->offset, tile->size))
    {
        ctx->error = VP9_BAD_MARKER;
        return 1;
    }
    t.st = ctx->stats;
    uint32_t consumed_before = ctx->stats.consumed;
    uint32_t over_before = ctx->stats.over;
    if (UINT32_MAX - t.st.tile_bytes < tile->size)
    {
        ctx->error = VP9_CORRUPT;
        return 1;
    }
    t.st.tile_bytes += tile->size;
    t.st.tx_mode = ctx->tx_mode;

    for (uint32_t mr = 0; mr < tile_header.mi_rows; mr += 8)
    {
        for (int i = 0; i < 8; i++)
            t.l_part[i] = t.l_skip[i] = t.l_tx[i] = 0;
        for (int i = 0; i < 16; i++)
            t.l_mode[i] = 0;
        for (int p = 0; p < 3; p++)
            for (int i = 0; i < 16; i++)
                t.l_nz[p][i] = 0;

        vp9_row_checkpoint checkpoint = {0};
        checkpoint.frame_id = ctx->frame_id;
        checkpoint.tile_index = tile->tile_index;
        checkpoint.tile_col = tile->col;
        checkpoint.tile_row = tile->row;
        checkpoint.sb_row = mr >> 3;
        checkpoint.mi_cols = tile_header.mi_cols;
        checkpoint.mi_rows = tile_header.mi_rows;
        checkpoint.tile_mi_col_start = mi_col_start;
        checkpoint.tile_mi_row_start = mi_row_start;
        checkpoint.tile_offset = tile->offset;
        checkpoint.tile_size = tile->size;
        checkpoint.tile_bytes = t.st.tile_bytes;
        checkpoint.compressed_header_offset = ctx->compressed_header_offset;
        checkpoint.compressed_header_size = ctx->compressed_header_size;
        checkpoint.blocks = t.st.blocks;
        checkpoint.eob_sum = t.st.eob_sum;
        checkpoint.nz_blocks = t.st.nz_blocks;
        checkpoint.consumed_before = consumed_before;
        checkpoint.over_before = over_before;
        checkpoint.bool_value = t.b.value;
        checkpoint.bool_range = t.b.range;
        checkpoint.bool_pos = t.b.pos;
        checkpoint.bool_end = t.b.end;
        checkpoint.bool_over = t.b.over;
        checkpoint.bool_cur = t.b.cur;
        checkpoint.bool_bits = t.b.bits;
        checkpoint.bool_wpos = t.b.wpos;
        checkpoint.bool_wlen = t.b.wlen;
        for (int i = 0; i < 16; i++)
            checkpoint.bool_window[i] = t.b.win[i];
        checkpoint.tx_mode = ctx->tx_mode;
        checkpoint.above_partition = t.a_part;
        checkpoint.above_skip = t.a_skip;
        checkpoint.above_tx = t.a_tx;
        checkpoint.above_mode = t.a_mode;
        checkpoint.above_partition_size = tile_header.mi_cols + 8;
        checkpoint.above_skip_size = tile_header.mi_cols + 8;
        checkpoint.above_tx_size = tile_header.mi_cols + 8;
        checkpoint.above_mode_size = 2 * tile_header.mi_cols + 16;
        for (int p = 0; p < 3; p++)
            checkpoint.above_nz[p] = t.a_nz[p];
        checkpoint.above_nz_size = 2 * tile_header.mi_cols + 16;
        if (ctx->sink(ctx->sink_ctx, &checkpoint))
        {
            ctx->error = VP9_IO_ERROR;
            return 1;
        }

        for (uint32_t mc = 0; mc < tile_header.mi_cols; mc += 8)
            decode_partition(&t, mr, mc, 3);
    }

    uint32_t consumed = bool_consumed(&t.b, tile->offset);
    if (UINT32_MAX - consumed_before < consumed || UINT32_MAX - over_before < t.b.over)
    {
        ctx->error = VP9_CORRUPT;
        return 1;
    }
    ctx->stats = t.st;
    ctx->stats.consumed = consumed_before + consumed;
    ctx->stats.over = over_before + t.b.over;
    return 0;
}

static void tile_mi_range(uint32_t idx, uint32_t n, uint32_t log2, uint32_t *start, uint32_t *end)
{
    uint32_t mi = ((n + 7) >> 3) << 3;
    uint32_t base = (mi >> log2) & ~7u;
    uint32_t s = 0;
    for (uint32_t i = 0; i < idx; i++)
    {
        uint32_t size = base + ((i < (mi & ((1u << log2) - 1))) ? 8 : 0);
        s += size;
    }
    uint32_t size = base + ((idx < (mi & ((1u << log2) - 1))) ? 8 : 0);
    *start = s;
    *end = s + size;
    if (*end > n)
        *end = n;
}

typedef struct
{
    vp9_dev *d;
    const vp9_header *h;
    const Probs *probs;
    vp9_stats *stats;
    int tx_mode;
    int error;
} DecodeTileCtx;

static int decode_tile_normal(void *opaque, const vp9_tile_index_entry *tile)
{
    DecodeTileCtx *ctx = opaque;
    if (ctx->error)
        return 1;
    uint32_t mi_col_start = 0, mi_col_end = 0, mi_row_start = 0, mi_row_end = 0;
    tile_mi_range(tile->col, ctx->h->mi_cols, ctx->h->log2_tc, &mi_col_start, &mi_col_end);
    tile_mi_range(tile->row, ctx->h->mi_rows, ctx->h->log2_tr, &mi_row_start, &mi_row_end);
    if (mi_col_end <= mi_col_start || mi_row_end <= mi_row_start ||
        mi_col_end - mi_col_start > MAXW_MI)
    {
        ctx->error = (mi_col_end - mi_col_start > MAXW_MI) ? VP9_TOO_WIDE : VP9_CORRUPT;
        return 1;
    }

    vp9_header th = *ctx->h;
    th.mi_cols = mi_col_end - mi_col_start;
    th.mi_rows = mi_row_end - mi_row_start;
    Tile t = {0};
    t.h = &th;
    t.p = ctx->probs;
    t.tx_mode = ctx->tx_mode;
    uint8_t *z = (uint8_t *)&t.a_part;
    for (uint32_t i = 0; i < sizeof(Tile) - ((uint8_t *)&t.a_part - (uint8_t *)&t); i++)
        z[i] = 0;
    for (int i = 0; i < 1024; i++)
        t.coef[i] = 0;
    int e = bool_init(&t.b, ctx->d, tile->offset, tile->size);
    if (e)
    {
        ctx->error = e;
        return 1;
    }
    t.st = (vp9_stats){0};
    t.st.tile_bytes = tile->size;
    t.st.tx_mode = ctx->tx_mode;

    for (uint32_t mr = 0; mr < th.mi_rows; mr += 8)
    {
        for (int i = 0; i < 8; i++)
            t.l_part[i] = t.l_skip[i] = t.l_tx[i] = 0;
        for (int i = 0; i < 16; i++)
            t.l_mode[i] = 0;
        for (int p2 = 0; p2 < 3; p2++)
            for (int i = 0; i < 16; i++)
                t.l_nz[p2][i] = 0;
        for (uint32_t mc = 0; mc < th.mi_cols; mc += 8)
            decode_partition(&t, mr, mc, 3);
    }
    ctx->stats->blocks += t.st.blocks;
    ctx->stats->eob_sum += t.st.eob_sum;
    ctx->stats->nz_blocks += t.st.nz_blocks;
    ctx->stats->tile_bytes += t.st.tile_bytes;
    ctx->stats->consumed += bool_consumed(&t.b, tile->offset);
    ctx->stats->over += t.b.over;
    return 0;
}

static int decode_intra(vp9_dev *d,
                        uint32_t off,
                        uint32_t len,
                        vp9_header *h,
                        vp9_stats *s,
                        vp9_recon *rc,
                        vp9_sink sink,
                        void *su,
                        uint32_t frame_id,
                        vp9_row_checkpoint_sink checkpoint_sink,
                        void *checkpoint_ctx)
{
    (void)rc;
    (void)sink;
    (void)su;
    int e = parse_header(d, off, len, 0, h);
    if (e)
        return e;
    if (s)
        *s = (vp9_stats){0};
    if (h->show_existing)
        return VP9_OK;
    if (checkpoint_sink && (!h->key || !h->intra_only == 0))
    {    }
    if (checkpoint_sink && !h->key)
        return VP9_UNSUPPORTED;
    Probs probs;
    init_probs(&probs);
    uint32_t cstart = off + h->hdr_bytes;
    Bool cb;
    if ((e = bool_init(&cb, d, cstart, h->comp_size)))
        return e;
    int tx_mode = read_compressed(&cb, h, &probs);
    uint32_t tstart = cstart + h->comp_size, tsize = off + len - tstart;
    if (checkpoint_sink)
    {
        IntraIndexContext ctx = {0};
        ctx.d = d;
        ctx.h = h;
        ctx.probs = &probs;
        ctx.frame_id = frame_id;
        ctx.compressed_header_offset = cstart;
        ctx.compressed_header_size = h->comp_size;
        ctx.tx_mode = tx_mode;
        ctx.sink = checkpoint_sink;
        ctx.sink_ctx = checkpoint_ctx;

        vp9_index_entry frame = {0};
        frame.frame_id = frame_id;
        frame.frame_offset = off;
        frame.frame_size = len;
        frame.hdr_bytes = h->hdr_bytes;
        frame.comp_size = h->comp_size;
        frame.tile_cols_log2 = (uint8_t)h->log2_tc;
        frame.tile_rows_log2 = (uint8_t)h->log2_tr;
        e = vp9_index_frame_tiles(d, &frame, scan_intra_tile, &ctx);
        if (e)
            return ctx.error ? ctx.error : e;
        if (s)
            *s = ctx.stats;
        return VP9_OK;
    }

    /* Tiled decode (normal parse path): iterate tiles. */
    if (h->log2_tc || h->log2_tr)
    {
        if (h->mi_cols > MAXW_MI && h->log2_tc == 0)
            return VP9_TOO_WIDE;
        vp9_index_entry frame = {0};
        frame.frame_id = frame_id;
        frame.frame_offset = off;
        frame.frame_size = len;
        frame.hdr_bytes = h->hdr_bytes;
        frame.comp_size = h->comp_size;
        frame.tile_cols_log2 = (uint8_t)h->log2_tc;
        frame.tile_rows_log2 = (uint8_t)h->log2_tr;
        DecodeTileCtx ctx = {0};
        ctx.d = d;
        ctx.h = h;
        ctx.probs = &probs;
        ctx.stats = s;
        ctx.tx_mode = tx_mode;
        if (s)
        {
            s->tx_mode = tx_mode;
            s->tile_bytes = 0;
        }
        e = vp9_index_frame_tiles(d, &frame, decode_tile_normal, &ctx);
        if (e)
            return ctx.error ? ctx.error : e;
        if (s)
            s->tx_mode = tx_mode;
        return VP9_OK;
    }

    if (h->mi_cols > MAXW_MI)
        return VP9_TOO_WIDE;
    Tile t;
    t.h = h;
    t.p = &probs;
    t.tx_mode = tx_mode;
    uint8_t *z = (uint8_t *)&t.a_part; /* zero the context arrays */
    for (uint32_t i = 0; i < sizeof(Tile) - ((uint8_t *)&t.a_part - (uint8_t *)&t); i++)
        z[i] = 0;
#ifdef VP9_RECON
    t.rc = rc;
    t.pass = -1;
    t.lean = 0;
    for (int sg = 0; sg < 8; sg++)
    {
        int q = h->base_q;
        if (h->seg_enabled && (h->seg_feat[sg] & 1))
        {
            q = h->seg_abs ? h->seg_data[sg][0] : h->base_q + h->seg_data[sg][0];
            q = q < 0 ? 0 : q > 255 ? 255 : q;
        }
        t.dq[sg][0][0] = DC_QLOOKUP[clampq(q + h->dq[0])];
        t.dq[sg][0][1] = AC_QLOOKUP[clampq(q)];
        t.dq[sg][1][0] = DC_QLOOKUP[clampq(q + h->dq[1])];
        t.dq[sg][1][1] = AC_QLOOKUP[clampq(q + h->dq[2])];
    }
#endif
    for (int i = 0; i < 1024; i++)
        t.coef[i] = 0;
    if ((e = bool_init(&t.b, d, tstart, tsize)))
        return e;
    t.st = (vp9_stats){0};
    t.st.tile_bytes = tsize;
    t.st.tx_mode = tx_mode;
#ifdef VP9_RECON
    if (sink)
    {
        lean_run(&t, h, sink, su);
    }
    else
#endif
    {
        for (uint32_t mr = 0; mr < h->mi_rows; mr += 8)
        {
            for (int i = 0; i < 8; i++)
                t.l_part[i] = t.l_skip[i] = t.l_tx[i] = 0;
            for (int i = 0; i < 16; i++)
                t.l_mode[i] = 0;
            for (int p2 = 0; p2 < 3; p2++)
                for (int i = 0; i < 16; i++)
                    t.l_nz[p2][i] = 0;
            for (uint32_t mc = 0; mc < h->mi_cols; mc += 8)
                decode_partition(&t, mr, mc, 3);
        }
    }
    if (s)
    {
        *s = t.st;
        s->consumed = bool_consumed(&t.b, tstart);
        s->over = t.b.over;
    }
    return VP9_OK;
}

int vp9_decode_intra_frame(
    vp9_dev *d, uint32_t off, uint32_t len, vp9_header *h, vp9_stats *s, vp9_recon *rc)
{
    return decode_intra(d, off, len, h, s, rc, 0, 0, 0, 0, 0);
}
int vp9_parse_frame_header(
    vp9_dev *d, uint32_t off, uint32_t len, const vp9_ref_state *refs, vp9_header *h)
{
    return parse_header(d, off, len, refs, h);
}

int vp9_parse_frame(vp9_dev *d, uint32_t off, uint32_t len, vp9_ref_state *refs, vp9_header *h)
{
    int e = parse_header(d, off, len, refs, h);
    if (e)
        return e;
    /* show_existing does not update ref slots and does not carry coded data */
    if (!h->show_existing)
        vp9_ref_state_update(refs, h, 0);
    return VP9_OK;
}

int vp9_parse_superframe(vp9_dev *d, uint32_t off, uint32_t len, uint32_t sizes[8], uint32_t *count)
{
    if (count)
        *count = 0;
    if (!d || !d->read || !sizes || !count || len == 0)
        return VP9_CORRUPT;
    uint8_t marker = 0;
    d->read(d->ctx, off + len - 1, &marker, 1);
    /* Superframe marker: 110xxxxx */
    if ((marker & 0xe0) != 0xc0)
    {
        sizes[0] = len;
        *count = 1;
        return VP9_OK;
    }
    uint32_t bytes_per = ((marker >> 3) & 3) + 1;
    uint32_t frames = (marker & 7) + 1;
    uint32_t index_size = 2 + frames * bytes_per;
    if (index_size > len)
        return VP9_CORRUPT;
    uint8_t start_marker = 0;
    d->read(d->ctx, off + len - index_size, &start_marker, 1);
    if (start_marker != marker)
        return VP9_CORRUPT;

    uint32_t total = 0;
    for (uint32_t i = 0; i < frames; i++)
    {
        uint8_t szb[4] = {0, 0, 0, 0};
        d->read(d->ctx, off + len - index_size + 1 + i * bytes_per, szb, bytes_per);
        uint32_t sz = (uint32_t)szb[0] | ((uint32_t)szb[1] << 8) | ((uint32_t)szb[2] << 16) |
                      ((uint32_t)szb[3] << 24);
        if (sz == 0 || sz > len - index_size - total)
            return VP9_CORRUPT;
        sizes[i] = sz;
        total += sz;
    }
    if (total != len - index_size)
        return VP9_CORRUPT;
    *count = frames;
    return VP9_OK;
}

void vp9_ref_state_update(vp9_ref_state *refs, const vp9_header *h, uint32_t frame_id)
{
    if (!refs || !h || h->show_existing)
        return;
    for (uint32_t slot = 0; slot < VP9_REF_SLOTS; slot++)
    {
        if (h->refresh_frame_flags & (1u << slot))
        {
            refs->valid[slot] = 1;
            refs->w[slot] = h->w;
            refs->h[slot] = h->h;
            refs->frame_id[slot] = frame_id;
        }
    }
}
void vp9_indexer_init(vp9_indexer *indexer)
{
    if (indexer)
        *indexer = (vp9_indexer){0};
}
int vp9_indexer_add_frame(
    vp9_indexer *indexer, vp9_dev *d, uint32_t off, uint32_t len, vp9_index_entry *entry)
{
    if (!indexer || !d || !d->read || !entry || indexer->next_frame_id == UINT32_MAX)
        return VP9_CORRUPT;

    vp9_header h;
    int e = vp9_parse_frame_header(d, off, len, &indexer->refs, &h);
    if (e)
        return e;

    vp9_index_entry record = {0};
    record.frame_id = indexer->next_frame_id;
    record.frame_offset = off;
    record.frame_size = len;
    record.w = h.w;
    record.h = h.h;
    record.render_w = h.render_w;
    record.render_h = h.render_h;
    for (int i = 0; i < 3; i++)
    {
        record.ref_frame_id[i] = h.ref_frame_id[i];
        record.ref_frame_idx[i] = h.ref_frame_idx[i];
        record.ref_frame_sign_bias[i] = h.ref_frame_sign_bias[i];
    }
    record.show_existing_frame_id = h.show_existing_frame_id;
    record.hdr_bytes = h.hdr_bytes;
    record.comp_size = h.comp_size;
    record.refresh_frame_flags = h.refresh_frame_flags;
    record.show_existing_slot = h.frame_to_show_map_idx;
    record.tile_cols_log2 = (uint8_t)h.log2_tc;
    record.tile_rows_log2 = (uint8_t)h.log2_tr;
    if (h.key)
        record.flags |= VP9_INDEX_KEY;
    if (h.intra_only)
        record.flags |= VP9_INDEX_INTRA_ONLY;
    if (h.show)
        record.flags |= VP9_INDEX_SHOW;
    if (h.show_existing)
        record.flags |= VP9_INDEX_SHOW_EXISTING;

    vp9_ref_state_update(&indexer->refs, &h, indexer->next_frame_id);
    indexer->next_frame_id++;
    *entry = record;
    return VP9_OK;
}
int vp9_index_frame_tiles(
    vp9_dev *d, const vp9_index_entry *frame, vp9_tile_index_sink sink, void *ctx)
{
    if (!d || !d->read || !frame || !sink)
        return VP9_CORRUPT;
    if (frame->flags & VP9_INDEX_SHOW_EXISTING)
        return VP9_OK;
    if (frame->tile_cols_log2 > 6 || frame->tile_rows_log2 > 2 ||
        frame->tile_cols_log2 + frame->tile_rows_log2 > 8 ||
        frame->frame_offset > UINT32_MAX - frame->frame_size ||
        frame->hdr_bytes > frame->frame_size ||
        frame->comp_size > frame->frame_size - frame->hdr_bytes)
        return VP9_CORRUPT;

    uint32_t cols = 1u << frame->tile_cols_log2;
    uint32_t rows = 1u << frame->tile_rows_log2;
    uint32_t tile_count = cols * rows;
    uint32_t pos = frame->frame_offset + frame->hdr_bytes + frame->comp_size;
    uint32_t end = frame->frame_offset + frame->frame_size;
    for (uint32_t tile_index = 0; tile_index < tile_count; tile_index++)
    {
        uint32_t tile_size;
        if (tile_index + 1 == tile_count)
            tile_size = end - pos;
        else
        {
            if (end - pos < 4)
                return VP9_CORRUPT;
            uint8_t size_bytes[4];
            d->read(d->ctx, pos, size_bytes, sizeof(size_bytes));
            uint32_t size_minus_one = (uint32_t)size_bytes[0] |
                                      (uint32_t)size_bytes[1] << 8 |
                                      (uint32_t)size_bytes[2] << 16 |
                                      (uint32_t)size_bytes[3] << 24;
            if (size_minus_one == UINT32_MAX)
                return VP9_CORRUPT;
            tile_size = size_minus_one + 1;
            pos += 4;
            if (tile_size > end - pos)
                return VP9_CORRUPT;
        }

        vp9_tile_index_entry tile = {0};
        tile.frame_id = frame->frame_id;
        tile.tile_index = tile_index;
        tile.offset = pos;
        tile.size = tile_size;
        tile.col = (uint8_t)(tile_index % cols);
        tile.row = (uint8_t)(tile_index / cols);
        if (sink(ctx, &tile))
            return VP9_IO_ERROR;
        pos += tile_size;
    }
    return pos == end ? VP9_OK : VP9_CORRUPT;
}
int vp9_parse_intra_frame(vp9_dev *d, uint32_t off, uint32_t len, vp9_header *h, vp9_stats *s)
{
    return decode_intra(d, off, len, h, s, 0, 0, 0, 0, 0, 0);
}
#ifdef VP9_RECON
int vp9_lean_decode_intra(
    vp9_dev *d, uint32_t off, uint32_t len, vp9_header *h, vp9_stats *s, vp9_sink sink, void *su)
{
    return decode_intra(d, off, len, h, s, 0, sink, su, 0, 0, 0);
}
#endif
int vp9_index_intra_rows(vp9_dev *d,
                         uint32_t off,
                         uint32_t len,
                         uint32_t frame_id,
                         vp9_header *h,
                         vp9_stats *s,
                         vp9_row_checkpoint_sink sink,
                         void *ctx)
{
    if (!d || !d->read || !sink || !h || !s)
        return VP9_CORRUPT;
    return decode_intra(d, off, len, h, s, 0, 0, 0, frame_id, sink, ctx);
}
int vp9_parse_intra_resume(
    vp9_dev *d, const vp9_header *h, const vp9_row_checkpoint *checkpoint, vp9_stats *s)
{
    if (!d || !d->read || !h || !checkpoint || !s || !h->key || h->log2_tc > 6 ||
        h->log2_tr > 2 || h->log2_tc + h->log2_tr > 8)
        return VP9_CORRUPT;

    uint32_t tile_cols = 1u << h->log2_tc, tile_rows = 1u << h->log2_tr;
    if (checkpoint->tile_col >= tile_cols || checkpoint->tile_row >= tile_rows ||
        checkpoint->tile_index != (uint32_t)checkpoint->tile_row * tile_cols +
                                       checkpoint->tile_col)
        return VP9_CORRUPT;
    uint32_t mi_col_start = tile_mi_offset(checkpoint->tile_col, h->mi_cols, h->log2_tc);
    uint32_t mi_col_end =
        tile_mi_offset((uint32_t)checkpoint->tile_col + 1, h->mi_cols, h->log2_tc);
    uint32_t mi_row_start = tile_mi_offset(checkpoint->tile_row, h->mi_rows, h->log2_tr);
    uint32_t mi_row_end =
        tile_mi_offset((uint32_t)checkpoint->tile_row + 1, h->mi_rows, h->log2_tr);
    if (mi_col_end <= mi_col_start || mi_row_end <= mi_row_start ||
        checkpoint->tile_mi_col_start != mi_col_start ||
        checkpoint->tile_mi_row_start != mi_row_start ||
        checkpoint->mi_cols != mi_col_end - mi_col_start ||
        checkpoint->mi_rows != mi_row_end - mi_row_start ||
        checkpoint->mi_cols > MAXW_MI ||
        checkpoint->sb_row >= ((checkpoint->mi_rows + 7) >> 3) ||
        checkpoint->tx_mode < 0 || checkpoint->tx_mode > 4 ||
        checkpoint->above_partition_size != checkpoint->mi_cols + 8 ||
        checkpoint->above_skip_size != checkpoint->mi_cols + 8 ||
        checkpoint->above_tx_size != checkpoint->mi_cols + 8 ||
        checkpoint->above_mode_size != 2 * checkpoint->mi_cols + 16 ||
        checkpoint->above_nz_size != 2 * checkpoint->mi_cols + 16 ||
        !checkpoint->above_partition || !checkpoint->above_skip || !checkpoint->above_tx ||
        !checkpoint->above_mode || !checkpoint->above_nz[0] || !checkpoint->above_nz[1] ||
        !checkpoint->above_nz[2] ||
        checkpoint->tile_offset > UINT32_MAX - checkpoint->tile_size ||
        checkpoint->bool_end != checkpoint->tile_offset + checkpoint->tile_size ||
        checkpoint->tile_bytes < checkpoint->tile_size ||
        checkpoint->compressed_header_size != h->comp_size ||
        checkpoint->compressed_header_offset >
            UINT32_MAX - checkpoint->compressed_header_size ||
        checkpoint->compressed_header_offset + checkpoint->compressed_header_size >
            checkpoint->tile_offset ||
        checkpoint->bool_pos < checkpoint->tile_offset ||
        checkpoint->bool_pos > checkpoint->bool_end || checkpoint->bool_range < 128 ||
        checkpoint->bool_range > 255 || checkpoint->bool_bits > 8 ||
        checkpoint->bool_wpos > checkpoint->bool_wlen || checkpoint->bool_wlen > 16)
        return VP9_CORRUPT;

    vp9_header tile_header = *h;
    tile_header.mi_cols = checkpoint->mi_cols;
    tile_header.mi_rows = checkpoint->mi_rows;
    Probs probs;
    init_probs(&probs);
    Bool compressed;
    int e = bool_init(
        &compressed, d, checkpoint->compressed_header_offset, checkpoint->compressed_header_size);
    if (e)
        return e;
    int tx_mode = read_compressed(&compressed, &tile_header, &probs);
    if (compressed.over || tx_mode != checkpoint->tx_mode)
        return VP9_CORRUPT;

    Tile t = {0};
    t.h = &tile_header;
    t.p = &probs;
    t.tx_mode = tx_mode;
    uint8_t *z = (uint8_t *)&t.a_part;
    for (uint32_t i = 0; i < sizeof(Tile) - ((uint8_t *)&t.a_part - (uint8_t *)&t); i++)
        z[i] = 0;
    t.b.d = d;
    t.b.value = checkpoint->bool_value;
    t.b.range = checkpoint->bool_range;
    t.b.pos = checkpoint->bool_pos;
    t.b.end = checkpoint->bool_end;
    t.b.cur = checkpoint->bool_cur;
    t.b.bits = checkpoint->bool_bits;
    t.b.wpos = checkpoint->bool_wpos;
    t.b.wlen = checkpoint->bool_wlen;
    t.b.over = checkpoint->bool_over;
    for (int i = 0; i < 16; i++)
        t.b.win[i] = checkpoint->bool_window[i];
    t.st.blocks = checkpoint->blocks;
    t.st.eob_sum = checkpoint->eob_sum;
    t.st.nz_blocks = checkpoint->nz_blocks;
    t.st.tile_bytes = checkpoint->tile_bytes;
    t.st.consumed = checkpoint->consumed_before;
    t.st.over = checkpoint->over_before;
    t.st.tx_mode = tx_mode;
    for (uint32_t i = 0; i < checkpoint->above_partition_size; i++)
    {
        t.a_part[i] = checkpoint->above_partition[i];
        t.a_skip[i] = checkpoint->above_skip[i];
        t.a_tx[i] = checkpoint->above_tx[i];
    }
    for (uint32_t i = 0; i < checkpoint->above_mode_size; i++)
    {
        t.a_mode[i] = checkpoint->above_mode[i];
        for (int p = 0; p < 3; p++)
            t.a_nz[p][i] = checkpoint->above_nz[p][i];
    }

    for (uint32_t mr = checkpoint->sb_row << 3; mr < tile_header.mi_rows; mr += 8)
    {
        for (int i = 0; i < 8; i++)
            t.l_part[i] = t.l_skip[i] = t.l_tx[i] = 0;
        for (int i = 0; i < 16; i++)
            t.l_mode[i] = 0;
        for (int p = 0; p < 3; p++)
            for (int i = 0; i < 16; i++)
                t.l_nz[p][i] = 0;
        for (uint32_t mc = 0; mc < tile_header.mi_cols; mc += 8)
            decode_partition(&t, mr, mc, 3);
    }
    *s = t.st;
    uint32_t consumed = bool_consumed(&t.b, checkpoint->tile_offset);
    if (UINT32_MAX - checkpoint->consumed_before < consumed ||
        UINT32_MAX - checkpoint->over_before < t.b.over)
        return VP9_CORRUPT;
    s->consumed = checkpoint->consumed_before + consumed;
    s->over = checkpoint->over_before + t.b.over;
    return VP9_OK;
}
