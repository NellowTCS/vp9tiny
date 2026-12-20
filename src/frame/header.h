#ifndef VP9TINY_FRAME_HEADER_H
#define VP9TINY_FRAME_HEADER_H

#include "vp9tiny.h"

/* Parse the uncompressed frame header. refs may be NULL for intra-only use. */
int vp9_read_frame_header(
    vp9_dev *d, uint32_t off, uint32_t len, const vp9_ref_state *refs, vp9_header *h);

#endif
