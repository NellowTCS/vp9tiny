#ifndef VP9TINY_H
#define VP9TINY_H
#include <stdint.h>
#ifdef __cplusplus
extern "C"
{
#endif
#define VP9_REF_SLOTS 8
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
        VP9_CORRUPT
    };
    typedef struct
    {
        int key, intra_only, show, err_res, profile;
        int show_existing;
        uint8_t frame_to_show_map_idx;
        uint8_t refresh_frame_flags;
        uint8_t ref_frame_idx[3], ref_frame_sign_bias[3];
        int allow_high_precision_mv, interpolation_filter;
        uint32_t w, h, mi_cols, mi_rows;
        uint32_t render_w, render_h;
        int lf_level, lf_sharp, base_q, dq[3], lossless;
        int seg_enabled, seg_update_map;
        uint8_t seg_tree[7];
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
    } vp9_ref_state;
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
    /* Apply a successfully parsed frame's refresh flags to reference-slot dimensions. */
    void vp9_ref_state_update(vp9_ref_state *refs, const vp9_header *h);
    int vp9_parse_intra_frame(vp9_dev *d, uint32_t off, uint32_t len, vp9_header *h, vp9_stats *s);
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
