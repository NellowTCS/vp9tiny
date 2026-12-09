#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vpx_config.h"
#include "vp9/common/vp9_onyxc_int.h"
#include "vp9/common/vp9_loopfilter.h"
#include "vp9/common/vp9_seg_common.h"
#include "vp9tiny.h"
#include "md5.h"
typedef struct
{
    uint8_t *p;
    size_t n;
} Mem;
static void rd(void *c, uint32_t o, uint8_t *b, uint32_t n)
{
    Mem *m = c;
    size_t k = o < m->n ? (m->n - o < n ? m->n - o : n) : 0;
    memcpy(b, m->p + o, k);
}
int main(int argc, char **argv)
{
    FILE *f = fopen(argv[1], "rb");
    fseek(f, 0, SEEK_END);
    size_t n = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc(n);
    if (fread(buf, 1, n, f) != n)
        return 1;
    fclose(f);
    Mem m = {buf, n};
    vp9_dev dev = {&m, rd};
    size_t off = 32;
    int fi = 0;
    while (off + 12 <= n)
    {
        uint32_t sz =
            buf[off] | buf[off + 1] << 8 | buf[off + 2] << 16 | (uint32_t)buf[off + 3] << 24;
        vp9_header h;
        vp9_stats s;
        /* need header first for dims */
        vp9_stats s0;
        vp9_header h0;
        (void)s0;
        int e = vp9_parse_intra_frame(&dev, (uint32_t)(off + 12), sz, &h0, &s0);
        if (e)
        {
            printf("frame %d: err %d\n", fi, e);
            off += 12 + sz;
            fi++;
            continue;
        }
        int aw = (int)((h0.w + 7) & ~7u), ah = (int)((h0.h + 7) & ~7u);
        int sw = ((aw + 63) & ~63) + 128, sh = ((ah + 63) & ~63) + 128;
        uint8_t *pl[3];
        int stride[3];
        stride[0] = sw;
        stride[1] = stride[2] = sw / 2;
        uint8_t *base[3];
        base[0] = calloc((size_t)sw * sh, 1);
        base[1] = calloc((size_t)sw * sh / 4, 1);
        base[2] = calloc((size_t)sw * sh / 4, 1);
        pl[0] = base[0] + 32 * stride[0] + 32;
        pl[1] = base[1] + 16 * stride[1] + 16;
        pl[2] = base[2] + 16 * stride[2] + 16;
        int mi_cols = (int)h0.mi_cols, mi_rows = (int)h0.mi_rows;
        vp9_mi *mi = calloc((size_t)mi_cols * mi_rows, sizeof(vp9_mi));
        vp9_recon rc = {{pl[0], pl[1], pl[2]}, {stride[0], stride[1], stride[2]}, mi, mi_cols};
        e = vp9_decode_intra_frame(&dev, (uint32_t)(off + 12), sz, &h, &s, &rc);
        if (e)
        {
            printf("frame %d: err %d\n", fi, e);
            return 1;
        }
        /* loop filter via libvpx */
        if (h.lf_level)
        {
            VP9_COMMON *cm = calloc(1, sizeof(VP9_COMMON));
            MODE_INFO *mis = calloc((size_t)mi_cols * mi_rows, sizeof(MODE_INFO));
            MODE_INFO **grid = calloc((size_t)mi_cols * mi_rows, sizeof(MODE_INFO *));
            for (int i = 0; i < mi_cols * mi_rows; i++)
            {
                mis[i].sb_type = mi[i].bs;
                mis[i].tx_size = mi[i].tx;
                mis[i].skip = mi[i].skip;
                mis[i].ref_frame[0] = INTRA_FRAME;
                mis[i].ref_frame[1] = NO_REF_FRAME;
                mis[i].mode = mi[i].mode;
                mis[i].segment_id = mi[i].seg;
                grid[i] = &mis[i];
            }
            cm->mi_rows = mi_rows;
            cm->mi_cols = mi_cols;
            cm->mi_stride = mi_cols;
            cm->mi_grid_visible = grid;
            cm->lf.filter_level = h.lf_level;
            cm->lf.sharpness_level = h.lf_sharp;
            cm->lf.mode_ref_delta_enabled = h.lf_delta_enabled;
            for (int i = 0; i < 4; i++)
                cm->lf.ref_deltas[i] = h.lf_ref[i];
            for (int i = 0; i < 2; i++)
                cm->lf.mode_deltas[i] = h.lf_mode[i];
            cm->seg.enabled = (uint8_t)h.seg_enabled;
            cm->seg.abs_delta = (uint8_t)h.seg_abs;
            for (int sg = 0; sg < 8; sg++)
            {
                cm->seg.feature_mask[sg] = h.seg_feat[sg];
                for (int j = 0; j < 4; j++)
                    cm->seg.feature_data[sg][j] = h.seg_data[sg][j];
            }
            cm->lf.lfm_stride = (mi_cols + 7) >> 3;
            cm->lf.lfm =
                calloc((size_t)((mi_rows + 7) >> 3) * cm->lf.lfm_stride, sizeof(LOOP_FILTER_MASK));
            vp9_loop_filter_init(cm);
            vp9_build_mask_frame(cm, h.lf_level, 0);
            YV12_BUFFER_CONFIG fb;
            memset(&fb, 0, sizeof(fb));
            fb.y_buffer = pl[0];
            fb.u_buffer = pl[1];
            fb.v_buffer = pl[2];
            fb.y_stride = stride[0];
            fb.uv_stride = stride[1];
            fb.y_crop_width = (int)h.w;
            fb.y_crop_height = (int)h.h;
            fb.y_width = aw;
            fb.y_height = ah;
            fb.uv_width = aw / 2;
            fb.uv_height = ah / 2;
            MACROBLOCKD xd;
            memset(&xd, 0, sizeof(xd));
            for (int p = 0; p < 3; p++)
            {
                xd.plane[p].subsampling_x = p > 0;
                xd.plane[p].subsampling_y = p > 0;
            }
            vp9_loop_filter_frame(&fb, cm, &xd, h.lf_level, 0, 0);
        }
        /* md5 over cropped I420 */
        MD5_CTX ctx;
        MD5_Init(&ctx);
        for (int y = 0; y < (int)h.h; y++)
            MD5_Update(&ctx, pl[0] + y * stride[0], (size_t)h.w);
        int cw = ((int)h.w + 1) / 2, ch = ((int)h.h + 1) / 2;
        for (int p = 1; p < 3; p++)
            for (int y = 0; y < ch; y++)
                MD5_Update(&ctx, pl[p] + y * stride[1], (size_t)cw);
        if (getenv("DUMPYUV") && fi == 0)
        {
            const char *path = getenv("DUMPYUV_PATH");
            if (!path || !*path)
                path = "ref.yuv";
            FILE *o = fopen(path, "wb");
            if (!o)
            {
                perror(path);
                return 1;
            }
            for (int y = 0; y < (int)h.h; y++)
                fwrite(pl[0] + y * stride[0], 1, h.w, o);
            for (int p = 1; p < 3; p++)
                for (int y = 0; y < ch; y++)
                    fwrite(pl[p] + y * stride[1], 1, (size_t)cw, o);
            fclose(o);
        } /*DUMPYUV*/
        unsigned char dg[16];
        MD5_Final(dg, &ctx);
        printf("%d ", fi);
        for (int i = 0; i < 16; i++)
            printf("%02x", dg[i]);
        printf("\n");
        off += 12 + sz;
        fi++;
    }
    return 0;
}
