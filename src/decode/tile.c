#include "tile.h"

#include "partition.h"

uint32_t tile_mi_offset(uint32_t idx, uint32_t mi_size, int log2_tiles)
{
    uint32_t sb_count = (mi_size + 7) >> 3;
    uint32_t offset = ((idx * sb_count) >> log2_tiles) << 3;
    return offset < mi_size ? offset : mi_size;
}

int scan_intra_tile(void *opaque, const vp9_tile_index_entry *tile)
{
    IntraIndexContext *ctx = opaque;
    vp9_header tile_header = *ctx->h;
    uint32_t mi_col_start = tile_mi_offset(tile->col, ctx->h->mi_cols, ctx->h->log2_tc);
    uint32_t mi_col_end =
        tile_mi_offset((uint32_t)tile->col + 1, ctx->h->mi_cols, ctx->h->log2_tc);
    uint32_t mi_row_start = tile_mi_offset(tile->row, ctx->h->mi_rows, ctx->h->log2_tr);
    uint32_t mi_row_end =
        tile_mi_offset((uint32_t)tile->row + 1, ctx->h->mi_rows, ctx->h->log2_tr);
    if (mi_col_end <= mi_col_start || mi_row_end <= mi_row_start)
    {
        ctx->error = VP9_CORRUPT;
        return 1;
    }

    tile_header.mi_cols = mi_col_end - mi_col_start;
    tile_header.mi_rows = mi_row_end - mi_row_start;
    if (tile_header.mi_cols > VP9_BAND_MI)
    {
        ctx->error = VP9_TOO_WIDE;
        return 1;
    }

    Tile t = {0};
    t.h = &tile_header;
    t.p = ctx->probs;
    t.tx_mode = ctx->tx_mode;
    t.mi_col0 = mi_col_start;
    t.mi_row0 = mi_row_start;
    t.frame_mi_cols = ctx->h->mi_cols;
    t.frame_mi_rows = ctx->h->mi_rows;
#ifdef VP9_RECON
    t.pass = -1;
#endif
    if (bool_init(&t.b, ctx->d, tile->offset, tile->size))
    {
        ctx->error = VP9_BAD_MARKER;
        return 1;
    }
    t.st = ctx->stats;
    uint32_t consumed_before = ctx->stats.consumed;
    uint32_t over_before = ctx->stats.over;
    if (UINT32_MAX - t.st.tile_bytes < tile->size)
    {
        ctx->error = VP9_CORRUPT;
        return 1;
    }
    t.st.tile_bytes += tile->size;
    t.st.tx_mode = ctx->tx_mode;

    for (uint32_t mr = 0; mr < tile_header.mi_rows; mr += 8)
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
        for (int p = 0; p < 3; p++)
            for (int i = 0; i < 16; i++)
                t.left.nz[p][i] = 0;

        vp9_row_checkpoint checkpoint = {0};
        checkpoint.frame_id = ctx->frame_id;
        checkpoint.tile_index = tile->tile_index;
        checkpoint.tile_col = tile->col;
        checkpoint.tile_row = tile->row;
        checkpoint.sb_row = mr >> 3;
        checkpoint.mi_cols = tile_header.mi_cols;
        checkpoint.mi_rows = tile_header.mi_rows;
        checkpoint.tile_mi_col_start = mi_col_start;
        checkpoint.tile_mi_row_start = mi_row_start;
        checkpoint.tile_offset = tile->offset;
        checkpoint.tile_size = tile->size;
        checkpoint.tile_bytes = t.st.tile_bytes;
        checkpoint.compressed_header_offset = ctx->compressed_header_offset;
        checkpoint.compressed_header_size = ctx->compressed_header_size;
        checkpoint.blocks = t.st.blocks;
        checkpoint.eob_sum = t.st.eob_sum;
        checkpoint.nz_blocks = t.st.nz_blocks;
        checkpoint.consumed_before = consumed_before;
        checkpoint.over_before = over_before;
        checkpoint.bool_value = t.b.value;
        checkpoint.bool_range = t.b.range;
        checkpoint.bool_pos = t.b.pos;
        checkpoint.bool_end = t.b.end;
        checkpoint.bool_over = t.b.over;
        checkpoint.bool_cur = t.b.cur;
        checkpoint.bool_bits = t.b.bits;
        checkpoint.bool_wpos = t.b.wpos;
        checkpoint.bool_wlen = t.b.wlen;
        for (int i = 0; i < 16; i++)
            checkpoint.bool_window[i] = t.b.win[i];
        checkpoint.tx_mode = ctx->tx_mode;
        checkpoint.above_partition = t.band.part;
        checkpoint.above_skip = t.band.skip;
        checkpoint.above_tx = t.band.tx;
        checkpoint.above_mode = t.band.mode;
        checkpoint.above_partition_size = tile_header.mi_cols + 8;
        checkpoint.above_skip_size = tile_header.mi_cols + 8;
        checkpoint.above_tx_size = tile_header.mi_cols + 8;
        checkpoint.above_mode_size = 2 * tile_header.mi_cols + 16;
        for (int p = 0; p < 3; p++)
            checkpoint.above_nz[p] = t.band.nz[p];
        checkpoint.above_nz_size = 2 * tile_header.mi_cols + 16;
        if (ctx->sink(ctx->sink_ctx, &checkpoint))
        {
            ctx->error = VP9_IO_ERROR;
            return 1;
        }

        for (uint32_t mc = 0; mc < tile_header.mi_cols; mc += 8)
            decode_partition(&t, mr, mc, 3);
    }

    uint32_t consumed = bool_consumed(&t.b, tile->offset);
    if (UINT32_MAX - consumed_before < consumed || UINT32_MAX - over_before < t.b.over)
    {
        ctx->error = VP9_CORRUPT;
        return 1;
    }
    ctx->stats = t.st;
    ctx->stats.consumed = consumed_before + consumed;
    ctx->stats.over = over_before + t.b.over;
    return 0;
}

