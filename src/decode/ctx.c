/* Neighbour-derived entropy contexts, ported from libvpx vp9_pred_common.c/.h */

#include "ctx.h"

#include "mv.h"

static inline int has_second_ref(const MiRef *m)
{
    return m->ref1 > INTRA_FRAME;
}

/* libvpx get_intra_inter_context() */
int get_intra_inter_context(const Tile *t, int mr, int mc)
{
    MiRef a, l;
    int ha = mi_ref_at(t, mr, mc, -1, 0, &a);
    int hl = mi_ref_at(t, mr, mc, 0, -1, &l);
    if (ha && hl)
    {
        int ai = !a.inter, li = !l.inter;
        return (li && ai) ? 3 : (li || ai);
    }
    if (ha || hl)
    {
        const MiRef *e = ha ? &a : &l;
        return 2 * !e->inter;
    }
    return 0;
}

/* libvpx vp9_get_reference_mode_context() */
int get_reference_mode_context(const Tile *t, int mr, int mc, int fixed)
{
    MiRef a, l;
    int ha = mi_ref_at(t, mr, mc, -1, 0, &a);
    int hl = mi_ref_at(t, mr, mc, 0, -1, &l);
    if (ha && hl)
    {
        if (!has_second_ref(&a) && !has_second_ref(&l))
            return (a.ref0 == fixed) ^ (l.ref0 == fixed);
        if (!has_second_ref(&a))
            return 2 + (a.ref0 == fixed || !a.inter);
        if (!has_second_ref(&l))
            return 2 + (l.ref0 == fixed || !l.inter);
        return 4;
    }
    if (ha || hl)
    {
        const MiRef *e = ha ? &a : &l;
        if (!has_second_ref(e))
            return e->ref0 == fixed;
        return 3;
    }
    return 1;
}

/* libvpx vp9_get_pred_context_comp_ref_p() */
int get_comp_ref_context(const Tile *t, int mr, int mc, int fixed, const int var[2])
{
    MiRef a, l;
    int ha = mi_ref_at(t, mr, mc, -1, 0, &a);
    int hl = mi_ref_at(t, mr, mc, 0, -1, &l);
    const int fix_idx = ref_sign_bias(t->h, fixed);
    const int var_idx = !fix_idx;

    if (ha && hl)
    {
        int ai = !a.inter, li = !l.inter;
        if (ai && li)
            return 2;
        if (ai || li)
        {
            const MiRef *e = ai ? &l : &a;
            if (!has_second_ref(e))
                return 1 + 2 * (e->ref0 != var[1]);
            return 1 + 2 * ((var_idx ? e->ref1 : e->ref0) != var[1]);
        }
        {
            const int l_sg = !has_second_ref(&l);
            const int a_sg = !has_second_ref(&a);
            const int vrfa = a_sg ? a.ref0 : (var_idx ? a.ref1 : a.ref0);
            const int vrfl = l_sg ? l.ref0 : (var_idx ? l.ref1 : l.ref0);
            if (vrfa == vrfl && var[1] == vrfa)
                return 0;
            if (l_sg && a_sg)
            {
                if ((vrfa == fixed && vrfl == var[0]) || (vrfl == fixed && vrfa == var[0]))
                    return 4;
                if (vrfa == vrfl)
                    return 3;
                return 1;
            }
            if (l_sg || a_sg)
            {
                const int vrfc = l_sg ? vrfa : vrfl;
                const int rfs = a_sg ? vrfa : vrfl;
                if (vrfc == var[1] && rfs != var[1])
                    return 1;
                if (rfs == var[1] && vrfc != var[1])
                    return 2;
                return 4;
            }
            return vrfa == vrfl ? 4 : 2;
        }
    }
    if (ha || hl)
    {
        const MiRef *e = ha ? &a : &l;
        if (!e->inter)
            return 2;
        if (has_second_ref(e))
            return 4 * ((var_idx ? e->ref1 : e->ref0) != var[1]);
        return 3 * (e->ref0 != var[1]);
    }
    return 2;
}

