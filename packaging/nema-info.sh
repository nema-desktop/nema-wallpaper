#!/bin/sh
# Collects what is needed to make Nema Wallpaper fit the Nema session.
# It only READS and prints; nothing is sent anywhere. Read the result before you share it.
#
#     sh nema-info.sh > nema-info.txt
#
# Run it INSIDE the Nema graphical session (a terminal in Nema), not over ssh.

sect() { printf '\n== %s ==\n' "$1"; }
have() { command -v "$1" >/dev/null 2>&1; }

sect "session variables"
for v in XDG_CURRENT_DESKTOP DESKTOP_SESSION XDG_SESSION_TYPE GDMSESSION WAYLAND_DISPLAY DISPLAY; do
    printf '%s=%s\n' "$v" "$(printenv "$v")"
done

sect "system"
grep -E '^(PRETTY_NAME|ID|ID_LIKE)=' /etc/os-release 2>/dev/null
have icewm && icewm --version 2>&1 | head -n1

sect "processes of this user that could paint or manage the desktop (names only)"
ps -u "$(id -u)" -o comm= 2>/dev/null | sort -u |
    grep -i -E 'icewm|nema|pcmanfm|desktop|panel|nemo|nautilus|caja|thunar|spacefm|xfdesktop|plasma|gnome-shell|sway|picom|compton|xcompmgr|feh|nitrogen|hsetroot|xwallpaper|swaybg|conky'

sect "IceWM: is a background image set in its preferences?"
grep -s -H -E '^[# ]*DesktopBackground' "$HOME/.icewm/preferences" "$HOME/.config/icewm/preferences" \
    /usr/share/icewm/preferences /etc/icewm/preferences /etc/X11/icewm/preferences 2>/dev/null

sect "how the session starts (first 60 lines of each file that exists)"
for f in "$HOME/.icewm/startup" "$HOME/.config/icewm/startup" "$HOME/.xinitrc" "$HOME/.xprofile" "$HOME/.xsession"; do
    [ -f "$f" ] && { echo "--- $f"; head -n 60 "$f"; }
done

sect "autostart entries (names only)"
ls "$HOME/.config/autostart" /etc/xdg/autostart 2>/dev/null

sect "root window background (X11)"
have xprop && xprop -root 2>/dev/null | grep -E '_XROOTPMAP_ID|ESETROOT_PMAP_ID'

sect "monitors"
have xrandr && xrandr --listmonitors 2>&1

sect "other wallpaper tools installed"
for t in feh nitrogen hsetroot xwallpaper pcmanfm pcmanfm-qt xfdesktop swaybg; do have "$t" && command -v "$t"; done

sect "nema-wallpaper"
if have nema-wallpaper; then
    nema-wallpaper --detect 2>&1
    nema-wallpaper --list-backends 2>&1
    nema-wallpaper --list-monitors 2>&1
else
    echo "nema-wallpaper is not installed"
fi
echo
