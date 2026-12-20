#include "vp9tiny.h"

void vp9_ref_state_update(vp9_ref_state *refs, const vp9_header *h, uint32_t frame_id)
{
    if (!refs || !h || h->show_existing)
        return;
    for (uint32_t slot = 0; slot < VP9_REF_SLOTS; slot++)
    {
        if (h->refresh_frame_flags & (1u << slot))
        {
            refs->valid[slot] = 1;
            refs->w[slot] = h->w;
            refs->h[slot] = h->h;
            refs->frame_id[slot] = frame_id;
        }
    }
}

void vp9_indexer_init(vp9_indexer *indexer)
{
    if (indexer)
        *indexer = (vp9_indexer){0};
}

int vp9_indexer_add_frame(
    vp9_indexer *indexer, vp9_dev *d, uint32_t off, uint32_t len, vp9_index_entry *entry)
{
    if (!indexer || !d || !d->read || !entry || indexer->next_frame_id == UINT32_MAX)
        return VP9_CORRUPT;

    vp9_header h;
    int e = vp9_parse_frame_header(d, off, len, &indexer->refs, &h);
    if (e)
        return e;

    vp9_index_entry record = {0};
    record.frame_id = indexer->next_frame_id;
    record.frame_offset = off;
    record.frame_size = len;
    record.w = h.w;
    record.h = h.h;
    record.render_w = h.render_w;
    record.render_h = h.render_h;
    for (int i = 0; i < 3; i++)
    {
        record.ref_frame_id[i] = h.ref_frame_id[i];
        record.ref_frame_idx[i] = h.ref_frame_idx[i];
        record.ref_frame_sign_bias[i] = h.ref_frame_sign_bias[i];
    }
    record.show_existing_frame_id = h.show_existing_frame_id;
    record.hdr_bytes = h.hdr_bytes;
    record.comp_size = h.comp_size;
    record.refresh_frame_flags = h.refresh_frame_flags;
    record.show_existing_slot = h.frame_to_show_map_idx;
    record.tile_cols_log2 = (uint8_t)h.log2_tc;
    record.tile_rows_log2 = (uint8_t)h.log2_tr;
    if (h.key)
        record.flags |= VP9_INDEX_KEY;
    if (h.intra_only)
        record.flags |= VP9_INDEX_INTRA_ONLY;
    if (h.show)
        record.flags |= VP9_INDEX_SHOW;
    if (h.show_existing)
        record.flags |= VP9_INDEX_SHOW_EXISTING;

    vp9_ref_state_update(&indexer->refs, &h, indexer->next_frame_id);
    indexer->next_frame_id++;
    *entry = record;
    return VP9_OK;
}

int vp9_index_frame_tiles(
    vp9_dev *d, const vp9_index_entry *frame, vp9_tile_index_sink sink, void *ctx)
{
    if (!d || !d->read || !frame || !sink)
        return VP9_CORRUPT;
    if (frame->flags & VP9_INDEX_SHOW_EXISTING)
        return VP9_OK;
    if (frame->tile_cols_log2 > 6 || frame->tile_rows_log2 > 2 ||
        frame->tile_cols_log2 + frame->tile_rows_log2 > 8 ||
        frame->frame_offset > UINT32_MAX - frame->frame_size ||
        frame->hdr_bytes > frame->frame_size ||
        frame->comp_size > frame->frame_size - frame->hdr_bytes)
        return VP9_CORRUPT;

    uint32_t cols = 1u << frame->tile_cols_log2;
    uint32_t rows = 1u << frame->tile_rows_log2;
    uint32_t tile_count = cols * rows;
    uint32_t pos = frame->frame_offset + frame->hdr_bytes + frame->comp_size;
    uint32_t end = frame->frame_offset + frame->frame_size;
    for (uint32_t tile_index = 0; tile_index < tile_count; tile_index++)
    {
        uint32_t tile_size;
        if (tile_index + 1 == tile_count)
            tile_size = end - pos;
        else
        {
            if (end - pos < 4)
                return VP9_CORRUPT;
            uint8_t size_bytes[4];
            d->read(d->ctx, pos, size_bytes, sizeof(size_bytes));
            uint32_t size_minus_one = (uint32_t)size_bytes[0] |
                                      (uint32_t)size_bytes[1] << 8 |
                                      (uint32_t)size_bytes[2] << 16 |
                                      (uint32_t)size_bytes[3] << 24;
            if (size_minus_one == UINT32_MAX)
                return VP9_CORRUPT;
            tile_size = size_minus_one + 1;
            pos += 4;
            if (tile_size > end - pos)
                return VP9_CORRUPT;
        }

        vp9_tile_index_entry tile = {0};
        tile.frame_id = frame->frame_id;
        tile.tile_index = tile_index;
        tile.offset = pos;
        tile.size = tile_size;
        tile.col = (uint8_t)(tile_index % cols);
        tile.row = (uint8_t)(tile_index / cols);
        if (sink(ctx, &tile))
            return VP9_IO_ERROR;
        pos += tile_size;
    }
    return pos == end ? VP9_OK : VP9_CORRUPT;
}
