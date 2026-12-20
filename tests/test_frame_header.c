#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vp9tiny.h"

#define CHECK(expr)                                                                                \
    do                                                                                             \
    {                                                                                              \
        if (!(expr))                                                                               \
            return __LINE__;                                                                       \
    } while (0)

typedef struct
{
    uint8_t bytes[1024];
    uint32_t bit;
} BitWriter;

typedef struct
{
    const uint8_t *bytes;
    uint32_t len;
    uint32_t base;
} Memory;

typedef struct
{
    vp9_tile_index_entry tiles[4];
    uint32_t count;
    int fail;
} TileCollector;

typedef struct
{
    vp9_row_checkpoint checkpoint;
    uint8_t above_partition[72], above_skip[72], above_tx[72], above_mode[144];
    uint8_t above_nz[3][144];
} SavedRowCheckpoint;

typedef struct
{
    uint32_t count;
    uint32_t expected_frame_id, expected_mi_cols;
    SavedRowCheckpoint rows[16];
    int fail;
} RowCollector;

static void put_bits(BitWriter *w, uint32_t value, int n)
{
    for (int i = n - 1; i >= 0; i--)
    {
        uint32_t bit = (value >> i) & 1;
        w->bytes[w->bit >> 3] |= (uint8_t)(bit << (7 - (w->bit & 7)));
        w->bit++;
    }
}

static void read_memory(void *ctx, uint32_t off, uint8_t *buf, uint32_t n)
{
    Memory *mem = ctx;
    memset(buf, 0, n);
    if (off >= mem->base && off - mem->base < mem->len)
    {
        uint32_t relative = off - mem->base;
        uint32_t available = mem->len - relative;
        if (n > available)
            n = available;
        memcpy(buf, mem->bytes + relative, n);
    }
}

static void put_common_header(BitWriter *w)
{
    put_bits(w, 0, 2);  /* frame context index */
    put_bits(w, 10, 6); /* loop filter level */
    put_bits(w, 0, 3);  /* loop filter sharpness */
    put_bits(w, 0, 1);  /* loop filter deltas disabled */
    put_bits(w, 20, 8); /* base quantizer */
    put_bits(w, 0, 1);  /* Y DC delta */
    put_bits(w, 0, 1);  /* Y AC delta */
    put_bits(w, 0, 1);  /* UV DC delta */
    put_bits(w, 0, 1);  /* UV AC delta */
    put_bits(w, 0, 1);  /* segmentation disabled */
    put_bits(w, 0, 1);  /* tile rows */
    put_bits(w, 0, 16); /* compressed header size */
}

static BitWriter make_keyframe(uint32_t width, uint32_t height)
{
    BitWriter w = {0};
    put_bits(&w, 2, 2); /* frame marker */
    put_bits(&w, 0, 2); /* profile 0 */
    put_bits(&w, 0, 1); /* show_existing_frame */
    put_bits(&w, 0, 1); /* key frame */
    put_bits(&w, 1, 1); /* show frame */
    put_bits(&w, 1, 1); /* error resilient */
    put_bits(&w, 0x498342, 24);
    put_bits(&w, 1, 3); /* color space */
    put_bits(&w, 0, 1); /* color range */
    put_bits(&w, width - 1, 16);
    put_bits(&w, height - 1, 16);
    put_bits(&w, 0, 1); /* render size matches frame size */
    put_common_header(&w);
    return w;
}

