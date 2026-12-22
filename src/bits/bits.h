#ifndef VP9TINY_BITS_H
#define VP9TINY_BITS_H

#include "vp9tiny.h"
#include <stdint.h>

/* uncompressed header bit reader */
typedef struct
{
    vp9_dev *d;
    uint32_t off, bit, len;
    int error;
} Rb;

/* bool decoder, 16-byte streaming window */
typedef struct
{
    vp9_dev *d;
    uint32_t value, range, pos, end;
    uint8_t cur, bits, win[16], wpos, wlen;
    uint32_t over;
} Bool;

uint32_t rb_bit(Rb *r);
uint32_t rb_lit(Rb *r, int n);
int rb_slit(Rb *r, int n);

int bool_read(Bool *b, int p);
uint32_t bool_lit(Bool *b, int n);
int bool_init(Bool *b, vp9_dev *d, uint32_t start, uint32_t size);
uint32_t bool_consumed(const Bool *b, uint32_t start);

int read_tree(Bool *b, const int8_t *t, const uint8_t *probs);

typedef struct
{
    uint32_t value, range, pos, end;
    uint8_t cur, bits, wpos, wlen, win[16];
    uint32_t over;
} BoolState;

static inline BoolState bool_save(const Bool *b)
{
    BoolState s;
    s.value = b->value; s.range = b->range; s.pos = b->pos; s.end = b->end;
    s.cur = b->cur; s.bits = b->bits; s.wpos = b->wpos; s.wlen = b->wlen; s.over = b->over;
    for (int i = 0; i < 16; i++) s.win[i] = b->win[i];
    return s;
}
static inline void bool_restore(Bool *b, vp9_dev *d, const BoolState *s)
{
    b->d = d;
    b->value = s->value; b->range = s->range; b->pos = s->pos; b->end = s->end;
    b->cur = s->cur; b->bits = s->bits; b->wpos = s->wpos; b->wlen = s->wlen; b->over = s->over;
    for (int i = 0; i < 16; i++) b->win[i] = s->win[i];
}

#endif
