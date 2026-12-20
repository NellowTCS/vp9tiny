#include "probs.h"

#include "decode_tables.h"
#include "tables.h"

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

/* MV probabilities use their own update syntax (libvpx update_mv_probs). */
static void update_mv_prob(Bool *b, uint8_t *p)
{
    if (bool_read(b, 252))
        *p = (uint8_t)((bool_lit(b, 7) << 1) | 1);
}

static void read_mv_probs(Bool *b, Probs *p, int allow_hp)
{
    int i, j, k;
    for (i = 0; i < 3; i++)
        update_mv_prob(b, &p->mv_joint[i]);
    for (i = 0; i < 2; i++)
    {
        update_mv_prob(b, &p->mv_sign[i]);
        for (j = 0; j < 10; j++)
            update_mv_prob(b, &p->mv_class[i][j]);
        update_mv_prob(b, &p->mv_class0_bit[i]);
        for (j = 0; j < 10; j++)
            update_mv_prob(b, &p->mv_bits[i][j]);
    }
    for (i = 0; i < 2; i++)
    {
        for (j = 0; j < 2; j++)
            for (k = 0; k < 3; k++)
                update_mv_prob(b, &p->mv_class0_fr[i][j][k]);
        for (j = 0; j < 3; j++)
            update_mv_prob(b, &p->mv_fr[i][j]);
    }
    if (allow_hp)
        for (i = 0; i < 2; i++)
        {
            update_mv_prob(b, &p->mv_class0_hp[i]);
            update_mv_prob(b, &p->mv_hp[i]);
        }
}

int read_compressed(Bool *b, vp9_header *h, Probs *p)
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
        /* same order as libvpx read_compressed_header() */
        for (i = 0; i < 7; i++)
            for (j = 0; j < 3; j++)
                diff_update(b, &p->inter_mode[i][j]);
        if (h->interpolation_filter == SWITCHABLE)
            for (i = 0; i < 4; i++)
                for (j = 0; j < 2; j++)
                    diff_update(b, &p->interp_filter[i][j]);
        for (i = 0; i < 4; i++)
            diff_update(b, &p->is_inter[i]);

        /* reference_mode lives in the compressed header */
        int compound_allowed =
            !(h->ref_frame_sign_bias[0] == h->ref_frame_sign_bias[1] &&
              h->ref_frame_sign_bias[0] == h->ref_frame_sign_bias[2]);
        if (compound_allowed)
            h->refmode = !bool_read(b, 128)
                             ? SINGLE_REFERENCE
                             : (bool_read(b, 128) ? REFERENCE_MODE_SELECT : COMPOUND_REFERENCE);
        else
            h->refmode = SINGLE_REFERENCE;

        if (h->refmode == REFERENCE_MODE_SELECT)
            for (i = 0; i < 5; i++)
                diff_update(b, &p->comp_mode[i]);
        if (h->refmode != COMPOUND_REFERENCE)
            for (i = 0; i < 5; i++)
            {
                diff_update(b, &p->single_ref[i][0]);
                diff_update(b, &p->single_ref[i][1]);
            }
        if (h->refmode != SINGLE_REFERENCE)
            for (i = 0; i < 5; i++)
                diff_update(b, &p->comp_ref[i]);
        for (i = 0; i < 4; i++)
            for (j = 0; j < 9; j++)
                diff_update(b, &p->y_mode[i][j]);
        for (i = 0; i < 16; i++)
            for (j = 0; j < 3; j++)
                diff_update(b, &p->partition[i][j]);
        read_mv_probs(b, p, h->allow_high_precision_mv);
    }
    return tx_mode;
}

