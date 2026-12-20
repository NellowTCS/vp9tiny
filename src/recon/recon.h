#ifndef VP9TINY_RECON_H
#define VP9TINY_RECON_H

#include "internal/types.h"
#include <stddef.h>

/* intra prediction + residual for one transform block */
void recon_predict(Tile *t,
                   int pl,
                   int tx,
                   int row,
                   int col,
                   int n4w,
                   uint32_t mr,
                   uint32_t mc,
                   int bs,
                   const int *bmi,
                   int ymode,
                   int uvmode,
                   int has_above,
                   int has_left,
                   int right_ext,
                   int bottom_ext);

void recon_residual(Tile *t,
                    int pl,
                    int tx,
                    int ttype,
                    int row,
                    int col,
                    uint32_t mr,
                    uint32_t mc,
                    uint32_t eob,
                    int seg);

/* lean row-band decoder driver */
void lean_run(Tile *t, const vp9_header *h, vp9_sink sink, void *su);

#endif