/* libvpx vp9_get_pred_context_single_ref_p1() */
int get_single_ref_p1_context(const Tile *t, int mr, int mc)
{
    MiRef a, l;
    int ha = mi_ref_at(t, mr, mc, -1, 0, &a);
    int hl = mi_ref_at(t, mr, mc, 0, -1, &l);
    if (ha && hl)
    {
        int ai = !a.inter, li = !l.inter;
        if (ai && li)
            return 2;
        if (ai || li)
        {
            const MiRef *e = ai ? &l : &a;
            if (!has_second_ref(e))
                return 4 * (e->ref0 == LAST_FRAME);
            return 1 + (e->ref0 == LAST_FRAME || e->ref1 == LAST_FRAME);
        }
        {
            int as = has_second_ref(&a), ls = has_second_ref(&l);
            if (as && ls)
                return 1 + (a.ref0 == LAST_FRAME || a.ref1 == LAST_FRAME ||
                            l.ref0 == LAST_FRAME || l.ref1 == LAST_FRAME);
            if (as || ls)
            {
                const int rfs = !as ? a.ref0 : l.ref0;
                const int crf1 = as ? a.ref0 : l.ref0;
                const int crf2 = as ? a.ref1 : l.ref1;
                if (rfs == LAST_FRAME)
                    return 3 + (crf1 == LAST_FRAME || crf2 == LAST_FRAME);
                return (crf1 == LAST_FRAME || crf2 == LAST_FRAME);
            }
            return 2 * (a.ref0 == LAST_FRAME) + 2 * (l.ref0 == LAST_FRAME);
        }
    }
    if (ha || hl)
    {
        const MiRef *e = ha ? &a : &l;
        if (!e->inter)
            return 2;
        if (!has_second_ref(e))
            return 4 * (e->ref0 == LAST_FRAME);
        return 1 + (e->ref0 == LAST_FRAME || e->ref1 == LAST_FRAME);
    }
    return 2;
}

/* libvpx vp9_get_pred_context_single_ref_p2() */
int get_single_ref_p2_context(const Tile *t, int mr, int mc)
{
    MiRef a, l;
    int ha = mi_ref_at(t, mr, mc, -1, 0, &a);
    int hl = mi_ref_at(t, mr, mc, 0, -1, &l);
    if (ha && hl)
    {
        int ai = !a.inter, li = !l.inter;
        if (ai && li)
            return 2;
        if (ai || li)
        {
            const MiRef *e = ai ? &l : &a;
            if (!has_second_ref(e))
            {
                if (e->ref0 == LAST_FRAME)
                    return 3;
                return 4 * (e->ref0 == GOLDEN_FRAME);
            }
            return 1 + 2 * (e->ref0 == GOLDEN_FRAME || e->ref1 == GOLDEN_FRAME);
        }
        {
            int as = has_second_ref(&a), ls = has_second_ref(&l);
            if (as && ls)
            {
                if (a.ref0 == l.ref0 && a.ref1 == l.ref1)
                    return 3 * (a.ref0 == GOLDEN_FRAME || a.ref1 == GOLDEN_FRAME ||
                                l.ref0 == GOLDEN_FRAME || l.ref1 == GOLDEN_FRAME);
                return 2;
            }
            if (as || ls)
            {
                const int rfs = !as ? a.ref0 : l.ref0;
                const int crf1 = as ? a.ref0 : l.ref0;
                const int crf2 = as ? a.ref1 : l.ref1;
                if (rfs == GOLDEN_FRAME)
                    return 3 + (crf1 == GOLDEN_FRAME || crf2 == GOLDEN_FRAME);
                if (rfs == ALTREF_FRAME)
                    return crf1 == GOLDEN_FRAME || crf2 == GOLDEN_FRAME;
                return 1 + 2 * (crf1 == GOLDEN_FRAME || crf2 == GOLDEN_FRAME);
            }
            if (a.ref0 == LAST_FRAME && l.ref0 == LAST_FRAME)
                return 3;
            if (a.ref0 == LAST_FRAME || l.ref0 == LAST_FRAME)
            {
                const int edge0 = a.ref0 == LAST_FRAME ? l.ref0 : a.ref0;
                return 4 * (edge0 == GOLDEN_FRAME);
            }
            return 2 * (a.ref0 == GOLDEN_FRAME) + 2 * (l.ref0 == GOLDEN_FRAME);
        }
    }
    if (ha || hl)
    {
        const MiRef *e = ha ? &a : &l;
        if (!e->inter || (e->ref0 == LAST_FRAME && !has_second_ref(e)))
            return 2;
        if (!has_second_ref(e))
            return 4 * (e->ref0 == GOLDEN_FRAME);
        return 3 * (e->ref0 == GOLDEN_FRAME || e->ref1 == GOLDEN_FRAME);
    }
    return 2;
}

/* libvpx get_pred_context_switchable_interp() */
int get_interp_context(const Tile *t, int mr, int mc)
{
    MiRef a, l;
    int ha = mi_ref_at(t, mr, mc, -1, 0, &a);
    int hl = mi_ref_at(t, mr, mc, 0, -1, &l);
    int lt = hl ? l.interp : SWITCHABLE_FILTERS;
    int at = ha ? a.interp : SWITCHABLE_FILTERS;
    if (lt == at)
        return lt;
    if (lt == SWITCHABLE_FILTERS)
        return at;
    if (at == SWITCHABLE_FILTERS)
        return lt;
    return SWITCHABLE_FILTERS;
}
