/*
 * Nema Wallpaper 1.0
 * Standalone wallpaper manager for IceWM (GTK3 + X11 + cairo).
 *
 * Modes:
 *   nema-wallpaper              open the GUI
 *   nema-wallpaper --restore    re-apply saved wallpaper (use at login). Stays
 *                               resident ONLY if auto-change is enabled.
 *   nema-wallpaper --next       switch to the next valid image in the folder
 *   nema-wallpaper --apply FILE [--monitor NAME|N] [--mode MODE]
 *   nema-wallpaper --list-monitors
 *
 * Build with -DNEMA_CORE_ONLY to get the command-line part without GTK
 * (used by tests/e2e.py).
 *
 * No network access, no ads, no resident process unless auto-change is on.
 */
#define _GNU_SOURCE
#ifdef NEMA_CORE_ONLY
#include <glib.h>
#include <glib-object.h>
#include <gio/gio.h>
#include <cairo/cairo.h>
#if defined(__has_include)
#  if __has_include(<gdk/gdk.h>)
#    include <gdk/gdk.h>      /* gdk_cairo_set_source_pixbuf; absent => test double */
#  endif
#endif
#else
#include <gtk/gtk.h>
#endif
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/extensions/Xrandr.h>
#include <cairo/cairo-xlib.h>
#include "monmatch.h"
#include <signal.h>
#include <unistd.h>
#include <locale.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <errno.h>

#define APP_ID        "org.nema.Wallpaper"
#define APP_NAME      "nema-wallpaper"
#define MAX_MON       8      /* saved per-monitor slots */
#define MAX_ENUM_MON  16     /* monitors enumerated at once */
#define MAX_RECENT    24
#define THUMB_W       200
#define THUMB_H       120
#define PREVIEW_MAX   1600

/* ------------------------------------------------------------------ */
/* i18n                                                               */
/* ------------------------------------------------------------------ */
enum {
    S_TITLE, S_FOLDER, S_IMAGE, S_REFRESH, S_SHOW, S_APPLY, S_FAV, S_UNFAV,
    S_REMOVE, S_RESTORE_REMOVED, S_MODE, S_FILL, S_FIT, S_STRETCH, S_CENTER,
    S_TILE, S_SCREEN, S_ALL, S_SCREEN_N, S_V_ALL, S_V_RECENT, S_V_FAV,
    S_AUTO, S_MIN, S_DARK, S_LANG, S_NO_IMAGE, S_APPLIED, S_FAILED,
    S_COUNT, S_CHOOSE_FOLDER, S_CHOOSE_IMAGE, S_OPEN, S_CANCEL, S_IMAGES,
    S_HINT, S_BAD_IMAGE, S_SAVE_FAILED, S_N
};

static const char *TR[2][S_N] = {
    [0] = {
        [S_TITLE] = "Nema Wallpaper",
        [S_FOLDER] = "Choose folder…",
        [S_IMAGE] = "Choose image…",
        [S_REFRESH] = "Refresh",
        [S_SHOW] = "Show folder",
        [S_APPLY] = "Apply wallpaper",
        [S_FAV] = "☆ Favorite",
        [S_UNFAV] = "★ Favorite",
        [S_REMOVE] = "Remove from list",
        [S_RESTORE_REMOVED] = "Restore removed",
        [S_MODE] = "Mode",
        [S_FILL] = "Fill", [S_FIT] = "Fit", [S_STRETCH] = "Stretch",
        [S_CENTER] = "Center", [S_TILE] = "Tile",
        [S_SCREEN] = "Screen",
        [S_ALL] = "All screens",
        [S_SCREEN_N] = "Screen %d",
        [S_V_ALL] = "Folder", [S_V_RECENT] = "Recent", [S_V_FAV] = "Favorites",
        [S_AUTO] = "Change automatically every",
        [S_MIN] = "min",
        [S_DARK] = "Dark mode",
        [S_LANG] = "العربية",
        [S_NO_IMAGE] = "No image selected",
        [S_APPLIED] = "Wallpaper applied",
        [S_FAILED] = "Could not apply wallpaper",
        [S_COUNT] = "%d images",
        [S_CHOOSE_FOLDER] = "Choose a wallpapers folder",
        [S_CHOOSE_IMAGE] = "Choose an image",
        [S_OPEN] = "Open", [S_CANCEL] = "Cancel",
        [S_IMAGES] = "Images",
        [S_HINT] = "Ctrl+O folder · Ctrl+I image · F5 refresh · Enter apply · "
                   "Ctrl+D favorite · Del remove · Ctrl+Q quit",
        [S_BAD_IMAGE] = "Image missing or unsupported",
        [S_SAVE_FAILED] = "Applied, but settings could not be saved",
    },
    [1] = {
        [S_TITLE] = "خلفيات نيما",
        [S_FOLDER] = "اختيار مجلد…",
        [S_IMAGE] = "اختيار صورة…",
        [S_REFRESH] = "تحديث",
        [S_SHOW] = "فتح المجلد",
        [S_APPLY] = "تطبيق الخلفية",
        [S_FAV] = "☆ مفضلة",
        [S_UNFAV] = "★ مفضلة",
        [S_REMOVE] = "إزالة من القائمة",
        [S_RESTORE_REMOVED] = "استعادة المزالة",
        [S_MODE] = "الوضع",
        [S_FILL] = "ملء", [S_FIT] = "احتواء", [S_STRETCH] = "تمديد",
        [S_CENTER] = "توسيط", [S_TILE] = "تكرار",
        [S_SCREEN] = "الشاشة",
        [S_ALL] = "كل الشاشات",
        [S_SCREEN_N] = "شاشة %d",
        [S_V_ALL] = "المجلد", [S_V_RECENT] = "الأخيرة", [S_V_FAV] = "المفضلة",
        [S_AUTO] = "تغيير تلقائي كل",
        [S_MIN] = "دقيقة",
        [S_DARK] = "الوضع الداكن",
        [S_LANG] = "English",
        [S_NO_IMAGE] = "لم يتم اختيار صورة",
        [S_APPLIED] = "تم تطبيق الخلفية",
        [S_FAILED] = "تعذر تطبيق الخلفية",
        [S_COUNT] = "%d صورة",
        [S_CHOOSE_FOLDER] = "اختر مجلد الخلفيات",
        [S_CHOOSE_IMAGE] = "اختر صورة",
        [S_OPEN] = "فتح", [S_CANCEL] = "إلغاء",
        [S_IMAGES] = "صور",
        [S_HINT] = "Ctrl+O مجلد · Ctrl+I صورة · F5 تحديث · Enter تطبيق · "
                   "Ctrl+D مفضلة · Del إزالة · Ctrl+Q خروج",
        [S_BAD_IMAGE] = "الصورة غير موجودة أو غير مدعومة",
        [S_SAVE_FAILED] = "تم التطبيق لكن تعذر حفظ الإعدادات",
    },
};

/* ------------------------------------------------------------------ */
/* Config                                                             */
/* ------------------------------------------------------------------ */
typedef enum { M_FILL, M_FIT, M_STRETCH, M_CENTER, M_TILE, M_COUNT } Mode;
static const char *mode_key[M_COUNT] = { "fill", "fit", "stretch", "center", "tile" };

typedef struct {
    gchar     *folder;
    gchar     *lang;                 /* "ar" or "en" */
    gboolean   dark;
    gint       interval;             /* minutes, 0 = off */
    gchar     *path[MAX_MON + 1];    /* [0] = all screens, [1..] = per-monitor slots */
    gchar     *mname[MAX_MON + 1];   /* monitor name (e.g. HDMI-1) bound to each slot */
    Mode       mode[MAX_MON + 1];
    GPtrArray *recent, *fav, *hidden;
} Config;

static Config C;

static gboolean is_ar(void) { return C.lang && !strcmp(C.lang, "ar"); }
static const char *T(int id) { return TR[is_ar() ? 1 : 0][id]; }

static GPtrArray *list_new(void) { return g_ptr_array_new_with_free_func(g_free); }

static int list_find(GPtrArray *l, const char *s)
{
    for (guint i = 0; i < l->len; i++)
        if (!g_strcmp0(l->pdata[i], s)) return (int)i;
    return -1;
}
static void list_remove(GPtrArray *l, const char *s)
{
    int i = list_find(l, s);
    if (i >= 0) g_ptr_array_remove_index(l, i);
}
static void list_push_front(GPtrArray *l, const char *s)
{
    list_remove(l, s);
    g_ptr_array_insert(l, 0, g_strdup(s));
}
static void list_clear(GPtrArray *l)
{
    if (l->len) g_ptr_array_remove_range(l, 0, l->len);
}

