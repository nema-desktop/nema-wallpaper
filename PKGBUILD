# Maintainer: Nema <maintainer@example.com>            # TODO: your name / e-mail
#
# LOCAL build: compiles the sources that are in THIS folder. Nothing is
# downloaded and no GitHub repository is needed.
#
#     cd nema-wallpaper-1.0 && makepkg -si
#
# (packaging/arch/release and packaging/arch/git are the variants that fetch
#  the sources from your GitHub repository, for when you have published it.)

pkgname=nema-wallpaper
pkgver=1.0
pkgrel=1
pkgdesc='Standalone wallpaper manager for IceWM (Nema): multi-monitor, no daemon, no network'
arch=('x86_64' 'aarch64')
url='https://github.com/nema-desktop/nema-wallpaper'
license=('GPL-3.0-or-later')                               # TODO: set your real licence
depends=('gtk3' 'glib2' 'cairo' 'libx11' 'libxrandr' 'webp-pixbuf-loader')
makedepends=('pkgconf')
checkdepends=('xorg-server-xvfb' 'imagemagick' 'python-pillow' 'gsettings-desktop-schemas')
optdepends=('adwaita-icon-theme: window and menu icon'
            'gsettings-desktop-schemas: GNOME, Budgie, Pantheon, Unity (GSettings backend)'
            'xfconf: Xfce backend (xfconf-query)'
            'plasma-workspace: KDE Plasma backend (plasma-apply-wallpaperimage)'
            'pcmanfm: LXDE backend'
            'pcmanfm-qt: LXQt backend'
            'sway: sway backend (swaymsg)')
source=()

prepare() {
  rm -rf "$srcdir/build"
  mkdir -p "$srcdir/build"
  cd "$startdir"
  cp -a nema-wallpaper.c monmatch.h backends.h Makefile README.md packaging tests "$srcdir/build/"
}

build() {
  cd "$srcdir/build"
  make
}

check() {
  cd "$srcdir/build"
  make test
}

package() {
  cd "$srcdir/build"
  make DESTDIR="$pkgdir" PREFIX=/usr SYSCONFDIR=/etc install
}
