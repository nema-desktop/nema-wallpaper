/*
 * backends.h - desktop integration layer for Nema Wallpaper.
 *
 * Painting the X11 root window only works when nothing else owns the desktop
 * (IceWM, i3, openbox, fluxbox, ...). GNOME, Cinnamon, MATE, XFCE, KDE, LXQt,
 * LXDE and Wayland compositors draw their own background, so there the
 * wallpaper has to be handed to the desktop through ITS setting.
 *
 *   x11-root   paint the root window ourselves (per-monitor, every mode)
 *   gnome      GSettings org.gnome.desktop.background  (GNOME, Unity, Budgie, Pantheon, ...)
 *   cinnamon   GSettings org.cinnamon.desktop.background
 *   mate       GSettings org.mate.background
 *   xfce       xfconf-query (xfce4-desktop)
 *   kde        plasma-apply-wallpaperimage
 *   lxqt       pcmanfm-qt --set-wallpaper
 *   lxde       pcmanfm --set-wallpaper
 *   sway       swaymsg output * bg ...      (sway and compatible compositors)
 *   custom     YOUR command from the settings file - the way to support any
 *              desktop that has no built-in backend, today or in the future.
 *
 * "composed" backends (gnome, cinnamon, mate, xfce) receive ONE image that is
 * already the whole multi-monitor layout (per-monitor wallpapers, modes,
 * background colour) and show it "spanned", so they behave like x11-root.
 * The others receive the default wallpaper image and a mode.
 *
 * Plain C + GLib/GIO only.
 */
#ifndef NEMA_BACKENDS_H
#define NEMA_BACKENDS_H

#include <glib.h>
#include <gio/gio.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>

typedef enum { M_FILL, M_FIT, M_STRETCH, M_CENTER, M_TILE, M_SPAN, M_COUNT } Mode;
static const char *mode_key[M_COUNT] = { "fill", "fit", "stretch", "center", "tile", "span" };

typedef struct {
    const char *id;
    const char *label;
    gboolean    composed;     /* wants one image holding the whole desktop layout */
    gboolean    x11_root;     /* painted by the program itself */
} BackendInfo;

static const BackendInfo BACKENDS[] = {
    { "x11-root", "X11 root window (IceWM, i3, openbox, fluxbox, ...)", FALSE, TRUE  },
    { "gnome",    "GNOME / Unity / Budgie / Pantheon (GSettings)",       TRUE,  FALSE },
    { "cinnamon", "Cinnamon (GSettings)",                                TRUE,  FALSE },
    { "mate",     "MATE (GSettings)",                                    TRUE,  FALSE },
    { "xfce",     "Xfce (xfconf-query)",                                 TRUE,  FALSE },
    { "kde",      "KDE Plasma (plasma-apply-wallpaperimage)",            FALSE, FALSE },
    { "lxqt",     "LXQt (pcmanfm-qt)",                                   FALSE, FALSE },
    { "lxde",     "LXDE (pcmanfm)",                                      FALSE, FALSE },
    { "sway",     "sway and compatible Wayland compositors (swaymsg)",   FALSE, FALSE },
    { "custom",   "Your own command (settings: custom_command)",         FALSE, FALSE },
};
#define BK_COUNT ((int)(sizeof BACKENDS / sizeof BACKENDS[0]))

typedef struct {
    const char *file;        /* image to show */
    Mode        mode;        /* how to show it (ignored when composed) */
    gboolean    composed;    /* file already contains the whole layout */
    const char *color;       /* "#rrggbb" background colour */
} BkRequest;

static int bk_find(const char *id)
{
    for (int i = 0; id && i < BK_COUNT; i++)
        if (!strcmp(BACKENDS[i].id, id)) return i;
    return -1;
}

/* ------------------------------------------------------------------ */
/* detection                                                          */
/* ------------------------------------------------------------------ */

/* Which desktop shell is RUNNING for this user? Catches e.g. IceWM +
 * "pcmanfm --desktop", where the environment variables say nothing.
 * Order = priority. NEMA_PROC_DIR lets the tests fake /proc. */
