#ifndef VP9TINY_BLOCK_H
#define VP9TINY_BLOCK_H

#include "internal/types.h"

/* Decode one partition leaf: mode info, neighbours and coefficients. */
void decode_block(Tile *t, uint32_t mr, uint32_t mc, int bs);

#endif
