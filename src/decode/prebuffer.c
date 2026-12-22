#include "prebuffer.h"

void prebuffer_push_frame(Prebuffer *p, const FrameRecord *r)
{
    if (!p || !r) return;
    uint16_t idx;
    if (p->frame_count < VP9_MAX_FRAME_RECORDS) {
        idx = (uint16_t)((p->frame_head + p->frame_count) % VP9_MAX_FRAME_RECORDS);
        p->frame_count++;
    } else {
        /* TODO: drop oldest non-key if possible; simple ring overwrite for now */
        idx = p->frame_head;
        p->frame_head = (uint16_t)((p->frame_head + 1) % VP9_MAX_FRAME_RECORDS);
    }
    p->frames[idx] = *r;
}

const FrameRecord *prebuffer_get_frame(const Prebuffer *p, uint32_t frame_id)
{
    if (!p) return 0;
    for (uint16_t i = 0; i < p->frame_count; i++) {
        uint16_t idx = (uint16_t)((p->frame_head + i) % VP9_MAX_FRAME_RECORDS);
        if (p->frames[idx].frame_id == frame_id) return &p->frames[idx];
    }
    return 0;
}

void prebuffer_push_checkpoint(Prebuffer *p, const RowCheckpoint *c)
{
    if (!p || !c) return;
    uint16_t idx;
    if (p->cp_count < VP9_MAX_CHECKPOINTS) {
        idx = (uint16_t)((p->cp_head + p->cp_count) % VP9_MAX_CHECKPOINTS);
        p->cp_count++;
    } else {
        idx = p->cp_head;
        p->cp_head = (uint16_t)((p->cp_head + 1) % VP9_MAX_CHECKPOINTS);
    }
    p->cps[idx] = *c;
}

const RowCheckpoint *prebuffer_find_checkpoint(const Prebuffer *p, uint32_t frame_id,
                                               uint32_t mi_row_start, uint32_t mi_col_start)
{
    if (!p) return 0;
    for (uint16_t i = 0; i < p->cp_count; i++) {
        /* search newest-first */
        uint16_t k = (uint16_t)((p->cp_head + p->cp_count - 1 - i) % VP9_MAX_CHECKPOINTS);
        const RowCheckpoint *c = &p->cps[k];
        if (c->frame_id == frame_id && c->mi_row_start == mi_row_start && c->mi_col_start == mi_col_start)
            return c;
    }
    return 0;
}

void prebuffer_save_probs(Prebuffer *p, int slot, uint32_t frame_id, const Probs *probs)
{
    if (!p || slot < 0 || slot > 1 || !probs) return;
    p->prob[slot].frame_id = frame_id;
    p->prob[slot].probs = *probs;
    p->prob[slot].valid = 1;
}

const Probs *prebuffer_get_probs(const Prebuffer *p, uint32_t frame_id)
{
    if (!p) return 0;
    for (int i = 0; i < 2; i++)
        if (p->prob[i].valid && p->prob[i].frame_id == frame_id) return &p->prob[i].probs;
    return 0;
}
