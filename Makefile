CC       ?= gcc
CFLAGS   ?= -O2 -Wall -Wextra
PKGS      = gtk+-3.0 cairo-xlib x11
PREFIX   ?= /usr/local
SYSCONFDIR ?= /etc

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

nema-wallpaper: nema-wallpaper.c
	$(CC) $(CFLAGS) $< -o $@ `pkg-config --cflags --libs $(PKGS)` -lm

install: nema-wallpaper
	install -Dm755 nema-wallpaper $(DESTDIR)$(PREFIX)/bin/nema-wallpaper
	install -d $(DESTDIR)$(PREFIX)/share/applications $(DESTDIR)$(SYSCONFDIR)/xdg/autostart
	@printf '%s\n' "$$APP_ENTRY" > $(DESTDIR)$(PREFIX)/share/applications/nema-wallpaper.desktop
	@printf '%s\n' "$$AUTOSTART_ENTRY" > $(DESTDIR)$(SYSCONFDIR)/xdg/autostart/nema-wallpaper-restore.desktop
	@echo "Installed. Autostart entry: $(SYSCONFDIR)/xdg/autostart/nema-wallpaper-restore.desktop"
	@echo "If your IceWM session ignores XDG autostart, also run (as your normal user): make install-user-startup"

# Per-user fallback for IceWM: adds one line to ~/.icewm/startup (idempotent).
# Run WITHOUT sudo.
install-user-startup:
	mkdir -p $(HOME)/.icewm
	touch $(HOME)/.icewm/startup
	grep -qs 'nema-wallpaper --restore' $(HOME)/.icewm/startup || echo 'nema-wallpaper --restore &' >> $(HOME)/.icewm/startup
	chmod +x $(HOME)/.icewm/startup
	@echo "Added to $(HOME)/.icewm/startup"

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/nema-wallpaper
	rm -f $(DESTDIR)$(PREFIX)/share/applications/nema-wallpaper.desktop
	rm -f $(DESTDIR)$(SYSCONFDIR)/xdg/autostart/nema-wallpaper-restore.desktop

clean:
	rm -f nema-wallpaper

.PHONY: all install install-user-startup uninstall clean