static BitWriter make_two_tile_keyframe(int vertical)
{
    BitWriter w = {0};
    put_bits(&w, 2, 2); /* frame marker */
    put_bits(&w, 0, 2); /* profile 0 */
    put_bits(&w, 0, 1); /* show_existing_frame */
    put_bits(&w, 0, 1); /* key frame */
    put_bits(&w, 1, 1); /* show frame */
    put_bits(&w, 1, 1); /* error resilient */
    put_bits(&w, 0x498342, 24);
    put_bits(&w, 1, 3); /* color space */
    put_bits(&w, 0, 1); /* color range */
    put_bits(&w, vertical ? 63 : 1023, 16);  /* width */
    put_bits(&w, vertical ? 255 : 63, 16);   /* height */
    put_bits(&w, 0, 1);    /* render size matches frame size */
    put_bits(&w, 0, 2);    /* frame context index */
    put_bits(&w, 10, 6);   /* loop filter level */
    put_bits(&w, 0, 3);    /* loop filter sharpness */
    put_bits(&w, 0, 1);    /* loop filter deltas disabled */
    put_bits(&w, 20, 8);   /* base quantizer */
    put_bits(&w, 0, 3);    /* quantizer deltas */
    put_bits(&w, 0, 1);    /* segmentation disabled */
    if (!vertical)
    {
        put_bits(&w, 1, 1); /* one extra tile column bit */
        put_bits(&w, 0, 1); /* terminate tile-column syntax */
    }
    if (vertical)
    {
        put_bits(&w, 1, 1); /* one extra tile row bit */
        put_bits(&w, 0, 1); /* terminate tile-row syntax */
    }
    else
        put_bits(&w, 0, 1); /* tile rows */
    put_bits(&w, 4, 16);   /* compressed header size */
    while (w.bit & 7)
        put_bits(&w, 0, 1);
    put_bits(&w, 0, 32); /* compressed header */
    put_bits(&w, 255, 8); /* first tile size minus one (little-endian) */
    put_bits(&w, 0, 24);
    for (int i = 0; i < 256; i++)
        put_bits(&w, 0, 8);
    for (int i = 0; i < 256; i++)
        put_bits(&w, 0, 8);
    return w;
}

static BitWriter make_interframe(int use_ref_size)
{
    BitWriter w = {0};
    put_bits(&w, 2, 2); /* frame marker */
    put_bits(&w, 0, 2); /* profile 0 */
    put_bits(&w, 0, 1); /* show_existing_frame */
    put_bits(&w, 1, 1); /* inter frame */
    put_bits(&w, 1, 1); /* show frame */
    put_bits(&w, 1, 1); /* error resilient */
    put_bits(&w, 2, 8); /* refresh slot 1 */
    put_bits(&w, 0, 3); /* LAST slot */
    put_bits(&w, 0, 1); /* LAST sign bias */
    put_bits(&w, 1, 3); /* GOLDEN slot */
    put_bits(&w, 1, 1); /* GOLDEN sign bias */
    put_bits(&w, 2, 3); /* ALTREF slot */
    put_bits(&w, 0, 1); /* ALTREF sign bias */
    put_bits(&w, use_ref_size, 1);
    if (!use_ref_size)
    {
        put_bits(&w, 0, 1);
        put_bits(&w, 0, 1);
        put_bits(&w, 79, 16);
        put_bits(&w, 59, 16);
    }
    put_bits(&w, use_ref_size ? 0 : 1, 1);
    if (!use_ref_size)
    {
        put_bits(&w, 39, 16);
        put_bits(&w, 29, 16);
    }
    put_bits(&w, 1, 1); /* high precision MV allowed */
    put_bits(&w, use_ref_size ? 1 : 0, 1);
    if (!use_ref_size)
        put_bits(&w, 3, 2);
    put_common_header(&w);
    return w;
}

static BitWriter make_show_existing(uint8_t slot)
{
    BitWriter w = {0};
    put_bits(&w, 2, 2); /* frame marker */
    put_bits(&w, 0, 2); /* profile 0 */
    put_bits(&w, 1, 1); /* show_existing_frame */
    put_bits(&w, slot, 3);
    return w;
}

static vp9_dev make_device(Memory *mem, const BitWriter *w, uint32_t base)
{
    mem->bytes = w->bytes;
    mem->len = (w->bit + 7) >> 3;
    mem->base = base;
    vp9_dev dev = {mem, read_memory};
    return dev;
}

static int collect_tile(void *ctx, const vp9_tile_index_entry *tile)
{
    TileCollector *collector = ctx;
    if (collector->fail || collector->count == 4)
        return 1;
    collector->tiles[collector->count++] = *tile;
    return 0;
}