static const struct { const char *comm, *arg, *backend; } BK_PROCS[] = {
    { "gnome-shell", NULL,        "gnome"    },
    { "budgie-wm",   NULL,        "gnome"    },
    { "gala",        NULL,        "gnome"    },
    { "cinnamon",    NULL,        "cinnamon" },
    { "mate-session",NULL,        "mate"     },
    { "plasmashell", NULL,        "kde"      },
    { "xfdesktop",   NULL,        "xfce"     },
    { "pcmanfm-qt",  "--desktop", "lxqt"     },
    { "pcmanfm",     "--desktop", "lxde"     },
    { "sway",        NULL,        "sway"     },
};
#define BK_NPROCS ((int)(sizeof BK_PROCS / sizeof BK_PROCS[0]))

static const char *bk_scan_procs(void)
{
    const char *root = g_getenv("NEMA_PROC_DIR");
    if (!root) root = "/proc";
    GDir *d = g_dir_open(root, 0, NULL);
    if (!d) return NULL;

    gboolean hit[BK_NPROCS];
    memset(hit, 0, sizeof hit);
    const gchar *name;
    while ((name = g_dir_read_name(d))) {
        if (!g_ascii_isdigit(name[0])) continue;
        gchar *dir = g_build_filename(root, name, NULL);
        struct stat st;
        if (stat(dir, &st) != 0 || st.st_uid != getuid()) { g_free(dir); continue; }  /* only OUR session */

        gchar *cp = g_build_filename(dir, "comm", NULL), *comm = NULL;
        if (g_file_get_contents(cp, &comm, NULL, NULL)) {
            g_strstrip(comm);
            for (int i = 0; i < BK_NPROCS; i++) {
                if (strcmp(comm, BK_PROCS[i].comm)) continue;
                if (!BK_PROCS[i].arg) { hit[i] = TRUE; continue; }
                gchar *ap = g_build_filename(dir, "cmdline", NULL), *cmd = NULL;
                gsize len = 0;
                if (g_file_get_contents(ap, &cmd, &len, NULL)) {
                    for (gsize off = 0; off < len; off += strlen(cmd + off) + 1)
                        if (g_str_has_prefix(cmd + off, BK_PROCS[i].arg)) { hit[i] = TRUE; break; }
                }
                g_free(cmd); g_free(ap);
            }
        }
        g_free(comm); g_free(cp); g_free(dir);
    }
    g_dir_close(d);
    for (int i = 0; i < BK_NPROCS; i++) if (hit[i]) return BK_PROCS[i].backend;
    return NULL;
}

static const char *bk_from_env(void)
{
    const char *a = g_getenv("XDG_CURRENT_DESKTOP"), *b = g_getenv("DESKTOP_SESSION");
    gchar *joined = g_strdup_printf("%s:%s", a ? a : "", b ? b : "");
    gchar *all = g_ascii_strdown(joined, -1);
    g_free(joined);
    static const struct { const char *needle, *backend; } T[] = {
        { "cinnamon", "cinnamon" }, { "mate", "mate" },   { "xfce", "xfce" },
        { "lxqt", "lxqt" },         { "lxde", "lxde" },   { "kde", "kde" },
        { "plasma", "kde" },        { "sway", "sway" },   { "gnome", "gnome" },
        { "unity", "gnome" },       { "budgie", "gnome" },{ "pantheon", "gnome" },
    };
    const char *res = NULL;
    for (guint i = 0; i < G_N_ELEMENTS(T) && !res; i++)
        if (strstr(all, T[i].needle)) res = T[i].backend;
    g_free(all);
    if (!res && g_getenv("SWAYSOCK")) res = "sway";
    return res;
}

/*
 * Chooses the backend. `forced` is the settings value ("auto" or an id).
 * Returns the index into BACKENDS, or -1 with an explanation in `why`.
 */
