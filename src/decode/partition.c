#include "partition.h"

#include "block.h"
#include "decode_tables.h"
#include "tables.h"

void decode_partition(Tile *t, uint32_t mr, uint32_t mc, int bsl)
{
    const vp9_header *h = t->h;
    if (mr >= h->mi_rows || mc >= h->mi_cols)
        return;
    uint32_t n8 = 1u << bsl, hbs = n8 >> 1;
    int has_rows = (mr + hbs) < h->mi_rows, has_cols = (mc + hbs) < h->mi_cols;
    int above = (t->band.part[mc] >> bsl) & 1, left = (t->left.part[mr & 7] >> bsl) & 1;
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
            t->band.part[mc + i] = PCTX[sub][0];
            t->left.part[(((mr & 7) + i)) & 7] = PCTX[sub][1];
        }
}
