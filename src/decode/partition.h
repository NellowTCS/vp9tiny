#ifndef VP9TINY_PARTITION_H
#define VP9TINY_PARTITION_H

#include "internal/types.h"

/* Recursively decode a superblock partition tree. */
void decode_partition(Tile *t, uint32_t mr, uint32_t mc, int bsl);

#endif
