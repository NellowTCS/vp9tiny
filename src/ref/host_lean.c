#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vp9tiny.h"
#include "md5.h"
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
typedef struct
{
    uint8_t *pl[3];
    int stride[3];
} Canvas;
static void sink(void *u, int p, int x, int y, int w, int h, const uint8_t *src, int stride)
{
    Canvas *c = u;
    for (int j = 0; j < h; j++)
        memcpy(c->pl[p] + (y + j) * c->stride[p] + x, src + j * stride, (size_t)w);
}
int main(int argc, char **argv)
{
    FILE *f = fopen(argv[1], "rb");
    fseek(f, 0, SEEK_END);
    size_t n = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc(n);
    if (fread(buf, 1, n, f) != n)
        return 1;
    fclose(f);
    Mem m = {buf, n};
    vp9_dev dev = {&m, rd};
    size_t off = 32;
    int fi = 0;
    while (off + 12 <= n)
    {
        uint32_t sz =
            buf[off] | buf[off + 1] << 8 | buf[off + 2] << 16 | (uint32_t)buf[off + 3] << 24;
        vp9_header h;
        vp9_stats s;
        int e = vp9_parse_intra_frame(&dev, (uint32_t)(off + 12), sz, &h, &s);
        if (e)
        {
            printf("frame %d: err %d\n", fi, e);
            off += 12 + sz;
            fi++;
            continue;
        }
        int aw = (int)(h.mi_cols * 8), ah = (int)(h.mi_rows * 8);
        Canvas c;
        c.stride[0] = aw;
        c.stride[1] = c.stride[2] = aw / 2;
        c.pl[0] = calloc((size_t)aw * ah, 1);
        c.pl[1] = calloc((size_t)aw * ah / 4, 1);
        c.pl[2] = calloc((size_t)aw * ah / 4, 1);
        e = vp9_lean_decode_intra(&dev, (uint32_t)(off + 12), sz, &h, &s, sink, &c);
        if (e)
        {
            printf("frame %d: err %d\n", fi, e);
            return 1;
        }
        MD5_CTX ctx;
        MD5_Init(&ctx);
        for (int y = 0; y < (int)h.h; y++)
            MD5_Update(&ctx, c.pl[0] + y * c.stride[0], (size_t)h.w);
        int cw = ((int)h.w + 1) / 2, ch = ((int)h.h + 1) / 2;
        for (int p = 1; p < 3; p++)
            for (int y = 0; y < ch; y++)
                MD5_Update(&ctx, c.pl[p] + y * c.stride[1], (size_t)cw);
        int dump_frame = getenv("DUMPYUV_FRAME") ? atoi(getenv("DUMPYUV_FRAME")) : 0;
        if (getenv("DUMPYUV") && fi == dump_frame)
        {
            const char *path = getenv("DUMPYUV_PATH");
            if (!path || !*path)
                path = "lean.yuv";
            FILE *o = fopen(path, "wb");
            if (!o)
            {
                perror(path);
                return 1;
            }
            for (int y = 0; y < (int)h.h; y++)
                fwrite(c.pl[0] + y * c.stride[0], 1, h.w, o);
            for (int p = 1; p < 3; p++)
                for (int y = 0; y < ch; y++)
                    fwrite(c.pl[p] + y * c.stride[1], 1, (size_t)cw, o);
            fclose(o);
        } /*DUMPYUV*/
        unsigned char dg[16];
        MD5_Final(dg, &ctx);
        printf("%d ", fi);
        for (int i = 0; i < 16; i++)
            printf("%02x", dg[i]);
        printf("\n");
        off += 12 + sz;
        fi++;
    }
    return 0;
}
