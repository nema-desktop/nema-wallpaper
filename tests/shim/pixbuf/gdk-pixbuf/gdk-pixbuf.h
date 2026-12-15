/*
 * TEST DOUBLE for <gdk-pixbuf/gdk-pixbuf.h>, used only by tests/e2e.py when
 * building with -DNEMA_CORE_ONLY on a machine without gdk-pixbuf headers.
 * It decodes PNG through cairo and implements just what the core needs.
 * The real program always uses the real gdk-pixbuf.
 */
#ifndef SHIM_GDK_PIXBUF_H
#define SHIM_GDK_PIXBUF_H
#include <glib-object.h>
#include <gio/gio.h>
#include <cairo/cairo.h>
#include <stdio.h>
#include <string.h>

typedef GObject GdkPixbuf;
typedef struct { int dummy; } GdkPixbufFormat;

static inline GdkPixbuf *gdk_pixbuf_new_from_file(const char *p, GError **err)
{
    cairo_surface_t *s = cairo_image_surface_create_from_png(p);
    if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS) {
        g_set_error(err, G_FILE_ERROR, G_FILE_ERROR_FAILED, "cannot decode %s: %s", p,
                    cairo_status_to_string(cairo_surface_status(s)));
        cairo_surface_destroy(s);
        return NULL;
    }
    GObject *o = g_object_new(G_TYPE_OBJECT, NULL);
    g_object_set_data_full(o, "surf", s, (GDestroyNotify)cairo_surface_destroy);
    return o;
}
static inline int gdk_pixbuf_get_width(GdkPixbuf *pb)
{ return cairo_image_surface_get_width(g_object_get_data(pb, "surf")); }
static inline int gdk_pixbuf_get_height(GdkPixbuf *pb)
{ return cairo_image_surface_get_height(g_object_get_data(pb, "surf")); }
static inline void gdk_cairo_set_source_pixbuf(cairo_t *cr, GdkPixbuf *pb, double x, double y)
{ cairo_set_source_surface(cr, g_object_get_data(pb, "surf"), x, y); }

/* Header-only check, like the real gdk_pixbuf_get_file_info(): PNG signature. */
static inline GdkPixbufFormat *gdk_pixbuf_get_file_info(const char *p, int *w, int *h)
{
    static GdkPixbufFormat png;
    unsigned char sig[8] = { 0 };
    FILE *f = fopen(p, "rb");
    if (w) *w = 0;
    if (h) *h = 0;
    if (!f) return NULL;
    size_t n = fread(sig, 1, 8, f);
    fclose(f);
    return (n == 8 && !memcmp(sig, "\x89PNG\r\n\x1a\n", 8)) ? &png : NULL;
}
static inline char *gdk_pixbuf_format_get_name(GdkPixbufFormat *f)
{ (void)f; return g_strdup("png"); }
#endif
