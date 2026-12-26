#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
WINE_REPO_URL="https://gitlab.winehq.org/wine/wine.git"
WINE_TAG="wine-12.0-rc3"
WINE_SRC="$REPO_ROOT/third_party/wine"
BUILD_DIR="$REPO_ROOT/build/wine-12-arm64"
PREFIX="$REPO_ROOT/.local/wine-12-arm64"
DEPS_DIR="$PREFIX/deps"
DEPS_SRC_DIR="$BUILD_DIR/deps/src"
DEPS_BUILD_DIR="$BUILD_DIR/deps/build/freetype"
FREETYPE_VERSION="2.15.0"
FREETYPE_URL="https://download.savannah.gnu.org/releases/freetype/freetype-${FREETYPE_VERSION}.tar.xz"
LLVM_MINGW_VERSION="20261215"
LLVM_MINGW_ARCHIVE="llvm-mingw-${LLVM_MINGW_VERSION}-ucrt-macos-universal.tar.xz"
LLVM_MINGW_SHA256="b4351e7d29b9b0a706802a29e9006b0c617e06608d8d781d521d463c783bf46c"
LLVM_MINGW_URL="https://github.com/mstorsjo/llvm-mingw/releases/download/${LLVM_MINGW_VERSION}/${LLVM_MINGW_ARCHIVE}"
TOOLCHAIN_DIR="$BUILD_DIR/toolchain/llvm-mingw-${LLVM_MINGW_VERSION}-ucrt-macos-universal"
ARCHS="${WINE_ARM64_ARCHS:-aarch64}"
JOBS="${JOBS:-8}"
RECONFIGURE=0

for arg in "$@"; do
	case "$arg" in
	--reconfigure) RECONFIGURE=1 ;;
	-h | --help)
		echo "Usage: $0 [--reconfigure]"
		echo "  WINE_ARM64_ARCHS=aarch64,arm64ec  select PE architectures (default: aarch64)"
		echo "  PROVISIONING_PROFILE=/path/to.provisionprofile CODESIGN_IDENTITY=...  optional signing inputs"
		exit 0
		;;
	*)
		echo "Unknown option: $arg" >&2
		exit 2
		;;
	esac
done

if [ "$(uname -m)" != "arm64" ]; then
	echo "This script builds native arm64 Wine and must run on Apple Silicon (arm64)." >&2
	exit 1
fi

HOMEBREW_PREFIX="${HOMEBREW_PREFIX:-/opt/homebrew}"
export PATH="$TOOLCHAIN_DIR/bin:$HOMEBREW_PREFIX/opt/bison/bin:$HOMEBREW_PREFIX/opt/flex/bin:$HOMEBREW_PREFIX/bin:/usr/bin:/bin:/usr/sbin:/sbin"

for tool in git make clang pkg-config bison flex curl tar python3; do
	if ! command -v "$tool" >/dev/null 2>&1; then
		echo "Missing build tool: $tool" >&2
		exit 1
	fi
done

mkdir -p "$BUILD_DIR" "$PREFIX" "$DEPS_SRC_DIR" "$DEPS_BUILD_DIR" "$BUILD_DIR/toolchain"

if [ ! -x "$TOOLCHAIN_DIR/bin/aarch64-w64-mingw32-clang" ]; then
	echo "Downloading llvm-mingw $LLVM_MINGW_VERSION into $BUILD_DIR/toolchain"
	if [ ! -f "$BUILD_DIR/toolchain/$LLVM_MINGW_ARCHIVE" ]; then
		curl -fSL -o "$BUILD_DIR/toolchain/$LLVM_MINGW_ARCHIVE" "$LLVM_MINGW_URL"
	fi
	echo "$LLVM_MINGW_SHA256  $BUILD_DIR/toolchain/$LLVM_MINGW_ARCHIVE" | shasum -a 256 -c -
	tar -xJf "$BUILD_DIR/toolchain/$LLVM_MINGW_ARCHIVE" -C "$BUILD_DIR/toolchain"
fi

if [ ! -d "$WINE_SRC/.git" ]; then
	echo "Cloning Wine $WINE_TAG into $WINE_SRC"
	mkdir -p "$(dirname "$WINE_SRC")"
	git clone --branch "$WINE_TAG" --depth 1 "$WINE_REPO_URL" "$WINE_SRC"