static gchar *config_file(void)
{
    return g_build_filename(g_get_user_config_dir(), APP_NAME, "config.ini", NULL);
}

static Mode mode_from(const char *s)
{
    if (s) for (int i = 0; i < M_COUNT; i++) if (!strcmp(s, mode_key[i])) return (Mode)i;
    return M_FILL;
}

static void load_list(GKeyFile *kf, const char *key, GPtrArray *dst)
{
    gsize n = 0;
    list_clear(dst);
    gchar **v = g_key_file_get_string_list(kf, "Lists", key, &n, NULL);
    for (gsize i = 0; v && i < n; i++) g_ptr_array_add(dst, g_strdup(v[i]));
    g_strfreev(v);
}

static void config_load(void)
{
    if (!C.recent) { C.recent = list_new(); C.fav = list_new(); C.hidden = list_new(); }

    GKeyFile *kf = g_key_file_new();
    gchar *file = config_file();
    g_key_file_load_from_file(kf, file, G_KEY_FILE_NONE, NULL);
    g_free(file);

    g_free(C.folder);
    C.folder = g_key_file_get_string(kf, "General", "folder", NULL);
    if (!C.folder) {
        const gchar *pics = g_get_user_special_dir(G_USER_DIRECTORY_PICTURES);
        C.folder = g_strdup(pics ? pics : g_get_home_dir());
    }

    g_free(C.lang);
    C.lang = g_key_file_get_string(kf, "General", "lang", NULL);
    if (!C.lang) {
        const gchar *l = g_getenv("LANG");
        C.lang = g_strdup(l && g_str_has_prefix(l, "ar") ? "ar" : "en");
    }

    C.dark = g_key_file_get_boolean(kf, "General", "dark", NULL);
    C.interval = CLAMP(g_key_file_get_integer(kf, "General", "interval", NULL), 0, 1440);

    for (int i = 0; i <= MAX_MON; i++) {
        gchar *k = g_strdup_printf("wp%d", i), *m = g_strdup_printf("mode%d", i);
        g_free(C.path[i]);
        C.path[i] = g_key_file_get_string(kf, "Wallpaper", k, NULL);
        gchar *mk = g_strdup_printf("mon%d", i);
        g_free(C.mname[i]);
        C.mname[i] = g_key_file_get_string(kf, "Wallpaper", mk, NULL);
        g_free(mk);
        gchar *ms = g_key_file_get_string(kf, "Wallpaper", m, NULL);
        C.mode[i] = mode_from(ms);
        g_free(ms); g_free(k); g_free(m);
    }

    load_list(kf, "recent", C.recent);
    load_list(kf, "favorites", C.fav);
    load_list(kf, "hidden", C.hidden);
    g_key_file_free(kf);
}

static void save_list(GKeyFile *kf, const char *key, GPtrArray *l)
{
    g_key_file_set_string_list(kf, "Lists", key, (const gchar * const *)l->pdata, l->len);
}

static gboolean config_save(void)
{
    GKeyFile *kf = g_key_file_new();
    g_key_file_set_string(kf, "General", "folder", C.folder);
    g_key_file_set_string(kf, "General", "lang", C.lang);
    g_key_file_set_boolean(kf, "General", "dark", C.dark);
    g_key_file_set_integer(kf, "General", "interval", C.interval);
    for (int i = 0; i <= MAX_MON; i++) {
        gchar *k = g_strdup_printf("wp%d", i), *m = g_strdup_printf("mode%d", i);
        gchar *mk = g_strdup_printf("mon%d", i);
        if (C.path[i]) {
            g_key_file_set_string(kf, "Wallpaper", k, C.path[i]);
            g_key_file_set_string(kf, "Wallpaper", m, mode_key[C.mode[i]]);
            if (i > 0 && C.mname[i]) g_key_file_set_string(kf, "Wallpaper", mk, C.mname[i]);
        }
        g_free(k); g_free(m); g_free(mk);
    }
    save_list(kf, "recent", C.recent);
    save_list(kf, "favorites", C.fav);
    save_list(kf, "hidden", C.hidden);

    gchar *file = config_file(), *dir = g_path_get_dirname(file);
    GError *e = NULL;
    gboolean ok = (g_mkdir_with_parents(dir, 0755) == 0);
    if (ok) ok = g_key_file_save_to_file(kf, file, &e);
    if (!ok)
        fprintf(stderr, APP_NAME ": cannot save settings (%s): %s\n", file,
                e ? e->message : g_strerror(errno));
    g_clear_error(&e);
    g_free(file); g_free(dir);
    g_key_file_free(kf);
    return ok;
}

static void recent_trim(void)
{
    while (C.recent->len > MAX_RECENT) g_ptr_array_remove_index(C.recent, C.recent->len - 1);
}

/* Snapshot of the wallpaper assignments, so a failed apply can be rolled back. */
typedef struct {
    gchar *path[MAX_MON + 1];
    gchar *mname[MAX_MON + 1];
    Mode   mode[MAX_MON + 1];
} Snap;

static void snap_take(Snap *s)
{
    for (int i = 0; i <= MAX_MON; i++) {
        s->path[i] = g_strdup(C.path[i]);
        s->mname[i] = g_strdup(C.mname[i]);
        s->mode[i] = C.mode[i];
    }
}
static void snap_restore(Snap *s)
{
    for (int i = 0; i <= MAX_MON; i++) {
        g_free(C.path[i]);  C.path[i] = s->path[i];   s->path[i] = NULL;
        g_free(C.mname[i]); C.mname[i] = s->mname[i]; s->mname[i] = NULL;
        C.mode[i] = s->mode[i];
    }
}
static void snap_free(Snap *s)
{
    for (int i = 0; i <= MAX_MON; i++) {
        g_free(s->path[i]); g_free(s->mname[i]);
        s->path[i] = s->mname[i] = NULL;
    }
}

/* ------------------------------------------------------------------ */
/* Image helpers                                                      */
/* ------------------------------------------------------------------ */
static const char *EXTS[] = { "png", "jpg", "jpeg", "webp", "bmp", NULL };

static gboolean is_image_name(const char *name)
{
    const char *dot = strrchr(name, '.');
    if (!dot) return FALSE;
    for (int i = 0; EXTS[i]; i++)
        if (!g_ascii_strcasecmp(dot + 1, EXTS[i])) return TRUE;
    return FALSE;
}

static gint cmp_path(gconstpointer a, gconstpointer b)
{
    return g_ascii_strcasecmp(*(gchar * const *)a, *(gchar * const *)b);
}

/* All images in the saved folder, sorted, minus the ones the user removed. */
static GPtrArray *collect_folder_images(void)
{
    GPtrArray *out = list_new();
    GDir *d = g_dir_open(C.folder, 0, NULL);
    if (!d) return out;
    const gchar *n;
    while ((n = g_dir_read_name(d))) {
        if (!is_image_name(n)) continue;
        gchar *full = g_build_filename(C.folder, n, NULL);
        if (g_file_test(full, G_FILE_TEST_IS_REGULAR) && list_find(C.hidden, full) < 0)
            g_ptr_array_add(out, full);
        else
            g_free(full);
    }
    g_dir_close(d);
    g_ptr_array_sort(out, cmp_path);
    return out;
}

static GPtrArray *collect_paths(int view)
{
    if (view == 0) return collect_folder_images();
    GPtrArray *out = list_new(), *src = (view == 1) ? C.recent : C.fav;
    for (guint i = 0; i < src->len; i++) {
        const gchar *p = src->pdata[i];
        if (g_file_test(p, G_FILE_TEST_IS_REGULAR) && list_find(C.hidden, p) < 0)
            g_ptr_array_add(out, g_strdup(p));
    }
    return out;
}

