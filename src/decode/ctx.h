#ifndef VP9TINY_CTX_H
#define VP9TINY_CTX_H

#include "internal/types.h"

int get_intra_inter_context(const Tile *t, int mr, int mc);
int get_reference_mode_context(const Tile *t, int mr, int mc, int fixed);
int get_comp_ref_context(const Tile *t, int mr, int mc, int fixed, const int var[2]);
int get_single_ref_p1_context(const Tile *t, int mr, int mc);
int get_single_ref_p2_context(const Tile *t, int mr, int mc);
int get_interp_context(const Tile *t, int mr, int mc);

#endif