static int bk_resolve(const char *forced, char *why, size_t n)
{
    if (forced && *forced && strcmp(forced, "auto")) {
        int i = bk_find(forced);
        if (i < 0) snprintf(why, n, "unknown backend '%s' in settings", forced);
        else snprintf(why, n, "chosen in settings");
        return i;
    }
    const char *b = bk_scan_procs();
    if (b) { snprintf(why, n, "detected a running desktop shell"); return bk_find(b); }
    b = bk_from_env();
    if (b) { snprintf(why, n, "detected from XDG_CURRENT_DESKTOP / DESKTOP_SESSION"); return bk_find(b); }

    gboolean wayland = (g_getenv("WAYLAND_DISPLAY") != NULL) ||
                       !g_strcmp0(g_getenv("XDG_SESSION_TYPE"), "wayland");
    if (wayland) {
        snprintf(why, n, "Wayland session with no built-in backend: set backend=custom and "
                         "custom_command=... in the settings file");
        return -1;                       /* painting XWayland's root would be invisible */
    }
    if (g_getenv("DISPLAY")) { snprintf(why, n, "plain X11 window manager"); return 0; }
    snprintf(why, n, "no display found");
    return -1;
}

/* ------------------------------------------------------------------ */
/* helpers                                                            */
/* ------------------------------------------------------------------ */
static gboolean bk_run(char **argv, GError **err, char **out)
{
    gint status = 0;
    gchar *so = NULL, *se = NULL;
    GError *e = NULL;
    if (out) *out = NULL;
    if (!g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, &so, &se, &status, &e)) {
        g_set_error(err, G_IO_ERROR, G_IO_ERROR_FAILED, "cannot run '%s': %s (is it installed?)",
                    argv[0], e->message);
        g_clear_error(&e);
        return FALSE;
    }
#if GLIB_CHECK_VERSION(2, 70, 0)
    gboolean ok = g_spawn_check_wait_status(status, &e);
#else
    gboolean ok = g_spawn_check_exit_status(status, &e);
#endif
    if (!ok) {
        if (se) g_strstrip(se);
        g_set_error(err, G_IO_ERROR, G_IO_ERROR_FAILED, "'%s' failed: %s%s%s", argv[0], e->message,
                    se && *se ? ": " : "", se && *se ? se : "");
        g_clear_error(&e);
    }
    if (out) { *out = so; so = NULL; }
    g_free(so); g_free(se);
    return ok;
}

static const char *bk_gs_option(Mode m, gboolean composed)
{
    if (composed) return "spanned";
    switch (m) {
    case M_FILL:    return "zoom";
    case M_FIT:     return "scaled";
    case M_STRETCH: return "stretched";
    case M_CENTER:  return "centered";
    case M_TILE:    return "wallpaper";
    case M_SPAN:    return "spanned";
    default:        return "zoom";
    }
}

/* Sets a key if the schema exists (ENOSCHEMA is reported only for `required`). */
static gboolean bk_gs_set(const char *schema, const char *key, const char *str, gboolean boolean,
                          gboolean is_bool, gboolean required, GError **err)
{
    GSettingsSchemaSource *src = g_settings_schema_source_get_default();
    GSettingsSchema *sc = src ? g_settings_schema_source_lookup(src, schema, TRUE) : NULL;
    if (!sc) {
        if (required)
            g_set_error(err, G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
                        "GSettings schema %s is not installed", schema);
        return !required;
    }
    gboolean ok = TRUE;
    if (g_settings_schema_has_key(sc, key)) {
        GSettings *st = g_settings_new_full(sc, NULL, NULL);
        ok = is_bool ? g_settings_set_boolean(st, key, boolean) : g_settings_set_string(st, key, str);
        g_settings_sync();
        g_object_unref(st);
        if (!ok)
            g_set_error(err, G_IO_ERROR, G_IO_ERROR_FAILED, "cannot set %s.%s", schema, key);
    } else if (required) {
        ok = FALSE;
        g_set_error(err, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "%s has no key '%s'", schema, key);
    }
    g_settings_schema_unref(sc);
    return ok;
}