/* Checks that the file exists, is readable and is one of PNG/JPEG/WEBP/BMP. */
static gboolean validate_image(const char *path, GError **err)
{
    if (!path || !g_file_test(path, G_FILE_TEST_IS_REGULAR)) {
        g_set_error(err, G_FILE_ERROR, G_FILE_ERROR_NOENT, "file not found: %s", path ? path : "(none)");
        return FALSE;
    }
    if (access(path, R_OK) != 0) {
        g_set_error(err, G_FILE_ERROR, G_FILE_ERROR_ACCES, "cannot read file: %s", path);
        return FALSE;
    }
    GdkPixbufFormat *f = gdk_pixbuf_get_file_info(path, NULL, NULL);
    gchar *fmt = f ? gdk_pixbuf_format_get_name(f) : NULL;
    gboolean ok = fmt && (!strcmp(fmt, "png") || !strcmp(fmt, "jpeg") ||
                          !strcmp(fmt, "webp") || !strcmp(fmt, "bmp"));
    g_free(fmt);
    if (!ok)
        g_set_error(err, G_FILE_ERROR, G_FILE_ERROR_INVAL,
                    "not a supported image (PNG/JPG/WEBP/BMP): %s", path);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Monitors + drawing                                                 */
/* ------------------------------------------------------------------ */
static guint64 fnv1a(const unsigned char *d, unsigned long n)
{
    guint64 h = 1469598103934665603ULL;
    for (unsigned long i = 0; i < n; i++) { h ^= d[i]; h *= 1099511628211ULL; }
    return h ? h : 1;
}

static int xerr_ignore(Display *d, XErrorEvent *e) { (void)d; (void)e; return 0; }

static guint64 output_edid(Display *dpy, RROutput out)
{
    Atom a = XInternAtom(dpy, "EDID", True);
    if (a == None) return 0;
    Atom type; int fmt; unsigned long n = 0, after; unsigned char *prop = NULL;
    guint64 h = 0;
    if (XRRGetOutputProperty(dpy, out, a, 0, 256, False, False, AnyPropertyType,
                             &type, &fmt, &n, &after, &prop) == Success && prop && n > 0)
        h = fnv1a(prop, n);
    if (prop) XFree(prop);
    return h;
}

/*
 * Connected + active monitors as RandR reports them (RandR 1.5 "monitors":
 * mirrored outputs are merged into one, virtual monitors are included).
 * Coordinates are physical pixels, so HiDPI needs no extra scaling.
 * Falls back to one monitor covering the whole screen.
 */
static int enum_monitors(Display *dpy, NemaMon *out, int max)
{
    int n = 0, ev, er;
    Window root = DefaultRootWindow(dpy);
    int (*old)(Display *, XErrorEvent *) = XSetErrorHandler(xerr_ignore);

    if (XRRQueryExtension(dpy, &ev, &er)) {
        int nm = 0;
        XRRMonitorInfo *mi = XRRGetMonitors(dpy, root, True, &nm);
        for (int i = 0; mi && i < nm && n < max; i++) {
            if (mi[i].width <= 0 || mi[i].height <= 0) continue;
            NemaMon *m = &out[n++];
            memset(m, 0, sizeof *m);
            char *an = XGetAtomName(dpy, mi[i].name);
            snprintf(m->name, sizeof m->name, "%s", an ? an : "monitor");
            if (an) XFree(an);
            m->x = mi[i].x; m->y = mi[i].y; m->w = mi[i].width; m->h = mi[i].height;
            m->primary = mi[i].primary ? 1 : 0;
            if (mi[i].noutput > 0) m->edid = output_edid(dpy, mi[i].outputs[0]);
        }
        if (mi) XRRFreeMonitors(mi);
    }
    XSync(dpy, False);
    XSetErrorHandler(old);

    if (n == 0) {
        NemaMon *m = &out[n++];
        memset(m, 0, sizeof *m);
        snprintf(m->name, sizeof m->name, "screen");
        m->w = DisplayWidth(dpy, DefaultScreen(dpy));
        m->h = DisplayHeight(dpy, DefaultScreen(dpy));
        m->primary = 1;
    }
    nm_sort(out, n);
    return n;
}

static void slot_ids(const char **ids)
{
    ids[0] = NULL;
    for (int i = 1; i <= MAX_MON; i++) ids[i] = C.path[i] ? C.mname[i] : NULL;
}

static int slot_find_mon(const NemaMon *m, const NemaMon *all, int n)
{
    const char *ids[MAX_MON + 1];
    slot_ids(ids);
    return nm_find_slot(ids, MAX_MON, m, all, n);
}

/* Slot for this monitor, creating one if needed (evicting a slot whose
 * monitor is no longer connected when all slots are taken). 0 = no room. */
static int slot_for_mon(const NemaMon *m, const NemaMon *all, int n)
{
    int s = slot_find_mon(m, all, n);
    if (!s)
        for (int i = 1; i <= MAX_MON && !s; i++)
            if (!C.path[i]) s = i;
    if (!s) {
        for (int i = 1; i <= MAX_MON && !s; i++) {
            gboolean used = FALSE;
            for (int k = 0; k < n; k++)
                if (slot_find_mon(&all[k], all, n) == i) used = TRUE;
            if (!used) { g_clear_pointer(&C.path[i], g_free); s = i; }
        }
    }
    if (s) {
        char id[96];
        nm_make_id(m, id, sizeof id);
        g_free(C.mname[s]);
        C.mname[s] = g_strdup(id);      /* refresh: the display may have changed port */
    }
    return s;
}

/*
 * Draw `pb` inside the rectangle (x,y,w,h) using `mode`.
 * ow/oh = original image size; `unit` converts original pixels to destination
 * pixels (1.0 for the real desktop, <1 for the preview). pb may be a
 * downscaled copy of the original.
 */
static void draw_wp(cairo_t *cr, GdkPixbuf *pb, double ow, double oh,
                    double x, double y, double w, double h, Mode mode, double unit)
{
    double pw = gdk_pixbuf_get_width(pb), ph = gdk_pixbuf_get_height(pb);
    double iw = ow * unit, ih = oh * unit, dw = iw, dh = ih;

    cairo_save(cr);
    cairo_rectangle(cr, x, y, w, h);
    cairo_clip(cr);
    cairo_set_source_rgb(cr, 0, 0, 0);
    cairo_paint(cr);

    switch (mode) {
    case M_FILL:    { double s = MAX(w / iw, h / ih); dw = iw * s; dh = ih * s; break; }
    case M_FIT:     { double s = MIN(w / iw, h / ih); dw = iw * s; dh = ih * s; break; }
    case M_STRETCH: dw = w; dh = h; break;
    default: break;
    }

    if (mode == M_TILE) {
        cairo_translate(cr, x, y);
        cairo_scale(cr, iw / pw, ih / ph);
        gdk_cairo_set_source_pixbuf(cr, pb, 0, 0);
        cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_REPEAT);
        cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BEST);
        cairo_paint(cr);
    } else {
        double ox = floor(x + (w - dw) / 2 + 0.5), oy = floor(y + (h - dh) / 2 + 0.5);
        cairo_translate(cr, ox, oy);
        cairo_scale(cr, dw / pw, dh / ph);
        gdk_cairo_set_source_pixbuf(cr, pb, 0, 0);
        cairo_pattern_t *src = cairo_get_source(cr);
        cairo_pattern_set_filter(src, CAIRO_FILTER_BEST);
        if (mode == M_FILL || mode == M_STRETCH) {
            cairo_pattern_set_extend(src, CAIRO_EXTEND_PAD);
            cairo_paint(cr);
        } else {
            cairo_rectangle(cr, 0, 0, pw, ph);
            cairo_fill(cr);
        }
    }
    cairo_restore(cr);
}

/* ------------------------------------------------------------------ */
/* Apply to the X root window (instant, no logout needed)             */
/* ------------------------------------------------------------------ */
static Pixmap read_pixmap_prop(Display *d, Window r, Atom a)
{
    Atom type; int fmt; unsigned long n, after; unsigned char *data = NULL;
    Pixmap p = None;
    if (XGetWindowProperty(d, r, a, 0, 1, False, XA_PIXMAP, &type, &fmt, &n, &after, &data) == Success
        && data) {
        if (type == XA_PIXMAP && fmt == 32 && n == 1) p = *(Pixmap *)data;
        XFree(data);
    }
    return p;
}

static GdkPixbuf *load_cached(GdkPixbuf **cache, gchar **cpath, const gchar *p, GError **e)
{
    if (*cache && !g_strcmp0(p, *cpath)) return *cache;
    g_clear_object(cache);
    g_free(*cpath);
    *cpath = g_strdup(p);
    *cache = gdk_pixbuf_new_from_file(p, e);
    return *cache;
}

/*
 * Paint every monitor and publish the result as the root background.
 * All-or-nothing: if an image cannot be drawn, the current wallpaper is left
 * untouched and FALSE is returned.
 *
 * strict = FALSE (restore / slideshow): a broken per-monitor image falls back
 *          to the default wallpaper for that monitor instead of failing
 *          (*degraded is set so the caller can report it).
 * strict = TRUE  (user just asked for this image): any failure is an error.
 */
