# Nema Wallpaper 1.0

Wallpaper manager for IceWM. GTK3 + X11 + RandR + cairo. No network access.

## Build and install

    sudo apt install build-essential pkg-config libgtk-3-dev libx11-dev libxrandr-dev webp-pixbuf-loader
    make
    sudo make install            # binary, menu entry, XDG autostart entry
    make install-user-startup    # as your normal user: adds a line to ~/.icewm/startup if your
                                 # session ignores XDG autostart (running both is harmless)

    sudo make uninstall          # removes everything above, including the ~/.icewm/startup line

## Arch / Nema package

    packaging/arch/release/PKGBUILD   builds the tagged GitHub release (tag v1.0, then run `updpkgsums`)
    packaging/arch/git/PKGBUILD       builds the latest commit from GitHub:  cd packaging/arch/git && makepkg -si

Before publishing replace `YOUR_GITHUB_USER` (url), the maintainer line and the licence in both files.
The repository root must contain the files of this folder (Makefile, nema-wallpaper.c, ...).
`makepkg` runs `make test` (needs xorg-server-xvfb, imagemagick, python-pillow); use `--nocheck` to skip it.
`.github/workflows/ci.yml` builds and tests every push inside an Arch container.

## Command line

    nema-wallpaper                         open the window
    nema-wallpaper --restore               re-apply the saved wallpaper (stays resident only if auto-change is on)
    nema-wallpaper --next                  next valid image of the folder
    nema-wallpaper --apply FILE [--monitor NAME|N] [--mode fill|fit|stretch|center|tile]
    nema-wallpaper --list-monitors         names, geometry, EDID hash, wallpaper per monitor

Exit codes: 0 ok, 1 failed (nothing was changed or saved), 2 bad usage.

## Multi-monitor

Monitors come from RandR 1.5 (physical pixels, mirrored outputs merged). Each one is identified by
`<connector name>|<EDID hash>`, so wallpapers survive re-ordering, re-arranging, and moving a display
to another port. Run `nema-wallpaper --list-monitors` on a real machine and compare with `xrandr --listmonitors`.

## Tests

    make test-unit    # identity/matching logic, plain C
    make test-e2e     # real X server (Xvfb) with virtual RandR monitors, checks real pixels

The e2e test builds the real source with `-DNEMA_CORE_ONLY` (everything except the GTK window).
When gdk-pixbuf / libxrandr headers are absent it uses the doubles in `tests/shim` (PNG only).
Needs: Xvfb, ImageMagick `import`, python3-pil.
