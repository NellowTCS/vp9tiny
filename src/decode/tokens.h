#ifndef VP9TINY_TOKENS_H
#define VP9TINY_TOKENS_H

#include "internal/types.h"

/* Decode the coefficients of one transform block; returns the EOB position. */
uint32_t tokens(Tile *t,
                int pl,
                int tx,
                int ttype,
                int ax,
                int ly,
                int wleft,
                int seg,
                int is_inter);

#endif
