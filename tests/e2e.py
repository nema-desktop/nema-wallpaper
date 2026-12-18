#!/usr/bin/env python3
"""
End-to-end test of the Nema Wallpaper core (everything except the GTK window)
on a real X server: Xvfb with RandR virtual monitors.

It builds the real nema-wallpaper.c with -DNEMA_CORE_ONLY, creates monitors of
different sizes/positions, applies wallpapers through the real CLI, takes a
screenshot of the root window and checks actual pixels.

Needs: gcc, pkg-config (glib-2.0 gobject-2.0 gio-2.0 cairo cairo-xlib x11),
Xvfb, ImageMagick `import`, python3-pil. If gdk-pixbuf / libxrandr headers are
missing, small test doubles from tests/shim are used (PNG-only decoding).

Run:  python3 tests/e2e.py
"""
import os, re, shutil, subprocess, sys, tempfile, time, glob

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DISPLAY = ":97"
SCREEN = "5120x1440x24"

try:
    from PIL import Image
except ImportError:
    sys.exit("SKIP: python3-pil is required")
for tool in ("gcc", "Xvfb", "import", "pkg-config"):
    if not shutil.which(tool):
        sys.exit(f"SKIP: '{tool}' not found")

RED, BLUE, GREEN, YELLOW = (220, 30, 30), (30, 30, 220), (30, 200, 30), (230, 220, 30)
BLACK = (0, 0, 0)

passed = failed = 0


def check(cond, msg):
    global passed, failed
    if cond:
        passed += 1
        print(f"  ok    {msg}")
    else:
        failed += 1
        print(f"  FAIL  {msg}")


def near(a, b, tol=6):
    return all(abs(x - y) <= tol for x, y in zip(a, b))


# ------------------------------------------------------------------ build
tmp = tempfile.mkdtemp(prefix="nwtest-")
home = os.path.join(tmp, "home")
run = os.path.join(tmp, "run")
os.makedirs(home)
os.makedirs(run, mode=0o700)
BIN = os.path.join(tmp, "nema-wallpaper")      # name matters: kill_daemon checks /proc/PID/comm
MONCTL = os.path.join(tmp, "monctl")


def pkg(*mods):
    return subprocess.check_output(["pkg-config", "--cflags", "--libs", *mods], text=True).split()


REAL_PIXBUF = False


def exists(mod):
    return subprocess.run(["pkg-config", "--exists", mod], capture_output=True).returncode == 0


def build():
    global REAL_PIXBUF
    inc = [f"-I{ROOT}"]
    libs = []
    if exists("xrandr"):
        libs += pkg("xrandr")
        print("build: real libXrandr headers")
    else:
        so = glob.glob("/usr/lib/*/libXrandr.so.2") + glob.glob("/usr/lib64/libXrandr.so.2")
        if not so:
            sys.exit("SKIP: libXrandr not found")
        libs += [so[0]]
        inc.append(f"-I{ROOT}/tests/shim/xrandr")
        print("build: Xrandr.h test double (libxrandr-dev not installed)")
    base = pkg("glib-2.0", "gobject-2.0", "gio-2.0", "cairo", "cairo-xlib", "x11")
    if exists("gdk-3.0") and exists("gdk-pixbuf-2.0"):
        base += pkg("gdk-3.0", "gdk-pixbuf-2.0")
        REAL_PIXBUF = True
        print("build: real gdk-pixbuf (PNG, JPEG and BMP are tested)")
    else:
        inc.append(f"-I{ROOT}/tests/shim/pixbuf")
        print("build: gdk-pixbuf test double (PNG only)")
    cmd = ["gcc", "-O1", "-Wall", "-DNEMA_CORE_ONLY", *inc, f"{ROOT}/nema-wallpaper.c",
           "-o", BIN, *base, *libs, "-lm"]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        print(r.stderr)
        sys.exit("build of nema-wallpaper (core) failed")
    cmd = ["gcc", "-O1", "-Wall", *[i for i in inc if "pixbuf" not in i],
           f"{ROOT}/tests/monctl.c", "-o", MONCTL, "-lX11", *libs]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        print(r.stderr)
        sys.exit("build of monctl failed")


# ------------------------------------------------------------------ session
env = dict(os.environ, DISPLAY=DISPLAY, HOME=home, XDG_CONFIG_HOME=os.path.join(home, ".config"),
           XDG_RUNTIME_DIR=run, LANG="C")
CFG = os.path.join(home, ".config", "nema-wallpaper", "config.ini")
xvfb = monctl = None


