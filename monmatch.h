/*
 * monmatch.h - monitor identity helpers for Nema Wallpaper.
 *
 * Plain C, no dependencies, so it can be unit-tested on its own
 * (see tests/test_monmatch.c).
 *
 * A monitor is identified by:   <RandR name>|<hash of its EDID block>
 *   - the RandR name (HDMI-1, DP-2, eDP-1 ...) is the physical connector,
 *     not the "model" string, and never depends on enumeration order;
 *   - the EDID hash lets a wallpaper follow the same physical display when
 *     it is moved to another port. It is 0 for virtual/unknown monitors.
 *
 * Saved wallpapers live in numbered "slots"; slot i (1..nslots) stores the id
 * of the monitor it belongs to. Slot 0 is the default for every monitor.
 */
#ifndef NEMA_MONMATCH_H
#define NEMA_MONMATCH_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char name[64];
    unsigned long long edid;   /* 0 = unknown */
    int x, y, w, h;            /* physical pixels, root-window coordinates */
    int primary;
} NemaMon;

static inline void nm_make_id(const NemaMon *m, char *out, size_t n)
{
    snprintf(out, n, "%s|%016llx", m->name, m->edid);
}

/* Legacy ids without '|' are treated as a bare name with unknown EDID. */
static inline void nm_parse_id(const char *id, char *name, size_t n, unsigned long long *edid)
{
    const char *bar = strrchr(id, '|');
    *edid = 0;
    if (!bar) { snprintf(name, n, "%s", id); return; }
    size_t len = (size_t)(bar - id);
    if (len >= n) len = n - 1;
    memcpy(name, id, len);
    name[len] = 0;
    *edid = strtoull(bar + 1, NULL, 16);
}

/* Stable left-to-right, top-to-bottom order, independent of X's own order. */
static inline int nm_cmp(const void *a, const void *b)
{
    const NemaMon *p = a, *q = b;
    if (p->x != q->x) return p->x < q->x ? -1 : 1;
    if (p->y != q->y) return p->y < q->y ? -1 : 1;
    return strcmp(p->name, q->name);
}

static inline void nm_sort(NemaMon *m, int n)
{
    qsort(m, (size_t)n, sizeof *m, nm_cmp);
}

/*
 * ids[1..nslots]: id string stored in each slot, or NULL for a free slot.
 * Returns the slot belonging to monitor `m`, or 0 if it has none.
 *
 *  1. exact id match (same connector, same display);
 *  2. same EDID on another connector: the display was moved to another port.
 *     Only when that EDID is unique among the connected monitors AND among
 *     the saved slots (two identical monitors cannot be told apart);
 *  3. same connector name, as long as the EDIDs are not known to differ
 *     (virtual monitors, or ids saved by an older version).
 * A different display plugged into the same connector gets no slot.
 */
static inline int nm_find_slot(const char *const *ids, int nslots,
                               const NemaMon *m, const NemaMon *all, int nall)
{
    char id[96], nm[64];
    unsigned long long e;

    nm_make_id(m, id, sizeof id);
    for (int i = 1; i <= nslots; i++)
        if (ids[i] && !strcmp(ids[i], id)) return i;

    if (m->edid) {
        int same = 0, cnt = 0, hit = 0;
        for (int k = 0; k < nall; k++)
            if (all[k].edid == m->edid) same++;
        for (int i = 1; i <= nslots; i++) {
            if (!ids[i]) continue;
            nm_parse_id(ids[i], nm, sizeof nm, &e);
            if (e == m->edid) { cnt++; hit = i; }
        }
        if (same == 1 && cnt == 1) return hit;
    }

    for (int i = 1; i <= nslots; i++) {
        if (!ids[i]) continue;
        nm_parse_id(ids[i], nm, sizeof nm, &e);
        if (!strcmp(nm, m->name) && (e == m->edid || e == 0 || m->edid == 0)) return i;
    }
    return 0;
}

#endif