static int collect_row(void *ctx, const vp9_row_checkpoint *checkpoint)
{
    RowCollector *collector = ctx;
    if (collector->fail || collector->count == 16 ||
        checkpoint->frame_id != collector->expected_frame_id ||
        checkpoint->mi_cols != collector->expected_mi_cols ||
        checkpoint->bool_range < 128 || checkpoint->bool_bits > 8 ||
        checkpoint->bool_wpos > checkpoint->bool_wlen || !checkpoint->above_partition ||
        !checkpoint->above_skip || !checkpoint->above_tx || !checkpoint->above_mode ||
        !checkpoint->above_nz[0] || !checkpoint->above_nz[1] || !checkpoint->above_nz[2] ||
        checkpoint->above_partition_size != collector->expected_mi_cols + 8 ||
        checkpoint->above_mode_size != 2 * collector->expected_mi_cols + 16 ||
        checkpoint->above_nz_size != 2 * collector->expected_mi_cols + 16 ||
        checkpoint->bool_end != checkpoint->tile_offset + checkpoint->tile_size)
        return 1;
    SavedRowCheckpoint *saved = &collector->rows[collector->count];
    saved->checkpoint = *checkpoint;
    if (checkpoint->above_partition_size > sizeof(saved->above_partition) ||
        checkpoint->above_mode_size > sizeof(saved->above_mode) ||
        checkpoint->above_nz_size > sizeof(saved->above_nz[0]))
        return 1;
    memcpy(saved->above_partition,
           checkpoint->above_partition,
           checkpoint->above_partition_size);
    memcpy(saved->above_skip, checkpoint->above_skip, checkpoint->above_skip_size);
    memcpy(saved->above_tx, checkpoint->above_tx, checkpoint->above_tx_size);
    memcpy(saved->above_mode, checkpoint->above_mode, checkpoint->above_mode_size);
    for (int p = 0; p < 3; p++)
        memcpy(saved->above_nz[p], checkpoint->above_nz[p], checkpoint->above_nz_size);
    saved->checkpoint.above_partition = saved->above_partition;
    saved->checkpoint.above_skip = saved->above_skip;
    saved->checkpoint.above_tx = saved->above_tx;
    saved->checkpoint.above_mode = saved->above_mode;
    for (int p = 0; p < 3; p++)
        saved->checkpoint.above_nz[p] = saved->above_nz[p];
    collector->count++;
    return 0;
}

static int test_row_checkpoints(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return 1;
    if (fseek(f, 0, SEEK_END))
    {
        fclose(f);
        return 1;
    }
    long file_size = ftell(f);
    if (file_size < 44 || fseek(f, 0, SEEK_SET))
    {
        fclose(f);
        return 1;
    }
    uint8_t *data = malloc((size_t)file_size);
    if (!data || fread(data, 1, (size_t)file_size, f) != (size_t)file_size)
    {
        free(data);
        fclose(f);
        return 1;
    }
    fclose(f);
    uint32_t frame_size = (uint32_t)data[32] | (uint32_t)data[33] << 8 |
                          (uint32_t)data[34] << 16 | (uint32_t)data[35] << 24;
    if (frame_size > (uint32_t)file_size - 44)
    {
        free(data);
        return 1;
    }
    Memory mem = {data, (uint32_t)file_size, 0};
    vp9_dev dev = {&mem, read_memory};
    vp9_header h;
    vp9_stats stats;
    RowCollector collector = {0};
    collector.expected_frame_id = 77;
    collector.expected_mi_cols = 16;
    int e = vp9_index_intra_rows(
        &dev, 44, frame_size, 77, &h, &stats, collect_row, &collector);
    int expected_rows = (int)((h.mi_rows + 7) >> 3);
    int ok = e == VP9_OK && h.key && h.w == 128 && h.h == 96 && collector.count == 2 &&
             expected_rows == 2 && collector.rows[0].checkpoint.sb_row == 0 &&
             collector.rows[1].checkpoint.sb_row == 1 &&
             collector.rows[0].checkpoint.bool_pos <= collector.rows[1].checkpoint.bool_pos;
    for (uint32_t i = 0; ok && i < collector.count; i++)
    {
        vp9_stats resumed;
        const vp9_row_checkpoint *checkpoint = &collector.rows[i].checkpoint;
        e = vp9_parse_intra_resume(&dev, &h, checkpoint, &resumed);
        ok = e == VP9_OK && resumed.blocks == stats.blocks && resumed.eob_sum == stats.eob_sum &&
             resumed.nz_blocks == stats.nz_blocks && resumed.tile_bytes == stats.tile_bytes &&
             resumed.consumed == stats.consumed && resumed.over == stats.over &&
             resumed.tx_mode == stats.tx_mode;
    }
    if (ok)
    {
        vp9_row_checkpoint invalid = collector.rows[0].checkpoint;
        invalid.bool_range = 0;
        vp9_stats resumed;
        ok = vp9_parse_intra_resume(&dev, &h, &invalid, &resumed) == VP9_CORRUPT;
    }
    if (ok)
    {
        collector.fail = 1;
        ok = vp9_index_intra_rows(
                 &dev, 44, frame_size, 77, &h, &stats, collect_row, &collector) == VP9_IO_ERROR;
    }
    free(data);
    return ok ? 0 : 1;
}