static gboolean render_root(GError **err, gboolean strict, gboolean *degraded)
{
    if (degraded) *degraded = FALSE;
    gboolean any = FALSE;
    for (int i = 0; i <= MAX_MON; i++) if (C.path[i]) any = TRUE;
    if (!any) return TRUE;

    Display *dpy = XOpenDisplay(NULL);
    if (!dpy) {
        g_set_error(err, G_FILE_ERROR, G_FILE_ERROR_FAILED, "Cannot open X display");
        return FALSE;
    }
    int scr = DefaultScreen(dpy);
    Window root = RootWindow(dpy, scr);
    int W = DisplayWidth(dpy, scr), H = DisplayHeight(dpy, scr);
    int depth = DefaultDepth(dpy, scr);

    NemaMon mons[MAX_ENUM_MON];
    int n = enum_monitors(dpy, mons, MAX_ENUM_MON);

    Pixmap pm = XCreatePixmap(dpy, root, W, H, depth);
    cairo_surface_t *sf = cairo_xlib_surface_create(dpy, pm, DefaultVisual(dpy, scr), W, H);
    cairo_t *cr = cairo_create(sf);
    cairo_set_source_rgb(cr, 0, 0, 0);
    cairo_paint(cr);

    GdkPixbuf *cache = NULL;
    gchar *cache_path = NULL;
    gboolean ok = TRUE;
    for (int m = 0; m < n && ok; m++) {
        int s = slot_find_mon(&mons[m], mons, n);
        const gchar *p = s ? C.path[s] : C.path[0];
        Mode md = s ? C.mode[s] : C.mode[0];
        if (!p) continue;

        GError *e = NULL;
        GdkPixbuf *pb = load_cached(&cache, &cache_path, p, &e);
        if (!pb && s && !strict && C.path[0]) {
            fprintf(stderr, APP_NAME ": %s: %s (using the default wallpaper)\n",
                    mons[m].name, e ? e->message : "cannot load image");
            if (degraded) *degraded = TRUE;
            g_clear_error(&e);
            p = C.path[0];
            md = C.mode[0];
            pb = load_cached(&cache, &cache_path, p, &e);
        }
        if (!pb) {
            if (err && !*err) g_propagate_error(err, e); else g_clear_error(&e);
            ok = FALSE;
            break;
        }
        draw_wp(cr, pb, gdk_pixbuf_get_width(pb), gdk_pixbuf_get_height(pb),
                mons[m].x, mons[m].y, mons[m].w, mons[m].h, md, 1.0);
    }
    g_clear_object(&cache);
    g_free(cache_path);

    if (!ok) {   /* leave the current wallpaper untouched */
        cairo_destroy(cr);
        cairo_surface_destroy(sf);
        XFreePixmap(dpy, pm);
        XCloseDisplay(dpy);
        return FALSE;
    }

    cairo_destroy(cr);
    cairo_surface_flush(sf);
    cairo_surface_destroy(sf);

    /* Publish the pixmap the same way Esetroot/feh do, so other programs
     * (and transparent terminals) can see it. */
    Atom a_root = XInternAtom(dpy, "_XROOTPMAP_ID", False);
    Atom a_eset = XInternAtom(dpy, "ESETROOT_PMAP_ID", False);
    Pixmap old = read_pixmap_prop(dpy, root, a_eset);

    XChangeProperty(dpy, root, a_root, XA_PIXMAP, 32, PropModeReplace, (unsigned char *)&pm, 1);
    XChangeProperty(dpy, root, a_eset, XA_PIXMAP, 32, PropModeReplace, (unsigned char *)&pm, 1);
    XSetWindowBackgroundPixmap(dpy, root, pm);
    XClearWindow(dpy, root);

    /* Free the pixmap we retained last time (only the one we published). */
    if (old != None && old != pm) XKillClient(dpy, old);

    /* Keep the pixmap alive after we exit: nothing stays in memory. */
    XSetCloseDownMode(dpy, RetainPermanent);
    XSync(dpy, False);
    XCloseDisplay(dpy);
    return TRUE;
}

/* ------------------------------------------------------------------ */
/* Background slideshow process (only when auto-change is enabled)    */
/* ------------------------------------------------------------------ */
static gchar *pid_file(void)
{
    return g_build_filename(g_get_user_runtime_dir(), APP_NAME ".pid", NULL);
}

static void kill_daemon(void)
{
    gchar *f = pid_file(), *txt = NULL;
    if (g_file_get_contents(f, &txt, NULL, NULL)) {
        int pid = atoi(txt);
        if (pid > 1 && pid != (int)getpid()) {
            gchar *cp = g_strdup_printf("/proc/%d/comm", pid), *comm = NULL;
            if (g_file_get_contents(cp, &comm, NULL, NULL) && g_str_has_prefix(comm, APP_NAME))
                kill(pid, SIGTERM);
            g_free(cp); g_free(comm);
        }
        g_free(txt);
        unlink(f);
    }
    g_free(f);
}

static void write_pid(void)
{
    gchar *f = pid_file(), *s = g_strdup_printf("%d\n", (int)getpid());
    g_file_set_contents(f, s, -1, NULL);
    g_free(f); g_free(s);
}

static void spawn_daemon(void)
{
    gchar *exe = g_file_read_link("/proc/self/exe", NULL);
    if (!exe) exe = g_strdup(APP_NAME);
    gchar *argv[] = { exe, "--restore", NULL };
    g_spawn_async(NULL, argv, NULL,
                  G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
                  NULL, NULL, NULL, NULL);
    g_free(exe);
}

static GMainLoop *daemon_loop;
static GHashTable *bad_images;      /* images that failed to draw in this process */

static gboolean check_display(void)
{
    Display *d = XOpenDisplay(NULL);
    if (!d) {
        fprintf(stderr, APP_NAME ": cannot open display (is X running / DISPLAY set?)\n");
        return FALSE;
    }
    XCloseDisplay(d);
    return TRUE;
}

static void usage(FILE *o)
{
    fprintf(o,
        "Usage: " APP_NAME "                      open the window\n"
        "       " APP_NAME " --restore            re-apply the saved wallpaper\n"
        "       " APP_NAME " --next               switch to the next image of the folder\n"
        "       " APP_NAME " --apply FILE [--monitor NAME|N] [--mode fill|fit|stretch|center|tile]\n"
        "       " APP_NAME " --list-monitors\n");
}

typedef enum { ADV_OK, ADV_FAILED, ADV_UNSAVED } AdvResult;

/*
 * Slideshow step: find the next image that can really be drawn, draw it and
 * only THEN save it as the current wallpaper. Images that fail are skipped
 * (and not retried in this process); a failure leaves wallpaper and settings
 * exactly as they were.
 */
static AdvResult advance_and_apply(GError **err)
{
    GPtrArray *l = collect_folder_images();
    guint start = 0;
    for (guint i = 0; i < l->len; i++)
        if (!g_strcmp0(l->pdata[i], C.path[0])) { start = i + 1; break; }
    if (!bad_images) bad_images = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);

    AdvResult res = ADV_FAILED;
    GError *last = NULL;
    for (guint k = 0; k < l->len; k++) {
        const gchar *cand = l->pdata[(start + k) % l->len];
        if (!g_strcmp0(cand, C.path[0]) || g_hash_table_contains(bad_images, cand)) continue;

        GError *e = NULL;
        if (!validate_image(cand, &e)) {
            g_hash_table_add(bad_images, g_strdup(cand));
            g_clear_error(&last);
            last = e;
            continue;
        }
        Snap sn;
        snap_take(&sn);
        g_free(C.path[0]);
        C.path[0] = g_strdup(cand);
        if (render_root(&e, FALSE, NULL)) {
            snap_free(&sn);
            res = config_save() ? ADV_OK : ADV_UNSAVED;
            break;
        }
        snap_restore(&sn);
        snap_free(&sn);
        g_hash_table_add(bad_images, g_strdup(cand));
        g_clear_error(&last);
        last = e;
    }
    g_ptr_array_unref(l);

    if (res == ADV_FAILED) {
        if (last) g_propagate_error(err, last);
        else g_set_error(err, G_FILE_ERROR, G_FILE_ERROR_NOENT,
                         "no other valid image in %s", C.folder);
    } else {
        g_clear_error(&last);
    }
    return res;
}

static gboolean daemon_tick(gpointer data)
{
    (void)data;
    config_load();
    if (C.interval <= 0) { g_main_loop_quit(daemon_loop); return G_SOURCE_REMOVE; }
    GError *e = NULL;
    if (advance_and_apply(&e) == ADV_FAILED)
        fprintf(stderr, APP_NAME ": %s\n", e ? e->message : "slideshow step failed");
    g_clear_error(&e);
    return G_SOURCE_CONTINUE;
}

