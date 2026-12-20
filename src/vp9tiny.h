#ifndef VP9TINY_H
#define VP9TINY_H
#include <stdint.h>
#ifdef __cplusplus
extern "C"
{
#endif
#define VP9_REF_SLOTS 8
    enum
    {
        VP9_INDEX_KEY = 1u << 0,
        VP9_INDEX_INTRA_ONLY = 1u << 1,
        VP9_INDEX_SHOW = 1u << 2,
        VP9_INDEX_SHOW_EXISTING = 1u << 3
    };
    typedef struct vp9_dev
    {
        void *ctx;
        void (*read)(void *ctx, uint32_t off, uint8_t *buf, uint32_t n);
    } vp9_dev;
    enum
    {
        VP9_OK = 0,
        VP9_BAD_MARKER,
        VP9_BAD_SYNC,
        VP9_UNSUPPORTED,
        VP9_TOO_WIDE,
        VP9_CORRUPT,
        VP9_IO_ERROR
    };
    typedef struct
    {
        int key, intra_only, show, err_res, profile;
        int show_existing;
        uint8_t frame_to_show_map_idx;
        uint32_t show_existing_frame_id;
        uint8_t refresh_frame_flags;
        uint8_t ref_frame_idx[3], ref_frame_sign_bias[3];
        uint32_t ref_frame_id[3];
        int allow_high_precision_mv, interpolation_filter;
        int refmode; /* 0=single,1=compound,2=select; set while parsing tile data */
        uint32_t w, h, mi_cols, mi_rows;
        uint32_t render_w, render_h;
        int lf_level, lf_sharp, base_q, dq[3], lossless;
        int seg_enabled, seg_update_map, seg_temporal;
        uint8_t seg_tree[7], seg_pred_prob[3];
        uint8_t seg_skip[8];
        uint32_t log2_tc, log2_tr;
        int reset_frame_context, refresh_ctx, parallel, ctx_idx;
        uint32_t hdr_bytes, comp_size;
        int lf_delta_enabled;
        int8_t lf_ref[4], lf_mode[2];
        uint8_t seg_feat[8];
        int16_t seg_data[8][4];
        int seg_abs;
    } vp9_header;
    typedef struct
    {
        uint8_t valid[VP9_REF_SLOTS];
        uint32_t w[VP9_REF_SLOTS], h[VP9_REF_SLOTS];
        uint32_t frame_id[VP9_REF_SLOTS];
    } vp9_ref_state;
    typedef struct
    {
        vp9_ref_state refs;
        uint32_t next_frame_id;
    } vp9_indexer;
    typedef struct
    {
        uint32_t frame_id, frame_offset, frame_size;
        uint32_t w, h, render_w, render_h;
        uint32_t ref_frame_id[3], show_existing_frame_id;
        uint32_t hdr_bytes, comp_size;
        uint8_t flags, refresh_frame_flags, show_existing_slot;
        uint8_t tile_cols_log2, tile_rows_log2;
        uint8_t ref_frame_idx[3], ref_frame_sign_bias[3];
    } vp9_index_entry;
    typedef struct
    {
        uint32_t frame_id, tile_index, offset, size;
        uint8_t col, row;
    } vp9_tile_index_entry;
    typedef int (*vp9_tile_index_sink)(void *ctx, const vp9_tile_index_entry *tile);
    typedef struct
    {
        uint32_t frame_id, tile_index, sb_row, mi_cols, mi_rows;
        uint32_t tile_mi_col_start, tile_mi_row_start;
        uint8_t tile_col, tile_row;
        uint32_t tile_offset, tile_size, tile_bytes;
        uint32_t compressed_header_offset, compressed_header_size;
        uint32_t blocks, eob_sum, nz_blocks;
        uint32_t consumed_before, over_before;
        uint32_t bool_value, bool_range, bool_pos, bool_end, bool_over;
        uint8_t bool_cur, bool_bits, bool_wpos, bool_wlen, bool_window[16];
        int tx_mode;
        const uint8_t *above_partition, *above_skip, *above_tx, *above_mode;
        const uint8_t *above_nz[3];
        uint32_t above_partition_size, above_skip_size, above_tx_size;
        uint32_t above_mode_size, above_nz_size;
    } vp9_row_checkpoint;
    typedef int (*vp9_row_checkpoint_sink)(void *ctx, const vp9_row_checkpoint *checkpoint);
    /* optional reconstruction (needs frame buffers; enable with -DVP9_RECON) */
    typedef struct
    {
        uint8_t bs, tx, skip, ref0, mode, seg;
    } vp9_mi;
    typedef struct
    {
        uint8_t *pl[3];
        int stride[3];
        vp9_mi *mi;
        int mi_stride;
    } vp9_recon;
    typedef struct
    {
        uint32_t blocks, eob_sum, nz_blocks, tile_bytes, consumed, over;
        int tx_mode;
    } vp9_stats;
    /* Parse profile-0 frame headers in decode order; refs is updated separately. */
    int vp9_parse_frame_header(
        vp9_dev *d, uint32_t off, uint32_t len, const vp9_ref_state *refs, vp9_header *h);
    /* Associate refreshed slots with the source frame's caller-defined ID. */
    void vp9_ref_state_update(vp9_ref_state *refs, const vp9_header *h, uint32_t frame_id);
    /* Parse a frame and update ref state (show_existing is handled via refs). */
    int vp9_parse_frame(vp9_dev *d, uint32_t off, uint32_t len, vp9_ref_state *refs, vp9_header *h);
    void vp9_indexer_init(vp9_indexer *indexer);
    int vp9_indexer_add_frame(vp9_indexer *indexer,
                              vp9_dev *d,
                              uint32_t off,
                              uint32_t len,
                              vp9_index_entry *entry);
    /* Streams tile boundaries in raster order; nonzero sink results return VP9_IO_ERROR. */
    int vp9_index_frame_tiles(
        vp9_dev *d, const vp9_index_entry *frame, vp9_tile_index_sink sink, void *ctx);
    /* Emits keyframe tile-row checkpoints; context pointers are valid only during the callback. */
    int vp9_index_intra_rows(vp9_dev *d,
                             uint32_t off,
                             uint32_t len,
                             uint32_t frame_id,
                             vp9_header *h,
                             vp9_stats *s,
                             vp9_row_checkpoint_sink sink,
                             void *ctx);
    int vp9_parse_intra_resume(
        vp9_dev *d, const vp9_header *h, const vp9_row_checkpoint *checkpoint, vp9_stats *s);
    /* Parse a VP9 superframe index */
    int vp9_parse_superframe(vp9_dev *d,
                             uint32_t off,
                             uint32_t len,
                             uint32_t sizes[8],
                             uint32_t *count);
    int vp9_parse_intra_frame(vp9_dev *d, uint32_t off, uint32_t len, vp9_header *h, vp9_stats *s);
    /* Parse tile data for any frame type; refs supplies sizes/ids for inter headers. */
    int vp9_parse_frame_data(vp9_dev *d,
                             uint32_t off,
                             uint32_t len,
                             const vp9_ref_state *refs,
                             vp9_header *h,
                             vp9_stats *s);
    typedef void (*vp9_sink)(
        void *u, int plane, int x, int y, int w, int h, const uint8_t *src, int stride);
    int vp9_lean_decode_intra(vp9_dev *d,
                              uint32_t off,
                              uint32_t len,
                              vp9_header *h,
                              vp9_stats *s,
                              vp9_sink sink,
                              void *u);
    int vp9_decode_intra_frame(
        vp9_dev *d, uint32_t off, uint32_t len, vp9_header *h, vp9_stats *s, vp9_recon *rc);
#ifdef __cplusplus
}
#endif
#endif
