#!/bin/sh
# Adds / removes Nema Wallpaper in the IceWM configuration of the CURRENT USER.
#
#   icewm-integrate.sh install   startup|menu|all
#   icewm-integrate.sh uninstall startup|menu|all
#
# startup  adds "nema-wallpaper --restore &" to IceWM's startup file
# menu     adds "Change Desktop Background" to IceWM's menu, i.e. the menu that
#          opens when you right-click the desktop (and the start menu)
#
# IceWM reads ONLY THE FIRST menu file it finds (see icewm-menu(5)):
#     $ICEWM_PRIVCFG/menu  $XDG_CONFIG_HOME/icewm/menu  ~/.icewm/menu  <system menu>
# so a new, nearly empty user menu would hide every other entry. When there is
# no user menu yet, this script therefore starts from a COPY of the system
# menu, and on uninstall deletes that copy again if nothing else was changed.
#
# Test hooks: HOME, XDG_CONFIG_HOME, ICEWM_PRIVCFG, NEMA_ICEWM_SYSTEM_DIRS.
set -u

PROG=nema-wallpaper
STARTUP_LINE="$PROG --restore &"
MENU_LINE='prog "Change Desktop Background" preferences-desktop-wallpaper nema-wallpaper'
TAG="# nema-wallpaper:"

home=${HOME:?HOME is not set}
xdg=${XDG_CONFIG_HOME:-$home/.config}

# user config directories, in IceWM's search order
user_dirs() {
    [ -n "${ICEWM_PRIVCFG:-}" ] && printf '%s\n' "$ICEWM_PRIVCFG"
    printf '%s\n' "$xdg/icewm" "$home/.icewm"
}

# first existing user file called $1
user_file() {
    user_dirs | while IFS= read -r d; do
        if [ -f "$d/$1" ]; then printf '%s\n' "$d/$1"; break; fi
    done
}

# where a NEW user file goes
new_dir() {
    if [ -n "${ICEWM_PRIVCFG:-}" ]; then printf '%s\n' "$ICEWM_PRIVCFG"
    elif [ -d "$xdg/icewm" ]; then printf '%s\n' "$xdg/icewm"
    else printf '%s\n' "$home/.icewm"; fi
}

system_menu() {
    dirs=${NEMA_ICEWM_SYSTEM_DIRS:-"/etc/icewm /etc/X11/icewm /usr/local/etc/icewm /usr/share/icewm /usr/local/share/icewm"}
    for d in $dirs; do
        if [ -f "$d/menu" ]; then printf '%s\n' "$d/menu"; return 0; fi
    done
    return 1
}

# overwrite $2 with the content of $1 (keeps the owner and permissions of $2)
put() { cat "$1" > "$2"; }

# ---------------------------------------------------------------- startup
startup_install() {
    f=$(user_file startup)
    if [ -z "$f" ]; then
        d=$(new_dir); mkdir -p "$d" || exit 1
        f="$d/startup"; : > "$f"; chmod 755 "$f"
    fi
    if grep -qF "$PROG --restore" "$f"; then
        echo "startup: already present in $f"
    else
        [ -s "$f" ] && [ -n "$(tail -c1 "$f")" ] && echo >> "$f"     # file without final newline
        printf '%s\n' "$STARTUP_LINE" >> "$f"
        chmod u+x "$f"
        echo "startup: added to $f"
    fi
}

startup_uninstall() {
    found=0; dl=$(mktemp) || exit 1; user_dirs > "$dl"
    while IFS= read -r d; do
        f="$d/startup"
        if [ -f "$f" ] && grep -qF "$PROG --restore" "$f"; then
            t=$(mktemp) || exit 1
            grep -vF "$PROG --restore" "$f" > "$t"
            put "$t" "$f"; rm -f "$t"
            echo "startup: removed from $f"; found=1
        fi
    done < "$dl"
    rm -f "$dl"
    [ $found = 1 ] || echo "startup: nothing to remove"
}

# ---------------------------------------------------------------- menu
menu_install() {
    f=$(user_file menu)
    if [ -n "$f" ]; then
        if grep -qF "$MENU_LINE" "$f"; then echo "menu: already present in $f"; return 0; fi
        t=$(mktemp) || exit 1
        { printf '%s menu entry\n%s\n' "$TAG" "$MENU_LINE"; cat "$f"; } > "$t"
        put "$t" "$f"; rm -f "$t"
        echo "menu: added to $f"
        return 0
    fi
    src=$(system_menu) || {
        echo "menu: no IceWM menu found to copy. A user menu containing only this entry would hide" >&2
        echo "      all your other menu entries, so nothing was changed. Add this line to your menu yourself:" >&2
        echo "      $MENU_LINE" >&2
        return 1
    }
    d=$(new_dir); mkdir -p "$d" || exit 1
    f="$d/menu"
    { printf '%s created-from=%s\n' "$TAG" "$src"
      printf '%s menu entry\n%s\n' "$TAG" "$MENU_LINE"
      cat "$src"; } > "$f"
    echo "menu: created $f (a copy of $src plus the new entry)"
}

menu_uninstall() {
    found=0; dl=$(mktemp) || exit 1; user_dirs > "$dl"
    while IFS= read -r d; do
        f="$d/menu"
        [ -f "$f" ] || continue
        grep -qF "$TAG" "$f" || grep -qF "$MENU_LINE" "$f" || continue
        src=$(sed -n "s/^$TAG created-from=//p" "$f" | head -n1)
        t=$(mktemp) || exit 1
        grep -vF "$TAG" "$f" | grep -vxF "$MENU_LINE" > "$t"
        if [ -n "$src" ] && [ -f "$src" ] && cmp -s "$t" "$src"; then
            rm -f "$f"                                  # it was only our copy: the system menu is back
            echo "menu: removed $f (the system menu is used again)"
        else
            put "$t" "$f"
            echo "menu: removed the entry from $f"
        fi
        rm -f "$t"; found=1
    done < "$dl"
    rm -f "$dl"
    [ $found = 1 ] || echo "menu: nothing to remove"
}

# ---------------------------------------------------------------- main
action=${1:-}; what=${2:-all}
case "$action:$what" in
    install:startup)   startup_install ;;
    install:menu)      menu_install ;;
    install:all)       startup_install; menu_install ;;
    uninstall:startup) startup_uninstall ;;
    uninstall:menu)    menu_uninstall ;;
    uninstall:all)     startup_uninstall; menu_uninstall ;;
    *) echo "usage: $0 install|uninstall startup|menu|all" >&2; exit 2 ;;
esac
