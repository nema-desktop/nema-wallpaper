# Helwan Linux Distro Product
# Maintainer        : Saeed Badreldin (sma Coding Channel)
# Project Name      : Nema Desktop
# Project Repsitory : https://github.com/nema-desktop
# Distro Repsitory  : https://github.com/helwan-linux
# Website           : https://helwan-linux.github.io/helwanlinux/
# E-mail            : helwanlinux@gmail.com

_repo=nema-wallpaper
pkgname=nema-wallpaper-git
pkgver=1.0.r4.gbc74439
pkgrel=1
pkgdesc='Standalone wallpaper manager for IceWM (Nema): multi-monitor, no daemon, no network (git version)'
arch=('x86_64' 'aarch64')
url='https://github.com/nema-desktop/nema-wallpaper'   # TODO: your repository
license=('GPL-3.0-or-later')                               # TODO: set your real licence
depends=('gtk3' 'cairo' 'libx11' 'libxrandr' 'webp-pixbuf-loader')
makedepends=('pkgconf' 'git')
checkdepends=('xorg-server-xvfb' 'imagemagick' 'python-pillow')
optdepends=('adwaita-icon-theme: window and menu icon')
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
