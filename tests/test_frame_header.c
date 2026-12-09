#include <stdint.h>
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
    uint8_t bytes[64];
    uint32_t bit;
} BitWriter;

typedef struct
{
    const uint8_t *bytes;
    uint32_t len;
    uint32_t base;
} Memory;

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

int main(void)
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
    return 0;
}
