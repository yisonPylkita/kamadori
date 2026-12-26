#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WINE_REPO_URL="https://gitlab.winehq.org/wine/wine.git"
WINE_TAG="wine-12.0-rc3"
WINE_SRC="$REPO_ROOT/third_party/wine"
BUILD_DIR="$REPO_ROOT/build/wine-12"
PREFIX="$REPO_ROOT/.local/wine-12"
DEPS_DIR="$PREFIX/deps"
DEPS_SRC_DIR="$BUILD_DIR/deps/src"
DEPS_BUILD_DIR="$BUILD_DIR/deps/build/freetype"
FREETYPE_VERSION="2.15.0"
FREETYPE_URL="https://download.savannah.gnu.org/releases/freetype/freetype-${FREETYPE_VERSION}.tar.xz"
JOBS="${JOBS:-8}"
RECONFIGURE=0

for arg in "$@"; do
	case "$arg" in
	--reconfigure) RECONFIGURE=1 ;;
	-h | --help)
		echo "Usage: $0 [--reconfigure]"
		exit 0
		;;
	*)
		echo "Unknown option: $arg" >&2
		exit 2
		;;
	esac
done

HOMEBREW_PREFIX="${HOMEBREW_PREFIX:-/opt/homebrew}"
export PATH="$HOMEBREW_PREFIX/opt/bison/bin:$HOMEBREW_PREFIX/opt/flex/bin:$HOMEBREW_PREFIX/bin:/usr/bin:/bin:/usr/sbin:/sbin"

for tool in git make clang i686-w64-mingw32-gcc x86_64-w64-mingw32-gcc pkg-config bison flex curl tar; do
	if ! command -v "$tool" >/dev/null 2>&1; then
		echo "Missing build tool: $tool" >&2
		echo "Install with: brew install bison flex mingw-w64 pkgconf" >&2
		exit 1
	fi
done

if [ "$(uname -m)" = "arm64" ]; then
	if ! /usr/bin/arch -x86_64 /usr/bin/true >/dev/null 2>&1; then
		echo "Rosetta 2 is required to run the x86_64 Wine build on Apple Silicon." >&2
		echo "Install with: softwareupdate --install-rosetta --agree-to-license" >&2
		exit 1
	fi
fi

mkdir -p "$BUILD_DIR" "$PREFIX" "$DEPS_SRC_DIR" "$DEPS_BUILD_DIR"

if [ ! -d "$WINE_SRC/.git" ]; then
	echo "Cloning Wine $WINE_TAG into $WINE_SRC"
	mkdir -p "$(dirname "$WINE_SRC")"
	git clone --branch "$WINE_TAG" --depth 1 "$WINE_REPO_URL" "$WINE_SRC"
fi

echo "Wine source: $(git -C "$WINE_SRC" describe --tags --always) $(git -C "$WINE_SRC" rev-parse HEAD)"

if [ ! -f "$DEPS_DIR/lib/libfreetype.6.dylib" ]; then
	echo "Building x86_64 FreeType $FREETYPE_VERSION into $DEPS_DIR"
	if [ ! -f "$DEPS_SRC_DIR/freetype-${FREETYPE_VERSION}.tar.xz" ]; then
		curl -fSL -o "$DEPS_SRC_DIR/freetype-${FREETYPE_VERSION}.tar.xz" "$FREETYPE_URL"
	fi
	if [ ! -d "$DEPS_SRC_DIR/freetype-${FREETYPE_VERSION}" ]; then
		tar -xf "$DEPS_SRC_DIR/freetype-${FREETYPE_VERSION}.tar.xz" -C "$DEPS_SRC_DIR"
	fi
	(
		cd "$DEPS_BUILD_DIR"
		CC="/usr/bin/clang -arch x86_64" CFLAGS="-O2" LDFLAGS="-Wl,-headerpad_max_install_names" \
			"$DEPS_SRC_DIR/freetype-${FREETYPE_VERSION}/configure" \
			--prefix="$DEPS_DIR" --enable-shared --disable-static \
			--without-zlib --without-bzip2 --without-png --without-harfbuzz --without-brotli \
			>"$BUILD_DIR/deps-freetype-configure.log" 2>&1
		make -j"$JOBS" >"$BUILD_DIR/deps-freetype-build.log" 2>&1
		make install >"$BUILD_DIR/deps-freetype-install.log" 2>&1
	)
	file "$DEPS_DIR/lib/libfreetype.6.dylib"
fi

export CC="/usr/bin/clang -arch x86_64"
export CXX="/usr/bin/clang++ -arch x86_64"
export OBJC="/usr/bin/clang -arch x86_64"
export CFLAGS="-O2"
export CXXFLAGS="-O2"
export CROSSCFLAGS="-O2"
export LDFLAGS="-Wl,-headerpad_max_install_names"
export PKG_CONFIG_PATH=""
export PKG_CONFIG_LIBDIR="$DEPS_DIR/lib/pkgconfig"

if [ "$RECONFIGURE" -eq 1 ] || [ ! -f "$BUILD_DIR/Makefile" ]; then
	echo "Configuring Wine (log: $BUILD_DIR/configure.log)"
	if ! "$WINE_SRC/configure" \
		--build=x86_64-apple-darwin \
		--prefix="$PREFIX" \
		--enable-archs=i386,x86_64 \
		--disable-tests \
		--without-alsa --without-capi --with-coreaudio --without-cups \
		--without-dbus --without-ffmpeg --without-fontconfig --with-freetype \
		--without-gettext --without-gphoto --without-gnutls --without-gssapi \
		--without-gstreamer --without-krb5 --without-netapi --without-opencl \
		--without-oss --without-pcap --without-pcsclite --with-pthread \
		--without-pulse --without-sane --without-sdl --without-udev \
		--without-usb --without-v4l2 --without-va --without-vulkan \
		--without-wayland --without-x >"$BUILD_DIR/configure.log" 2>&1; then
		tail -40 "$BUILD_DIR/configure.log" >&2
		exit 1
	fi
	tail -8 "$BUILD_DIR/configure.log"
fi

echo "Building Wine with make -j$JOBS (log: $BUILD_DIR/build.log)"
if ! (cd "$BUILD_DIR" && make -j"$JOBS" >"$BUILD_DIR/build.log" 2>&1); then
	tail -40 "$BUILD_DIR/build.log" >&2
	exit 1
fi

echo "Installing Wine into $PREFIX (log: $BUILD_DIR/install.log)"
if ! (cd "$BUILD_DIR" && make install >"$BUILD_DIR/install.log" 2>&1); then
	tail -40 "$BUILD_DIR/install.log" >&2
	exit 1
fi

cp -f "$DEPS_DIR/lib/libfreetype.6.dylib" "$PREFIX/lib/wine/x86_64-unix/"

echo "Wine installed: $("$PREFIX/bin/wine" --version)"
echo "Next: ./wine-local/configure-prefix.sh && ./wine-local/verify.sh"