void init_probs(Probs *p)
{
    memset(p, 0, sizeof(*p));
    /* coef defaults: libvpx order [tx][plane_type][ref_type][band][ctx][node] */
    const int bctx[6] = {3, 6, 6, 6, 6, 6};
    for (int tx = 0; tx < 4; tx++)
        for (int pt = 0; pt < 2; pt++)
        {
            /* the generated table keeps all 6 contexts per band: stride 216 */
            const uint8_t *src = &DEFAULT_COEF_PROBS[(tx * 2 + pt) * 216];
            for (int ref = 0; ref < 2; ref++)
                for (int band = 0; band < 6; band++)
                    for (int ctx = 0; ctx < bctx[band]; ctx++)
                        for (int n = 0; n < 3; n++)
                            p->coef[tx][pt][ref][band][ctx][n] =
                                src[((ref * 6 + band) * 6 + ctx) * 3 + n];
        }
    p->skip[0] = 192;
    p->skip[1] = 128;
    p->skip[2] = 64;
    p->tx8[0][0] = 100;
    p->tx8[1][0] = 66;
    p->tx16[0][0] = 20;
    p->tx16[0][1] = 152;
    p->tx16[1][0] = 15;
    p->tx16[1][1] = 101;
    p->tx32[0][0] = 3;
    p->tx32[0][1] = 136;
    p->tx32[0][2] = 37;
    p->tx32[1][0] = 5;
    p->tx32[1][1] = 52;
    p->tx32[1][2] = 13;
    /* inter defaults */
    static const uint8_t inter_mode[7][3] = {{2, 173, 34},  {7, 145, 85},  {7, 166, 63},
                                            {7, 94, 66},   {8, 64, 46},   {17, 81, 31},
                                            {25, 29, 30}};
    memcpy(p->inter_mode, inter_mode, sizeof(inter_mode));
    static const uint8_t interp[4][2] = {{235, 162}, {36, 255}, {34, 3}, {149, 144}};
    memcpy(p->interp_filter, interp, sizeof(interp));
    p->is_inter[0] = 9;
    p->is_inter[1] = 102;
    p->is_inter[2] = 187;
    p->is_inter[3] = 225;
    p->comp_mode[0] = 239;
    p->comp_mode[1] = 183;
    p->comp_mode[2] = 119;
    p->comp_mode[3] = 96;
    p->comp_mode[4] = 41;
    static const uint8_t sref[5][2] = {{33, 16}, {77, 74}, {142, 142}, {172, 170}, {238, 247}};
    memcpy(p->single_ref, sref, sizeof(sref));
    p->comp_ref[0] = 50;
    p->comp_ref[1] = 126;
    p->comp_ref[2] = 123;
    p->comp_ref[3] = 221;
    p->comp_ref[4] = 226;
    /* y/uv/partition inter defaults */
    static const uint8_t ydef[4][9] = {{65, 32, 18, 144, 162, 194, 41, 51, 98},
                                      {132, 68, 18, 165, 217, 196, 45, 40, 78},
                                      {173, 80, 19, 176, 240, 193, 64, 35, 46},
                                      {221, 135, 38, 194, 248, 121, 96, 85, 29}};
    memcpy(p->y_mode, ydef, sizeof(ydef));
    static const uint8_t uvdef[10][9] = {
        {120, 7, 76, 176, 208, 126, 28, 54, 103},  {48, 12, 154, 155, 139, 90, 34, 117, 119},
        {67, 6, 25, 204, 243, 158, 13, 21, 96},    {97, 5, 44, 131, 176, 139, 48, 68, 97},
        {83, 5, 42, 156, 111, 152, 26, 49, 152},   {80, 5, 58, 178, 74, 83, 33, 62, 145},
        {86, 5, 32, 154, 192, 168, 14, 22, 163},   {85, 5, 32, 156, 216, 148, 19, 29, 73},
        {77, 7, 64, 116, 132, 122, 37, 126, 120},  {101, 21, 107, 181, 192, 103, 19, 67, 125}};
    memcpy(p->uv_mode, uvdef, sizeof(uvdef));
    /* inter partition defaults (kf frames use the kf table instead) */
    static const uint8_t pdef[16][3] = {
        {199, 122, 141}, {147, 63, 159}, {148, 133, 118}, {121, 104, 114}, {174, 73, 87},
        {92, 41, 83},    {82, 99, 50},   {53, 39, 39},    {177, 58, 59},   {68, 26, 63},
        {52, 79, 25},    {17, 14, 12},   {222, 34, 30},   {72, 16, 44},    {58, 32, 12},
        {10, 7, 6}};
    memcpy(p->partition, pdef, sizeof(pdef));
    /* mv defaults */
    p->mv_joint[0] = 32;
    p->mv_joint[1] = 64;
    p->mv_joint[2] = 96;
    for (int c = 0; c < 2; c++)
    {
        p->mv_sign[c] = 128;
        p->mv_class0_bit[c] = c ? 208 : 216;
        p->mv_class0_hp[c] = 160;
        p->mv_hp[c] = 128;
    }
    static const uint8_t cls[2][10] = {{224, 144, 192, 168, 192, 176, 192, 198, 198, 245},
                                      {216, 128, 176, 160, 176, 176, 192, 198, 198, 208}};
    static const uint8_t bitsd[10] = {136, 140, 148, 160, 176, 192, 224, 234, 234, 240};
    static const uint8_t frd[3] = {64, 96, 64};
    for (int c = 0; c < 2; c++)
    {
        memcpy(p->mv_class[c], cls[c], 10);
        memcpy(p->mv_bits[c], bitsd, 10);
        memcpy(p->mv_fr[c], frd, 3);
        p->mv_class0_fr[c][0][0] = 128;
        p->mv_class0_fr[c][0][1] = 128;
        p->mv_class0_fr[c][0][2] = 64;
        p->mv_class0_fr[c][1][0] = 96;
        p->mv_class0_fr[c][1][1] = 112;
        p->mv_class0_fr[c][1][2] = 64;
    }
}
