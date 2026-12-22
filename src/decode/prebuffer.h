#ifndef VP9TINY_PREBUFFER_H
#define VP9TINY_PREBUFFER_H

#include "internal/types.h"
#include "bits/bits.h"

#ifndef VP9_MAX_FRAME_RECORDS
#define VP9_MAX_FRAME_RECORDS 64
#endif
#ifndef VP9_MAX_CHECKPOINTS
#define VP9_MAX_CHECKPOINTS 32
#endif

typedef struct
{
    uint32_t frame_id;
    uint32_t off, size;
    uint32_t show_existing_frame_id;
    uint8_t flags; /* VP9_INDEX_* */
    uint8_t refresh_frame_flags;
    uint8_t ref_idx[3];
    uint8_t ref_sign_bias[3];
} FrameRecord;

typedef struct
{
    /* Seek point: restart decode at tile data offset with bool state + row ctx. */
    uint32_t frame_id;
    uint32_t tile_offset, tile_size;
    uint32_t mi_row_start; /* SB row start (MI units) */
    uint32_t mi_col_start; /* band/col start (MI units) */
    uint16_t mi_cols, mi_rows;
    uint16_t tx_mode;
    BoolState bs;
    RowBandCtx above; /* above-row context entering this SB row */
} RowCheckpoint;

/* A prob snapshot captured after decoding a frame's compressed header.
   Needed for non-error-resilient streams and for ref recompute. */
typedef struct
{
    uint32_t frame_id;
    Probs probs;
    uint8_t valid;
} ProbSnapshot;

typedef struct
{
    FrameRecord frames[VP9_MAX_FRAME_RECORDS];
    uint16_t frame_count;
    uint16_t frame_head; /* ring start */

    RowCheckpoint cps[VP9_MAX_CHECKPOINTS];
    uint16_t cp_count;
    uint16_t cp_head;

    ProbSnapshot prob[2]; /* cur/last (fixed) */
} Prebuffer;

static inline void prebuffer_init(Prebuffer *p) { memset(p, 0, sizeof(*p)); }

#endif
