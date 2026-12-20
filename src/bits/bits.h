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

#endif