static int cli_restore(void)
{
    if (!check_display()) return 1;
    int rc = 0;
    kill_daemon();
    GError *e = NULL;
    gboolean degraded = FALSE;
    if (!render_root(&e, FALSE, &degraded)) {
        fprintf(stderr, APP_NAME ": %s\n", e ? e->message : "could not restore wallpaper");
        rc = 1;
    } else if (degraded) {
        rc = 1;
    }
    g_clear_error(&e);
    if (C.interval > 0) {
        write_pid();
        daemon_loop = g_main_loop_new(NULL, FALSE);
        g_timeout_add_seconds(C.interval * 60, daemon_tick, NULL);
        g_main_loop_run(daemon_loop);
    }
    return rc;
}

static int cli_next(void)
{
    if (!check_display()) return 1;
    GError *e = NULL;
    AdvResult r = advance_and_apply(&e);
    if (r == ADV_FAILED) {
        fprintf(stderr, APP_NAME ": %s\n", e ? e->message : "failed");
        g_clear_error(&e);
        return 1;
    }
    return r == ADV_OK ? 0 : 1;
}

static int cli_apply(int argc, char **argv)    /* argv[0] == "--apply" */
{
    const char *file = NULL, *mon = NULL, *modestr = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--monitor") && i + 1 < argc) mon = argv[++i];
        else if (!strcmp(argv[i], "--mode") && i + 1 < argc) modestr = argv[++i];
        else if (argv[i][0] != '-' && !file) file = argv[i];
        else { usage(stderr); return 2; }
    }
    if (!file) { usage(stderr); return 2; }

    Mode md = C.mode[0];
    if (modestr) {
        gboolean found = FALSE;
        for (int j = 0; j < M_COUNT; j++)
            if (!strcmp(modestr, mode_key[j])) { md = (Mode)j; found = TRUE; }
        if (!found) { fprintf(stderr, APP_NAME ": unknown mode '%s'\n", modestr); return 2; }
    }
    if (!check_display()) return 1;

    gchar *cwd = g_get_current_dir();
    gchar *abs = g_canonicalize_filename(file, cwd);
    g_free(cwd);

    GError *e = NULL;
    if (!validate_image(abs, &e)) {
        fprintf(stderr, APP_NAME ": %s\n", e->message);
        g_clear_error(&e);
        g_free(abs);
        return 1;
    }

    Snap sn;
    snap_take(&sn);
    if (mon) {
        Display *dpy = XOpenDisplay(NULL);
        NemaMon mons[MAX_ENUM_MON];
        int n = enum_monitors(dpy, mons, MAX_ENUM_MON);
        XCloseDisplay(dpy);

        int idx = -1;
        char *end = NULL;
        long num = strtol(mon, &end, 10);
        if (*mon && !*end && num >= 1 && num <= n) idx = (int)num - 1;
        else for (int k = 0; k < n; k++) if (!strcmp(mons[k].name, mon)) idx = k;
        if (idx < 0) {
            fprintf(stderr, APP_NAME ": monitor '%s' not found (see --list-monitors)\n", mon);
            snap_free(&sn); g_free(abs);
            return 1;
        }
        int slot = slot_for_mon(&mons[idx], mons, n);
        if (!slot) {
            fprintf(stderr, APP_NAME ": no free per-monitor slot\n");
            snap_restore(&sn); snap_free(&sn); g_free(abs);
            return 1;
        }
        if (!C.path[0]) { C.path[0] = g_strdup(abs); C.mode[0] = md; }
        g_free(C.path[slot]);
        C.path[slot] = g_strdup(abs);
        C.mode[slot] = md;
    } else {
        g_free(C.path[0]);
        C.path[0] = g_strdup(abs);
        C.mode[0] = md;
        for (int i = 1; i <= MAX_MON; i++) g_clear_pointer(&C.path[i], g_free);
    }

    if (!render_root(&e, TRUE, NULL)) {     /* e.g. corrupt file: nothing is saved */
        fprintf(stderr, APP_NAME ": %s\n", e ? e->message : "could not apply image");
        g_clear_error(&e);
        snap_restore(&sn);
        snap_free(&sn);
        g_free(abs);
        return 1;
    }
    snap_free(&sn);
    list_push_front(C.recent, abs);
    recent_trim();
    g_free(abs);
    return config_save() ? 0 : 1;
}

static int cli_list_monitors(void)
{
    Display *dpy = XOpenDisplay(NULL);
    if (!dpy) { fprintf(stderr, APP_NAME ": cannot open display\n"); return 1; }
    NemaMon mons[MAX_ENUM_MON];
    int n = enum_monitors(dpy, mons, MAX_ENUM_MON);
    printf("X root window: %dx%d\n", DisplayWidth(dpy, DefaultScreen(dpy)),
           DisplayHeight(dpy, DefaultScreen(dpy)));
    XCloseDisplay(dpy);
    for (int i = 0; i < n; i++) {
        int slot = slot_find_mon(&mons[i], mons, n);
        const char *wp = slot ? C.path[slot] : C.path[0];
        printf("[%d] %-12s %dx%d+%d+%d%s  edid=%016llx  wallpaper=%s%s\n", i + 1, mons[i].name,
               mons[i].w, mons[i].h, mons[i].x, mons[i].y, mons[i].primary ? " primary" : "",
               mons[i].edid, wp ? wp : "(none)", slot ? " (own)" : "");
    }
    return 0;
}

#ifndef NEMA_CORE_ONLY
/* ------------------------------------------------------------------ */
/* GUI                                                                */
/* ------------------------------------------------------------------ */
static struct {
    GtkApplication *app;
    GtkWidget *win, *iconview, *preview, *view_combo, *mode_combo, *screen_combo;
    GtkWidget *status, *fav_btn, *auto_check, *auto_spin, *dark_check, *screen_label;
    NemaMon mons[MAX_ENUM_MON];
    int nmon;
    guint rerender_id;
    GtkListStore *store;
    GPtrArray *pending;
    guint pending_idx, loader_id, timer_id;
    GdkPixbuf *prev_pb;
    double prev_ow, prev_oh;
    gchar *prev_path, *want_select;
    gboolean updating;
} A;

static void gui_load_monitors(void)
{
    Display *dpy = XOpenDisplay(NULL);
    A.nmon = 0;
    if (!dpy) return;
    A.nmon = enum_monitors(dpy, A.mons, MAX_ENUM_MON);
    XCloseDisplay(dpy);
}

static void set_status(const char *msg) { gtk_label_set_text(GTK_LABEL(A.status), msg); }

static void update_fav_button(void)
{
    gboolean fav = A.prev_path && list_find(C.fav, A.prev_path) >= 0;
    gtk_button_set_label(GTK_BUTTON(A.fav_btn), fav ? T(S_UNFAV) : T(S_FAV));
}

static void set_preview(const gchar *path)
{
    if (!path || !g_strcmp0(path, A.prev_path)) return;
    int w = 0, h = 0;
    if (!gdk_pixbuf_get_file_info(path, &w, &h)) return;
    GdkPixbuf *pb = (MAX(w, h) > PREVIEW_MAX)
        ? gdk_pixbuf_new_from_file_at_scale(path, PREVIEW_MAX, PREVIEW_MAX, TRUE, NULL)
        : gdk_pixbuf_new_from_file(path, NULL);
    if (!pb) return;
    g_clear_object(&A.prev_pb);
    A.prev_pb = pb;
    A.prev_ow = w; A.prev_oh = h;
    g_free(A.prev_path);
    A.prev_path = g_strdup(path);
    update_fav_button();
    gtk_widget_queue_draw(A.preview);
}

static gboolean on_preview_draw(GtkWidget *w, cairo_t *cr, gpointer data)
{
    (void)data;
    int aw = gtk_widget_get_allocated_width(w), ah = gtk_widget_get_allocated_height(w);
    int sc = gtk_combo_box_get_active(GTK_COMBO_BOX(A.screen_combo));
    int md = gtk_combo_box_get_active(GTK_COMBO_BOX(A.mode_combo));
    if (sc < 0) sc = 0;
    if (md < 0) md = 0;

    GdkRectangle g = { 0, 0, 1920, 1080 };
    int mi = sc > 0 ? sc - 1 : 0;
    if (sc == 0)                         /* "all screens": preview the primary one */
        for (int k = 0; k < A.nmon; k++) if (A.mons[k].primary) { mi = k; break; }
    if (mi < A.nmon) { g.width = A.mons[mi].w; g.height = A.mons[mi].h; }

    double u = MIN((aw - 16.0) / g.width, (ah - 16.0) / g.height);
    if (u <= 0) return FALSE;
    double pw = g.width * u, ph = g.height * u;
    double px = floor((aw - pw) / 2), py = floor((ah - ph) / 2);

    cairo_set_source_rgb(cr, 0.10, 0.10, 0.12);
    cairo_rectangle(cr, px, py, pw, ph);
    cairo_fill(cr);

    if (A.prev_pb) {
        draw_wp(cr, A.prev_pb, A.prev_ow, A.prev_oh, px, py, pw, ph, (Mode)md, u);
    } else {
        PangoLayout *l = gtk_widget_create_pango_layout(w, T(S_NO_IMAGE));
        int tw, th;
        pango_layout_get_pixel_size(l, &tw, &th);
        cairo_set_source_rgb(cr, 0.7, 0.7, 0.7);
        cairo_move_to(cr, (aw - tw) / 2.0, (ah - th) / 2.0);
        pango_cairo_show_layout(cr, l);
        g_object_unref(l);
    }
    cairo_set_source_rgba(cr, 0.5, 0.5, 0.5, 0.6);
    cairo_set_line_width(cr, 1);
    cairo_rectangle(cr, px + 0.5, py + 0.5, pw - 1, ph - 1);
    cairo_stroke(cr);
    return TRUE;
}

