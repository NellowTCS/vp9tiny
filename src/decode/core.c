#include "vp9tiny.h"

#include "internal/types.h"
#include "frame/header.h"
#include "partition.h"
#include "probs.h"
#include "tables.h"
#include "tile.h"
#ifdef VP9_RECON
#include "recon/recon.h"
#endif

static inline int clampq(int q)
{
    return q < 0 ? 0 : q > 255 ? 255 : q;
}

static int decode_frame(vp9_dev *d,
                        uint32_t off,
                        uint32_t len,
                        const vp9_ref_state *refs,
                        vp9_header *h,
                        vp9_stats *s,
                        vp9_recon *rc,
                        vp9_sink sink,
                        void *su,
                        uint32_t frame_id,
                        vp9_row_checkpoint_sink checkpoint_sink,
                        void *checkpoint_ctx)
{
    (void)rc;
    (void)sink;
    (void)su;
    int e = vp9_read_frame_header(d, off, len, refs, h);
    if (e)
        return e;
    if (s)
        *s = (vp9_stats){0};
#ifdef VP9_TRACE
    fprintf(stderr, "FRAME off=%u len=%u key=%d\n", off, len, h->key);
#endif
    if (h->show_existing)
        return VP9_OK;
    if (checkpoint_sink && !h->key)
        return VP9_UNSUPPORTED;
    Probs probs;
    init_probs(&probs);
    uint32_t cstart = off + h->hdr_bytes;
    Bool cb;
    if ((e = bool_init(&cb, d, cstart, h->comp_size)))
        return e;
    int tx_mode = read_compressed(&cb, h, &probs);
#ifdef VP9_TRACE
    fprintf(stderr,
            "CH refmode=%d tx=%d P tx8=%d tx32=%d coef=%d skip=%d im=%d sw=%d ii=%d ci=%d "
            "sr=%d cr=%d ym=%d pt=%d mvj=%d uvm=%d im62=%d pt152=%d\n",
            h->refmode, tx_mode, probs.tx8[0][0], probs.tx32[1][0], probs.coef[0][0][0][0][0][0],
            probs.skip[0], probs.inter_mode[0][0], probs.interp_filter[0][0], probs.is_inter[0],
            probs.comp_mode[0], probs.single_ref[0][0], probs.comp_ref[0], probs.y_mode[0][0],
            probs.partition[0][0], probs.mv_joint[0], probs.uv_mode[0][0], probs.inter_mode[6][2],
            probs.partition[15][2]);
#endif
    uint32_t tstart = cstart + h->comp_size, tsize = off + len - tstart;
    if (checkpoint_sink)
    {
        IntraIndexContext ctx = {0};
        ctx.d = d;
        ctx.h = h;
        ctx.probs = &probs;
        ctx.frame_id = frame_id;
        ctx.compressed_header_offset = cstart;
        ctx.compressed_header_size = h->comp_size;
        ctx.tx_mode = tx_mode;
        ctx.sink = checkpoint_sink;
        ctx.sink_ctx = checkpoint_ctx;

        vp9_index_entry frame = {0};
        frame.frame_id = frame_id;
        frame.frame_offset = off;
        frame.frame_size = len;
        frame.hdr_bytes = h->hdr_bytes;
        frame.comp_size = h->comp_size;
        frame.tile_cols_log2 = (uint8_t)h->log2_tc;
        frame.tile_rows_log2 = (uint8_t)h->log2_tr;
        e = vp9_index_frame_tiles(d, &frame, scan_intra_tile, &ctx);
        if (e)
            return ctx.error ? ctx.error : e;
        if (s)
            *s = ctx.stats;
        return VP9_OK;
    }

    /* Tiled decode (normal parse path): iterate tiles. */
    if (h->log2_tc || h->log2_tr)
    {
        if (h->mi_cols > VP9_BAND_MI && h->log2_tc == 0)
            return VP9_TOO_WIDE;
        vp9_index_entry frame = {0};
        frame.frame_id = frame_id;
        frame.frame_offset = off;
        frame.frame_size = len;
        frame.hdr_bytes = h->hdr_bytes;
        frame.comp_size = h->comp_size;
        frame.tile_cols_log2 = (uint8_t)h->log2_tc;
        frame.tile_rows_log2 = (uint8_t)h->log2_tr;
        DecodeTileCtx ctx = {0};
        ctx.d = d;
        ctx.h = h;
        ctx.probs = &probs;
        ctx.stats = s;
        ctx.tx_mode = tx_mode;
        if (s)
        {
            s->tx_mode = tx_mode;
            s->tile_bytes = 0;
        }
        e = vp9_index_frame_tiles(d, &frame, decode_tile_normal, &ctx);
        if (e)
            return ctx.error ? ctx.error : e;
        if (s)
            s->tx_mode = tx_mode;
        return VP9_OK;
    }

    if (h->mi_cols > VP9_BAND_MI)
        return VP9_TOO_WIDE;
    Tile t;
    t.h = h;
    t.p = &probs;
    t.tx_mode = tx_mode;
    t.mi_col0 = t.mi_row0 = 0;
    t.frame_mi_cols = h->mi_cols;
    t.frame_mi_rows = h->mi_rows;
    uint8_t *z = (uint8_t *)&t.band.part; /* zero the context arrays */
    for (uint32_t i = 0; i < sizeof(Tile) - ((uint8_t *)&t.band.part - (uint8_t *)&t); i++)
        z[i] = 0;
#ifdef VP9_RECON
    t.rc = rc;
    t.pass = -1;
    t.lean = 0;
    for (int sg = 0; sg < 8; sg++)
    {
        int q = h->base_q;
        if (h->seg_enabled && (h->seg_feat[sg] & 1))
        {
            q = h->seg_abs ? h->seg_data[sg][0] : h->base_q + h->seg_data[sg][0];
            q = q < 0 ? 0 : q > 255 ? 255 : q;
        }
        t.dq[sg][0][0] = DC_QLOOKUP[clampq(q + h->dq[0])];
        t.dq[sg][0][1] = AC_QLOOKUP[clampq(q)];
        t.dq[sg][1][0] = DC_QLOOKUP[clampq(q + h->dq[1])];
        t.dq[sg][1][1] = AC_QLOOKUP[clampq(q + h->dq[2])];
    }
#endif
    for (int i = 0; i < 1024; i++)
        t.coef[i] = 0;
    if ((e = bool_init(&t.b, d, tstart, tsize)))
        return e;
    t.st = (vp9_stats){0};
    t.st.tile_bytes = tsize;
    t.st.tx_mode = tx_mode;
#ifdef VP9_RECON
    if (sink)
    {
        lean_run(&t, h, sink, su);
    }
    else
#endif
    {
        for (uint32_t mr = 0; mr < h->mi_rows; mr += 8)
        {
            for (int i = 0; i < 8; i++)
            {
                t.left.part[i] = t.left.skip[i] = t.left.tx[i] = 0;
                t.left.seg_pred[i] = 0;
                t.left.ref0[i] = t.left.ref1[i] = t.left.isinter[i] = 0;
                t.left.pred_mode[i] = SWITCHABLE_FILTERS;
                t.left.interp[i] = SWITCHABLE_FILTERS;
                t.left.mv0_row[i] = t.left.mv0_col[i] = 0;
                t.left.mv1_row[i] = t.left.mv1_col[i] = 0;
            }
            for (int i = 0; i < 16; i++)
                t.left.mode[i] = 0;
            for (int p2 = 0; p2 < 3; p2++)
                for (int i = 0; i < 16; i++)
                    t.left.nz[p2][i] = 0;
            for (uint32_t mc = 0; mc < h->mi_cols; mc += 8)
                decode_partition(&t, mr, mc, 3);
        }
    }
    if (s)
    {
        *s = t.st;
        s->consumed = bool_consumed(&t.b, tstart);
        s->over = t.b.over;
    }
    return VP9_OK;
}

