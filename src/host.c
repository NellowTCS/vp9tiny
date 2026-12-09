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
    memcpy(b, m->p + o, k);
}
int main(int argc, char **argv)
{
    FILE *f = fopen(argv[1], "rb");
    fseek(f, 0, SEEK_END);
    size_t n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc(n);
    fread(buf, 1, n, f);
    fclose(f);
    Mem m = {buf, n};
    vp9_dev dev = {&m, rd};
    size_t off = 32;
    int i = 0;
    while (off + 12 <= n)
    {
        uint32_t sz =
            buf[off] | buf[off + 1] << 8 | buf[off + 2] << 16 | (uint32_t)buf[off + 3] << 24;
        vp9_header h;
        vp9_stats s;
        int e = vp9_parse_intra_frame(&dev, (uint32_t)(off + 12), sz, &h, &s);
        if (e)
            printf("frame %d: err %d\n", i, e);
        else
            printf("frame %d: %ux%u q=%d lf=%d key=%s txmode=%d blocks=%u nzblk=%u eobsum=%u "
                   "tile=%uB consumed=%uB over=%u\n",
                   i,
                   h.w,
                   h.h,
                   h.base_q,
                   h.lf_level,
                   h.key ? "true" : "false",
                   s.tx_mode,
                   s.blocks,
                   s.nz_blocks,
                   s.eob_sum,
                   s.tile_bytes,
                   s.consumed,
                   s.over);
        off += 12 + sz;
        i++;
    }
    return 0;
}
