#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vp9tiny.h"
typedef struct
{
    uint8_t *p;
    size_t n;
} Mem;
static void rd(void *c, uint32_t o, uint8_t *b, uint32_t n)
{
    Mem *m = c;
    size_t k = o < m->n ? (m->n - o < n ? m->n - o : n) : 0;
    if (k < n)
        memset(b + k, 0, n - k);
    if (k)
        memcpy(b, m->p + o, k);
}
static void print_frame(int i, const vp9_header *h, const vp9_stats *s, int e)
{
    if (e)
        printf("frame %d: err %d\n", i, e);
    else if (h->show_existing)
        printf("frame %d: show_existing slot=%u id=%u %ux%u\n", i, h->frame_to_show_map_idx,
               h->show_existing_frame_id, h->w, h->h);
    else
    {
        printf("frame %d: %ux%u q=%d lf=%d key=%s intra_only=%s txmode=%d blocks=%u nzblk=%u "
               "eobsum=%u tile=%uB consumed=%uB over=%u\n",
               i, h->w, h->h, h->base_q, h->lf_level, h->key ? "true" : "false",
               h->intra_only ? "true" : "false", s->tx_mode, s->blocks, s->nz_blocks, s->eob_sum,
               s->tile_bytes, s->consumed, s->over);
        if (getenv("VP9_DBG"))
            printf("  show=%d err=%d refmode=%d refresh=%02x refidx=%u,%u,%u bias=%d,%d,%d "
                   "interp=%d hp=%d ctx=%d reset=%d tiles=%u,%u\n",
                   h->show, h->err_res, h->refmode, h->refresh_frame_flags, h->ref_frame_idx[0],
                   h->ref_frame_idx[1], h->ref_frame_idx[2], h->ref_frame_sign_bias[0],
                   h->ref_frame_sign_bias[1], h->ref_frame_sign_bias[2], h->interpolation_filter,
                   h->allow_high_precision_mv, h->ctx_idx, h->reset_frame_context, h->log2_tc,
                   h->log2_tr);
    }
}
int main(int argc, char **argv)
{
    (void)argc;
    FILE *f = fopen(argv[1], "rb");
    fseek(f, 0, SEEK_END);
    size_t n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc(n);
    if (!buf || fread(buf, 1, n, f) != n)
    {
        fclose(f);
        free(buf);
        return 1;
    }
    fclose(f);
    Mem m = {buf, n};
    vp9_dev dev = {&m, rd};
    vp9_ref_state refs = {0};
    size_t off = 32;
    int i = 0;
    while (off + 12 <= n)
    {
        uint32_t sz =
            buf[off] | buf[off + 1] << 8 | buf[off + 2] << 16 | (uint32_t)buf[off + 3] << 24;
        uint32_t sizes[8] = {0}, count = 0;
        int e = vp9_parse_superframe(&dev, (uint32_t)(off + 12), sz, sizes, &count);
        if (e)
        {
            printf("frame %d: superframe err %d\n", i, e);
            off += 12 + sz;
            i++;
            continue;
        }
        uint32_t inner_off = (uint32_t)(off + 12);
        for (uint32_t j = 0; j < count; j++)
        {
            vp9_header h;
            vp9_stats s = {0};
            e = vp9_parse_frame(&dev, inner_off, sizes[j], &refs, &h);
            if (!e && !h.show_existing)
                e = vp9_parse_frame_data(&dev, inner_off, sizes[j], &refs, &h, &s);
            print_frame(i, &h, &s, e);
            inner_off += sizes[j];
            i++;
        }
        off += 12 + sz;
    }
    return 0;
}