/* ---- thumbnails list ---- */
static gchar *selected_path(void)
{
    GList *l = gtk_icon_view_get_selected_items(GTK_ICON_VIEW(A.iconview));
    if (!l) return NULL;
    GtkTreeIter it;
    gchar *p = NULL;
    if (gtk_tree_model_get_iter(GTK_TREE_MODEL(A.store), &it, l->data))
        gtk_tree_model_get(GTK_TREE_MODEL(A.store), &it, 1, &p, -1);
    g_list_free_full(l, (GDestroyNotify)gtk_tree_path_free);
    return p;
}

static gboolean loader_step(gpointer data)
{
    (void)data;
    if (A.pending_idx >= A.pending->len) {
        A.loader_id = 0;
        if (A.pending->len == 0) {
            set_status(T(S_NO_IMAGE));
        } else {
            gchar *s = g_strdup_printf(T(S_COUNT), (int)A.pending->len);
            set_status(s);
            g_free(s);
        }
        return G_SOURCE_REMOVE;
    }
    const gchar *p = A.pending->pdata[A.pending_idx++];
    GdkPixbuf *th = gdk_pixbuf_new_from_file_at_scale(p, THUMB_W, THUMB_H, TRUE, NULL);
    if (!th) return G_SOURCE_CONTINUE;     /* unreadable / unsupported: skip */

    gchar *name = g_path_get_basename(p);
    GtkTreeIter it;
    gtk_list_store_append(A.store, &it);
    gtk_list_store_set(A.store, &it, 0, th, 1, p, 2, name, -1);

    const gchar *target = A.want_select ? A.want_select : C.path[0];
    if (target && !g_strcmp0(p, target)) {
        GtkTreePath *tp = gtk_tree_model_get_path(GTK_TREE_MODEL(A.store), &it);
        gtk_icon_view_select_path(GTK_ICON_VIEW(A.iconview), tp);
        gtk_icon_view_scroll_to_path(GTK_ICON_VIEW(A.iconview), tp, FALSE, 0, 0);
        gtk_tree_path_free(tp);
    }
    g_object_unref(th);
    g_free(name);
    return G_SOURCE_CONTINUE;
}

static void refresh_list(void)
{
    if (A.loader_id) { g_source_remove(A.loader_id); A.loader_id = 0; }
    gtk_list_store_clear(A.store);
    if (A.pending) g_ptr_array_unref(A.pending);
    A.pending = collect_paths(MAX(0, gtk_combo_box_get_active(GTK_COMBO_BOX(A.view_combo))));
    A.pending_idx = 0;
    A.loader_id = g_idle_add(loader_step, NULL);
}

static void on_selection_changed(GtkIconView *iv, gpointer data)
{
    (void)iv; (void)data;
    gchar *p = selected_path();
    if (p) { set_preview(p); g_free(p); }
}

/* ---- actions ---- */
static void do_apply(void)
{
    if (!A.prev_path) { set_status(T(S_NO_IMAGE)); return; }

    GError *e = NULL;
    if (!validate_image(A.prev_path, &e)) {
        gchar *s = g_strdup_printf("%s: %s", T(S_BAD_IMAGE), e->message);
        set_status(s);
        g_free(s);
        g_clear_error(&e);
        return;
    }

    int sc = gtk_combo_box_get_active(GTK_COMBO_BOX(A.screen_combo));
    Mode md = (Mode)MAX(0, gtk_combo_box_get_active(GTK_COMBO_BOX(A.mode_combo)));

    Snap sn;
    snap_take(&sn);
    if (sc <= 0) {
        g_free(C.path[0]);
        C.path[0] = g_strdup(A.prev_path);
        C.mode[0] = md;
        for (int i = 1; i <= MAX_MON; i++) g_clear_pointer(&C.path[i], g_free);
    } else {
        gui_load_monitors();        /* the layout may have changed since the window opened */
        int slot = (sc - 1 < A.nmon) ? slot_for_mon(&A.mons[sc - 1], A.mons, A.nmon) : 0;
        if (!slot) { snap_restore(&sn); snap_free(&sn); set_status(T(S_FAILED)); return; }
        if (!C.path[0]) { C.path[0] = g_strdup(A.prev_path); C.mode[0] = md; }
        g_free(C.path[slot]);
        C.path[slot] = g_strdup(A.prev_path);
        C.mode[slot] = md;
    }

    if (render_root(&e, TRUE, NULL)) {
        list_push_front(C.recent, A.prev_path);
        recent_trim();
        set_status(config_save() ? T(S_APPLIED) : T(S_SAVE_FAILED));
    } else {
        snap_restore(&sn);          /* keep the previous, working settings */
        gchar *s = g_strdup_printf("%s: %s", T(S_FAILED), e ? e->message : "?");
        set_status(s);
        g_free(s);
    }
    snap_free(&sn);
    g_clear_error(&e);
}

static void toggle_fav(void)
{
    if (!A.prev_path) return;
    if (list_find(C.fav, A.prev_path) >= 0) list_remove(C.fav, A.prev_path);
    else list_push_front(C.fav, A.prev_path);
    config_save();
    update_fav_button();
    if (gtk_combo_box_get_active(GTK_COMBO_BOX(A.view_combo)) == 2) refresh_list();
}

static void remove_selected(void)
{
    GList *l = gtk_icon_view_get_selected_items(GTK_ICON_VIEW(A.iconview));
    if (!l) return;
    GtkTreeIter it;
    if (gtk_tree_model_get_iter(GTK_TREE_MODEL(A.store), &it, l->data)) {
        gchar *p = NULL;
        gtk_tree_model_get(GTK_TREE_MODEL(A.store), &it, 1, &p, -1);
        if (p && list_find(C.hidden, p) < 0) g_ptr_array_add(C.hidden, g_strdup(p));
        g_free(p);
        gtk_list_store_remove(A.store, &it);   /* file stays on disk */
        config_save();
    }
    g_list_free_full(l, (GDestroyNotify)gtk_tree_path_free);
}

static void restore_removed(void)
{
    list_clear(C.hidden);
    config_save();
    refresh_list();
}

static void show_folder(void)
{
    gchar *uri = g_filename_to_uri(C.folder, NULL, NULL);
    if (!uri || !g_app_info_launch_default_for_uri(uri, NULL, NULL)) {
        gchar *argv[] = { "xdg-open", C.folder, NULL };
        if (!g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL))
            set_status(T(S_FAILED));
    }
    g_free(uri);
}

static void switch_to_folder_view(void)
{
    A.updating = TRUE;
    gtk_combo_box_set_active(GTK_COMBO_BOX(A.view_combo), 0);
    A.updating = FALSE;
}

static void choose_folder(void)
{
    GtkFileChooserNative *d = gtk_file_chooser_native_new(
        T(S_CHOOSE_FOLDER), GTK_WINDOW(A.win), GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
        T(S_OPEN), T(S_CANCEL));
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(d), C.folder);
    if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
        gchar *f = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
        if (f) {
            g_free(C.folder);
            C.folder = f;
            config_save();
            g_clear_pointer(&A.want_select, g_free);
            switch_to_folder_view();
            refresh_list();
        }
    }
    g_object_unref(d);
}

