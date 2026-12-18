CC       ?= gcc
CFLAGS   ?= -O2 -Wall -Wextra
PKGS      = gtk+-3.0 cairo-xlib x11 xrandr
PREFIX   ?= /usr/local
SYSCONFDIR ?= /etc

# Home of the real user, also when this runs under sudo (uninstall only).
USER_HOME := $(if $(SUDO_USER),$(shell getent passwd $(SUDO_USER) | cut -d: -f6),$(HOME))
ICEWM_SH   = packaging/icewm-integrate.sh

# The .desktop files are generated here, so there is no separate file whose
# name could get mangled when copying/downloading the sources.
define APP_ENTRY
[Desktop Entry]
Type=Application
Name=Nema Wallpaper
Name[ar]=خلفيات نيما
Comment=Choose and apply desktop wallpapers
Comment[ar]=اختيار وتطبيق خلفيات سطح المكتب
Exec=nema-wallpaper
Icon=preferences-desktop-wallpaper
Terminal=false
Categories=Settings;DesktopSettings;GTK;
Keywords=wallpaper;background;خلفية;
endef
export APP_ENTRY

define AUTOSTART_ENTRY
[Desktop Entry]
Type=Application
Name=Nema Wallpaper (restore)
Name[ar]=استعادة خلفية نيما
Comment=Re-apply the last wallpaper at login
Exec=nema-wallpaper --restore
Terminal=false
NoDisplay=true
X-GNOME-Autostart-enabled=true
endef
export AUTOSTART_ENTRY

all: nema-wallpaper

nema-wallpaper: nema-wallpaper.c monmatch.h backends.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $< -o $@ $(LDFLAGS) `pkg-config --cflags --libs $(PKGS)` -lm

install: nema-wallpaper
	install -Dm755 nema-wallpaper $(DESTDIR)$(PREFIX)/bin/nema-wallpaper
	install -d $(DESTDIR)$(PREFIX)/share/applications $(DESTDIR)$(SYSCONFDIR)/xdg/autostart
	install -Dm755 $(ICEWM_SH) $(DESTDIR)$(PREFIX)/share/nema-wallpaper/icewm-integrate.sh
	@printf '%s\n' "$$APP_ENTRY" > $(DESTDIR)$(PREFIX)/share/applications/nema-wallpaper.desktop
	@printf '%s\n' "$$AUTOSTART_ENTRY" > $(DESTDIR)$(SYSCONFDIR)/xdg/autostart/nema-wallpaper-restore.desktop
	@echo "Installed. Autostart entry: $(SYSCONFDIR)/xdg/autostart/nema-wallpaper-restore.desktop"
	@echo "IceWM users, as your normal user:  make install-icewm   (or: sh $(PREFIX)/share/nema-wallpaper/icewm-integrate.sh install all)"

# IceWM: startup line + "Change Desktop Background" in the desktop right-click menu.
# Run as your normal user, WITHOUT sudo. Safe to repeat.
install-icewm install-user-startup install-user-menu:
	@if [ "$$(id -u)" = 0 ]; then echo "Run 'make $@' as your normal user, without sudo."; exit 1; fi
	@sh $(ICEWM_SH) install $(if $(findstring startup,$@),startup,$(if $(findstring menu,$@),menu,all))

uninstall-icewm:
	@HOME="$(USER_HOME)" sh $(ICEWM_SH) uninstall all

uninstall: uninstall-icewm
	-@pkill -x nema-wallpaper || true
	rm -f $(DESTDIR)$(PREFIX)/bin/nema-wallpaper
	rm -f $(DESTDIR)$(PREFIX)/share/applications/nema-wallpaper.desktop
	rm -f $(DESTDIR)$(SYSCONFDIR)/xdg/autostart/nema-wallpaper-restore.desktop
	rm -rf $(DESTDIR)$(PREFIX)/share/nema-wallpaper
	@echo "Settings are kept in ~/.config/nema-wallpaper (delete the folder to remove them)."

test-unit:
	@d=$$(mktemp -d) && $(CC) -Wall -Wextra -I. tests/test_monmatch.c -o $$d/t && $$d/t; r=$$?; rm -rf $$d; exit $$r

test-e2e:
	python3 tests/e2e.py

test: test-unit test-e2e

clean:
	rm -f nema-wallpaper

.PHONY: all install install-icewm install-user-startup install-user-menu uninstall-icewm uninstall test test-unit test-e2e clean
