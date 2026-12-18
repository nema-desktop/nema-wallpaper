# Nema Wallpaper 1.0

Wallpaper manager: GTK3 + X11 + RandR + cairo. No network access, no ads, no resident process
unless you switch on the automatic slideshow. Built for IceWM, but it hands the wallpaper to
whatever desktop is running (see "Desktop environments").

## Build and install

    sudo apt install build-essential pkg-config libgtk-3-dev libx11-dev libxrandr-dev webp-pixbuf-loader
    make
    sudo make install              # binary, menu entry, XDG autostart entry
    make install-icewm             # as your normal user: startup line + "Change Desktop Background"
                                   # in IceWM's menu (the desktop right-click menu). Safe to repeat.
    sudo make uninstall            # removes all of it, including the IceWM startup line and menu entry

`make install-icewm` never hides your existing menu: IceWM reads only the first menu file it finds, so
when you have no user menu yet the script starts from a COPY of the system menu, and `uninstall`
deletes that copy again if you did not edit it. Without `make`:
`sh /usr/share/nema-wallpaper/icewm-integrate.sh install all`.

## Arch / Nema package

    PKGBUILD                          LOCAL build of this folder: `makepkg -si` (no GitHub needed)
    packaging/arch/release/PKGBUILD   builds the tagged GitHub release (tag v1.0, then run `updpkgsums`)
    packaging/arch/git/PKGBUILD       builds the latest commit:  cd packaging/arch/git && makepkg -si

Set the maintainer line and the licence in the PKGBUILDs first (the repository is https://github.com/nema-desktop/nema-wallpaper). The repository root
must contain the files of this folder. `makepkg` runs `make test`; use `--nocheck` to skip it.
`.github/workflows/ci.yml` builds and tests every push inside an Arch container.

## Features

* images: PNG, JPG, WEBP, BMP; thumbnails; large preview; refresh; open folder
* modes: fill, fit, stretch, center, tile, **span** (one picture across all screens)
* several **folders**, optional **sub-folders**, hidden folders skipped, no symlink loops
* **random order** (every image once per round, survives restarts), **previous** / next
* **background colour** (bars, gaps) and **colour-only** wallpaper
* per-monitor wallpapers, bound to the display itself (connector + EDID), not to its position
* favourites, recent, remove-from-list (the file stays on disk)
* automatic change every N minutes; Arabic / English; light / dark; keyboard shortcuts

## Command line

    nema-wallpaper                          open the window
    nema-wallpaper --restore                re-apply the saved wallpaper (resident only if auto-change is on)
    nema-wallpaper --next | --prev          next / previous image
    nema-wallpaper --apply FILE [--monitor NAME|N] [--mode fill|fit|stretch|center|tile|span]
    nema-wallpaper --color #RRGGBB          nema-wallpaper --solid #RRGGBB|on|off
    nema-wallpaper --shuffle on|off         nema-wallpaper --recursive on|off
    nema-wallpaper --add-folder DIR | --remove-folder DIR | --folders
    nema-wallpaper --backend auto|NAME      nema-wallpaper --custom-command 'CMD'
    nema-wallpaper --detect | --list-backends | --list-monitors

Exit codes: 0 ok, 1 failed (nothing was changed or saved), 2 bad usage.

## Desktop environments

Painting the X11 root window only works when nothing else owns the desktop. Other desktops draw their
own background, so the wallpaper is handed to them through THEIR setting. `--detect` shows the choice;
`backend=` in `~/.config/nema-wallpaper/config.ini` (or `--backend`) overrides it.

| backend    | desktops                                  | how                                    | per-monitor / modes / colour |
|------------|-------------------------------------------|----------------------------------------|------------------------------|
| x11-root   | IceWM, i3, openbox, fluxbox, bspwm, ...   | paints the root window                 | all                          |
| gnome      | GNOME, Budgie, Pantheon, Unity            | GSettings `org.gnome.desktop.background` | all (composed picture, "spanned") |
| cinnamon   | Cinnamon                                  | GSettings `org.cinnamon.desktop.background` | all (composed)            |
| mate       | MATE                                      | GSettings `org.mate.background`        | all (composed)               |
| xfce       | Xfce                                      | `xfconf-query` (xfce4-desktop)         | all (composed)               |
| kde        | KDE Plasma                                | `plasma-apply-wallpaperimage`          | default image only           |
| lxqt, lxde | LXQt, LXDE                                | `pcmanfm-qt` / `pcmanfm --set-wallpaper` | default image + mode       |
| sway       | sway and compatible                       | `swaymsg output * bg ...`              | default image + mode + colour |
| custom     | **anything else, today or later**         | your own command                       | whatever your command does   |

"Composed" = the program draws the whole multi-monitor layout (per-monitor wallpapers, modes, colour) into
ONE picture and the desktop shows it spanned, so the result matches the x11-root backend.

Detection order: a running desktop shell of your user (`gnome-shell`, `plasmashell`, `xfdesktop`,
`pcmanfm --desktop` ... this also catches IceWM + pcmanfm), then `XDG_CURRENT_DESKTOP` / `DESKTOP_SESSION`,
then plain X11. A Wayland session with no known backend is reported instead of silently painting an
invisible XWayland root window.

### A desktop that has no backend (yet): `custom`

    nema-wallpaper --custom-command 'my-desktop-set-wallpaper --image %f --mode %m'
    nema-wallpaper --backend custom

`%f` file (quoted) `%u` file:// URI `%m` mode (fill fit stretch center tile span) `%c` colour `%%` percent.
The command runs through `/bin/sh -c` every time the wallpaper changes, including `--restore` at login.

## Multi-monitor

Monitors come from RandR 1.5 (physical pixels, mirrored outputs merged). Each is identified by
`<connector>|<EDID hash>`, so wallpapers survive re-ordering, re-arranging and moving a display to another
port. Compare `nema-wallpaper --list-monitors` with `xrandr --listmonitors` on your machine.

## Tests

    make test-unit    # monitor identity logic, plain C
    make test-e2e     # real X server (Xvfb) with virtual RandR monitors, checks real pixels

The e2e test builds the real source with `-DNEMA_CORE_ONLY` (everything except the GTK window) and covers
folders, shuffle, previous, colours, span, every backend (GSettings backends against real schemas in a
keyfile store, the others against fake commands), detection, and the IceWM script.
Needs: Xvfb, ImageMagick `import`, python3-pil, glib-compile-schemas. Missing gdk-pixbuf / libxrandr
headers are replaced by the doubles in `tests/shim` (PNG only).

## Fitting it to your session

    sh packaging/nema-info.sh > nema-info.txt     # run inside the graphical session; read it, then share it

It prints the session variables, which desktop shell/panel processes run, how the session starts, whether
IceWM has its own background set, the monitors, and what `nema-wallpaper --detect` decides.
