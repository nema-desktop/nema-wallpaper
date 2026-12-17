CC       ?= gcc
CFLAGS   ?= -O2 -Wall -Wextra
PKGS      = gtk+-3.0 cairo-xlib x11 xrandr
PREFIX   ?= /usr/local
SYSCONFDIR ?= /etc

# Home of the real user, also when this runs under sudo (uninstall only).
USER_HOME := $(if $(SUDO_USER),$(shell getent passwd $(SUDO_USER) | cut -d: -f6),$(HOME))
STARTUP    = $(USER_HOME)/.icewm/startup
STARTUP_LINE = nema-wallpaper --restore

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

nema-wallpaper: nema-wallpaper.c monmatch.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $< -o $@ $(LDFLAGS) `pkg-config --cflags --libs $(PKGS)` -lm

install: nema-wallpaper
	install -Dm755 nema-wallpaper $(DESTDIR)$(PREFIX)/bin/nema-wallpaper
	# "Change Desktop Wallpaper" in the right-click menu of the desktop drawn by Nemo (nemo-desktop)
	install -Dm644 nema-wallpaper.nemo_action $(DESTDIR)$(PREFIX)/share/nemo/actions/nema-wallpaper.nemo_action
	install -d $(DESTDIR)$(PREFIX)/share/applications $(DESTDIR)$(SYSCONFDIR)/xdg/autostart
	@printf '%s\n' "$$APP_ENTRY" > $(DESTDIR)$(PREFIX)/share/applications/nema-wallpaper.desktop
	@printf '%s\n' "$$AUTOSTART_ENTRY" > $(DESTDIR)$(SYSCONFDIR)/xdg/autostart/nema-wallpaper-restore.desktop
	@echo "Installed. Autostart entry: $(SYSCONFDIR)/xdg/autostart/nema-wallpaper-restore.desktop"
	@echo "If your IceWM session ignores XDG autostart, also run (as your normal user): make install-user-startup"

# Per-user fallback for IceWM: adds one line to ~/.icewm/startup (idempotent).
# Run as your normal user, WITHOUT sudo.
install-user-startup:
	@if [ "$$(id -u)" = 0 ]; then echo "Run 'make install-user-startup' as your normal user, without sudo."; exit 1; fi
	mkdir -p $(HOME)/.icewm
	touch $(HOME)/.icewm/startup
	@grep -qsF '$(STARTUP_LINE)' $(HOME)/.icewm/startup || echo '$(STARTUP_LINE) &' >> $(HOME)/.icewm/startup
	chmod +x $(HOME)/.icewm/startup
	@echo "Startup line present in $(HOME)/.icewm/startup"

# Removes only our line from ~/.icewm/startup; every other line, and the file's
# owner and permissions, are left as they are.
uninstall-user-startup:
	@if [ -f "$(STARTUP)" ] && grep -qF '$(STARTUP_LINE)' "$(STARTUP)"; then \
		t=$$(mktemp) && { grep -vF '$(STARTUP_LINE)' "$(STARTUP)" || true; } > "$$t" && \
		cat "$$t" > "$(STARTUP)" && rm -f "$$t" && echo "Removed the nema-wallpaper line from $(STARTUP)"; \
	else echo "No nema-wallpaper line in $(STARTUP)"; fi

uninstall: uninstall-user-startup
	-@pkill -x nema-wallpaper || true
	rm -f $(DESTDIR)$(PREFIX)/bin/nema-wallpaper
	rm -f $(DESTDIR)$(PREFIX)/share/applications/nema-wallpaper.desktop
	rm -f $(DESTDIR)$(SYSCONFDIR)/xdg/autostart/nema-wallpaper-restore.desktop
	@echo "Settings are kept in ~/.config/nema-wallpaper (delete the folder to remove them)."
	rm -f $(DESTDIR)$(PREFIX)/share/nemo/actions/nema-wallpaper.nemo_action

test-unit:
	@d=$$(mktemp -d) && $(CC) -Wall -Wextra -I. tests/test_monmatch.c -o $$d/t && $$d/t; r=$$?; rm -rf $$d; exit $$r

test-e2e:
	python3 tests/e2e.py

test: test-unit test-e2e

clean:
	rm -f nema-wallpaper

.PHONY: all install install-user-startup uninstall-user-startup uninstall test test-unit test-e2e clean
