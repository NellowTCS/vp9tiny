#ifndef VP9TINY_TILE_H
#define VP9TINY_TILE_H

#include "internal/types.h"

/* Start MI of tile idx along one dimension (libvpx get_tile_offset). */
uint32_t tile_mi_offset(uint32_t idx, uint32_t mi_size, int log2_tiles);

typedef struct
{
    vp9_dev *d;
    const vp9_header *h;
    const Probs *probs;
    uint32_t frame_id, compressed_header_offset;
    uint32_t compressed_header_size;
    int tx_mode;
    vp9_stats stats;
    vp9_row_checkpoint_sink sink;
    void *sink_ctx;
    int error;
} IntraIndexContext;

int scan_intra_tile(void *opaque, const vp9_tile_index_entry *tile);

typedef struct
{
    vp9_dev *d;
    const vp9_header *h;
    const Probs *probs;
    vp9_stats *stats;
    int tx_mode;
    int error;
} DecodeTileCtx;

int decode_tile_normal(void *opaque, const vp9_tile_index_entry *tile);

#endif
