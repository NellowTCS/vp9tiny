#ifndef VP9TINY_REF_H
#define VP9TINY_REF_H

#include "internal/types.h"

/* Reference pixel provider */
typedef struct vp9_ref_provider
{
    void *ctx;
    /* Fetch reference SB region. Returns 0 on success */
    int (*fetch)(void *ctx, int ref_idx, int pl, int sbx, int sby, int margin,
                 const uint8_t **out, int *stride);
} vp9_ref_provider;

#endif
