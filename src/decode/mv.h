#ifndef VP9TINY_MV_H
#define VP9TINY_MV_H

#include "internal/types.h"

/* inter mode constants (VP9 enums, order matters) */
enum { MV_JOINT_ZERO = 0, MV_JOINT_HNZVZ = 1, MV_JOINT_HZVNZ = 2, MV_JOINT_HNZVNZ = 3 };
enum { MV_CLASS_0 = 0, MV_CLASS_1, MV_CLASS_2, MV_CLASS_3, MV_CLASS_4, MV_CLASS_5,
       MV_CLASS_6, MV_CLASS_7, MV_CLASS_8, MV_CLASS_9, MV_CLASS_10 };
enum { DC_PRED = 0, V_PRED, H_PRED, D45_PRED, D135_PRED, D117_PRED, D153_PRED, D207_PRED,
       D63_PRED, TM_PRED, NEARESTMV, NEARMV, ZEROMV, NEWMV };

#define MAX_MV_REF_CANDIDATES 2
#define MV_BORDER (16 << 3)

/* inter trees (leaves are offsets from the first symbol) */
extern const int8_t INTER_MODE_TREE[6];
extern const int8_t INTERP_FILTER_TREE[4];

/* block size group used by inter-frame y mode probs (libvpx size_group_lookup) */
extern const uint8_t BS_GROUP[13];

typedef struct
{
    int inter, ref0, ref1, mode, interp;
    MV mv[2];
} MiRef;

int ref_sign_bias(const vp9_header *h, int rf);
void compound_refs(const vp9_header *h, int *fixed, int var[2]);
int mi_ref_at(const Tile *t, int mr, int mc, int dr, int dc, MiRef *m);
void lower_mv_precision(MV *mv, int allow_hp);
int get_mode_context(const Tile *t, int mr, int mc, int bs);
int find_mv_refs(const Tile *t, int mr, int mc, int bs, int ref_frame, int mode, MV list[2]);
MV append_sub8x8_mvs(const Tile *t, int mr, int mc, int bs, int ref_frame, int ref,
                    int b_mode, int block, const MV bmi_mv[4][2]);
MV read_mv(Bool *b, const Probs *p, const MV *ref, int allow_hp);

#endif