static void choose_image(void)
{
    GtkFileChooserNative *d = gtk_file_chooser_native_new(
        T(S_CHOOSE_IMAGE), GTK_WINDOW(A.win), GTK_FILE_CHOOSER_ACTION_OPEN,
        T(S_OPEN), T(S_CANCEL));
    GtkFileFilter *flt = gtk_file_filter_new();
    gtk_file_filter_set_name(flt, T(S_IMAGES));
    for (int i = 0; EXTS[i]; i++) {
        gchar *lo = g_strdup_printf("*.%s", EXTS[i]);
        gchar *up = g_ascii_strup(lo, -1);
        gtk_file_filter_add_pattern(flt, lo);
        gtk_file_filter_add_pattern(flt, up);
        g_free(lo); g_free(up);
    }
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), flt);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(d), C.folder);

    if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
        gchar *f = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
        GError *ve = NULL;
        if (f && !validate_image(f, &ve)) {
            gchar *msg = g_strdup_printf("%s: %s", T(S_BAD_IMAGE), ve->message);
            set_status(msg);
            g_free(msg);
            g_clear_error(&ve);
            g_free(f);
            f = NULL;
        }
        if (f) {
            g_free(C.folder);
            C.folder = g_path_get_dirname(f);
            list_remove(C.hidden, f);
            config_save();
            g_free(A.want_select);
            A.want_select = g_strdup(f);
            switch_to_folder_view();
            refresh_list();
            g_free(A.prev_path); A.prev_path = NULL;   /* force reload */
            set_preview(f);
            g_free(f);
        }
    }
    g_object_unref(d);
}

/* ---- slideshow while the window is open ---- */
static gboolean gui_tick(gpointer data)
{
    (void)data;
    GError *e = NULL;
    if (advance_and_apply(&e) != ADV_FAILED) set_preview(C.path[0]);
    g_clear_error(&e);
    return G_SOURCE_CONTINUE;
}

static void reset_timer(void)
{
    if (A.timer_id) { g_source_remove(A.timer_id); A.timer_id = 0; }
    if (C.interval > 0) A.timer_id = g_timeout_add_seconds(C.interval * 60, gui_tick, NULL);
}

static void on_auto_changed(GtkWidget *w, gpointer data)
{
    (void)w; (void)data;
    if (A.updating) return;
    gboolean on = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(A.auto_check));
    C.interval = on ? gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(A.auto_spin)) : 0;
    config_save();
    reset_timer();
}

/* ---- theme + language ---- */
static void apply_theme(void)
{
    g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", C.dark, NULL);
}

static void on_dark_toggled(GtkWidget *w, gpointer data)
{
    (void)data;
    if (A.updating) return;
    C.dark = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(w));
    apply_theme();
    config_save();
}

static void on_lang_clicked(GtkWidget *w, gpointer data)
{
    (void)w; (void)data;
    gchar *next = g_strdup(is_ar() ? "en" : "ar");
    g_free(C.lang);
    C.lang = next;
    config_save();
    /* Direction + all labels change: simplest and cleanest is to restart. */
    gchar *exe = g_file_read_link("/proc/self/exe", NULL);
    if (exe) {
        char *argv[] = { exe, NULL };
        execv(exe, argv);
    }
}

/* ---- combos / keyboard ---- */
static void on_view_changed(GtkWidget *w, gpointer data)
{
    (void)w; (void)data;
    if (!A.updating) { g_clear_pointer(&A.want_select, g_free); refresh_list(); }
}

static void on_mode_changed(GtkWidget *w, gpointer data)
{
    (void)w; (void)data;
    gtk_widget_queue_draw(A.preview);
}

static void on_screen_changed(GtkWidget *w, gpointer data)
{
    (void)w; (void)data;
    if (A.updating) return;
    int sc = MAX(0, gtk_combo_box_get_active(GTK_COMBO_BOX(A.screen_combo)));
    int slot = (sc > 0 && sc - 1 < A.nmon) ? slot_find_mon(&A.mons[sc - 1], A.mons, A.nmon) : 0;
    Mode md = slot ? C.mode[slot] : C.mode[0];
    A.updating = TRUE;
    gtk_combo_box_set_active(GTK_COMBO_BOX(A.mode_combo), md);
    A.updating = FALSE;
    gtk_widget_queue_draw(A.preview);
}

static void on_button(GtkWidget *w, gpointer data)
{
    (void)w;
    switch (GPOINTER_TO_INT(data)) {
    case 0: choose_folder(); break;
    case 1: choose_image(); break;
    case 2: refresh_list(); break;
    case 3: show_folder(); break;
    case 4: do_apply(); break;
    case 5: toggle_fav(); break;
    case 6: remove_selected(); break;
    case 7: restore_removed(); break;
    }
}

static void on_item_activated(GtkIconView *iv, GtkTreePath *p, gpointer data)
{
    (void)iv; (void)p; (void)data;
    do_apply();
}

static gboolean on_key(GtkWidget *w, GdkEventKey *ev, gpointer data)
{
    (void)data;
    gboolean ctrl = (ev->state & GDK_CONTROL_MASK) != 0;
    gboolean in_list = gtk_window_get_focus(GTK_WINDOW(w)) == A.iconview;

    if (ctrl) {
        switch (ev->keyval) {
        case GDK_KEY_o: choose_folder(); return TRUE;
        case GDK_KEY_i: choose_image(); return TRUE;
        case GDK_KEY_e: show_folder(); return TRUE;
        case GDK_KEY_d: toggle_fav(); return TRUE;
        case GDK_KEY_q: g_application_quit(G_APPLICATION(A.app)); return TRUE;
        case GDK_KEY_Return:
        case GDK_KEY_KP_Enter: do_apply(); return TRUE;
        }
    }
    if (ev->keyval == GDK_KEY_F5) { refresh_list(); return TRUE; }
    if (ev->keyval == GDK_KEY_Delete && in_list) { remove_selected(); return TRUE; }
    return FALSE;
}

/* ---- build the window ---- */
static GtkWidget *mk_button(const char *label, int id, const char *tip)
{
    GtkWidget *b = gtk_button_new_with_label(label);
    if (tip) gtk_widget_set_tooltip_text(b, tip);
    g_signal_connect(b, "clicked", G_CALLBACK(on_button), GINT_TO_POINTER(id));
    return b;
}

static void apply_css(void)
{
    GtkCssProvider *p = gtk_css_provider_new();
    gtk_css_provider_load_from_data(p,
        "button.suggested-action { padding: 8px 28px; font-weight: bold; }"
        ".nema-status { opacity: 0.7; }"
        "iconview { padding: 6px; }", -1, NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),
        GTK_STYLE_PROVIDER(p), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(p);
}

static void fill_screen_combo(void)
{
    int keep = MAX(0, gtk_combo_box_get_active(GTK_COMBO_BOX(A.screen_combo)));
    A.updating = TRUE;
    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(A.screen_combo));
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(A.screen_combo), T(S_ALL));
    for (int i = 0; i < A.nmon; i++) {
        gchar *base = g_strdup_printf(T(S_SCREEN_N), i + 1);
        gchar *lbl = g_strdup_printf("%s — %s (%d×%d)", base, A.mons[i].name, A.mons[i].w, A.mons[i].h);
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(A.screen_combo), lbl);
        g_free(lbl); g_free(base);
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(A.screen_combo), keep <= A.nmon ? keep : 0);
    A.updating = FALSE;
}

static void update_screen_row(void)
{
    gtk_widget_set_visible(A.screen_combo, A.nmon > 1);
    gtk_widget_set_visible(A.screen_label, A.nmon > 1);
}

static gboolean rerender_cb(gpointer data)
{
    (void)data;
    A.rerender_id = 0;
    GError *e = NULL;
    if (!render_root(&e, FALSE, NULL)) set_status(T(S_FAILED));
    g_clear_error(&e);
    return G_SOURCE_REMOVE;
}

/* A monitor was plugged in / removed / re-arranged while the window is open. */
static void on_monitors_changed(GdkScreen *scr, gpointer data)
{
    (void)scr; (void)data;
    gui_load_monitors();
    fill_screen_combo();
    update_screen_row();
    gtk_widget_queue_draw(A.preview);
    if (!A.rerender_id) A.rerender_id = g_timeout_add(700, rerender_cb, NULL);
}