typedef struct
{
    uint32_t blocks, eob_sum, nz_blocks, tile_bytes, consumed;
} FrameExpect;

static int test_inter_clip(const char *path)
{
    static const FrameExpect expect[] = {
        {16, 898, 20, 285, 285}, {11, 26, 16, 50, 50},   {14, 20, 20, 59, 59},
        {11, 15, 15, 46, 46},    {10, 14, 13, 49, 49},   {5, 116, 15, 52, 51},
        {7, 45, 11, 49, 48},     {5, 508, 13, 62, 62},   {5, 356, 14, 59, 59},
        {7, 550, 14, 76, 76},    {28, 953, 77, 280, 280}, {10, 225, 21, 83, 82},
    };
    FILE *f = fopen(path, "rb");
    if (!f)
        return 1;
    if (fseek(f, 0, SEEK_END))
    {
        fclose(f);
        return 1;
    }
    long file_size = ftell(f);
    if (file_size < 44 || fseek(f, 0, SEEK_SET))
    {
        fclose(f);
        return 1;
    }
    uint8_t *data = malloc((size_t)file_size);
    if (!data || fread(data, 1, (size_t)file_size, f) != (size_t)file_size)
    {
        free(data);
        fclose(f);
        return 1;
    }
    fclose(f);
    Memory mem = {data, (uint32_t)file_size, 0};
    vp9_dev dev = {&mem, read_memory};
    vp9_ref_state refs = {0};
    uint32_t off = 32, fi = 0;
    int ok = 1;
    while (ok && off + 12 <= (uint32_t)file_size)
    {
        uint32_t sz = (uint32_t)data[off] | (uint32_t)data[off + 1] << 8 |
                      (uint32_t)data[off + 2] << 16 | (uint32_t)data[off + 3] << 24;
        uint32_t sizes[8] = {0}, count = 0;
        ok = off + 12 + sz <= (uint32_t)file_size &&
             vp9_parse_superframe(&dev, off + 12, sz, sizes, &count) == VP9_OK;
        uint32_t inner = off + 12;
        for (uint32_t j = 0; ok && j < count; j++)
        {
            vp9_header h;
            vp9_stats s = {0};
            ok = vp9_parse_frame(&dev, inner, sizes[j], &refs, &h) == VP9_OK && !h.show_existing &&
                 vp9_parse_frame_data(&dev, inner, sizes[j], &refs, &h, &s) == VP9_OK;
            ok = ok && fi < sizeof(expect) / sizeof(expect[0]) && s.over == 0 &&
                 s.blocks == expect[fi].blocks && s.eob_sum == expect[fi].eob_sum &&
                 s.nz_blocks == expect[fi].nz_blocks && s.tile_bytes == expect[fi].tile_bytes &&
                 s.consumed == expect[fi].consumed;
            inner += sizes[j];
            fi++;
        }
        off += 12 + sz;
    }
    free(data);
    return ok && fi == sizeof(expect) / sizeof(expect[0]) ? 0 : 1;
}