static gboolean bk_apply_gsettings(const char *schema, const char *uri_key, gboolean as_uri,
                                   const BkRequest *r, GError **err)
{
    gchar *val = as_uri ? g_filename_to_uri(r->file, NULL, NULL) : g_strdup(r->file);
    if (!val) { g_set_error(err, G_IO_ERROR, G_IO_ERROR_FAILED, "bad file name"); return FALSE; }
    gboolean ok = bk_gs_set(schema, uri_key, val, FALSE, FALSE, TRUE, err);
    if (ok && as_uri) ok = bk_gs_set(schema, "picture-uri-dark", val, FALSE, FALSE, FALSE, err);
    if (ok) ok = bk_gs_set(schema, "picture-options", bk_gs_option(r->mode, r->composed), FALSE, FALSE, FALSE, err);
    if (ok) ok = bk_gs_set(schema, "primary-color", r->color, FALSE, FALSE, FALSE, err);
    if (ok) ok = bk_gs_set(schema, "color-shading-type", "solid", FALSE, FALSE, FALSE, err);
    g_free(val);
    return ok;
}

static int bk_xfce_style(Mode m, gboolean composed)
{
    if (composed) return 6;                              /* spanned */
    switch (m) {
    case M_FILL: return 5;  case M_FIT: return 4;  case M_STRETCH: return 3;
    case M_CENTER: return 1; case M_TILE: return 2; case M_SPAN: return 6;
    default: return 5;
    }
}

static gboolean bk_apply_xfce(const BkRequest *r, GError **err)
{
    char *list_argv[] = { "xfconf-query", "-c", "xfce4-desktop", "-l", NULL };
    gchar *out = NULL;
    if (!bk_run(list_argv, err, &out)) return FALSE;

    GPtrArray *bases = g_ptr_array_new_with_free_func(g_free);
    gchar **lines = g_strsplit(out ? out : "", "\n", -1);
    for (int i = 0; lines[i]; i++) {
        g_strstrip(lines[i]);
        if (g_str_has_suffix(lines[i], "/last-image"))
            g_ptr_array_add(bases, g_strndup(lines[i], strlen(lines[i]) - strlen("last-image")));
    }
    g_strfreev(lines);
    g_free(out);
    if (bases->len == 0)      /* xfdesktop has not written its properties yet */
        g_ptr_array_add(bases, g_strdup("/backdrop/screen0/monitor0/workspace0/"));

    gchar *style = g_strdup_printf("%d", bk_xfce_style(r->mode, r->composed));
    gboolean ok = TRUE;
    for (guint i = 0; i < bases->len && ok; i++) {
        gchar *p1 = g_strconcat(bases->pdata[i], "last-image", NULL);
        gchar *p2 = g_strconcat(bases->pdata[i], "image-style", NULL);
        char *a1[] = { "xfconf-query", "-c", "xfce4-desktop", "-p", p1, "-n", "-t", "string", "-s",
                       (char *)r->file, NULL };
        char *a2[] = { "xfconf-query", "-c", "xfce4-desktop", "-p", p2, "-n", "-t", "int", "-s",
                       style, NULL };
        ok = bk_run(a1, err, NULL) && bk_run(a2, err, NULL);
        g_free(p1); g_free(p2);
    }
    g_free(style);
    g_ptr_array_unref(bases);
    return ok;
}

/* %f file  %u file:// URI  %m mode name  %c #rrggbb  %% percent sign */
static gchar *bk_expand(const char *tmpl, const BkRequest *r)
{
    GString *s = g_string_new(NULL);
    for (const char *p = tmpl; *p; p++) {
        if (*p != '%' || !p[1]) { g_string_append_c(s, *p); continue; }
        p++;
        gchar *q = NULL;
        switch (*p) {
        case 'f': q = g_shell_quote(r->file); break;
        case 'u': { gchar *u = g_filename_to_uri(r->file, NULL, NULL); q = g_shell_quote(u ? u : ""); g_free(u); break; }
        case 'm': q = g_strdup(mode_key[r->mode]); break;
        case 'c': q = g_shell_quote(r->color); break;
        case '%': g_string_append_c(s, '%'); break;
        default:  g_string_append_c(s, '%'); g_string_append_c(s, *p); break;
        }
        if (q) { g_string_append(s, q); g_free(q); }
    }
    return g_string_free(s, FALSE);
}

