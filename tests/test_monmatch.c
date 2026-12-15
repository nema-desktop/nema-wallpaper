/* Unit tests for monmatch.h (plain C). Build: gcc -I. tests/test_monmatch.c -o t && ./t */
#include "../monmatch.h"
#include <assert.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static NemaMon mk(const char *n, unsigned long long e, int x, int y, int w, int h)
{ NemaMon m; memset(&m, 0, sizeof m); snprintf(m.name, sizeof m.name, "%s", n);
  m.edid = e; m.x = x; m.y = y; m.w = w; m.h = h; return m; }

static void put(const char **ids, char (*buf)[96], int slot, NemaMon m)
{ nm_make_id(&m, buf[slot], 96); ids[slot] = buf[slot]; }

int main(void)
{
    const char *ids[9] = { 0 };
    char buf[9][96];
    const int N = 8;

    /* saved: slot1 = HDMI-1 (edid A), slot2 = DP-1 (edid B) */
    put(ids, buf, 1, mk("HDMI-1", 0xA, 0, 0, 1920, 1080));
    put(ids, buf, 2, mk("DP-1",   0xB, 1920, 0, 2560, 1440));

    /* 1. exact match, order of enumeration irrelevant */
    NemaMon a = mk("HDMI-1", 0xA, 0, 0, 1920, 1080), b = mk("DP-1", 0xB, 1920, 0, 2560, 1440);
    NemaMon all1[2] = { a, b }, all2[2] = { b, a };
    CHECK(nm_find_slot(ids, N, &a, all1, 2) == 1 && nm_find_slot(ids, N, &b, all1, 2) == 2);
    CHECK(nm_find_slot(ids, N, &a, all2, 2) == 1 && nm_find_slot(ids, N, &b, all2, 2) == 2);

    /* 2. layout rearranged (positions/resolution change) -> same slots */
    NemaMon a2 = mk("HDMI-1", 0xA, 2560, 0, 3840, 2160), b2 = mk("DP-1", 0xB, 0, 0, 1280, 720);
    NemaMon all3[2] = { a2, b2 };
    CHECK(nm_find_slot(ids, N, &a2, all3, 2) == 1 && nm_find_slot(ids, N, &b2, all3, 2) == 2);

    /* 3. both displays moved to each other's ports: wallpapers follow the display */
    NemaMon a3 = mk("DP-1", 0xA, 0, 0, 1920, 1080), b3 = mk("HDMI-1", 0xB, 1920, 0, 2560, 1440);
    NemaMon all4[2] = { a3, b3 };
    CHECK(nm_find_slot(ids, N, &a3, all4, 2) == 1);
    CHECK(nm_find_slot(ids, N, &b3, all4, 2) == 2);

    /* 4. one display moved to a new port (HDMI-1 display now on HDMI-2) */
    NemaMon a4 = mk("HDMI-2", 0xA, 0, 0, 1920, 1080);
    NemaMon all5[2] = { a4, b };
    CHECK(nm_find_slot(ids, N, &a4, all5, 2) == 1);

    /* 5. a DIFFERENT display on the same connector must not inherit the wallpaper */
    NemaMon c = mk("HDMI-1", 0xC, 0, 0, 1920, 1080);
    NemaMon all6[2] = { c, b };
    CHECK(nm_find_slot(ids, N, &c, all6, 2) == 0);

    /* 6. brand-new connector, new display */
    NemaMon d = mk("DP-2", 0xD, 0, 0, 1920, 1080);
    NemaMon all7[3] = { a, b, d };
    CHECK(nm_find_slot(ids, N, &d, all7, 3) == 0);

    /* 7. two IDENTICAL monitors (same EDID, e.g. no serial): ids are exact, no mix-up */
    const char *ids2[9] = { 0 };
    char buf2[9][96];
    put(ids2, buf2, 1, mk("DP-1", 0x77, 0, 0, 1920, 1080));
    put(ids2, buf2, 2, mk("DP-2", 0x77, 1920, 0, 1920, 1080));
    NemaMon m1 = mk("DP-1", 0x77, 0, 0, 1920, 1080), m2 = mk("DP-2", 0x77, 1920, 0, 1920, 1080);
    NemaMon all8[2] = { m2, m1 };
    CHECK(nm_find_slot(ids2, N, &m1, all8, 2) == 1 && nm_find_slot(ids2, N, &m2, all8, 2) == 2);
    /* identical monitors, one unplugged: remaining one keeps its own slot */
    NemaMon all9[1] = { m2 };
    CHECK(nm_find_slot(ids2, N, &m2, all9, 1) == 2);
    /* identical monitors re-plugged on swapped ports: ambiguous EDID, falls back to port name */
    NemaMon sw1 = mk("DP-1", 0x77, 0, 0, 1, 1);
    CHECK(nm_find_slot(ids2, N, &sw1, all8, 2) == 1);

    /* 8. virtual monitors / ids saved by an older version (no EDID) match by name */
    const char *ids3[9] = { 0 };
    ids3[1] = "L";               /* legacy: bare name */
    ids3[2] = "R|0000000000000000";
    NemaMon L = mk("L", 0, 0, 0, 1920, 1080), R = mk("R", 0, 1920, 0, 2560, 1440);
    NemaMon all10[2] = { R, L };
    CHECK(nm_find_slot(ids3, N, &L, all10, 2) == 1 && nm_find_slot(ids3, N, &R, all10, 2) == 2);
    NemaMon R2 = mk("R2", 0, 1920, 0, 2560, 1440);
    NemaMon all11[2] = { L, R2 };
    CHECK(nm_find_slot(ids3, N, &R2, all11, 2) == 0);

    /* 9. id round trip */
    char id[96], nm[64]; unsigned long long e;
    nm_make_id(&a, id, sizeof id);
    nm_parse_id(id, nm, sizeof nm, &e);
    CHECK(!strcmp(nm, "HDMI-1") && e == 0xA);
    nm_parse_id("weird|name|00000000000000ff", nm, sizeof nm, &e);
    CHECK(!strcmp(nm, "weird|name") && e == 0xff);

    /* 10. sort: left-to-right then top-to-bottom, independent of input order */
    NemaMon s[4] = { mk("C", 0, 1920, 1080, 1, 1), mk("B", 0, 1920, 0, 1, 1),
                     mk("A", 0, 0, 0, 1, 1), mk("D", 0, 3840, 0, 1, 1) };
    nm_sort(s, 4);
    CHECK(!strcmp(s[0].name, "A") && !strcmp(s[1].name, "B") &&
          !strcmp(s[2].name, "C") && !strcmp(s[3].name, "D"));

    printf(fails ? "%d FAILED\n" : "all monitor-matching tests passed\n", fails);
    return fails ? 1 : 0;
}
