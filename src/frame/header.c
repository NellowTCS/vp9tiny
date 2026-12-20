#include "header.h"

#include "internal/types.h"

static const uint8_t SEG_BITS[4] = {8, 6, 2, 0};
static const int SEG_MAX[4] = {255, 63, 3, 0};

int vp9_read_frame_header(
    vp9_dev *d, uint32_t off, uint32_t len, const vp9_ref_state *refs, vp9_header *h)
{
    Rb r = {d, off, 0, len, 0};
    uint32_t i;
    *h = (vp9_header){0};
    if (rb_lit(&r, 2) != 2)
        return VP9_BAD_MARKER;
    int p = (int)rb_bit(&r);
    p |= (int)rb_bit(&r) << 1;
    if (p > 2)
        p += (int)rb_bit(&r);
    h->profile = p;
    if (p != 0)
        return VP9_UNSUPPORTED;
    if (rb_bit(&r))
    {
        h->show_existing = 1;
        h->show = 1;
        h->frame_to_show_map_idx = (uint8_t)rb_lit(&r, 3);
        if (!refs)
            return VP9_UNSUPPORTED;
        if (!refs->valid[h->frame_to_show_map_idx])
            return VP9_CORRUPT;
        h->show_existing_frame_id = refs->frame_id[h->frame_to_show_map_idx];
        h->w = refs->w[h->frame_to_show_map_idx];
        h->h = refs->h[h->frame_to_show_map_idx];
        h->render_w = h->w;
        h->render_h = h->h;
        h->mi_cols = (h->w + 7) >> 3;
        h->mi_rows = (h->h + 7) >> 3;
        h->hdr_bytes = (r.bit + 7) >> 3;
        return r.error ? VP9_CORRUPT : VP9_OK;
    }
    h->key = rb_bit(&r) == 0;
    h->show = (int)rb_bit(&r);
    h->err_res = (int)rb_bit(&r);
    if (h->key)
    {
        if (rb_lit(&r, 24) != 0x498342)
            return VP9_BAD_SYNC;
        if (p != 0)
            return VP9_UNSUPPORTED;
        if (rb_lit(&r, 3) == 7)
            return VP9_UNSUPPORTED;
        rb_bit(&r);
        h->w = rb_lit(&r, 16) + 1;
        h->h = rb_lit(&r, 16) + 1;
        h->refresh_frame_flags = 0xff;
        if (rb_bit(&r))
            rb_lit(&r, 32);
    }
    else
    {
        h->intra_only = h->show ? 0 : (int)rb_bit(&r);
        if (!h->err_res)
            h->reset_frame_context = (int)rb_lit(&r, 2);
        if (h->intra_only)
        {
            if (rb_lit(&r, 24) != 0x498342)
                return VP9_BAD_SYNC;
            if (p != 0)
                return VP9_UNSUPPORTED;
            h->refresh_frame_flags = (uint8_t)rb_lit(&r, 8);
            h->w = rb_lit(&r, 16) + 1;
            h->h = rb_lit(&r, 16) + 1;
            if (rb_bit(&r))
            {
                h->render_w = rb_lit(&r, 16) + 1;
                h->render_h = rb_lit(&r, 16) + 1;
            }
        }
        else
        {
            h->refresh_frame_flags = (uint8_t)rb_lit(&r, 8);
            for (i = 0; i < 3; i++)
            {
                h->ref_frame_idx[i] = (uint8_t)rb_lit(&r, 3);
                h->ref_frame_sign_bias[i] = (uint8_t)rb_bit(&r);
                if (!refs)
                    return VP9_UNSUPPORTED;
                if (!refs->valid[h->ref_frame_idx[i]])
                    return VP9_CORRUPT;
                h->ref_frame_id[i] = refs->frame_id[h->ref_frame_idx[i]];
            }
            int found_ref = 0;
            for (i = 0; i < 3; i++)
            {
                if (rb_bit(&r))
                {
                    uint8_t slot = h->ref_frame_idx[i];
                    h->w = refs->w[slot];
                    h->h = refs->h[slot];
                    found_ref = 1;
                    break;
                }
            }
            if (!found_ref)
            {
                h->w = rb_lit(&r, 16) + 1;
                h->h = rb_lit(&r, 16) + 1;
            }
            if (rb_bit(&r))
            {
                h->render_w = rb_lit(&r, 16) + 1;
                h->render_h = rb_lit(&r, 16) + 1;
            }
            h->allow_high_precision_mv = (int)rb_bit(&r);
            if (rb_bit(&r))
                h->interpolation_filter = SWITCHABLE;
            else
            {
                /* literal order differs from the filter enum (libvpx read_interp_filter) */
                static const uint8_t LITERAL_TO_FILTER[4] = {
                    EIGHTTAP_SMOOTH, EIGHTTAP, EIGHTTAP_SHARP, BILINEAR};
                h->interpolation_filter = LITERAL_TO_FILTER[rb_lit(&r, 2)];
            }
            /* reference_mode is coded in the compressed header */
        }
    }
    if (!h->render_w)
        h->render_w = h->w;
    if (!h->render_h)
        h->render_h = h->h;
    if (!h->err_res)
    {
        h->refresh_ctx = (int)rb_bit(&r);
        h->parallel = (int)rb_bit(&r);
    }
    else
        h->parallel = 1;
    h->ctx_idx = (int)rb_lit(&r, 2);
    h->lf_level = (int)rb_lit(&r, 6);
    h->lf_sharp = (int)rb_lit(&r, 3);
    h->lf_ref[0] = 1;
    h->lf_ref[1] = 0;
    h->lf_ref[2] = -1;
    h->lf_ref[3] = -1;
    h->lf_delta_enabled = (int)rb_bit(&r);
    if (h->lf_delta_enabled && rb_bit(&r))
    {
        for (i = 0; i < 4; i++)
            if (rb_bit(&r))
                h->lf_ref[i] = (int8_t)rb_slit(&r, 6);
        for (i = 0; i < 2; i++)
            if (rb_bit(&r))
                h->lf_mode[i] = (int8_t)rb_slit(&r, 6);
    }
    h->base_q = (int)rb_lit(&r, 8);
    for (i = 0; i < 3; i++)
        h->dq[i] = rb_bit(&r) ? rb_slit(&r, 4) : 0;
    h->lossless = h->base_q == 0 && !h->dq[0] && !h->dq[1] && !h->dq[2];
    h->seg_enabled = (int)rb_bit(&r);
    if (h->seg_enabled)
    {
        h->seg_update_map = (int)rb_bit(&r);
        for (i = 0; i < 3; i++)
            h->seg_pred_prob[i] = 255;
        if (h->seg_update_map)
        {
            for (i = 0; i < 7; i++)
                h->seg_tree[i] = rb_bit(&r) ? (uint8_t)rb_lit(&r, 8) : 255;
            h->seg_temporal = (int)rb_bit(&r);
            if (h->seg_temporal)
                for (i = 0; i < 3; i++)
                    h->seg_pred_prob[i] = rb_bit(&r) ? (uint8_t)rb_lit(&r, 8) : 255;
        }
        if (rb_bit(&r))
        {
            h->seg_abs = (int)rb_bit(&r);
            for (int s = 0; s < 8; s++)
                for (int j = 0; j < 4; j++)
                    if (rb_bit(&r))
                    {
                        int v = (int)rb_lit(&r, SEG_BITS[j]);
                        if (v > SEG_MAX[j])
                            v = SEG_MAX[j];
                        if (j < 2 && rb_bit(&r))
                            v = -v;
                        h->seg_feat[s] |= (uint8_t)(1 << j);
                        h->seg_data[s][j] = (int16_t)v;
                        if (j == 3)
                            h->seg_skip[s] = 1;
                    }
        }
    }
    h->mi_cols = (h->w + 7) >> 3;
    h->mi_rows = (h->h + 7) >> 3;
    uint32_t sb = (h->mi_cols + 7) >> 3, minl = 0, maxl = 1;
    while ((64u << minl) < sb)
        minl++;
    while ((sb >> maxl) >= 4)
        maxl++;
    maxl--;
    h->log2_tc = minl;
    uint32_t ones = maxl > minl ? maxl - minl : 0;
    while (ones)
    {
        ones--;
        if (rb_bit(&r))
            h->log2_tc++;
        else
            break;
    }
    h->log2_tr = rb_bit(&r);
    if (h->log2_tr)
        h->log2_tr += rb_bit(&r);
    h->comp_size = rb_lit(&r, 16);
    h->hdr_bytes = (r.bit + 7) >> 3;
    if (h->hdr_bytes > len || h->comp_size > len - h->hdr_bytes)
        return VP9_CORRUPT;
    return r.error ? VP9_CORRUPT : VP9_OK;
}