/* ------------------------------------------------------------------ */
/* entry point (the x11-root backend is handled by the caller)        */
/* ------------------------------------------------------------------ */
static gboolean bk_apply(int idx, const BkRequest *r, const char *custom_cmd, GError **err)
{
    const char *id = BACKENDS[idx].id;
    const char *mk = mode_key[r->mode];

    if (!strcmp(id, "gnome"))
        return bk_apply_gsettings("org.gnome.desktop.background", "picture-uri", TRUE, r, err);

    if (!strcmp(id, "cinnamon")) {
        gboolean ok = bk_apply_gsettings("org.cinnamon.desktop.background", "picture-uri", TRUE, r, err);
        if (ok)   /* Cinnamon's own slideshow would override what we just set */
            bk_gs_set("org.cinnamon.desktop.background.slideshow", "slideshow-enabled", NULL, FALSE, TRUE, FALSE, NULL);
        return ok;
    }
    if (!strcmp(id, "mate")) {
        gboolean ok = bk_apply_gsettings("org.mate.background", "picture-filename", FALSE, r, err);
        if (ok) ok = bk_gs_set("org.mate.background", "draw-background", NULL, TRUE, TRUE, FALSE, err);
        return ok;
    }
    if (!strcmp(id, "xfce"))
        return bk_apply_xfce(r, err);

    if (!strcmp(id, "kde")) {
        char *argv[] = { "plasma-apply-wallpaperimage", (char *)r->file, NULL };
        return bk_run(argv, err, NULL);
    }
    if (!strcmp(id, "lxqt")) {
        const char *m = r->mode == M_FIT ? "fit" : r->mode == M_STRETCH ? "stretch" :
                        r->mode == M_CENTER ? "center" : r->mode == M_TILE ? "tile" : "zoom";
        char *argv[] = { "pcmanfm-qt", "--set-wallpaper", (char *)r->file, "--wallpaper-mode", (char *)m, NULL };
        return bk_run(argv, err, NULL);
    }
    if (!strcmp(id, "lxde")) {
        const char *m = r->mode == M_FIT ? "fit" : r->mode == M_STRETCH ? "stretch" :
                        r->mode == M_CENTER ? "center" : r->mode == M_TILE ? "tile" :
                        r->mode == M_SPAN ? "screen" : "crop";
        char *argv[] = { "pcmanfm", "--set-wallpaper", (char *)r->file, "--wallpaper-mode", (char *)m, NULL };
        return bk_run(argv, err, NULL);
    }
    if (!strcmp(id, "sway")) {
        const char *m = r->mode == M_FIT ? "fit" : r->mode == M_STRETCH ? "stretch" :
                        r->mode == M_CENTER ? "center" : r->mode == M_TILE ? "tile" : "fill";
        char *argv[] = { "swaymsg", "output", "*", "bg", (char *)r->file, (char *)m, (char *)r->color, NULL };
        return bk_run(argv, err, NULL);
    }
    if (!strcmp(id, "custom")) {
        if (!custom_cmd || !*custom_cmd) {
            g_set_error(err, G_IO_ERROR, G_IO_ERROR_FAILED,
                        "backend 'custom' needs custom_command=... in the settings file");
            return FALSE;
        }
        gchar *cmd = bk_expand(custom_cmd, r);
        char *argv[] = { "/bin/sh", "-c", cmd, NULL };
        gboolean ok = bk_run(argv, err, NULL);
        g_free(cmd);
        return ok;
    }
    (void)mk;
    g_set_error(err, G_IO_ERROR, G_IO_ERROR_FAILED, "backend '%s' cannot be applied here", id);
    return FALSE;
}

#endif