fi
echo "Wine source: $(git -C "$WINE_SRC" describe --tags --always) $(git -C "$WINE_SRC" rev-parse HEAD)"

if [ ! -f "$DEPS_DIR/lib/libfreetype.6.dylib" ]; then
	echo "Building arm64 FreeType $FREETYPE_VERSION into $DEPS_DIR"
	if [ ! -f "$DEPS_SRC_DIR/freetype-${FREETYPE_VERSION}.tar.xz" ]; then
		curl -fSL -o "$DEPS_SRC_DIR/freetype-${FREETYPE_VERSION}.tar.xz" "$FREETYPE_URL"
	fi
	if [ ! -d "$DEPS_SRC_DIR/freetype-${FREETYPE_VERSION}" ]; then
		tar -xf "$DEPS_SRC_DIR/freetype-${FREETYPE_VERSION}.tar.xz" -C "$DEPS_SRC_DIR"
	fi
	(
		cd "$DEPS_BUILD_DIR"
		CC="/usr/bin/clang -arch arm64" CFLAGS="-O2" LDFLAGS="-Wl,-headerpad_max_install_names" \
			"$DEPS_SRC_DIR/freetype-${FREETYPE_VERSION}/configure" \
			--prefix="$DEPS_DIR" --enable-shared --disable-static \
			--without-zlib --without-bzip2 --without-png --without-harfbuzz --without-brotli \
			>"$BUILD_DIR/deps-freetype-configure.log" 2>&1
		make -j"$JOBS" >"$BUILD_DIR/deps-freetype-build.log" 2>&1
		make install >"$BUILD_DIR/deps-freetype-install.log" 2>&1
	)
	file "$DEPS_DIR/lib/libfreetype.6.dylib"
fi

export CC="/usr/bin/clang"
export CXX="/usr/bin/clang++"
export OBJC="/usr/bin/clang"
export CFLAGS="-O2"
export CXXFLAGS="-O2"
export CROSSCFLAGS="-O2"
export LDFLAGS="-Wl,-headerpad_max_install_names"
export PKG_CONFIG_PATH=""
export PKG_CONFIG_LIBDIR="$DEPS_DIR/lib/pkgconfig"

if [ "$RECONFIGURE" -eq 1 ] || [ ! -f "$BUILD_DIR/Makefile" ]; then
	echo "Configuring arm64 Wine (archs=$ARCHS, log: $BUILD_DIR/configure.log)"
	if ! "$WINE_SRC/configure" \
		--build=aarch64-apple-darwin \
		--prefix="$PREFIX" \
		--enable-archs="$ARCHS" \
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
	tail -10 "$BUILD_DIR/configure.log"
fi

echo "Building arm64 Wine with make -j$JOBS (log: $BUILD_DIR/build.log)"
if ! (cd "$BUILD_DIR" && make -j"$JOBS" >"$BUILD_DIR/build.log" 2>&1); then
	tail -40 "$BUILD_DIR/build.log" >&2
	exit 1
fi

echo "Installing arm64 Wine into $PREFIX (log: $BUILD_DIR/install.log)"
if ! (cd "$BUILD_DIR" && make install >"$BUILD_DIR/install.log" 2>&1); then
	tail -40 "$BUILD_DIR/install.log" >&2
	exit 1
fi

cp -f "$DEPS_DIR/lib/libfreetype.6.dylib" "$PREFIX/lib/wine/aarch64-unix/"
if [ -d "$BUILD_DIR/loader/wine.app/Contents/_CodeSignature" ] && [ ! -d "$PREFIX/lib/wine/aarch64-unix/wine.app/Contents/_CodeSignature" ]; then
	cp -R "$BUILD_DIR/loader/wine.app/Contents/_CodeSignature" "$PREFIX/lib/wine/aarch64-unix/wine.app/Contents/"
fi

echo "arm64 Wine installed: $("$PREFIX/bin/wine" --version)"
codesign -d --entitlements :- "$PREFIX/lib/wine/aarch64-unix/wine.app" 2>/dev/null | tail -2 || true
echo "Note: upstream arm64 Wine requires com.apple.developer.cross-architecture-support with a"
echo "provisioning profile and signing identity; ad-hoc signing is killed by macOS AMFI on launch."
echo "Next: ./investigation/arm64/verify-arm64.sh"
