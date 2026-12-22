#include "vp9tiny.h"

#include "internal/types.h"
#include "partition.h"
#include "probs.h"
#include "tile.h"

int vp9_parse_intra_resume(
    vp9_dev *d, const vp9_header *h, const vp9_row_checkpoint *checkpoint, vp9_stats *s)
{
    if (!d || !d->read || !h || !checkpoint || !s || !h->key || h->log2_tc > 6 ||
        h->log2_tr > 2 || h->log2_tc + h->log2_tr > 8)
        return VP9_CORRUPT;

    uint32_t tile_cols = 1u << h->log2_tc, tile_rows = 1u << h->log2_tr;
    if (checkpoint->tile_col >= tile_cols || checkpoint->tile_row >= tile_rows ||
        checkpoint->tile_index != (uint32_t)checkpoint->tile_row * tile_cols +
                                       checkpoint->tile_col)
        return VP9_CORRUPT;
    uint32_t mi_col_start = tile_mi_offset(checkpoint->tile_col, h->mi_cols, h->log2_tc);
    uint32_t mi_col_end =
        tile_mi_offset((uint32_t)checkpoint->tile_col + 1, h->mi_cols, h->log2_tc);
    uint32_t mi_row_start = tile_mi_offset(checkpoint->tile_row, h->mi_rows, h->log2_tr);
    uint32_t mi_row_end =
        tile_mi_offset((uint32_t)checkpoint->tile_row + 1, h->mi_rows, h->log2_tr);
    if (mi_col_end <= mi_col_start || mi_row_end <= mi_row_start ||
        checkpoint->tile_mi_col_start != mi_col_start ||
        checkpoint->tile_mi_row_start != mi_row_start ||
        checkpoint->mi_cols != mi_col_end - mi_col_start ||
        checkpoint->mi_rows != mi_row_end - mi_row_start ||
        checkpoint->mi_cols > VP9_BAND_MI ||
        checkpoint->sb_row >= ((checkpoint->mi_rows + 7) >> 3) ||
        checkpoint->tx_mode < 0 || checkpoint->tx_mode > 4 ||
        checkpoint->above_partition_size != checkpoint->mi_cols + 8 ||
        checkpoint->above_skip_size != checkpoint->mi_cols + 8 ||
        checkpoint->above_tx_size != checkpoint->mi_cols + 8 ||
        checkpoint->above_mode_size != 2 * checkpoint->mi_cols + 16 ||
        checkpoint->above_nz_size != 2 * checkpoint->mi_cols + 16 ||
        !checkpoint->above_partition || !checkpoint->above_skip || !checkpoint->above_tx ||
        !checkpoint->above_mode || !checkpoint->above_nz[0] || !checkpoint->above_nz[1] ||
        !checkpoint->above_nz[2] ||
        checkpoint->tile_offset > UINT32_MAX - checkpoint->tile_size ||
        checkpoint->bool_end != checkpoint->tile_offset + checkpoint->tile_size ||
        checkpoint->tile_bytes < checkpoint->tile_size ||
        checkpoint->compressed_header_size != h->comp_size ||
        checkpoint->compressed_header_offset >
            UINT32_MAX - checkpoint->compressed_header_size ||
        checkpoint->compressed_header_offset + checkpoint->compressed_header_size >
            checkpoint->tile_offset ||
        checkpoint->bool_pos < checkpoint->tile_offset ||
        checkpoint->bool_pos > checkpoint->bool_end || checkpoint->bool_range < 128 ||
        checkpoint->bool_range > 255 || checkpoint->bool_bits > 8 ||
        checkpoint->bool_wpos > checkpoint->bool_wlen || checkpoint->bool_wlen > 16)
        return VP9_CORRUPT;

    vp9_header tile_header = *h;
    tile_header.mi_cols = checkpoint->mi_cols;
    tile_header.mi_rows = checkpoint->mi_rows;
    Probs probs;
    init_probs(&probs);
    Bool compressed;
    int e = bool_init(
        &compressed, d, checkpoint->compressed_header_offset, checkpoint->compressed_header_size);
    if (e)
        return e;
    int tx_mode = read_compressed(&compressed, &tile_header, &probs);
    if (compressed.over || tx_mode != checkpoint->tx_mode)
        return VP9_CORRUPT;

    Tile t = {0};
    t.h = &tile_header;
    t.p = &probs;
    t.tx_mode = tx_mode;
    t.mi_col0 = checkpoint->tile_mi_col_start;
    t.mi_row0 = checkpoint->tile_mi_row_start;
    t.frame_mi_cols = h->mi_cols;
    t.frame_mi_rows = h->mi_rows;
    uint8_t *z = (uint8_t *)&t.band.part;
    for (uint32_t i = 0; i < sizeof(Tile) - ((uint8_t *)&t.band.part - (uint8_t *)&t); i++)
        z[i] = 0;
    t.b.d = d;
    t.b.value = checkpoint->bool_value;
    t.b.range = checkpoint->bool_range;
    t.b.pos = checkpoint->bool_pos;
    t.b.end = checkpoint->bool_end;
    t.b.cur = checkpoint->bool_cur;
    t.b.bits = checkpoint->bool_bits;
    t.b.wpos = checkpoint->bool_wpos;
    t.b.wlen = checkpoint->bool_wlen;
    t.b.over = checkpoint->bool_over;
    for (int i = 0; i < 16; i++)
        t.b.win[i] = checkpoint->bool_window[i];
    t.st.blocks = checkpoint->blocks;
    t.st.eob_sum = checkpoint->eob_sum;
    t.st.nz_blocks = checkpoint->nz_blocks;
    t.st.tile_bytes = checkpoint->tile_bytes;
    t.st.consumed = checkpoint->consumed_before;
    t.st.over = checkpoint->over_before;
    t.st.tx_mode = tx_mode;
    for (uint32_t i = 0; i < checkpoint->above_partition_size; i++)
    {
        t.band.part[i] = checkpoint->above_partition[i];
        t.band.skip[i] = checkpoint->above_skip[i];
        t.band.tx[i] = checkpoint->above_tx[i];
    }
    for (uint32_t i = 0; i < checkpoint->above_mode_size; i++)
    {
        t.band.mode[i] = checkpoint->above_mode[i];
        for (int p = 0; p < 3; p++)
            t.band.nz[p][i] = checkpoint->above_nz[p][i];
    }

    for (uint32_t mr = checkpoint->sb_row << 3; mr < tile_header.mi_rows; mr += 8)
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
        for (uint32_t mc = 0; mc < tile_header.mi_cols; mc += 8)
            decode_partition(&t, mr, mc, 3);
    }
    *s = t.st;
    uint32_t consumed = bool_consumed(&t.b, checkpoint->tile_offset);
    if (UINT32_MAX - checkpoint->consumed_before < consumed ||
        UINT32_MAX - checkpoint->over_before < t.b.over)
        return VP9_CORRUPT;
    s->consumed = checkpoint->consumed_before + consumed;
    s->over = checkpoint->over_before + t.b.over;
    return VP9_OK;
}
