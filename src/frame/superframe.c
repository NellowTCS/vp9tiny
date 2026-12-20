#include "vp9tiny.h"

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