def start_x():
    global xvfb, monctl
    for f in (f"/tmp/.X11-unix/X{DISPLAY[1:]}", f"/tmp/.X{DISPLAY[1:]}-lock"):
        if os.path.exists(f):
            os.remove(f)
    xvfb = subprocess.Popen(["Xvfb", DISPLAY, "-screen", "0", SCREEN, "-nolisten", "tcp"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(50):
        if os.path.exists(f"/tmp/.X11-unix/X{DISPLAY[1:]}"):
            break
        time.sleep(0.1)
    time.sleep(1.0)
    monctl = subprocess.Popen([MONCTL], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              text=True, env=env, bufsize=1)


current = []


def mctl(line):
    monctl.stdin.write(line + "\n")
    monctl.stdin.flush()
    assert monctl.stdout.readline().strip() == "ok"


def layout(*mons):
    """(name, x, y, w, h) tuples, created in the given order."""
    for n in list(current):
        mctl(f"del {n}")
    current.clear()
    for name, x, y, w, h in mons:
        mctl(f"set {name} {x} {y} {w} {h}")
        current.append(name)


STD = [("L", 0, 0, 1920, 1080), ("R", 1920, 0, 2560, 1440)]
L_C, R_C = (960, 540), (3200, 720)       # centres of L and R in the standard layout


DEFAULT_EXTRA = {}


def nw(*args, extra=None):
    e = {**env, **DEFAULT_EXTRA, **(extra or {})}
    r = subprocess.run([BIN, *args], env=e, capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout, r.stderr


def shot():
    path = os.path.join(tmp, "shot.png")
    subprocess.run(["import", "-window", "root", f"png:{path}"], env=env, check=True, timeout=60)
    return Image.open(path).convert("RGB")


def cfg():
    return open(CFG, encoding="utf-8").read() if os.path.exists(CFG) else ""


def set_cfg(key, value):
    t = cfg()
    t = re.sub(rf"^{key}=.*$", f"{key}={value}", t, flags=re.M)
    open(CFG, "w", encoding="utf-8").write(t)


def set_folders(*paths):
    set_cfg("folder", paths[0])
    set_cfg("folders", ";".join(paths) + ";")


def img(name, color=None, size=(64, 64)):
    p = os.path.join(tmp, name)
    Image.new("RGB", size, color).save(p)
    return p


def quad():
    p = os.path.join(tmp, "quad.png")
    im = Image.new("RGB", (800, 600))
    for (x0, y0, c) in ((0, 0, RED), (400, 0, GREEN), (0, 300, BLUE), (400, 300, YELLOW)):
        im.paste(Image.new("RGB", (400, 300), c), (x0, y0))
    im.save(p)
    return p


def corrupt(name="corrupt.png"):
    p = os.path.join(tmp, name)
    data = open(quad(), "rb").read()
    open(p, "wb").write(data[:100])      # valid PNG signature, truncated body
    return p


# ------------------------------------------------------------------ tests
def main():
    red, blue, green, yellow = (img("red.png", RED), img("blue.png", BLUE),
                                img("green.png", GREEN), img("yellow.png", YELLOW))
    start_x()
    layout(*STD)

    print("\n[1] monitor enumeration (RandR)")
    rc, out, _ = nw("--list-monitors")
    check(rc == 0 and "[1] L " in out and "1920x1080+0+0" in out, "monitor L listed first, 1920x1080+0+0")
    check("[2] R " in out and "2560x1440+1920+0" in out, "monitor R listed second, 2560x1440+1920+0")

    print("\n[2] same wallpaper on all screens")
    rc, _, err = nw("--apply", red)
    s = shot()
    check(rc == 0, f"--apply exits 0 {err.strip()}")
    check(near(s.getpixel(L_C), RED) and near(s.getpixel(R_C), RED), "both monitors red")
    check(s.getpixel((500, 1300)) == BLACK and s.getpixel((4800, 700)) == BLACK,
          "area outside the monitors stays black")

    print("\n[3] different wallpaper per monitor (by name)")
    rc, out, err = nw("--apply", blue, "--monitor", "R")
    s = shot()
    check(rc == 0, f"--apply --monitor R exits 0 {err.strip()}")
    check(near(s.getpixel(L_C), RED) and near(s.getpixel(R_C), BLUE), "L red, R blue")
    check("R|0000000000000000" in cfg(), "config stores the monitor id (name|edid), not an index")
    rc, out, _ = nw("--list-monitors")
    check(re.search(r"\[2\] R .*blue\.png \(own\)", out) is not None, "--list-monitors shows R's own wallpaper")

    print("\n[4] enumeration order changes (monitors created in reverse order)")
    layout(("R", 1920, 0, 2560, 1440), ("L", 0, 0, 1920, 1080))
    rc, _, _ = nw("--restore")
    s = shot()
    check(rc == 0 and near(s.getpixel(L_C), RED) and near(s.getpixel(R_C), BLUE),
          "wallpapers still follow the right monitors after --restore")

    print("\n[5] monitors swap positions (L right, R left, different sizes)")
    layout(("R", 0, 0, 2560, 1440), ("L", 2560, 0, 1920, 1080))
    rc, out, _ = nw("--restore")
    s = shot()
    check(near(s.getpixel((1280, 720)), BLUE), "R (now on the left) still blue")
    check(near(s.getpixel((2560 + 960, 540)), RED), "L (now on the right) still red")
    check(out == "" and "[1] R" in nw("--list-monitors")[1], "numbering follows screen position (left to right)")

    print("\n[6] a different display appears (new name) / old one comes back")
    layout(("R2", 0, 0, 2560, 1440), ("L", 2560, 0, 1920, 1080))
    nw("--restore")
    s = shot()
    check(near(s.getpixel((1280, 720)), RED), "unknown monitor R2 gets the default wallpaper, not R's")
    layout(("R", 0, 0, 2560, 1440), ("L", 2560, 0, 1920, 1080))
    nw("--restore")
    s = shot()
    check(near(s.getpixel((1280, 720)), BLUE), "R's wallpaper is remembered when R comes back")

    print("\n[7] display modes on a 2560x1440 monitor (4:3 test image)")
    layout(*STD)
    q = quad()
    X = 1920            # R's x offset

    def mode(m):
        rc, _, err = nw("--apply", q, "--monitor", "R", "--mode", m)
        assert rc == 0, err
        return shot()

    s = mode("fit")
    check(s.getpixel((X + 10, 700)) == BLACK and s.getpixel((X + 2550, 700)) == BLACK, "fit: black bars left/right")
    check(near(s.getpixel((X + 330, 10)), RED) and near(s.getpixel((X + 2230, 10)), GREEN) and
          near(s.getpixel((X + 330, 1430)), BLUE) and near(s.getpixel((X + 2230, 1430)), YELLOW), "fit: corners of the picture")
    s = mode("fill")
    check(near(s.getpixel((X + 10, 10)), RED) and near(s.getpixel((X + 2550, 10)), GREEN) and
          near(s.getpixel((X + 10, 1430)), BLUE) and near(s.getpixel((X + 2550, 1430)), YELLOW), "fill: covers the screen, crops top/bottom")
    s = mode("stretch")
    check(near(s.getpixel((X + 10, 10)), RED) and near(s.getpixel((X + 2550, 10)), GREEN) and
          near(s.getpixel((X + 10, 1430)), BLUE) and near(s.getpixel((X + 2550, 1430)), YELLOW), "stretch: corners")
    s = mode("center")
    check(s.getpixel((X + 10, 10)) == BLACK and near(s.getpixel((X + 890, 430)), RED) and
          near(s.getpixel((X + 1660, 430)), GREEN) and near(s.getpixel((X + 890, 1010)), BLUE), "center: 800x600 in the middle")
    s = mode("tile")
    check(near(s.getpixel((X + 10, 10)), RED) and near(s.getpixel((X + 790, 10)), GREEN) and
          near(s.getpixel((X + 810, 10)), RED) and near(s.getpixel((X + 10, 590)), BLUE) and
          near(s.getpixel((X + 10, 610)), RED), "tile: repeats from the monitor's top-left")
    check(near(s.getpixel(L_C), RED), "other monitor untouched by the per-monitor change")

    print("\n[8] bad input is rejected and nothing changes")
    nw("--apply", red)
    before_cfg, before = cfg(), shot().getpixel(R_C)
    for label, args, want in (
        ("missing file", ["--apply", "/nonexistent/x.png"], 1),
        ("corrupt PNG", ["--apply", corrupt()], 1),
        ("not an image", ["--apply", os.path.join(ROOT, "Makefile")], 1),
        ("no file given", ["--apply"], 2),
        ("unknown option", ["--bogus"], 2),
        ("unknown monitor", ["--apply", red, "--monitor", "NOPE"], 1),
        ("unknown mode", ["--apply", red, "--mode", "weird"], 2),
    ):
        rc, _, err = nw(*args)
        check(rc == want and err.strip() != "", f"{label}: exit {rc} (expected {want}) with a message")
    check(cfg() == before_cfg, "settings file unchanged after all failures")
    check(near(shot().getpixel(R_C), before), "wallpaper unchanged after all failures")

    print("\n[9] slideshow: broken image is skipped, never saved before it draws")
    slides = os.path.join(tmp, "slides"); os.makedirs(slides)
    shutil.copy(green, os.path.join(slides, "a.png"))
    shutil.copy(corrupt(), os.path.join(slides, "b.png"))
    shutil.copy(yellow, os.path.join(slides, "c.png"))
    nw("--apply", os.path.join(slides, "a.png"))
    set_folders(slides)
    rc, _, err = nw("--next")
    s = shot()
    check(rc == 0 and near(s.getpixel(R_C), YELLOW), f"--next skips corrupt b.png and shows c.png {err.strip()}")
    check("b.png" not in cfg() and re.search(r"^wp0=.*c\.png$", cfg(), re.M) is not None,
          "settings never contained the broken image")
    rc, _, _ = nw("--next")
    check(rc == 0 and near(shot().getpixel(R_C), GREEN), "wraps around to a.png")

    only = os.path.join(tmp, "slides2"); os.makedirs(only)
    shutil.copy(green, os.path.join(only, "a.png"))
    shutil.copy(corrupt(), os.path.join(only, "b.png"))
    nw("--apply", os.path.join(only, "a.png"))
    set_folders(only)
    before_cfg = cfg()
    rc, _, err = nw("--next")
    check(rc == 1 and err.strip() != "", "only a broken candidate left: exit 1 with a message")
    check(cfg() == before_cfg and near(shot().getpixel(R_C), GREEN), "settings and screen unchanged")

    print("\n[10] a deleted per-monitor image falls back to the default")
    set_folders(slides)
    nw("--apply", red)
    ov = os.path.join(tmp, "override.png"); shutil.copy(blue, ov)
    nw("--apply", ov, "--monitor", "R")
    check(near(shot().getpixel(R_C), BLUE), "override applied")
    os.remove(ov)
    rc, _, err = nw("--restore")
    s = shot()
    check(rc == 1 and "default wallpaper" in err, "--restore reports the problem (exit 1)")
    check(near(s.getpixel(R_C), RED) and near(s.getpixel(L_C), RED), "R shows the default instead of failing")
    rc, _, err = nw("--next")
    s = shot()
    check(rc == 0 and near(s.getpixel(R_C), s.getpixel(L_C)) and not near(s.getpixel(L_C), RED),
          f"slideshow keeps working with a broken override {err.strip()[:80]}")

    print("\n[11] auto-change process: one instance, replaced on next login")
    set_cfg("interval", "1")
    pidfile = os.path.join(run, "nema-wallpaper.pid")
    p1 = subprocess.Popen([BIN, "--restore"], env=env, stderr=subprocess.DEVNULL)
    time.sleep(1.5)
    check(p1.poll() is None and os.path.exists(pidfile) and int(open(pidfile).read()) == p1.pid,
          "resident process running, pid file written")
    p2 = subprocess.Popen([BIN, "--restore"], env=env, stderr=subprocess.DEVNULL)
    time.sleep(1.5)
    check(p1.poll() is not None and p2.poll() is None, "second --restore replaced the first")
    p2.terminate(); p2.wait(5)
    set_cfg("interval", "0")
    nw("--apply", red)                    # clear the deliberately broken override of [10]
    p3 = subprocess.run([BIN, "--restore"], env=env, timeout=30)
    check(p3.returncode == 0, "with auto-change off, --restore exits immediately")


def pix(path, xy):
    return Image.open(path).convert("RGB").getpixel(xy)


def extra_features():
    X = 1920
    red, blue = os.path.join(tmp, "red.png"), os.path.join(tmp, "blue.png")
    palette = [(220, 30, 30), (30, 200, 30), (30, 30, 220), (230, 220, 30), (200, 30, 200), (30, 200, 200)]

    print("\n[13] random order: every image once per round, no immediate repeat")
    layout(*STD)
    shuf = os.path.join(tmp, "shuf"); os.makedirs(shuf)
    for i, c in enumerate(palette):
        Image.new("RGB", (64, 64), c).save(os.path.join(shuf, f"s{i + 1}.png"))
    set_folders(shuf)
    nw("--apply", os.path.join(shuf, "s1.png"))
    check(nw("--shuffle", "on")[0] == 0, "--shuffle on")
    seen = [shot().getpixel(R_C)]
    for _ in range(5):
        rc, _, err = nw("--next")
        seen.append(shot().getpixel(R_C))
        assert rc == 0, err
    check(len({tuple(c) for c in seen}) == 6, "6 consecutive images are all different (one full round)")

    def current():
        m = re.search(r"^wp0=(.*)$", cfg(), re.M)
        return os.path.basename(m.group(1)) if m else None
    bad = 0
    for trial in range(10):               # the first round after switching on must also be complete
        nw("--shuffle", "off"); nw("--apply", os.path.join(shuf, "s1.png")); nw("--shuffle", "on")
        names = [current()]
        for _ in range(5):
            nw("--next"); names.append(current())
        bad += len(set(names)) != 6
    check(bad == 0, "10 fresh rounds in a row: always all 6 different, the one on screen counts as shown")
    rc, _, _ = nw("--next")
    check(rc == 0 and shot().getpixel(R_C) != seen[-1], "a new round never repeats the image just shown")
    check("seen=" in cfg(), "the round is saved, so it survives a restart")
    nw("--shuffle", "off")
    nw("--apply", os.path.join(shuf, "s1.png"))
    order = []
    for _ in range(3):
        nw("--next"); order.append(shot().getpixel(R_C))
    check(all(near(a, b) for a, b in zip(order, palette[1:4])), "sequential order when random is off")

    print("\n[14] previous image")
    nw("--apply", os.path.join(shuf, "s1.png"))
    nw("--apply", os.path.join(shuf, "s4.png"))
    rc, _, _ = nw("--prev")
    check(rc == 0 and near(shot().getpixel(R_C), palette[0]), "--prev after a manual change returns to the earlier image")
    nw("--apply", os.path.join(shuf, "s2.png")); nw("--next"); nw("--next")     # s3, s4
    nw("--prev"); check(near(shot().getpixel(R_C), palette[2]), "--prev walks back one step (s4 -> s3)")
    nw("--prev"); check(near(shot().getpixel(R_C), palette[1]), "and one more (s3 -> s2)")

    print("\n[15] several folders, sub-folders, hidden folders, symlink loops")
    A, B = os.path.join(tmp, "dirA"), os.path.join(tmp, "dirB")
    for d in (A, os.path.join(B, "sub"), os.path.join(B, ".hid")):
        os.makedirs(d)
    cols = {"a1": (220, 30, 30), "b1": (30, 200, 30), "c1": (30, 30, 220), "d1": (230, 220, 30)}
    for name, path in (("a1", A), ("b1", B), ("c1", os.path.join(B, "sub")), ("d1", os.path.join(B, ".hid"))):
        Image.new("RGB", (64, 64), cols[name]).save(os.path.join(path, name + ".png"))
    os.symlink(B, os.path.join(B, "loop"))
    set_folders(A)
    check(nw("--add-folder", B)[0] == 0, "--add-folder")
    check(nw("--add-folder", B)[0] == 1, "adding the same folder twice is refused")
    check(nw("--add-folder", "/nonexistent-dir")[0] == 1, "a missing folder is refused")
    rc, out, _ = nw("--folders")
    check(out.split() == [A, B], "--folders lists both")
    nw("--apply", os.path.join(A, "a1.png")); nw("--recursive", "off")
    got = set()
    for _ in range(4):
        nw("--next"); got.add(tuple(shot().getpixel(R_C)))
    check(got == {cols["a1"], cols["b1"]}, "without sub-folders only a1 and b1 are used")
    nw("--recursive", "on")
    got = set()
    for _ in range(6):
        rc, _, _ = nw("--next"); got.add(tuple(shot().getpixel(R_C)))
    check(got == {cols["a1"], cols["b1"], cols["c1"]}, "with sub-folders c1 joins; hidden folder and symlink loop are skipped")
    check(nw("--remove-folder", B)[0] == 0 and nw("--remove-folder", A)[0] == 1, "removing works, the last folder cannot be removed")
    nw("--recursive", "off")

    print("\n[16] background colour, solid wallpaper, span across screens")
    layout(*STD)
    q = quad()
    check(nw("--color", "zzz")[0] == 2, "invalid colour rejected (exit 2)")
    check(nw("--color", "#00ff00")[0] == 0, "--color #00ff00")
    nw("--apply", red)
    nw("--apply", q, "--monitor", "R", "--mode", "fit")
    s = shot()
    check(near(s.getpixel((X + 10, 700)), (0, 255, 0), 2), "fit: the bars use the background colour")
    check(near(s.getpixel((4800, 700)), (0, 255, 0), 2), "area outside the monitors uses it too")
    nw("--color", "#000")
    check(nw("--solid", "#ff00ff")[0] == 0, "--solid #ff00ff")
    s = shot()
    check(near(s.getpixel(L_C), (255, 0, 255), 2) and near(s.getpixel(R_C), (255, 0, 255), 2), "colour-only wallpaper on all screens")
    nw("--solid", "off")
    check(near(shot().getpixel(L_C), RED), "--solid off brings the images back")
    nw("--color", "#000000")

    check(nw("--apply", q, "--mode", "span", "--monitor", "R")[0] == 2, "span with --monitor is refused")
    rc, _, err = nw("--apply", q, "--mode", "span")
    s = shot()
    check(rc == 0, f"--mode span {err.strip()}")
    check(near(s.getpixel((10, 10)), RED) and near(s.getpixel((4470, 10)), GREEN) and
          near(s.getpixel((10, 1070)), BLUE) and near(s.getpixel((4470, 1430)), YELLOW), "one image across both monitors: the four corners")
    check(near(s.getpixel((1915, 10)), RED) and near(s.getpixel((1925, 10)), RED), "no seam where the monitors meet (it is ONE picture)")
    nw("--apply", blue, "--monitor", "R")
    s = shot()
    check(near(s.getpixel(R_C), BLUE) and near(s.getpixel((10, 10)), RED) and near(s.getpixel((1915, 10)), RED),
          "a monitor with its own wallpaper leaves the span alone")
    nw("--apply", red)


def backends_test():
    print("\n[17] desktop-environment backends (fake commands, real GSettings)")
    layout(*STD)
    red, blue = os.path.join(tmp, "red.png"), os.path.join(tmp, "blue.png")
    nw("--apply", red)
    nw("--apply", blue, "--monitor", "R")

    binp = os.path.join(tmp, "bin"); os.makedirs(binp, exist_ok=True)
    log = os.path.join(tmp, "calls.log")
    open(log, "w").close()
    xfprops = os.path.join(tmp, "xfprops.txt")
    open(xfprops, "w").write("/backdrop/screen0/monitorL/workspace0/last-image\n"
                             "/backdrop/screen0/monitorR/workspace0/last-image\n/other/prop\n")

    def fake(name, body=None):
        p = os.path.join(binp, name)
        open(p, "w").write("#!/bin/sh\n" + (body or f'echo "{name} $*" >> "{log}"\n'))
        os.chmod(p, 0o755)

    for n in ("plasma-apply-wallpaperimage", "pcmanfm", "pcmanfm-qt", "swaymsg"):
        fake(n)
    fake("xfconf-query", f'echo "xfconf-query $*" >> "{log}"\n[ "$3" = "-l" ] && cat "{xfprops}"\nexit 0\n')
    cache = os.path.join(tmp, "cache")
    E = {"PATH": binp + ":" + os.environ["PATH"], "XDG_CACHE_HOME": cache}
    global DEFAULT_EXTRA
    DEFAULT_EXTRA = dict(E)       # every call in this section sees the fake tools

    def calls():
        t = open(log).read(); open(log, "w").close(); return t.splitlines()

    rc, _, err = nw("--backend", "kde", extra=E)
    check(rc == 0 and calls() == [f"plasma-apply-wallpaperimage {red}"], f"kde: plasma-apply-wallpaperimage gets the default image {err.strip()}")
    nw("--backend", "lxqt", extra=E)
    check(calls() == [f"pcmanfm-qt --set-wallpaper {red} --wallpaper-mode zoom"], "lxqt: pcmanfm-qt, mode fill -> zoom")
    nw("--apply", red, "--mode", "fit")
    nw("--backend", "lxde", extra=E)
    check(calls()[-1] == f"pcmanfm --set-wallpaper {red} --wallpaper-mode fit", "lxde: pcmanfm, mode fit")
    nw("--backend", "sway", extra=E)
    check(calls()[-1] == f"swaymsg output * bg {red} fit #000000", "sway: swaymsg output * bg FILE MODE COLOUR")
    nw("--apply", red, "--mode", "fill")

    outlog = os.path.join(tmp, "custom.log"); open(outlog, "w").close()
    nw("--custom-command", f'printf "%s|%s|%s|%s\\n" %f %u %m %c >> "{outlog}"')
    rc, _, err = nw("--backend", "custom", extra=E)
    line = open(outlog).read().strip()
    check(rc == 0 and line == f"{red}|file://{red}|fill|#000000", f"custom: %f %u %m %c expanded and quoted ({line[:60]})")

    nw("--apply", red); nw("--apply", blue, "--monitor", "R")          # the earlier tests reset it
    calls()                                                            # forget the calls so far
    rc, _, err = nw("--backend", "xfce", extra=E)
    c = calls()
    pngs = sorted(glob.glob(os.path.join(cache, "nema-wallpaper", "wallpaper-*.png")))
    check(rc == 0 and len(c) == 5 and c[0].endswith("-l"), f"xfce: lists properties, then sets each monitor {err.strip()}")
    check(len(pngs) == 1 and f"-p /backdrop/screen0/monitorL/workspace0/last-image -n -t string -s {pngs[0]}" in c[1], "xfce: sets last-image to the composed picture")
    check("/backdrop/screen0/monitorR/workspace0/image-style -n -t int -s 6" in c[4], "xfce: image-style 6 (spanned)")
    if pngs:
        im = Image.open(pngs[0]).convert("RGB")
        check(im.size == (4480, 1440) and near(im.getpixel(L_C), RED) and near(im.getpixel(R_C), BLUE) and im.getpixel((300, 1300)) == BLACK,
              "composed picture = the real layout (L red, R blue, empty area black)")

    rc, _, err = nw("--backend", "kde", extra=dict(E, PATH=binp.replace("bin", "nothing") + ":/usr/bin"))
    check(rc == 1 and "is it installed" in err, "missing tool: exit 1 with a clear message")
    nw("--backend", "x11-root", extra=E)
    fake("plasma-apply-wallpaperimage", 'echo boom >&2; exit 3\n')
    before = cfg()
    rc, _, err = nw("--backend", "kde", extra=E)
    check(rc == 1 and "boom" in err and cfg() == before, "failing tool: exit 1, its message shown, settings rolled back")
    check(near(shot().getpixel(R_C), BLUE), "and the x11 wallpaper is still there")
    check(nw("--backend", "nonsense")[0] == 2, "unknown backend name: exit 2")
    fake("plasma-apply-wallpaperimage")

    # --- GSettings backends with real schemas (keyfile backend)
    sch = os.path.join(tmp, "schemas"); os.makedirs(sch, exist_ok=True)
    enums = """<enum id="nema.test.PictureOptions"><value nick="none" value="0"/><value nick="wallpaper" value="1"/><value nick="centered" value="2"/>
<value nick="scaled" value="3"/><value nick="stretched" value="4"/><value nick="zoom" value="5"/><value nick="spanned" value="6"/></enum>
<enum id="nema.test.Shading"><value nick="solid" value="0"/><value nick="horizontal" value="1"/></enum>"""
    def keys(extra=""):
        return ("""<key name="picture-options" enum="nema.test.PictureOptions"><default>'zoom'</default></key>
<key name="primary-color" type="s"><default>'#000000'</default></key>
<key name="color-shading-type" enum="nema.test.Shading"><default>'solid'</default></key>""" + extra)
    xml = f"""<schemalist>{enums}
<schema id="org.gnome.desktop.background" path="/org/gnome/desktop/background/">
<key name="picture-uri" type="s"><default>''</default></key><key name="picture-uri-dark" type="s"><default>''</default></key>{keys()}</schema>
<schema id="org.cinnamon.desktop.background" path="/org/cinnamon/desktop/background/">
<key name="picture-uri" type="s"><default>''</default></key>{keys()}</schema>
<schema id="org.cinnamon.desktop.background.slideshow" path="/org/cinnamon/desktop/background/slideshow/">
<key name="slideshow-enabled" type="b"><default>true</default></key></schema>
<schema id="org.mate.background" path="/org/mate/desktop/background/">
<key name="picture-filename" type="s"><default>''</default></key><key name="draw-background" type="b"><default>false</default></key>{keys()}</schema>
</schemalist>"""
    open(os.path.join(sch, "nema.test.gschema.xml"), "w").write(xml)
    r = subprocess.run(["glib-compile-schemas", sch], capture_output=True, text=True)
    if r.returncode:
        print("  SKIP  GSettings tests:", r.stderr.strip()[:100]); return
    G = dict(E, GSETTINGS_SCHEMA_DIR=sch, GSETTINGS_BACKEND="keyfile")

    def gget(schema, key):
        r = subprocess.run(["gsettings", "get", schema, key], env=dict(env, **G), capture_output=True, text=True)
        return r.stdout.strip().strip("'")

    nw("--color", "#123456")
    rc, _, err = nw("--backend", "gnome", extra=G)
    uri = gget("org.gnome.desktop.background", "picture-uri")
    f = uri.replace("file://", "")
    check(rc == 0 and uri.startswith("file://") and os.path.exists(f), f"gnome: picture-uri points to the composed picture {err.strip()}")
    check(gget("org.gnome.desktop.background", "picture-options") == "spanned", "gnome: picture-options = spanned")
    check(gget("org.gnome.desktop.background", "picture-uri-dark") == uri, "gnome: dark-style URI set too")
    check(gget("org.gnome.desktop.background", "primary-color") == "#123456", "gnome: primary-color = background colour")
    if os.path.exists(f):
        check(near(pix(f, L_C), RED) and near(pix(f, R_C), BLUE), "gnome: the picture shows L red and R blue")
    nw("--apply", red, extra=G)
    uri2 = gget("org.gnome.desktop.background", "picture-uri")
    check(uri2 != uri, "a changed wallpaper gets a NEW file name (GNOME ignores same-URI changes)")
    check(len(glob.glob(os.path.join(cache, "nema-wallpaper", "wallpaper-*.png"))) == 1, "old composed pictures are deleted")

    nw("--backend", "cinnamon", extra=G)
    check(gget("org.cinnamon.desktop.background", "picture-options") == "spanned" and
          gget("org.cinnamon.desktop.background", "picture-uri").startswith("file://"), "cinnamon: keys set")
    check(gget("org.cinnamon.desktop.background.slideshow", "slideshow-enabled") == "false", "cinnamon: its own slideshow is switched off")
    nw("--backend", "mate", extra=G)
    mf = gget("org.mate.background", "picture-filename")
    check(os.path.isabs(mf) and os.path.exists(mf) and gget("org.mate.background", "draw-background") == "true", "mate: picture-filename (a path) and draw-background")
    os.makedirs(os.path.join(tmp, "empty-schemas"), exist_ok=True)
    rc, _, err = nw("--backend", "cinnamon", extra=dict(G, GSETTINGS_SCHEMA_DIR=os.path.join(tmp, "empty-schemas")))
    check(rc == 1 and "schema" in err and "not installed" in err, "schema not installed: clear error, exit 1")
    # the REAL org.gnome.desktop.background schema of this machine (gsettings-desktop-schemas), if present
    real = subprocess.run(["gsettings", "list-keys", "org.gnome.desktop.background"], env=dict(env, GSETTINGS_BACKEND="keyfile"),
                          capture_output=True, text=True)
    if real.returncode == 0 and "picture-options" in real.stdout:
        R = dict(E, GSETTINGS_BACKEND="keyfile")
        R.pop("GSETTINGS_SCHEMA_DIR", None)
        rc, _, err = nw("--backend", "gnome", extra=R)
        g = lambda k: subprocess.run(["gsettings", "get", "org.gnome.desktop.background", k], env=dict(env, **R),
                                     capture_output=True, text=True).stdout.strip().strip("'")
        check(rc == 0 and g("picture-options") == "spanned" and g("picture-uri").startswith("file://"),
              f"the real GNOME schema accepts our keys and values {err.strip()[:80]}")
    else:
        print("  SKIP  real GNOME schema not installed on this machine")

    print("\n[18] automatic detection")
    nw("--backend", "auto", extra=G)
    cases = (({"XDG_CURRENT_DESKTOP": "X-Cinnamon"}, "cinnamon"), ({"XDG_CURRENT_DESKTOP": "KDE"}, "kde"),
             ({"XDG_CURRENT_DESKTOP": "XFCE"}, "xfce"), ({"XDG_CURRENT_DESKTOP": "Budgie:GNOME"}, "gnome"),
             ({"XDG_CURRENT_DESKTOP": "LXQt"}, "lxqt"), ({"XDG_CURRENT_DESKTOP": "MATE"}, "mate"),
             ({"DESKTOP_SESSION": "plasma"}, "kde"), ({"XDG_CURRENT_DESKTOP": "ICEWM"}, "x11-root"), ({}, "x11-root"))
    clean = {"XDG_CURRENT_DESKTOP": "", "DESKTOP_SESSION": "", "NEMA_PROC_DIR": os.path.join(tmp, "emptyproc")}
    os.makedirs(clean["NEMA_PROC_DIR"], exist_ok=True)
    for ev, want in cases:
        rc, out, _ = nw("--detect", extra=dict(clean, **ev))
        check(out.split("\t")[0] == want, f"{ev or 'no desktop variables'} -> {want}")
    # a RUNNING desktop shell wins over the variables: IceWM + "pcmanfm --desktop"
    fp = os.path.join(tmp, "fakeproc"); os.makedirs(os.path.join(fp, "4242"), exist_ok=True)
    open(os.path.join(fp, "4242", "comm"), "w").write("pcmanfm\n")
    open(os.path.join(fp, "4242", "cmdline"), "wb").write(b"pcmanfm\x00--desktop\x00--profile\x00LXDE\x00")
    rc, out, _ = nw("--detect", extra=dict(clean, NEMA_PROC_DIR=fp, XDG_CURRENT_DESKTOP="ICEWM"))
    check(out.split("\t")[0] == "lxde", "IceWM + 'pcmanfm --desktop' running -> lxde (it would paint over the root window)")
    open(os.path.join(fp, "4242", "cmdline"), "wb").write(b"pcmanfm\x00/home\x00")
    rc, out, _ = nw("--detect", extra=dict(clean, NEMA_PROC_DIR=fp))
    check(out.split("\t")[0] == "x11-root", "pcmanfm as a plain file manager does not count")
    rc, out, err = nw("--detect", extra=dict(clean, WAYLAND_DISPLAY="wayland-1"))
    check(rc == 1 and "custom_command" in err, "unknown Wayland desktop: exit 1 and a pointer to the custom backend")
    rc, out, _ = nw("--list-backends", extra=dict(clean, XDG_CURRENT_DESKTOP="KDE"))
    check("* kde" in out and "  custom" in out, "--list-backends marks the active one")
    # automatic mode really applies through the detected backend
    open(log, "w").close()
    rc, _, err = nw("--restore", extra=dict(E, XDG_CURRENT_DESKTOP="KDE", NEMA_PROC_DIR=clean["NEMA_PROC_DIR"], DESKTOP_SESSION=""))
    check(rc == 0 and calls() == [f"plasma-apply-wallpaperimage {red}"], f"--restore under KDE uses plasma-apply-wallpaperimage {err.strip()}")
    nw("--backend", "x11-root")
    DEFAULT_EXTRA = {}


def icewm_test():
    print("\n[19] IceWM integration script (menu + startup)")
    script = os.path.join(ROOT, "packaging", "icewm-integrate.sh")
    base = os.path.join(tmp, "iw"); shutil.rmtree(base, ignore_errors=True); os.makedirs(base)
    sysd = os.path.join(base, "sys", "icewm"); os.makedirs(sysd)
    sysmenu = "prog xterm xterm xterm\nseparator\nmenuprog \"Desktop Apps\" folder icewm-menu-fdo\n"
    open(os.path.join(sysd, "menu"), "w").write(sysmenu)

    def run(home, *args, **extra):
        e = {"PATH": os.environ["PATH"], "HOME": home, "NEMA_ICEWM_SYSTEM_DIRS": sysd, **extra}
        r = subprocess.run(["sh", script, *args], env=e, capture_output=True, text=True)
        return r.returncode, r.stdout + r.stderr

    def fresh(name):
        h = os.path.join(base, name); os.makedirs(h); return h

    ML = 'prog "Change Desktop Background" preferences-desktop-wallpaper nema-wallpaper'
    # --- startup
    h = fresh("h1")
    rc, out = run(h, "install", "startup")
    f = os.path.join(h, ".icewm", "startup")
    check(rc == 0 and open(f).read().strip() == "nema-wallpaper --restore &" and os.access(f, os.X_OK), "startup: file created, executable")
    rc, out = run(h, "install", "startup")
    check(open(f).read().count("--restore") == 1 and "already" in out, "startup: second install changes nothing")
    open(f, "w").write("#!/bin/sh\nxterm &")          # no final newline
    os.chmod(f, 0o750)
    run(h, "install", "startup"); run(h, "install", "startup")
    check(open(f).read() == "#!/bin/sh\nxterm &\nnema-wallpaper --restore &\n", "startup: appended after a file without final newline")
    rc, out = run(h, "uninstall", "startup")
    check(open(f).read() == "#!/bin/sh\nxterm &\n" and (os.stat(f).st_mode & 0o777) == 0o750, "startup: only our line removed, permissions kept")
    h = fresh("h2"); os.makedirs(os.path.join(h, ".config", "icewm"))
    run(h, "install", "startup")
    check(os.path.exists(os.path.join(h, ".config", "icewm", "startup")) and not os.path.exists(os.path.join(h, ".icewm")),
          "startup: uses ~/.config/icewm when that is where the user keeps IceWM's files")
    h = fresh("h3")
    run(h, "install", "startup", ICEWM_PRIVCFG=os.path.join(h, "priv"))
    check(os.path.exists(os.path.join(h, "priv", "startup")), "startup: honours ICEWM_PRIVCFG")

    # --- menu with no user menu: start from a copy of the system menu
    h = fresh("h4")
    rc, out = run(h, "install", "menu")
    f = os.path.join(h, ".icewm", "menu")
    body = open(f).read() if os.path.exists(f) else ""
    check(rc == 0 and ML in body and body.endswith(sysmenu), "menu: new user menu = our entry + a full copy of the system menu")
    check(run(h, "install", "menu")[0] == 0 and open(f).read().count(ML) == 1, "menu: installing twice adds one entry")
    rc, out = run(h, "uninstall", "menu")
    check(not os.path.exists(f), "menu: uninstall deletes the copy, so the system menu is used again")
    # --- the user later edited the copy: keep it, remove only our lines
    run(h, "install", "menu")
    open(f, "a").write("prog gimp gimp gimp\n")
    run(h, "uninstall", "menu")
    check(os.path.exists(f) and open(f).read() == sysmenu + "prog gimp gimp gimp\n", "menu: an edited copy is kept, only our lines removed")
    # --- existing user menu: restore it byte for byte
    h = fresh("h5"); os.makedirs(os.path.join(h, ".icewm"))
    f = os.path.join(h, ".icewm", "menu")
    mine = "# my menu\nprog firefox firefox firefox\nseparator\n"
    open(f, "w").write(mine); os.chmod(f, 0o640)
    run(h, "install", "menu")
    now = open(f).read()
    check(ML in now and "firefox" in now and now.endswith(mine), "menu: entry added to the user's own menu, nothing lost")
    run(h, "uninstall", "menu")
    check(open(f).read() == mine and (os.stat(f).st_mode & 0o777) == 0o640, "menu: uninstall gives back the original menu exactly")
    # --- no system menu at all: refuse to create a menu that would hide everything
    h = fresh("h6")
    rc, out = run(h, "install", "menu", NEMA_ICEWM_SYSTEM_DIRS=os.path.join(base, "nothing"))
    check(rc == 1 and not os.path.exists(os.path.join(h, ".icewm", "menu")) and "hide" in out, "menu: no system menu to copy -> refuses, creates nothing")
    check(run(h, "frobnicate")[0] == 2, "usage error: exit 2")
    # --- everything together
    h = fresh("h7")
    run(h, "install", "all")
    check(os.path.exists(os.path.join(h, ".icewm", "startup")) and os.path.exists(os.path.join(h, ".icewm", "menu")), "install all: startup and menu")
    run(h, "uninstall", "all")
    check(not os.path.exists(os.path.join(h, ".icewm", "menu")) and "--restore" not in open(os.path.join(h, ".icewm", "startup")).read(),
          "uninstall all: both gone")


def formats():
    print("\n[12] other image formats through the real gdk-pixbuf")
    for ext, fmt in (("jpg", "JPEG"), ("bmp", "BMP")):
        p = os.path.join(tmp, f"fmt.{ext}")
        Image.new("RGB", (64, 64), BLUE).save(p, fmt)
        rc, _, err = nw("--apply", p)
        check(rc == 0 and near(shot().getpixel(R_C), BLUE, 12), f".{ext} applied {err.strip()[:60]}")


if __name__ == "__main__":
    try:
        build()
        main()
        extra_features()
        backends_test()
        icewm_test()
        if REAL_PIXBUF:
            formats()
    finally:
        try:
            if monctl:
                monctl.stdin.write("quit\n"); monctl.stdin.flush(); monctl.wait(3)
        except Exception:
            pass
        if xvfb:
            xvfb.terminate()
            try:
                xvfb.wait(5)
            except Exception:
                xvfb.kill()
        shutil.rmtree(tmp, ignore_errors=True)
    print(f"\n{passed} passed, {failed} failed")
    sys.exit(1 if failed else 0)
