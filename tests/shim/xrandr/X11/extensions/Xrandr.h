/*
 * Minimal declarations of the RandR 1.5 monitor API (stable libXrandr ABI),
 * used by the tests ONLY when the real <X11/extensions/Xrandr.h> is not
 * installed (no libxrandr-dev). Real builds use the real header.
 */
#ifndef SHIM_XRANDR_H
#define SHIM_XRANDR_H
#include <X11/Xlib.h>
typedef XID RROutput;
typedef struct _XRRMonitorInfo {
    Atom name;
    Bool primary;
    Bool automatic;
    int noutput;
    int x, y;
    int width, height;
    int mwidth, mheight;
    RROutput *outputs;
} XRRMonitorInfo;
Bool XRRQueryExtension(Display *dpy, int *event_base, int *error_base);
XRRMonitorInfo *XRRAllocateMonitor(Display *dpy, int noutput);
XRRMonitorInfo *XRRGetMonitors(Display *dpy, Window window, Bool get_active, int *nmonitors);
void XRRSetMonitor(Display *dpy, Window window, XRRMonitorInfo *monitor);
void XRRDeleteMonitor(Display *dpy, Window window, Atom name);
void XRRFreeMonitors(XRRMonitorInfo *monitors);
int XRRGetOutputProperty(Display *dpy, RROutput output, Atom property, long offset, long length,
                         Bool _delete, Bool pending, Atom req_type, Atom *actual_type,
                         int *actual_format, unsigned long *nitems, unsigned long *bytes_after,
                         unsigned char **prop);
#endif