int vp9_decode_intra_frame(
    vp9_dev *d, uint32_t off, uint32_t len, vp9_header *h, vp9_stats *s, vp9_recon *rc)
{
    return decode_frame(d, off, len, 0, h, s, rc, 0, 0, 0, 0, 0);
}

int vp9_parse_frame_header(
    vp9_dev *d, uint32_t off, uint32_t len, const vp9_ref_state *refs, vp9_header *h)
{
    return vp9_read_frame_header(d, off, len, refs, h);
}

int vp9_parse_frame(vp9_dev *d, uint32_t off, uint32_t len, vp9_ref_state *refs, vp9_header *h)
{
    int e = vp9_read_frame_header(d, off, len, refs, h);
    if (e)
        return e;
    /* show_existing does not update ref slots and does not carry coded data */
    if (!h->show_existing)
        vp9_ref_state_update(refs, h, 0);
    return VP9_OK;
}

int vp9_parse_intra_frame(vp9_dev *d, uint32_t off, uint32_t len, vp9_header *h, vp9_stats *s)
{
    return decode_frame(d, off, len, 0, h, s, 0, 0, 0, 0, 0, 0);
}

int vp9_parse_frame_data(vp9_dev *d,
                         uint32_t off,
                         uint32_t len,
                         const vp9_ref_state *refs,
                         vp9_header *h,
                         vp9_stats *s)
{
    return decode_frame(d, off, len, refs, h, s, 0, 0, 0, 0, 0, 0);
}

#ifdef VP9_RECON
int vp9_lean_decode_intra(
    vp9_dev *d, uint32_t off, uint32_t len, vp9_header *h, vp9_stats *s, vp9_sink sink, void *su)
{
    return decode_frame(d, off, len, 0, h, s, 0, sink, su, 0, 0, 0);
}
#endif

int vp9_index_intra_rows(vp9_dev *d,
                         uint32_t off,
                         uint32_t len,
                         uint32_t frame_id,
                         vp9_header *h,
                         vp9_stats *s,
                         vp9_row_checkpoint_sink sink,
                         void *ctx)
{
    if (!d || !d->read || !sink || !h || !s)
        return VP9_CORRUPT;
    return decode_frame(d, off, len, 0, h, s, 0, 0, 0, frame_id, sink, ctx);
}