static void build_ui(GtkApplication *app)
{
    gui_load_monitors();

    A.win = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(A.win), T(S_TITLE));
    gtk_window_set_default_size(GTK_WINDOW(A.win), 1120, 680);
    gtk_window_set_icon_name(GTK_WINDOW(A.win), "preferences-desktop-wallpaper");
    g_signal_connect(gdk_screen_get_default(), "monitors-changed", G_CALLBACK(on_monitors_changed), NULL);
    g_signal_connect(A.win, "key-press-event", G_CALLBACK(on_key), NULL);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(A.win), root);

    /* top toolbar */
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(bar), 8);
    gtk_box_pack_start(GTK_BOX(bar), mk_button(T(S_FOLDER), 0, "Ctrl+O"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), mk_button(T(S_IMAGE), 1, "Ctrl+I"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), mk_button(T(S_REFRESH), 2, "F5"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), mk_button(T(S_SHOW), 3, "Ctrl+E"), FALSE, FALSE, 0);

    GtkWidget *lang = gtk_button_new_with_label(T(S_LANG));
    g_signal_connect(lang, "clicked", G_CALLBACK(on_lang_clicked), NULL);
    gtk_box_pack_end(GTK_BOX(bar), lang, FALSE, FALSE, 0);

    A.dark_check = gtk_check_button_new_with_label(T(S_DARK));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(A.dark_check), C.dark);
    g_signal_connect(A.dark_check, "toggled", G_CALLBACK(on_dark_toggled), NULL);
    gtk_box_pack_end(GTK_BOX(bar), A.dark_check, FALSE, FALSE, 8);
    gtk_box_pack_start(GTK_BOX(root), bar, FALSE, FALSE, 0);

    GtkWidget *paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_box_pack_start(GTK_BOX(root), paned, TRUE, TRUE, 0);

    /* left: thumbnails */
    GtkWidget *left = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(left), 8);
    gtk_widget_set_size_request(left, 470, -1);

    GtkWidget *lrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    A.view_combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(A.view_combo), T(S_V_ALL));
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(A.view_combo), T(S_V_RECENT));
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(A.view_combo), T(S_V_FAV));
    gtk_combo_box_set_active(GTK_COMBO_BOX(A.view_combo), 0);
    g_signal_connect(A.view_combo, "changed", G_CALLBACK(on_view_changed), NULL);
    gtk_box_pack_start(GTK_BOX(lrow), A.view_combo, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(lrow), mk_button(T(S_RESTORE_REMOVED), 7, NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(left), lrow, FALSE, FALSE, 0);

    A.store = gtk_list_store_new(3, GDK_TYPE_PIXBUF, G_TYPE_STRING, G_TYPE_STRING);
    A.iconview = gtk_icon_view_new_with_model(GTK_TREE_MODEL(A.store));
    gtk_icon_view_set_pixbuf_column(GTK_ICON_VIEW(A.iconview), 0);
    gtk_icon_view_set_tooltip_column(GTK_ICON_VIEW(A.iconview), 2);
    gtk_icon_view_set_selection_mode(GTK_ICON_VIEW(A.iconview), GTK_SELECTION_SINGLE);
    gtk_icon_view_set_item_padding(GTK_ICON_VIEW(A.iconview), 4);
    g_signal_connect(A.iconview, "selection-changed", G_CALLBACK(on_selection_changed), NULL);
    g_signal_connect(A.iconview, "item-activated", G_CALLBACK(on_item_activated), NULL);
    GtkWidget *sw = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(sw), GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(sw), A.iconview);
    gtk_box_pack_start(GTK_BOX(left), sw, TRUE, TRUE, 0);
    gtk_paned_pack1(GTK_PANED(paned), left, FALSE, FALSE);

    /* right: preview + controls */
    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(right), 8);

    A.preview = gtk_drawing_area_new();
    gtk_widget_set_size_request(A.preview, 400, 300);
    g_signal_connect(A.preview, "draw", G_CALLBACK(on_preview_draw), NULL);
    gtk_box_pack_start(GTK_BOX(right), A.preview, TRUE, TRUE, 0);

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 8);

    A.mode_combo = gtk_combo_box_text_new();
    int mode_ids[M_COUNT] = { S_FILL, S_FIT, S_STRETCH, S_CENTER, S_TILE };
    for (int i = 0; i < M_COUNT; i++)
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(A.mode_combo), T(mode_ids[i]));
    gtk_combo_box_set_active(GTK_COMBO_BOX(A.mode_combo), C.mode[0]);
    g_signal_connect(A.mode_combo, "changed", G_CALLBACK(on_mode_changed), NULL);

    A.screen_combo = gtk_combo_box_text_new();
    fill_screen_combo();
    g_signal_connect(A.screen_combo, "changed", G_CALLBACK(on_screen_changed), NULL);

    GtkWidget *l1 = gtk_label_new(T(S_MODE)), *l2 = gtk_label_new(T(S_SCREEN));
    gtk_widget_set_halign(l1, GTK_ALIGN_START);
    gtk_widget_set_halign(l2, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(grid), l1, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), A.mode_combo, 1, 0, 1, 1);
    gtk_widget_set_hexpand(A.mode_combo, TRUE);
    A.screen_label = l2;
    gtk_grid_attach(GTK_GRID(grid), l2, 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), A.screen_combo, 1, 1, 1, 1);
    gtk_widget_set_hexpand(A.screen_combo, TRUE);

    GtkWidget *arow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    A.auto_check = gtk_check_button_new_with_label(T(S_AUTO));
    A.auto_spin = gtk_spin_button_new_with_range(1, 1440, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(A.auto_spin), C.interval > 0 ? C.interval : 10);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(A.auto_check), C.interval > 0);
    g_signal_connect(A.auto_check, "toggled", G_CALLBACK(on_auto_changed), NULL);
    g_signal_connect(A.auto_spin, "value-changed", G_CALLBACK(on_auto_changed), NULL);
    gtk_box_pack_start(GTK_BOX(arow), A.auto_check, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(arow), A.auto_spin, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(arow), gtk_label_new(T(S_MIN)), FALSE, FALSE, 0);
    gtk_grid_attach(GTK_GRID(grid), arow, 0, 2, 2, 1);
    gtk_box_pack_start(GTK_BOX(right), grid, FALSE, FALSE, 0);

    GtkWidget *brow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *apply = mk_button(T(S_APPLY), 4, "Enter");
    gtk_style_context_add_class(gtk_widget_get_style_context(apply), "suggested-action");
    A.fav_btn = mk_button(T(S_FAV), 5, "Ctrl+D");
    gtk_box_pack_start(GTK_BOX(brow), apply, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(brow), A.fav_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brow), mk_button(T(S_REMOVE), 6, "Del"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), brow, FALSE, FALSE, 0);
    gtk_paned_pack2(GTK_PANED(paned), right, TRUE, FALSE);

    /* status bar */
    A.status = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(A.status), "nema-status");
    gtk_widget_set_halign(A.status, GTK_ALIGN_START);
    gtk_widget_set_margin_start(A.status, 10);
    gtk_widget_set_margin_end(A.status, 10);
    GtkWidget *hint = gtk_label_new(T(S_HINT));
    gtk_style_context_add_class(gtk_widget_get_style_context(hint), "nema-status");
    gtk_widget_set_halign(hint, GTK_ALIGN_START);
    gtk_widget_set_margin_start(hint, 10);
    gtk_widget_set_margin_end(hint, 10);
    gtk_widget_set_margin_bottom(hint, 6);
    gtk_box_pack_start(GTK_BOX(root), A.status, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(root), hint, FALSE, FALSE, 0);

    gtk_widget_show_all(A.win);
    update_screen_row();
}

static void on_activate(GtkApplication *app, gpointer data)
{
    (void)data;
    if (A.win) { gtk_window_present(GTK_WINDOW(A.win)); return; }

    kill_daemon();      /* the window takes over the slideshow while open */

    gtk_widget_set_default_direction(is_ar() ? GTK_TEXT_DIR_RTL : GTK_TEXT_DIR_LTR);
    apply_theme();
    apply_css();
    build_ui(app);

    set_preview(C.path[0]);
    refresh_list();
    reset_timer();
}

static void on_shutdown(GApplication *app, gpointer data)
{
    (void)app; (void)data;
    /* Only stay alive in the background if the user asked for auto-change. */
    if (C.interval > 0) spawn_daemon();
}

#endif /* !NEMA_CORE_ONLY */

/* ------------------------------------------------------------------ */
int main(int argc, char **argv)
{
    setlocale(LC_ALL, "");
    config_load();

    if (argc > 1) {
        const char *a = argv[1];
        if (!strcmp(a, "--restore"))       return cli_restore();
        if (!strcmp(a, "--next"))          return cli_next();
        if (!strcmp(a, "--apply"))         return cli_apply(argc - 1, argv + 1);
        if (!strcmp(a, "--list-monitors")) return cli_list_monitors();
        if (!strcmp(a, "--help") || !strcmp(a, "-h")) { usage(stdout); return 0; }
        usage(stderr);                     /* unknown option: fail, don't open the GUI */
        return 2;
    }

#ifdef NEMA_CORE_ONLY
    usage(stderr);
    return 2;
#else
    GtkApplication *app = gtk_application_new(APP_ID, (GApplicationFlags)0);
    A.app = app;
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), NULL);
    g_signal_connect(app, "shutdown", G_CALLBACK(on_shutdown), NULL);
    int rc = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return rc;
#endif
}
