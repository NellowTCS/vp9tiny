#include "bits.h"

uint32_t rb_bit(Rb *r)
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

uint32_t rb_lit(Rb *r, int n)
{
    uint32_t v = 0;
    while (n--)
        v = (v << 1) | rb_bit(r);
    return v;
}

int rb_slit(Rb *r, int n)
{
    int v = (int)rb_lit(r, n);
    return rb_bit(r) ? -v : v;
}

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

int bool_read(Bool *b, int p)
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

uint32_t bool_lit(Bool *b, int n)
{
    uint32_t v = 0;
    while (n--)
        v = (v << 1) | (uint32_t)bool_read(b, 128);
    return v;
}

int bool_init(Bool *b, vp9_dev *d, uint32_t start, uint32_t size)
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

uint32_t bool_consumed(const Bool *b, uint32_t start)
{
    return b->pos - (uint32_t)(b->wlen - b->wpos) - start;
}

int read_tree(Bool *b, const int8_t *t, const uint8_t *probs)
{
    int i = 0;
    do
    {
        i = t[i + bool_read(b, probs[i >> 1])];
    } while (i > 0);
    return -i;
}
