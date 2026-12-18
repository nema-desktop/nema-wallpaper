# Maintainer: Nema <maintainer@example.com>            # TODO: your name / e-mail
#
# Development package: builds the latest commit straight from GitHub.
#   cd packaging/arch/git && makepkg -si

_repo=nema-wallpaper
pkgname=nema-wallpaper-git
pkgver=1.0.r0.g0000000
pkgrel=1
pkgdesc='Standalone wallpaper manager for IceWM (Nema): multi-monitor, no daemon, no network (git version)'
arch=('x86_64' 'aarch64')
url='https://github.com/YOUR_GITHUB_USER/nema-wallpaper'   # TODO: your repository
license=('GPL-3.0-or-later')                               # TODO: set your real licence
depends=('gtk3' 'glib2' 'cairo' 'libx11' 'libxrandr' 'webp-pixbuf-loader')
makedepends=('pkgconf' 'git')
checkdepends=('xorg-server-xvfb' 'imagemagick' 'python-pillow' 'gsettings-desktop-schemas')
optdepends=('adwaita-icon-theme: window and menu icon'
            'gsettings-desktop-schemas: GNOME, Budgie, Pantheon, Unity (GSettings backend)'
            'xfconf: Xfce backend (xfconf-query)'
            'plasma-workspace: KDE Plasma backend (plasma-apply-wallpaperimage)'
            'pcmanfm: LXDE backend'
            'pcmanfm-qt: LXQt backend'
            'sway: sway backend (swaymsg)')
provides=('nema-wallpaper')
conflicts=('nema-wallpaper')
source=("$_repo::git+$url.git")
sha256sums=('SKIP')

pkgver() {
  cd "$_repo"
  if tag=$(git describe --long --tags --abbrev=7 2>/dev/null); then
    printf '%s' "$tag" | sed 's/^v//;s/\([^-]*-g\)/r\1/;s/-/./g'
  else
    printf '1.0.r%s.g%s' "$(git rev-list --count HEAD)" "$(git rev-parse --short=7 HEAD)"
  fi
}

build() {
  cd "$_repo"
  make
}

check() {
  cd "$_repo"
  make test
}

package() {
  cd "$_repo"
  make DESTDIR="$pkgdir" PREFIX=/usr SYSCONFDIR=/etc install
}