static int test_tiled_row_checkpoints(void)
{
    for (int vertical = 0; vertical < 2; vertical++)
    {
        Memory mem;
        BitWriter w = make_two_tile_keyframe(vertical);
        vp9_dev dev = make_device(&mem, &w, 0);
        vp9_header h;
        vp9_stats stats;
        RowCollector collector = {0};
        collector.expected_frame_id = (uint32_t)(88 + vertical);
        collector.expected_mi_cols = vertical ? 8 : 64;
        int e = vp9_index_intra_rows(
            &dev, 0, mem.len, collector.expected_frame_id, &h, &stats, collect_row, &collector);
        uint32_t expected_count = vertical ? 4 : 2;
        int ok = e == VP9_OK && h.key && h.w == (vertical ? 64u : 1024u) &&
                 h.h == (vertical ? 256u : 64u) && h.log2_tc == (vertical ? 0 : 1) &&
                 h.log2_tr == (vertical ? 1 : 0) && collector.count == expected_count &&
                 collector.rows[0].checkpoint.tile_index == 0 &&
                 collector.rows[expected_count - 1].checkpoint.tile_index == 1 &&
                 collector.rows[expected_count - 1].checkpoint.tile_mi_row_start ==
                     (vertical ? 16u : 0u) &&
                 collector.rows[expected_count - 1].checkpoint.tile_mi_col_start ==
                     (vertical ? 0u : 64u) &&
                 stats.tile_bytes == 512 && stats.over == 0;
        for (uint32_t i = 0; ok && i < collector.count; i++)
        {
            vp9_stats resumed;
            const vp9_row_checkpoint *checkpoint = &collector.rows[i].checkpoint;
            e = vp9_parse_intra_resume(&dev, &h, checkpoint, &resumed);
            ok = e == VP9_OK;
            if (ok && i == collector.count - 1)
                ok = resumed.blocks == stats.blocks && resumed.eob_sum == stats.eob_sum &&
                     resumed.nz_blocks == stats.nz_blocks &&
                     resumed.tile_bytes == stats.tile_bytes && resumed.consumed == stats.consumed &&
                     resumed.over == stats.over && resumed.tx_mode == stats.tx_mode;
        }
        if (ok)
        {
            vp9_row_checkpoint invalid = collector.rows[expected_count - 1].checkpoint;
            if (vertical)
                invalid.tile_row = 0;
            else
                invalid.tile_col = 0;
            vp9_stats resumed;
            ok = vp9_parse_intra_resume(&dev, &h, &invalid, &resumed) == VP9_CORRUPT;
        }
        if (!ok)
            return 1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    vp9_ref_state refs = {0};
    vp9_header h;
    Memory mem;
    BitWriter w = make_keyframe(64, 48);
    vp9_dev dev = make_device(&mem, &w, 0);
    CHECK(vp9_parse_frame_header(&dev, 0, mem.len, &refs, &h) == VP9_OK);
    CHECK(h.key && h.w == 64 && h.h == 48);
    CHECK(h.render_w == 64 && h.render_h == 48);
    CHECK(h.refresh_frame_flags == 0xff);
    vp9_ref_state_update(&refs, &h, 100);
    for (int slot = 0; slot < VP9_REF_SLOTS; slot++)
        CHECK(refs.valid[slot] && refs.w[slot] == 64 && refs.h[slot] == 48 &&
              refs.frame_id[slot] == 100);

    w = make_interframe(1);
    dev = make_device(&mem, &w, 0);
    CHECK(vp9_parse_frame_header(&dev, 0, mem.len, &refs, &h) == VP9_OK);
    CHECK(!h.key && !h.intra_only && h.w == 64 && h.h == 48);
    CHECK(h.refresh_frame_flags == 2 && h.ref_frame_idx[1] == 1);
    CHECK(h.ref_frame_sign_bias[1] == 1);
    CHECK(h.allow_high_precision_mv && h.interpolation_filter == 4);
    CHECK(h.ref_frame_id[0] == 100 && h.ref_frame_id[1] == 100 &&
          h.ref_frame_id[2] == 100);
    vp9_ref_state_update(&refs, &h, 101);
    CHECK(refs.w[1] == 64 && refs.h[1] == 48 && refs.frame_id[1] == 101);

    vp9_ref_state empty = {0};
    CHECK(vp9_parse_frame_header(&dev, 0, mem.len, &empty, &h) == VP9_CORRUPT);

    w = make_interframe(0);
    dev = make_device(&mem, &w, 0);
    CHECK(vp9_parse_frame_header(&dev, 0, mem.len, &refs, &h) == VP9_OK);
    CHECK(h.w == 80 && h.h == 60);
    CHECK(h.render_w == 40 && h.render_h == 30);
    CHECK(h.interpolation_filter == 3);
    vp9_ref_state_update(&refs, &h, 102);
    CHECK(refs.w[1] == 80 && refs.h[1] == 60 && refs.frame_id[1] == 102);

    w = make_show_existing(1);
    dev = make_device(&mem, &w, 0);
    CHECK(vp9_parse_frame_header(&dev, 0, mem.len, &refs, &h) == VP9_OK);
    CHECK(h.show_existing && h.show && h.frame_to_show_map_idx == 1);
    CHECK(h.w == 80 && h.h == 60 && h.show_existing_frame_id == 102);
    uint8_t slot_width_before = refs.valid[1];
    vp9_ref_state_update(&refs, &h, 103);
    CHECK(refs.valid[1] == slot_width_before && refs.w[1] == 80 && refs.h[1] == 60 &&
          refs.frame_id[1] == 102);

    w = make_show_existing(7);
    dev = make_device(&mem, &w, 0);
    CHECK(vp9_parse_frame_header(&dev, 0, mem.len, &refs, &h) == VP9_OK);
    CHECK(h.show_existing && h.frame_to_show_map_idx == 7 && h.show_existing_frame_id == 100);

    CHECK(vp9_parse_frame_header(&dev, 0, mem.len, &empty, &h) == VP9_CORRUPT);

    vp9_indexer indexer;
    vp9_index_entry entry;
    vp9_indexer_init(&indexer);
    w = make_keyframe(64, 48);
    dev = make_device(&mem, &w, 0);
    CHECK(vp9_indexer_add_frame(&indexer, &dev, 0, mem.len, &entry) == VP9_OK);
    CHECK(entry.frame_id == 0 && entry.frame_offset == 0 && entry.frame_size == mem.len);
    CHECK(entry.flags == (VP9_INDEX_KEY | VP9_INDEX_SHOW));

    w = make_interframe(1);
    dev = make_device(&mem, &w, 40);
    CHECK(vp9_indexer_add_frame(&indexer, &dev, 40, mem.len, &entry) == VP9_OK);
    CHECK(entry.frame_id == 1 && entry.frame_offset == 40);
    CHECK(entry.ref_frame_id[0] == 0 && entry.ref_frame_id[1] == 0 &&
          entry.ref_frame_id[2] == 0);

    w = make_show_existing(1);
    dev = make_device(&mem, &w, 80);
    CHECK(vp9_indexer_add_frame(&indexer, &dev, 80, mem.len, &entry) == VP9_OK);
    CHECK(entry.frame_id == 2 && entry.show_existing_frame_id == 1);
    CHECK(entry.flags == (VP9_INDEX_SHOW | VP9_INDEX_SHOW_EXISTING));
    CHECK(indexer.next_frame_id == 3);

    uint8_t tile_bytes[13] = {0};
    tile_bytes[3] = 2; /* first tile has three bytes */
    Memory tile_memory = {tile_bytes, sizeof(tile_bytes), 100};
    vp9_dev tile_dev = {&tile_memory, read_memory};
    vp9_index_entry tile_frame = {0};
    tile_frame.frame_id = 9;
    tile_frame.frame_offset = 100;
    tile_frame.frame_size = sizeof(tile_bytes);
    tile_frame.hdr_bytes = 2;
    tile_frame.comp_size = 1;
    tile_frame.tile_cols_log2 = 1;
    TileCollector collector = {0};
    CHECK(vp9_index_frame_tiles(&tile_dev, &tile_frame, collect_tile, &collector) == VP9_OK);
    CHECK(collector.count == 2);
    CHECK(collector.tiles[0].frame_id == 9 && collector.tiles[0].tile_index == 0);
    CHECK(collector.tiles[0].col == 0 && collector.tiles[0].row == 0);
    CHECK(collector.tiles[0].offset == 107 && collector.tiles[0].size == 3);
    CHECK(collector.tiles[1].col == 1 && collector.tiles[1].row == 0);
    CHECK(collector.tiles[1].offset == 110 && collector.tiles[1].size == 3);

    tile_bytes[3] = 20;
    collector.count = 0;
    CHECK(vp9_index_frame_tiles(&tile_dev, &tile_frame, collect_tile, &collector) == VP9_CORRUPT);
    CHECK(collector.count == 0);
    tile_bytes[3] = 2;
    collector.fail = 1;
    CHECK(vp9_index_frame_tiles(&tile_dev, &tile_frame, collect_tile, &collector) == VP9_IO_ERROR);
    CHECK(test_tiled_row_checkpoints() == 0);
    if (argc > 2 && strcmp(argv[2], "inter") == 0)
        return test_inter_clip(argv[1]);
    if (argc > 1)
        return test_row_checkpoints(argv[1]);
    return 0;
}
