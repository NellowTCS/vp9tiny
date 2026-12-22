#include "tokens.h"

#include "tables.h"

static const uint8_t BAND4[16] = {0, 1, 1, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 5, 5, 5};
static const uint8_t BAND8[22] = {0, 1, 1, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4,
                                 4, 4, 4, 4, 4, 4, 4, 4, 5};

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

uint32_t tokens(Tile *t, int pl, int tx, int ttype, int ax, int ly, int wleft, int seg, int is_inter)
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
        a |= t->band.nz[pl][ax + i];
        l |= t->left.nz[pl][(ly + i) & 15];
    }
    int ctx = (a != 0) + (l != 0);
    const uint16_t *scan, *nb;
    /* alternate scans exist for 4x4, 8x8 and 16x16; 32x32 always uses default */
    int scan_type = tx == 3 ? 0 : (ttype == 1 ? 1 : ttype == 2 ? 2 : 0);
    switch (tx * 4 + scan_type)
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
            t->coef[scan[c]] = 0;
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
            const uint8_t *pa = &PARETO8_FULL[(cp[2] ? cp[2] - 1 : 0) * 8];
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
        t->band.nz[pl][ax + i] = i < wleft ? nz : 0;
        t->left.nz[pl][(ly + i) & 15] = nz;
    }
    return (uint32_t)c;
}
