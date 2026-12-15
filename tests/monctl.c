/*
 * Test helper: keeps virtual RandR monitors alive on $DISPLAY and edits them
 * on command. RandR drops a client's monitors when it disconnects, so this
 * stays running and reads commands from stdin (one per line, answers "ok"):
 *
 *   set NAME X Y W H     create/replace a monitor (the first one takes over
 *                        the server's only output, so the automatic
 *                        full-screen monitor disappears, as on real hardware
 *                        where each output belongs to one monitor)
 *   del NAME             remove it
 *   quit
 */
#include <X11/Xlib.h>
#include <X11/extensions/Xrandr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static RROutput automatic_output(Display *d, Window root)
{
    int n = 0;
    RROutput out = 0;
    XRRMonitorInfo *mi = XRRGetMonitors(d, root, True, &n);
    for (int i = 0; i < n; i++)
        if (mi[i].automatic && mi[i].noutput > 0) { out = mi[i].outputs[0]; break; }
    if (mi) XRRFreeMonitors(mi);
    return out;
}

int main(void)
{
    Display *d = XOpenDisplay(NULL);
    if (!d) { fprintf(stderr, "monctl: no display\n"); return 1; }
    Window root = DefaultRootWindow(d);
    char line[256];
    setvbuf(stdout, NULL, _IOLBF, 0);

    while (fgets(line, sizeof line, stdin)) {
        char cmd[16] = "", name[64] = "";
        int x = 0, y = 0, w = 0, h = 0;
        int n = sscanf(line, "%15s %63s %d %d %d %d", cmd, name, &x, &y, &w, &h);
        if (!strcmp(cmd, "set") && n == 6) {
            RROutput out = automatic_output(d, root);
            XRRMonitorInfo *m = XRRAllocateMonitor(d, out ? 1 : 0);
            m->name = XInternAtom(d, name, False);
            m->x = x; m->y = y; m->width = w; m->height = h;
            m->mwidth = w * 254 / 960; m->mheight = h * 254 / 960;
            if (out) m->outputs[0] = out;
            XRRSetMonitor(d, root, m);
            XRRFreeMonitors(m);
        } else if (!strcmp(cmd, "del") && n >= 2) {
            XRRDeleteMonitor(d, root, XInternAtom(d, name, False));
        } else if (!strcmp(cmd, "quit")) {
            break;
        }
        XSync(d, False);
        puts("ok");
    }
    XCloseDisplay(d);
    return 0;
}