int decode_tile_normal(void *opaque, const vp9_tile_index_entry *tile)
{
    DecodeTileCtx *ctx = opaque;
    if (ctx->error)
        return 1;
    uint32_t mi_col_start = tile_mi_offset(tile->col, ctx->h->mi_cols, ctx->h->log2_tc);
    uint32_t mi_col_end = tile_mi_offset((uint32_t)tile->col + 1, ctx->h->mi_cols, ctx->h->log2_tc);
    uint32_t mi_row_start = tile_mi_offset(tile->row, ctx->h->mi_rows, ctx->h->log2_tr);
    uint32_t mi_row_end = tile_mi_offset((uint32_t)tile->row + 1, ctx->h->mi_rows, ctx->h->log2_tr);
    if (mi_col_end <= mi_col_start || mi_row_end <= mi_row_start ||
        mi_col_end - mi_col_start > VP9_BAND_MI)
    {
        ctx->error = (mi_col_end - mi_col_start > VP9_BAND_MI) ? VP9_TOO_WIDE : VP9_CORRUPT;
        return 1;
    }

    vp9_header th = *ctx->h;
    th.mi_cols = mi_col_end - mi_col_start;
    th.mi_rows = mi_row_end - mi_row_start;
    Tile t = {0};
    t.h = &th;
    t.p = ctx->probs;
    t.tx_mode = ctx->tx_mode;
    t.mi_col0 = mi_col_start;
    t.mi_row0 = mi_row_start;
    t.frame_mi_cols = ctx->h->mi_cols;
    t.frame_mi_rows = ctx->h->mi_rows;
    uint8_t *z = (uint8_t *)&t.band.part;
    for (uint32_t i = 0; i < sizeof(Tile) - ((uint8_t *)&t.band.part - (uint8_t *)&t); i++)
        z[i] = 0;
    for (int i = 0; i < 1024; i++)
        t.coef[i] = 0;
    int e = bool_init(&t.b, ctx->d, tile->offset, tile->size);
    if (e)
    {
        ctx->error = e;
        return 1;
    }
    t.st = (vp9_stats){0};
    t.st.tile_bytes = tile->size;
    t.st.tx_mode = ctx->tx_mode;

    for (uint32_t mr = 0; mr < th.mi_rows; mr += 8)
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
        for (uint32_t mc = 0; mc < th.mi_cols; mc += 8)
            decode_partition(&t, mr, mc, 3);
    }
    ctx->stats->blocks += t.st.blocks;
    ctx->stats->eob_sum += t.st.eob_sum;
    ctx->stats->nz_blocks += t.st.nz_blocks;
    ctx->stats->tile_bytes += t.st.tile_bytes;
    ctx->stats->consumed += bool_consumed(&t.b, tile->offset);
    ctx->stats->over += t.b.over;
    return 0;
}
