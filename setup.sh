#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export PATH="/opt/homebrew/bin:$PATH"
ARCHIVE="${KAMADORI_ARCHIVE:-$HOME/Downloads/Games/kamadori.rar}"
FORCE_EXTRACT=0
SKIP_VERIFY=0
SKIP_EXTRACT=0
RUNTIME="${KAMADORI_RUNTIME:-auto}"

usage() {
	echo "Usage: $0 [--runtime auto|crossover|wine] [--archive PATH] [--force-extract] [--skip-extract] [--skip-verify]"
	echo ""
	echo "One-command setup for Kamidori Alchemy Meister on Apple Silicon macOS:"
	echo "  - auto (default): use CrossOver if installed, otherwise build local Wine 12"
	echo "  - crossover: configure a CrossOver bottle (recommended for performance; requires license)"
	echo "  - wine: clone and build local Wine 12 + WoW64 under Rosetta 2"
	echo ""
	echo "Steps: extract the game archive (read-only) with the English patch overlay,"
	echo "configure the runtime prefix (locale, UmeFont 670, fullscreen display), and verify."
	echo ""
	echo "Then launch the game with ./start.sh"
}

info() { echo "==> $1"; }
ok() { echo "OK: $1"; }
die() {
	echo "Error: $1" >&2
	exit 1
}

while [ $# -gt 0 ]; do
	case "$1" in
	--runtime)
		RUNTIME="${2:?missing runtime}"
		shift 2
		;;
	--archive)
		ARCHIVE="${2:?missing archive path}"
		shift 2
		;;
	--force-extract)
		FORCE_EXTRACT=1
		shift
		;;
	--skip-extract)
		SKIP_EXTRACT=1
		shift
		;;
	--skip-verify)
		SKIP_VERIFY=1
		shift
		;;
	-h | --help)
		usage
		exit 0
		;;
	*)
		echo "Unknown option: $1" >&2
		usage >&2
		exit 2
		;;
	esac
done

case "$RUNTIME" in
auto)
	if [ -d "/Applications/CrossOver.app" ]; then
		RUNTIME="crossover"
	else
		RUNTIME="wine"
	fi
	;;
crossover | wine) ;;
*)
	die "Unknown runtime '$RUNTIME' (expected auto, crossover, or wine)"
	;;
esac

cd "$REPO_ROOT"

if [ "$(uname -s)" != "Darwin" ] || [ "$(uname -m)" != "arm64" ]; then
	die "This setup targets Apple Silicon macOS (arm64)."
fi

info "Checking prerequisites (runtime: $RUNTIME)"
for tool in unar rsync python3 curl; do
	command -v "$tool" >/dev/null 2>&1 || die "Missing required tool: $tool"
done
if ! /usr/bin/arch -x86_64 /usr/bin/true >/dev/null 2>&1; then
	die "Rosetta 2 is required. Install with: softwareupdate --install-rosetta --agree-to-license"
fi

if [ "$RUNTIME" = "crossover" ]; then
	if [ ! -d "/Applications/CrossOver.app" ]; then
		die "CrossOver is not installed. Install with: brew install --cask crossover (or use --runtime wine)"
	fi
	ok "CrossOver found at /Applications/CrossOver.app"
else
	for tool in git make clang tar unzip; do
		command -v "$tool" >/dev/null 2>&1 || die "Missing required tool: $tool"
	done
	ok "macOS arm64 and Rosetta 2 available"
fi

if [ "$SKIP_EXTRACT" -eq 0 ]; then
	info "Extracting game archive with English patch overlay"
	EXTRACT_ARGS=(--archive "$ARCHIVE")
	if [ "$FORCE_EXTRACT" -eq 1 ]; then
		EXTRACT_ARGS+=(--force)
	fi
	"$REPO_ROOT/wine-local/extract-game.sh" "${EXTRACT_ARGS[@]}"
else
	ok "Skipping game extraction"
fi

if [ "$RUNTIME" = "crossover" ]; then
	info "Configuring CrossOver bottle"
	"$REPO_ROOT/crossover/setup-bottle.sh"
	echo ""
	echo "Setup complete (CrossOver runtime). Launch the game with:"
	echo "  ./start.sh"
else
	if [ ! -x "$REPO_ROOT/.local/wine-12/bin/wine" ]; then
		info "Building local Wine 12 (first run takes about 20 minutes)"
		"$REPO_ROOT/wine-local/build-wine.sh"
	else
		ok "Local Wine 12 already built at .local/wine-12 ($("$REPO_ROOT/.local/wine-12/bin/wine" --version))"
	fi
	info "Configuring Wine prefix"
	"$REPO_ROOT/wine-local/configure-prefix.sh"
	if [ "$SKIP_VERIFY" -eq 0 ]; then
		info "Verifying Wine 12 and prefix"
		"$REPO_ROOT/wine-local/verify.sh"
	fi
	echo ""
	echo "Setup complete (local Wine 12 runtime). Launch the game with:"
	echo "  ./start.sh --runtime wine"
fi

echo ""
echo "See README.md for usage and troubleshooting."
