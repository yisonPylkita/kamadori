# Wine 12 native ARM64 on this Mac: investigation and verdict

Date: 2026-12-26. Machine: macOS 27.3.1 (Darwin 27.3.0), Apple M1 arm64, 8 cores,
16 GB RAM, Xcode 21 / macOS 27.3 SDK, Homebrew arm64, Rosetta 2 working, SIP enabled.
Source: `third_party/wine` at tag `wine-12.0-rc3`
(`c8cb72863a2413b76c292ed9f2bd79cfcd1ecb32`, 2026-12-18). All work for this
investigation is isolated under `build/wine-12-arm64/`, `.local/wine-12-arm64/`,
`.wine-kamadori-arm64/` and `investigation/arm64/`; the working x86_64 build
(`.local/wine-12`, `.wine-kamadori`) was not touched.

## Verdict on the claim

> "Wine 12 has arm64 support and all Windows libraries can run as such, and only
> Intel code can be app-specific."

| Part of the claim | Verdict | What is actually true |
|---|---|---|
| Wine 12 has ARM64 support | **True (with requirements)** | Upstream native ARM64 macOS support landed in Wine 11.23 (2026-11-27) and is in 12.0-rc3. It needs macOS 27, Xcode/macOS 27 SDK, a native arm64 Unix build, and a signed `wine.app` loader. Our arm64 build of 12.0-rc3 succeeded. |
| "all Windows libraries can run as such" | **Misleading** | Wine's *own builtin* Windows DLLs/EXEs are rebuilt as native `aarch64` PE (`aarch64-windows/`: 591 DLLs, 108 EXEs, 4 drivers; all PE32+ AArch64 in our build). But on this Mac **none of them can run** until Wine is signed with Apple's restricted entitlement `com.apple.developer.cross-architecture-support` plus a provisioning profile (official docs: paid Apple Developer account, $99/year, currently). Ad-hoc signing is SIGKILLed by AMFI; removing the entitlement lets `wine --version` run but Wine initialization then fails mapping `USER_SHARED_DATA` at `0x7ffe0000` (`c0000017`). Third-party Windows DLLs must also be ARM64 PE; x86 DLLs are not magically runnable. |
| "only Intel code can be app-specific" | **False for Kamidori** | `age.exe` and `agerc.dll` are both 32-bit x86 PE32 (i386) from top to bottom; there is no ARM64 app part. Upstream Wine 12 arm64 has **no x86/i386 CPU emulator**. ARM64EC only targets 64-bit x86_64 hybrid apps, needs an external x86_64 emulator (`xtajit64.dll`; upstream's is a "x64 emulation not implemented" stub) and the same entitlement. 32-bit x86 on ARM64 needs a WoW64 stack plus FEX's `xtajit.dll` (`libwow64fex.dll`), which upstream does not ship. Rosetta 2 cannot be invoked by an arm64 Wine process to run PE code. |

**Bottom line for Kamidori:** native ARM64 Wine 12 cannot help run `age.exe` on
this Mac. It is blocked twice over: (1) the loader requires an Apple-issued
provisioning profile and signing identity that this Mac does not have, so not
even an aarch64 "hello world" PE executes here; (2) even with signing, an
aarch64-only upstream Wine build has no i386 PE builtins, no i386/x86_64 unix
modules and no x86 CPU emulator. Keep the existing x86_64 Wine 12.0-rc3 build
under Rosetta 2 (`wine-local/README.md`), which was verified to run `age.exe`.

## Research: what Wine 12 ARM64 macOS support actually is

Sources (all checked 2026-12-26):

- Wine 11.23 release notes (2026-11-27): "Support for ARM64 macOS", "AVX support
  in 32-bit emulation on ARM64". Wine 12.0-rc1 (2026-12-04) / rc3 (2026-12-18)
  are in code freeze. (`https://www.winehq.org/`, Wine-Announce / wine-devel
  mailing lists). The "32-bit emulation on ARM64" AVX item is Wine-side
  WoW64/ARM64EC XState and processor-feature plumbing
  (`dlls/ntdll/signal_arm64.c`, `dlls/ntdll/signal_arm64ec.c`) for an external
  emulator; it is not a bundled x86 emulator.
- Wine-Devel "Wine on ARM64 macOS" by Brendan Shanks (2026-08-06/09): macOS
  additions needed for native arm64 Wine: custom x18 ABI mode, 4K page mode
  (`posix_spawnattr_set_4k_page_size_np`), enlarged PAGEZERO via
  `-Wl,-x86_64_layout_emulation` to reserve the low ~8 GB, per-thread TSO
  (`thread_set_x86_64_compat`), and **restricted entitlements
  `com.apple.developer.cross-architecture-support` (paid developer account) /
  `...-unmanaged` (free accounts, not yet used by upstream Wine)**. He notes
  CodeWeavers' ARM64 Wine preview combines ARM64 Wine with FEX for
  i386/x86_64 emulation.
- Wine wiki (wiki git repo `https://gitlab.winehq.org/wine/wine.wiki.git`,
  `MacOS-Building/ARM64-Provisioning-Profiles.md`): running ARM64 macOS Wine
  natively requires a restricted entitlement, an Apple Developer account, a
  development certificate, an App ID with "Cross-architecture Compatibility
  Framework", a registered Mac (Provisioning UDID), and a development
  provisioning profile; "Currently, a paid Apple Developer membership ($99/year)
  is required to use this entitlement."
- Wine wiki `Emulation.md`: "Wine Is Not an Emulator ... x86 applications can't
  run on other architectures with Wine alone"; FEX/Box86/Box64/Hangover provide
  CPU emulation.
- Source `configure.ac`: on `aarch64` Darwin, `WINELOADER_PROGRAMS="wine.app"`,
  loader linked with `-Wl,-segalign,0x4000,-pagezero_size,0x200000000`,
  `-Wl,-no_fixup_chains`, `-Wl,-x86_64_layout_emulation`; configure warns
  "No provisioning profile supplied; Wine will crash on launch on an unmodified
  macOS system" and "Using ad-hoc code-signing; Wine will crash on launch ...".
  `loader/Makefile.in` signs the bundle with `codesign -s "$(CODESIGN_IDENTITY)"
  -f --entitlements loader/wine_arm64_entitlements.plist`, whose only key is
  `com.apple.developer.cross-architecture-support`.
- Source `dlls/xtajit64/cpu.c`: the only in-tree x86_64 "emulator" is an ARM64EC
  stub whose functions (`DispatchJump`, `RetToEntryThunk`, `ExitToX64`,
  `BeginSimulation`) print `x64 emulation not implemented` and call
  `NtTerminateProcess(1)`. `dlls/xtajit64/Makefile.in` has
  `ENABLE_ARCHS = arm64ec`; there is no 32-bit `xtajit` module in the tree.
  `loader/wine.inf.in` defines `HKLM\Software\Microsoft\Wow64\amd64` ->
  `xtajit64.dll` and `HKLM\Software\Microsoft\Wow64\x86` -> `xtajit.dll`;
  `dlls/ntdll/loader.c` loads `xtajit64.dll` and calls `arm64ec_process_init`.
  `dlls/wow64/Makefile.in` has `ENABLE_ARCHS = aarch64 x86_64`, but
  `dlls/wow64cpu/Makefile.in` only `x86_64`.
- Community ARM64 engines (Bridgeplay `docs/ARM64-ENGINE.md`, MacBox GDK
  `docs/macos-arm64.md`, fractuscontext/wine-darwin-nix, WinMac PR #200) show
  what is required beyond upstream: Wine built with `aarch64 + arm64ec + i386`
  PE archs, FEX's `libarm64ecfex.dll` (as `xtajit64.dll`) and `libwow64fex.dll`
  (as `xtajit.dll`), a Developer ID-signed loader with the
  `com.apple.developer.cross-architecture-support` entitlement and provisioning
  profile (or disabling SIP/AMFI / `csrutil enable --without debug`).
  `nixpkgs`/NixOS discussion confirms the provisioning profile is tied to the
  developer's App ID and registered Mac; ad-hoc builds are killed at launch.
- FreeType 2.15.0 (2026-10-12) was used for arm64 as well (built from source).

### What that means for each kind of Windows binary

| Windows binary type | Upstream Wine 12 arm64 build | On this Mac (no Apple Developer signing identity/profile) |
|---|---|---|
| Native ARM64 PE (aarch64) | Supported in code: aarch64 builtin DLLs and aarch64 PE execution; requires signed `wine.app` with entitlement | **Blocked**: loader SIGKILLed by AMFI (rc 137); no PE runs, prefix is never created |
| ARM64EC / ARM64X hybrid (x86_64 app + ARM64EC libs) | Needs `--enable-archs=aarch64,arm64ec` build and an external `xtajit64.dll` emulator (FEX/CrossArchitecture); upstream stub terminates; same entitlement | Not runnable here; also not applicable to 32-bit i386 |
| x86_64 PE | Not runnable by upstream arm64 Wine alone without ARM64EC/FEX stack | Not runnable |
| i386 (32-bit x86) PE, e.g. Kamidori `age.exe`/`agerc.dll` | Not supported by upstream arm64 Wine: no i386 PE builtins in an aarch64-only build, no 32-bit x86 emulator; needs a separate WoW64+FEX (`xtajit.dll`) stack and entitlement | Not runnable; fundamentally needs an x86 emulator even with signing |
| x86_64 Wine under Rosetta 2 (existing `.local/wine-12`) | n/a (different host arch) | **Works**; verified running `age.exe` via wined3d/OpenGL |

Rosetta 2 interaction: Rosetta 2 translates x86_64 Mach-O processes at exec
time; an arm64 process cannot call Rosetta to translate Windows PE code. Apple's
supported in-process x86 compatibility route is `CrossArchitecture.framework`
(GPTK 4.0 beta 4+, `com.apple.developer.cross-architecture-support`
entitlement), which is what community ARM64EC/FEX engines use for x86_64, not
something upstream Wine 12 ships or that covers 32-bit i386 `age.exe` without
FEX's WoW64 emulator.

## Hands-on: native arm64 build of Wine 12.0-rc3

### Toolchain

- PE toolchain: **llvm-mingw 20261215** (`llvm-mingw-20261215-ucrt-macos-universal.tar.xz`,
  125,039,136 bytes, SHA-256 `b4351e7d29b9b0a706802a29e9006b0c617e06608d8d781d521d463c783bf46c`),
  downloaded from
  `https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/llvm-mingw-20261215-ucrt-macos-universal.tar.xz`
  into `build/wine-12-arm64/toolchain/`. Clang 23.1.8; includes
  `aarch64-w64-mingw32-clang`, `arm64ec-w64-mingw32-clang`,
  `x86_64-w64-mingw32-clang` and UCRT headers/libraries. Homebrew's
  `mingw-w64` only has i686/x86_64, so it cannot build aarch64/arm64ec PE code.
- Host compiler/tools: `/usr/bin/clang` (arm64), Homebrew bison 3.8.2, flex,
  pkg-config, make.
- Runtime dependency: arm64 **FreeType 2.15.0** built locally into
  `.local/wine-12-arm64/deps` (same no-external-deps configuration as the
  x86_64 build) and copied next to `win32u.so` in
  `.local/wine-12-arm64/lib/wine/aarch64-unix/` because Wine `dlopen`s
  `libfreetype.6.dylib` via `@loader_path`.

### Configure and build

Command (also in `investigation/arm64/build-wine-arm64.sh`):

```sh
export PATH="$PWD/build/wine-12-arm64/toolchain/llvm-mingw-20261215-ucrt-macos-universal/bin:/opt/homebrew/opt/bison/bin:/opt/homebrew/opt/flex/bin:/opt/homebrew/bin:/usr/bin:/bin:/usr/sbin:/sbin"
export CC=/usr/bin/clang CXX=/usr/bin/clang++ OBJC=/usr/bin/clang
export CFLAGS=-O2 CXXFLAGS=-O2 CROSSCFLAGS=-O2 LDFLAGS=-Wl,-headerpad_max_install_names
export PKG_CONFIG_PATH=""
export PKG_CONFIG_LIBDIR="$PWD/.local/wine-12-arm64/deps/lib/pkgconfig"

./third_party/wine/configure \
  --build=aarch64-apple-darwin \
  --prefix="$PWD/.local/wine-12-arm64" \
  --enable-archs=aarch64 \
  --disable-tests \
  --without-alsa --without-capi --with-coreaudio --without-cups \
  --without-dbus --without-ffmpeg --without-fontconfig --with-freetype \
  --without-gettext --without-gphoto --without-gnutls --without-gssapi \
  --without-gstreamer --without-krb5 --without-netapi --without-opencl \
  --without-oss --without-pcap --without-pcsclite --with-pthread \
  --without-pulse --without-sane --without-sdl --without-udev \
  --without-usb --without-v4l2 --without-va --without-vulkan \
  --without-wayland --without-x
make -j8
make install
```

Configure accepted the llvm-mingw wrapper:

```text
checking for aarch64-w64-mingw32-clang... aarch64-w64-mingw32-clang
checking whether aarch64-w64-mingw32-clang supports -target aarch64-windows -fuse-ld=lld -Wl,-subsystem:console -Wl,-WX --no-default-config... yes
checking whether aarch64-w64-mingw32-clang supports SEH directives... yes
configure: WARNING: No provisioning profile supplied; Wine will crash on launch on an unmodified macOS system.
configure: WARNING: Using ad-hoc code-signing; Wine will crash on launch on an unmodified macOS system.
```

Key `Makefile`/`include/config.h` values:

```text
HOST_ARCH = aarch64; build_cpu = aarch64; host_cpu = aarch64
PE_ARCHS = aarch64; CXX_PE_ARCHS = aarch64
aarch64_CC = aarch64-w64-mingw32-clang; aarch64_TARGET = aarch64-windows
WINELOADER_PROGRAMS = wine.app
CODESIGN_IDENTITY = -; PROVISIONING_PROFILE =
i386_CC = (empty); x86_64_CC = (empty)
SONAME_LIBFREETYPE = "libfreetype.6.dylib"; no EGL/Vulkan/GnuTLS/SDL
```

Build: `make -j8` ran from 16:32:00 to 16:37:09 (5m09s), `MAKE_EXIT:0`, no
`error:` lines; `make install` succeeded (rc 0). Logs:
`build/wine-12-arm64/configure.log`, `build.log`, `install.log`. Disk usage:
main aarch64 build tree ~0.9 GB, llvm-mingw toolchain 896 MB, wiki clone
111 MB, separate arm64ec build 1.4 GB (`build/wine-12-arm64` total 3.3 GB);
installed `.local/wine-12-arm64` 613 MB.

Installed layout:

- `.local/wine-12-arm64/bin/wine`: Mach-O 64-bit arm64 (linker-signed ad-hoc,
  no entitlements); `bin/wineserver`: Mach-O arm64.
- `.local/wine-12-arm64/lib/wine/aarch64-unix/wine.app/Contents/MacOS/wine`:
  Mach-O 64-bit arm64, ad-hoc signed (`Signature=adhoc`, `TeamIdentifier=not
  set`) with entitlement plist
  `<key>com.apple.developer.cross-architecture-support</key><true/>`.
- `.local/wine-12-arm64/lib/wine/aarch64-unix/`: 28 files (`.so` unix modules,
  `wine.app`, copied `libfreetype.6.dylib`).
- `.local/wine-12-arm64/lib/wine/aarch64-windows/`: 999 files (591 DLLs,
  108 EXEs, 4 drivers, import libs, etc.); all 591 DLLs are `PE32+ executable
  (DLL) ... Aarch64` (0 non-Aarch64).
- Only `aarch64-unix` and `aarch64-windows` exist; there is **no**
  `i386-unix`, `x86_64-unix`, `i386-windows` or `x86_64-windows` directory.
  `aarch64-windows` does contain `wow64.dll` and `wow64win.dll` (support
  modules built for aarch64) but no `xtajit64.dll` (that module requires
  `arm64ec`) and no 32-bit `xtajit.dll`.

Packaging quirk found: upstream `make install` (via `tools/makedep.c`) copies
`wine.app/Contents/{Info.plist,PkgInfo,MacOS/wine}` but **not**
`Contents/_CodeSignature`, so the installed bundle fails
`codesign --verify --strict` ("invalid resource directory"). Copying
`loader/wine.app/Contents/_CodeSignature` from the build tree into the installed
bundle makes `codesign --verify --strict` pass; `build-wine-arm64.sh` does this.
The installed loader still gets SIGKILLed on launch because its only signature
is ad-hoc with a restricted entitlement (see below).

## Hands-on: runtime tests on this Mac

Host policy:

```text
System Integrity Protection status: enabled.
security find-identity -v -p codesigning  ->  0 valid identities found
Provisioning UDID exists (00008103-001D45DA023B001E), no provisioning profile installed
```

### Test programs built

| File | Machine | `file` output |
|---|---|---|
| `hello_arm64.exe` | `IMAGE_FILE_MACHINE_ARM64` (0xAA64) | PE32+ executable (console) Aarch64 |
| `hello_arm64ec.exe` | `IMAGE_FILE_MACHINE_ARM64EC` (0xA641), `Format: COFF-ARM64EC`, CHPE code map `ARM64EC` + `X64` | PE32+ executable (console) x86-64 (PE headers are x86_64-compatible by design) |
| `hello_x64.exe` | `IMAGE_FILE_MACHINE_AMD64` (0x8664) | PE32+ executable (console) x86-64 |
| `hello_x86.exe` | `IMAGE_FILE_MACHINE_I386` (0x14c) | PE32 executable (console) Intel 80386 |

`hello_arm64ec.exe` was built with `arm64ec-w64-mingw32-clang -O2 -static`;
`llvm-readobj --coff-load-config` shows `CHPEMetadataPointer` and
`CodeMap [0x1000-0x2CD0 ARM64EC, 0x3000-0x4010 X64]`.

### 1. Upstream build (ad-hoc + restricted entitlement) - blocked

- `bin/wine --version` -> `wine-12.0-rc3`, rc 0. (This is the small linker-signed
  `bin/wine` launcher; it exits before creating a prefix or spawning the app
  loader, so it does not prove PE execution.)
- `wine.app/Contents/MacOS/wine --version` -> **rc 137 (SIGKILL)** both in the
  build tree (with `_CodeSignature`) and installed (after copying
  `_CodeSignature`). AMFI kills the ad-hoc-signed binary that claims the
  restricted `com.apple.developer.cross-architecture-support` entitlement.
- `WINEPREFIX=.wine-kamadori-arm64 bin/wine wineboot -u` -> **rc -9 (SIGKILL)**;
  prefix `.wine-kamadori-arm64` is never created.
- Running any PE under the arm64 Wine, all with rc 137 / -9 and no output:
  `hello_arm64.exe`, `hello_arm64ec.exe`, `hello_x64.exe`, `hello_x86.exe`,
  `cmd /c ver`, and `game/Kamadori/age.exe` (from its own directory with
  `LC_ALL=ja_JP.UTF-8`). `investigation/arm64/verify-arm64.sh` reproduces this
  (`build/wine-12-arm64/verify.log`, exit code 1).
- `/usr/bin/log show` did not expose a readable AMFI denial line for the kill,
  but the sequence (ad-hoc restricted entitlement killed; re-signed without the
  entitlement -> `--version` succeeds) isolates it.

### 2. Diagnostic: remove the restricted entitlement (not a fix)

To check whether the kill was caused specifically by the entitlement, the
installed `wine.app` was re-signed `codesign -s - -f` (ad-hoc, **no
entitlements**; original restored afterwards):

- `wine.app/Contents/MacOS/wine --version` -> `wine-12.0-rc3`, rc 0 (it runs).
- Direct `wine.app/Contents/MacOS/wine hello_arm64.exe` -> rc 1 with:

```text
err:virtual:map_fixed_area out of memory for 0x7ffe0000-0x7ffe1000
err:virtual:virtual_alloc_first_thread_data wine: failed to map the shared user data: c0000017
```

- `bin/wine hello_arm64.exe` -> rc -9 (SIGKILL).
- A tiny arm64 C probe calling `posix_spawnattr_set_4k_page_size_np(&attr)` then
  `posix_spawn("/usr/bin/true", ...)` without entitlement printed
  `set_4k_page_size_np=0 (ok)`, `posix_spawn=88 (Malformed Mach-o file)`:
  4K-page spawning is denied without the entitlement. Wine's `preloader_exec`
  then falls back to `execv` of the loader, and the process still fails before
  Wine can initialize (`USER_SHARED_DATA` at 0x7ffe0000 cannot be mapped).

Conclusion: on unmodified macOS 27 without a provisioning profile/identity,
native arm64 Wine 12 cannot reach the point of executing any Windows PE,
aarch64 or x86. The only sanctioned fixes are an Apple Developer signing
identity + provisioning profile with the Cross-architecture Compatibility
Framework capability (official wiki: paid account currently) passed as
`CODESIGN_IDENTITY` / `PROVISIONING_PROFILE` at configure/build time (and
correct bundle installation/signing), or disabling SIP/AMFI (not recommended,
not done here).

### 3. 32-bit x86 `age.exe` specifically

- `game/Kamadori/age.exe` and `agerc.dll` are PE32 i386 (GUI subsystem; imports
  d3d9, winmm, IMM32, kernel32, user32, gdi32, etc.).
- On this Mac the arm64 loader dies on the entitlement/PAGEZERO problem above
  before any machine-type check, so no Wine "bad EXE format" message can even
  be reached.
- Even with a properly provisioned signed loader, this arm64-only build cannot
  run `age.exe` as-is: there are no `i386-unix`/`i386-windows` modules and no
  32-bit `xtajit.dll` x86 emulator in upstream Wine. ARM64EC does not cover
  i386 apps. Running 32-bit x86 Windows binaries on ARM64 Wine needs a
  community stack (Wine `--enable-archs=aarch64,arm64ec,i386` + FEX's
  `libwow64fex.dll` as `xtajit.dll`, plus signed entitled loader); that is
  outside upstream Wine 12 and would still require the Apple entitlement on
  this Mac. The existing x86_64 Wine under Rosetta 2 remains the verified
  working route for Kamidori.

## ARM64EC / hybrid experiment

A second out-of-tree configure/build was run in
`build/wine-12-arm64/arm64ec-build` (not installed; the main aarch64 install in
`.local/wine-12-arm64` was left untouched) with `--enable-archs=aarch64,arm64ec`
and llvm-mingw on `PATH`. Configure accepted both targets with llvm-mingw
20261215:

```text
PE_ARCHS = aarch64 arm64ec
CXX_PE_ARCHS = aarch64 arm64ec x86_64
aarch64_CC = aarch64-w64-mingw32-clang
arm64ec_CC = arm64ec-w64-mingw32-clang; arm64ec_TARGET = arm64ec-windows
x86_64_CC = x86_64-w64-mingw32-gcc (extra arch used for hybrid ARM64X linking)
```

`make -j8` ran from 16:39:44 to 16:48:41 (8m57s), `MAKE_EXIT:0`, no `error:`
lines (logs: `build/wine-12-arm64/arm64ec-build/{configure,build}.log`).
Artifacts inspected:

- 805 `aarch64-windows` dirs and 620 `arm64ec-windows` object dirs; 593 built
  DLLs (all placed under `aarch64-windows`).
- Core modules became **ARM64X hybrid PEs**: `ntdll.dll` and `kernelbase.dll`
  report `Format: COFF-ARM64X`, `Machine: IMAGE_FILE_MACHINE_ARM64X (0xA64E)`,
  with `CHPEMetadata` code maps containing `ARM64`, `ARM64EC` and `X64` ranges
  (e.g. ntdll: `0x10000-0x82BA8 ARM64`, `0x83000-0xF0F78 ARM64EC`,
  `0xF1000-0x113530 X64`).
- `dlls/xtajit64/aarch64-windows/xtajit64.dll` was built and reports
  `Format: COFF-ARM64EC`, `Machine: IMAGE_FILE_MACHINE_ARM64EC (0xA641)`,
  `CHPEMetadata` with `ARM64EC` + `X64` code map ranges. Its strings include
  `x64 emulation not implemented`, matching `dlls/xtajit64/cpu.c` where
  `DispatchJump`, `RetToEntryThunk`, `ExitToX64` and `BeginSimulation` call
  `ERR("x64 emulation not implemented")` and `NtTerminateProcess(1)`. To run
  x86_64 apps this slot must be replaced by an external emulator such as FEX's
  `libarm64ecfex.dll` (as `xtajit64.dll`) or Apple's CrossArchitecture
  framework, and Wine still needs the signed entitlement to launch.
- There is **no `i386-windows` output** (`i386-windows: 0` directories) and no
  32-bit `xtajit.dll`. ARM64EC is the Windows ARM64 ABI for mixing native
  ARM64/ARM64EC libraries with emulated **x86_64** application code; it does
  not run 32-bit i386 applications such as `age.exe`. Those need a separate
  WoW64 + FEX (`libwow64fex.dll` as `xtajit.dll`) + i386 PE stack, as used by
  community ARM64 engines.
- The ARM64EC build was not installed or launched; the same entitlement blocker
  applies to its loader. It is build-level evidence for what ARM64EC can and
  cannot cover.

## Recommended next steps

1. **For Kamidori: stay on the existing x86_64 Wine 12.0-rc3 under Rosetta 2**
   (`.local/wine-12`, `.wine-kamadori`, `wine-local/` scripts/docs). Do not
   switch the game setup to native ARM64.
2. If native ARM64 Wine is ever wanted (for native ARM64 Windows apps, or to
   prepare for a future where Rosetta 2 is reduced in macOS 28):
   - Obtain a paid Apple Developer account (or wait for upstream support of
     the free-account `com.apple.developer.cross-architecture-support-unmanaged`
     entitlement), create an App ID with "Cross-architecture Compatibility
     Framework", register this Mac's Provisioning UDID
     (`00008103-001D45DA023B001E`), create/download a development provisioning
     profile and certificate, then rebuild with
     `CODESIGN_IDENTITY="Apple Development: ..."` and
     `PROVISIONING_PROFILE=/path/to/profile` (and ensure installed
     `wine.app/Contents` includes `_CodeSignature` and
     `embedded.provisionprofile`; verify with `codesign --verify --strict`).
   - For x86/x86_64 Windows apps, evaluate a community FEX/ARM64EC engine
     (Bridgeplay, MacBox, fractuscontext wine-darwin-nix) rather than upstream
     Wine alone; expect the same entitlement requirement and extra moving
     parts.
3. Do not disable SIP/AMFI on this machine for this purpose.

## Reproduce

```sh
./investigation/arm64/build-wine-arm64.sh        # llvm-mingw + arm64 FreeType + arm64 Wine -> .local/wine-12-arm64
./investigation/arm64/verify-arm64.sh            # builds 4 test PEs, checks arch/signing/host policy, tries them (exits 1 while blocked)
```

Logs: `build/wine-12-arm64/{configure,build,install,verify}.log`; arm64ec
experiment under `build/wine-12-arm64/arm64ec-build/`.

## Suggested .gitignore additions

The current working `.gitignore` already ignores `/third_party/wine/`, `/build/`,
`/.local/` and `/.wine-kamadori/`, which covers `build/wine-12-arm64/` and
`.local/wine-12-arm64/`. `/.wine-kamadori-arm64/` is **not** covered by
`/.wine-kamadori/` and should be added if an arm64 prefix is ever created:

```gitignore
/.wine-kamadori-arm64/
```

`investigation/arm64/ARM64.md` and `investigation/arm64/` are deliverables and should be
tracked. No tracked root files were modified for this investigation.

## Sources

- WineHQ homepage / release announcements for 11.23 (2026-11-27), 12.0-rc1
  (2026-12-04), 12.0-rc2 (2026-12-11), 12.0-rc3 (2026-12-18):
  https://www.winehq.org/
- Wine-Devel "Wine on ARM64 macOS" (Brendan Shanks, Aug 2026) and MR12716
  ("Add support for ARM64 on macOS", merged for 11.23):
  https://list.winehq.org/hyperkitty/list/wine-devel@list.winehq.org/thread/CKG5CEN2BE5VRXZ7O7NX4YUSBH3247WH/
- Wine wiki (cloned to `build/wine-12-arm64/wiki` from
  `https://gitlab.winehq.org/wine/wine.wiki.git`):
  `MacOS-Building/ARM64-Provisioning-Profiles.md`, `MacOS-Building.md`,
  `Emulation.md`, `ARM64EC-Toolchain.md`, `ARM64.md`
- Wine 12.0-rc3 source in `third_party/wine`: `configure.ac`, `loader/Makefile.in`,
  `loader/wine_arm64_entitlements.plist`, `dlls/xtajit64/{cpu.c,Makefile.in}`,
  `dlls/wow64/Makefile.in`, `dlls/wow64cpu/Makefile.in`, `dlls/ntdll/loader.c`,
  `dlls/ntdll/unix/loader.c`, `loader/wine.inf.in`, `tools/makedep.c`
- llvm-mingw 20261215 release:
  https://github.com/mstorsjo/llvm-mingw/releases/tag/20261215
- Bridgeplay ARM64 engine docs (FEX + ARM64EC + signed loader):
  https://github.com/raymondchins/Bridgeplay/blob/main/docs/ARM64-ENGINE.md
- MacBox GDK native ARM64 notes (entitlement/provisioning, CrossArchitecture):
  https://github.com/srt54558/macbox-gdk/blob/main/docs/macos-arm64.md
- fractuscontext/wine-darwin-nix README (AMFI kills ad-hoc Wine 11.23+):
  https://github.com/fractuscontext/wine-darwin-nix
- NixOS Discourse "X86_64-darwin removal and Wine" (provisioning profile
  worked; App ID/profile machine-bound):
  https://discourse.nixos.org/t/x86-64-darwin-removal-and-wine/77532
- FreeType 2.15.0 announcement (2026-10-12): https://freetype.org/
