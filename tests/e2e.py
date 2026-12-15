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


def nw(*args):
    r = subprocess.run([BIN, *args], env=env, capture_output=True, text=True, timeout=60)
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
    set_cfg("folder", slides)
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
    set_cfg("folder", only)
    before_cfg = cfg()
    rc, _, err = nw("--next")
    check(rc == 1 and err.strip() != "", "only a broken candidate left: exit 1 with a message")
    check(cfg() == before_cfg and near(shot().getpixel(R_C), GREEN), "settings and screen unchanged")

    print("\n[10] a deleted per-monitor image falls back to the default")
    set_cfg("folder", slides)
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
