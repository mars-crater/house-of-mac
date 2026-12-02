# House Party — Apple silicon startup experiment

On Shade, open **`build-mac/HouseParty.app`** for the GPU version. For an
explicit software-renderer comparison only, launch that same executable with
`VK_DRIVER_FILES=/opt/homebrew/opt/mesa/share/vulkan/icd.d/lvp_icd.aarch64.json`.
For frame timing, set `RT_FPS=1` before launch. The current build uses the
patched DXVK-macOS pair in `build/dxvk/apple/x64`, with
`tools/dxvk-apple-unified-memory.patch` applied before compiling DXGI.
Older DXVK 3.1.1 and separate M3 app paths below are historical experiments.

**Shade M3 milestone: 40 FPS average in the Original Story couch save.**
The Finder launch uses three Unity job workers, `-force-gfx-direct`, and
`MVK_CONFIG_USE_METAL_ARGUMENT_BUFFERS=0`. On Potato with the game's 50%
FSR scale, VSync off and frame caps disabled, two independent loads produced
1920×1080 output and averaged 43.1 and 41.4 FPS over eight five-second
intervals each, excluding the screenshot interval. Slowest interval: 39.8
FPS; worst individual frame: 118 ms. See `build-mac/render-test-7io11suu`
and `build-mac/render-test-o37l5lp6`. A third replay with the final Finder
launch arguments averaged 40.4 FPS (39.6–41.7 across five-second intervals;
one 183 ms frame), in `build-mac/render-test-qlmeed63`. This is a stationary scene benchmark,
not a 40 FPS minimum throughout the story.

On shutdown, GameAssembly's managed worker uses an FH4 catch for
`NativeThreadAbortException`. The port runs the pinned wait-path cleanup
and resumes the worker's normal detach epilogue. Exiting translated threads
also deliver GameAssembly's thread-detach notification before waking joiners.
On Shade, window close exited 0 both from the menu and from the loaded
couch save (`build-mac/render-test-cznskjnq`). `tests/load_save.py --quit`
checks for a clean exit from a copied save.

With the game window focused, press **Control–Command–F** to enter or leave
macOS fullscreen. The same command is available in the **View** menu.

A small **FPS** readout in the upper-left counts successful Vulkan presents.
The Finder app requests 1920×1080. The game also reapplies a saved *mode
index* when loading a scene. On Shade the old default at index 1 selected
1440×936. The port now advertises Full HD and selects it once from the game's
actual mode list for its startup default; subsequent Settings changes use
the game's own selection logic.

The translated DLL runtime caches successful indirect-call lookups per thread.
To compare against binary search, launch with `HOUSEPARTY_DISABLE_LOOKUP_CACHE=1`.
On Shade, four quick-save replays in off/on/on/off order produced 1920×1080
gameplay frames without a fullscreen toggle or Metal capture. In the
reverse-order pair (`build-mac/render-test-dnkj_xjf` / `render-test-xdyxjweg`),
both runs averaged about 19 FPS, while median process CPU dropped from 235%
to 194% with caching. System GPU utilization was about 99% in both.

Set `HOUSEPARTY_FPS_LABEL=0` when launching from Terminal to hide it. For repeatable
performance comparisons, pass `--profile` to the save-load test below.
It prints five-second FPS and worst-frame measurements from the same
post-load view, excluding startup and the first screenshot interval. Inspect
`loaded.ppm` to confirm the same scene and camera before comparing runs.

To exercise save loading with a private copy and capture post-load frames:

```sh
.venv/bin/python tests/load_save.py build-mac/HouseParty.app \
  "$HOME/Library/Application Support/house-party-recomp/c/Saves/quick save.save"
```

In the original failing Shade run (`build-mac/load-crash.6Z49Ya`), Unity
read `quick save`, loaded Original Story, and reached GameMain before
`CancellationToken.ThrowIfCancellationRequested` in `RuntimeBuildAsync.MoveNext`
escaped the translated process. The pinned game's FH4 handler marks this
cloth build canceled and cleans it up. The port now takes the same path for
that method's cancellation checks, leaving other exception types alone.
`build-mac/load-save-inlwytig` on Shade contains a passing replay of a copy
of the same quick save. The runtime logged handled async cancellations and
continued presenting. `loaded.ppm` shows Rachael on the couch with dialogue
choices; `escape.ppm` shows the subsequent dialogue after the input interval.

Automatic graphics defaults use Unity's active device vendor, CPU count,
physical RAM and graphics budget. The Apple medium default requires at
least eight logical CPUs, 16 GiB RAM and 6 GiB graphics budget; otherwise
the game keeps its conservative default. These are startup policy thresholds,
not measured FPS guarantees. Saved graphics selections still take precedence.

This project builds the Windows x64 launcher and UnityPlayer as separate translations.
The first runtime checkpoint is a hit on `F_160808690`, the body of Unity's
`UnityMain2` export. The playability checkpoint is `Assets/Scenes/GameMain.unity`
loaded with working input. The first checkpoint passed on Shade; no playable
scene or input has been observed.

## Reproduce the input and translation

The framework is a git submodule at `80ab744ff1fbd67ff40676b4f6e212c41ff88e32`.
The input is Steam app 611790, depot 611791, manifest 2121367616345410477.
From the project directory on Miranda:

```sh
git submodule update --init vendor/Recomp-Framework
ln -s /home/ate/house-party-depot-611791 input
uv venv --python 3.11 .venv
uv pip install --python .venv/bin/python capstone==5.0.6 lief==0.16.6 UnityPy==1.25.4
mkdir -p build
.venv/bin/python inspect_depot.py input > build/depot.log
make gen PYTHON=.venv/bin/python > build/gen.log 2>&1
make gen-unityplayer PYTHON=.venv/bin/python > build/gen-unityplayer.log 2>&1
make gen-baselib gen-gameassembly PYTHON=.venv/bin/python > build/gen-il2cpp.log 2>&1
```

On the Mac, point `input` at the original depot instead. `inspect_depot.py`
opens files only for reading. Miranda's 257 files total 6,233,459,705 bytes,
matching the uncompressed size for this exact manifest in
[Steam app metadata](https://api.steamcmd.net/v1/info/611790). The tree fingerprint is
`ad2bc1d7cfe38952bd07cad1589dda7793c41da47684c92c2205a6a082091081`.
Shade's original produced the same file count, byte count and tree fingerprint,
confirming byte-for-byte transfer equality for every named file. This is a
comparison against the Mac original, not Steam's individual file hashes.

### Why these modules

* The launcher's IAT binds `unityplayer.dll!UnityMain2` at `0x14000e240`.
  The UnityPlayer module's strong import forwarder calls `rt_module_call` at
  `0x160808690` (RVA `0x808690`, also exported as `UnityMain`).
  `EXTRA_LIBS_FORCE` keeps its registration constructor and strong symbol.
* Unity **2022.3.62f2**: `globalgamemanagers` → `BuildSettings.m_GraphicsAPIs`
  is `[2]` (D3D11), and all 31 shaders in `unity_builtin_extra` list only
  shader compiler platform `4` (D3D11). `UnityPlayer.dll` contains strings
  `d3d11.dll` and `D3D11CreateDevice`. Its OpenGL imports and `force-glcore`
  string do not establish that the game's shaders work with OpenGL. The x64
  framework supplies WGL and Vulkan but no native D3D11 device implementation.
* `GameAssembly.dll` exports `il2cpp_init` (RVA `0x359df0`), imports `baselib.dll`,
  and is accompanied by `il2cpp_data/Metadata/global-metadata.dat` (magic
  `0xfab11baf`, version 31) and assembly resource files. The player contains
  `GameAssembly.dll` and `il2cpp_init` strings. For the later managed startup
  milestone, GameAssembly's mapped size (`0x4378000`) **alone** exceeds the
  framework's `0x4000000` reserved DLL segment. Plan a larger reservation and
  nonoverlapping rebases before depending on predictable mapping; the runtime
  tries a non-fixed `mmap` outside the reservation. After the first Unity
  startup run, module rules were added for baselib (`0x162000000`) and
  GameAssembly (`0x164000000`) to test that fallback. Steam, Burst, audio and
  Vuplex/CEF plugins are present; their startup order is untested.
* The translator reports unsupported instructions (including AVX in both
  modules). Those reports are static, not evidence that startup executes one.
  The launcher has 403 function table entries and UnityPlayer 59,794. A scan
  of the generated C found a body for every table entry and every direct
  guest-function call in each image; this does not validate indirect calls.

## Compile checks on Miranda

```sh
uv pip install --python .venv/bin/python ziglang==0.15.2
make -j8 build/libgame.a build/libunityplayer.a \
  CC='.venv/bin/python -m ziglang cc -target aarch64-macos' \
  GEN_CFLAGS='-O0 -g0 -mmacosx-version-min=26.0 -Ivendor/Recomp-Framework/runtime -Wno-parentheses-equality' \
  > build/cross-archives.log 2>&1
make runtime > build/runtime.log 2>&1
```

The archive build completed: `build/libgame.a` (3 objects, 9.6 MiB) and
`build/libunityplayer.a` (201 objects, 4.5 GiB at `-O0`). The module's
`tables.o` defines `_I_unityplayer_dll_UnityMain2` as a strong symbol; the
Mach-O arm64 object `build/gen_unityplayer/code_0075.o` defines `_F_160808690`.
These are static compile checks, not a linked executable or a runtime trace.

`make runtime` on Miranda fails generating `gl_thunks.h`: `xcrun: No such
file or directory`, then `OpenGL.framework/Headers/gl3.h` not found. The
Linux cross-compile checks guest C; it cannot exercise Apple's runtime.

## Native runtime evidence on Shade

The ad-hoc signed `build-mac/HouseParty.app` passed `codesign --verify`.
From the Shade workspace:

```sh
RT_WATCHDOG=10 HOUSEPARTY_STEAM_OFFLINE=1 \
  build-mac/HouseParty.app/Contents/MacOS/HouseParty \
  "$PWD/build-mac/depot/HouseParty.exe" "$PWD/build-mac/depot"
```

`unity-entry.log` records the rebased UnityPlayer loading and the `UnityMain2`
probe firing before a null write in `F_160355960+0x100`. The Mac crash report
confirms a native arm64 process with `F_160808690` on the stack. Implementing
`GetNativeSystemInfo` using the framework's existing x64 `GetSystemInfo`
advanced the next run to Unity's allocator configuration and an explicit
fatal error (`unity-sysinfo.log`):

```text
[HouseParty] entered UnityMain2 at 0x160808690
[win32] LoadLibrary(GameAssembly.dll) -> not available
[user32] MessageBox "Fatal error": Failed to load il2cpp
```

No renderer failure was observed in either run.

### IL2CPP build result

The module build translated 164,445 GameAssembly and 1,789 baselib functions.
The framework's non-fixed mapping returned `0x164d80000` rather than the
requested `0x164000000` (`unity-il2cpp.log`). The project Makefile now reserves
`0x8400000` bytes for DLL images in both the Mach-O layout and loader. After
`make app BUILD=build-mac CC=clang PYTHON=.venv/bin/python`, the runtime
loaded both modules and emitted `[HouseParty] entered il2cpp_init at 0x164359df0`.
`unity-reserved.log` then showed a null COM token dereference. Reporting
`E_NOTIMPL` for the unavailable context reached the metadata mapping request
(`unity-context.log`; `unity-mapping.log` identifies `global-metadata.dat`).
`CreateFileMappingW` now calls the framework's existing file mapping implementation.

With these changes the app remains in `il2cpp_init` for over two minutes.
`unity-metadata.log` and the two-second macOS sample `metadata-sample.txt`
pin the main thread to `F_1643f88f0` querying the preceding VM region via
`VirtualQuery`. The guest instruction at RVA `0x3f894f` tests `PAGE_READWRITE`
and the loop walks backward while the region is writable and unguarded. The
pinned implementation reports a committed, writable 4 KiB page even for
untracked addresses. The watchdog stayed there; the test process was stopped
after sampling (exit 143). This is before a scene or input test. The next
isolated test is to compare `VirtualQuery` results against actual mapped and
free ranges at a writable allocation boundary on Shade, then rerun the same
app with accurate region extents and protections.

### Finder launch and next failure

`finder-startup.log` confirms the picker accepted the selected depot, and
`finder-sample.txt` shows the same `VirtualQuery` loop as the command-line run.
`virtual_query.c` retains tracked guest allocations and uses `mach_vm_region`
to distinguish host mappings, their protection, and free ranges for other
addresses. On Shade the old `input` symlink no longer resolved, so the build
used `make app GAME_EXE=build-mac/depot/HouseParty.exe BUILD=build-mac CC=clang
PYTHON=.venv/bin/python`. With the same scratch-depot launch, this passed
the loop but aborted during garbage collection (exit 134, `unity-vm.log`):

```text
[rt] unimplemented import kernel32.dll!GetThreadContext (return 0x164400167)
[user32] MessageBox "Fatal error in GC": SuspendThread loop failed
```

In the pinned runtime `SuspendThread` only returns zero; it does not stop a
running guest thread. IL2CPP retries suspend/context/resume up to 1,000,000
times. The next isolated test needs two guest threads: park one, capture its
actual x64 stack pointer and integer registers at a consistent point, and
resume it. Returning a fabricated context would make GC root scanning unsafe.

### Graphics startup on Shade

The macOS report for binary UUID `8FBB8DE3-0E31-3E4B-94C4-0242C05D3886`
matches the GC abort above. Both worker threads were in `WaitForSingleObjectEx`.
`gc_threads.c` now snapshots guest registers on entry to that wait and prevents
a held worker returning to guest code until resumed. This handles the observed
GC call site's integer-register reads only; it cannot suspend arbitrary running
guest threads. Rebuilt and verified with `make app GAME_EXE=build-mac/depot/HouseParty.exe
BUILD=build-mac CC=clang PYTHON=.venv/bin/python` and `codesign --verify build-mac/HouseParty.app`.

The default scratch launch now initializes Unity's Input System and two-worker
PhysX dispatcher and creates a `UnityWndClass` window. Unity's own log reports
`d3d11: failed to load directx dlls (80029c4a)` and `InitializeEngineGraphics failed`.
Repeating the identical command with `-force-glcore` reports `Forced GfxDevice
'OpenGL Core' was not built from editor, shaders will not be available`.
Neither run rendered a scene. The runtime logs are `unity-gc.log` and
`unity-glcore.log`; the preserved Unity player logs are `graphics-default.log`
and `graphics-glcore.log` in the Shade workspace. Next renderer checkpoint:
a translated x64 D3D11/DXGI implementation must enumerate an adapter and
create a D3D11 device on Shade before attempting full scene startup.

### Translated D3D11 device experiment

Used the official DXVK v3.1.1 release, matching the framework's DXVK gitlink
`b1a1c99ab52b687cf950d62c88bc2fa316b41663`. On Miranda:

```sh
mkdir -p build/dxvk
gh release download v3.1.1 -R doitsujin/dxvk -p dxvk-3.1.1.tar.gz -D build/dxvk
echo '40565b4a724aadc4433fa4e010b4b23916d9b1f1baeee64e17186db94f54e608  build/dxvk/dxvk-3.1.1.tar.gz' | sha256sum -c -
tar xzf build/dxvk/dxvk-3.1.1.tar.gz -C build/dxvk
make gen-dxgi gen-d3d11 PYTHON=.venv/bin/python
.venv/bin/python -m ziglang cc -target x86_64-windows-gnu \
  -isystem .venv/lib/python3.11/site-packages/ziglang/lib/libc/include/any-windows-any \
  -O1 -funwind-tables -nostdlib -Wl,--entry,probe_entry -Wl,--subsystem,console \
  tests/d3d11_device.c -lkernel32 -o build/dxvk/probe.exe
# The framework reads a full 4096-byte first page even for a shorter PE.
.venv/bin/python -c 'from pathlib import Path; p=Path("build/dxvk/probe.exe"); f=p.open("ab"); f.write(bytes(max(0,4096-p.stat().st_size))); f.close()'
.venv/bin/python vendor/Recomp-Framework/tools/recomp64.py build/dxvk/probe.exe build/dxvk/probe-gen
```

Copy generated directories, `build/dxvk`, and project sources to the Shade workspace.
Use the system driver for this experiment (Homebrew Mesa 26.3.1, without the
framework's game-specific Mesa patches):

```sh
brew install mesa vulkan-loader vulkan-tools
make -j4 app build-mac/device-probe BUILD=build-mac GAME_EXE=build-mac/depot/HouseParty.exe CC=clang PYTHON=.venv/bin/python
export RT_MODULE_DIR="$PWD/build/dxvk/dxvk-3.1.1/x64"
export RT_VULKAN_LIB=/opt/homebrew/opt/vulkan-loader/lib/libvulkan.1.dylib
export VK_DRIVER_FILES=/opt/homebrew/opt/mesa/share/vulkan/icd.d/kosmickrisp_mesa_icd.aarch64.json
build-mac/device-probe "$PWD/build/dxvk/probe.exe" "$PWD/build-mac/depot"
HOUSEPARTY_STEAM_OFFLINE=1 build-mac/HouseParty.app/Contents/MacOS/HouseParty \
  "$PWD/build-mac/depot/HouseParty.exe" "$PWD/build-mac/depot"
```

The first D3D11 DLL startup fault (`unity-dxvk.log`, `F_162ce7160+1212`)
disappeared after binding DXVK's UCRT memory primitives to their vcruntime
implementations. Both the probe and Unity then created a Vulkan instance
through the translated DLLs. DXVK detected the Apple M3 but rejected the
adapter before returning it to D3D11. `dxgi-kk.log` reports missing
`fillModeNonSolid`; `dxgi-mvk.log`, from repeating the probe with the
MoltenVK ICD, reports missing `geometryShader`. Native `vulkaninfo` confirms
the feature bits (KosmicKrisp: both false; MoltenVK: only fillModeNonSolid true).
The pinned DXVK requires both in `src/dxvk/dxvk_device_info.cpp`. Its failure
path then branches to untranslated DXGI code at `0x162542655` constructing
“Failed to initialize DXVK.” Fixing that branch alone cannot create a device.
See `probe-dxvk.log`, `probe-mvk.log`, and `unity-dxvk-crt.log`. The probe
did not reach either success marker on those two drivers.

### Positive device and presentation test on Shade

The Homebrew Mesa installation also provides Lavapipe, a CPU Vulkan
driver. `probe-lvp-exit.log` records adapter enumeration, D3D11 feature
level 11_0 device creation, and `[boot] entry returned 0` after releasing
the device. Unity separately reports `[level 11.1]` on llvmpipe. In
`unity-callback.log`, the runtime created an 800×450 three-image swapchain
and reported `present #1 -> 0`. This is a real presentation milestone,
not evidence of a playable scene. These tests did not use Wine or Rosetta.

In addition to the generation steps above, run on Miranda:

```sh
make gen-unityplayer gen-vuplexwebviewwindows PYTHON=.venv/bin/python
```

Sync those generated directories and project sources to Shade. From the
Shade workspace, with the original depot still separate from `build-mac/depot`:

```sh
export RT_MODULE_DIR="$PWD/build/dxvk/dxvk-3.1.1/x64"
cp build-mac/depot/HouseParty_Data/Plugins/x86_64/VuplexWebViewWindows.dll \
  "$RT_MODULE_DIR/vuplexwebviewwindows.dll"
export RT_VULKAN_LIB=/opt/homebrew/opt/vulkan-loader/lib/libvulkan.1.dylib
export VK_DRIVER_FILES=/opt/homebrew/opt/mesa/share/vulkan/icd.d/lvp_icd.aarch64.json
export HOUSEPARTY_STEAM_API="$HOME/Library/Application Support/Steam/Steam.AppBundle/Steam/Contents/MacOS/Frameworks/Steam Helper.app/Contents/MacOS/libsteam_api.dylib"
export SteamAppId=611790 SteamGameId=611790
unset HOUSEPARTY_STEAM_OFFLINE
make -j4 app build-mac/device-probe GAME_EXE=build-mac/depot/HouseParty.exe BUILD=build-mac CC=clang PYTHON=.venv/bin/python
build-mac/device-probe "$PWD/build/dxvk/probe.exe" "$PWD/build-mac/depot"
build-mac/HouseParty.app/Contents/MacOS/HouseParty \
  "$PWD/build-mac/depot/HouseParty.exe" "$PWD/build-mac/depot" \
  -screen-fullscreen 0 -screen-width 800 -screen-height 450
```

Unity loaded the translated Vuplex plugin, identified House Party
1.5.2.14289 and HDRP Medium, and confirmed a successful login through the
running Mac Steam client. The game's own log still reports failed raw
mouse/keyboard registration and TLS certificate decoding. `unity-ccd.log`
records a successful present before a UnityPlayer MMX instruction trap.

On Shade, the workspace is `/Users/ate/Developer/house-of-mac/startup.aFJoUY`.
`uname -m` reported `arm64`, `sw_vers` reported macOS 27.2.1 (26B131), and
`xcrun clang --version` reported Apple clang 21.0.0. The Python 3.13 venv
has arm64 wheels for the pinned Capstone and LIEF. `input` points to the
original Steam depot; `cp -Rc "$(cd input && pwd -P)" build-mac/depot` made
a separate APFS clone for execution. The C generated on Miranda and the
framework's runtime, tools, build rules and Vulkan headers were copied to
the workspace. `make -j3 runtime BUILD=build-mac CC=clang PYTHON=.venv/bin/python`
passed there (`runtime.log`). LLDB over SSH could not obtain permission even
to launch a trivial arm64 test program. `unityplayer.probes` therefore emits
`[HouseParty] entered UnityMain2 at 0x160808690` from inside the translated
entry point without requiring a debugger. For the local native link:

```sh
make -j4 boot BUILD=build-mac CC=clang PYTHON=.venv/bin/python \
  GEN_CFLAGS='-O1 -g0 -arch arm64 -mmacosx-version-min=26.0 -Ivendor/Recomp-Framework/runtime -Wno-parentheses-equality' \
  > boot.log 2>&1
```

The pinned framework requires arm64, macOS 26+, Xcode Command Line Tools,
and the Python versions above. Verify `uname -m`, `sw_vers -productVersion`,
`xcode-select -p`, `xcrun --find clang`, and `xcrun --show-sdk-path`. Building
KosmicKrisp later also requires the Vulkan SDK, Homebrew `llvm`, `libclc`,
and `spirv-llvm-translator`. A Vulkan driver alone cannot implement D3D11.

Use the translation commands above, then build in a **fresh output directory**
so the native link never reuses Linux-produced archives. Run against a
scratch copy, since the runtime makes the game directory its working directory.

```sh
make -j4 boot BUILD=build-mac PYTHON=.venv/bin/python CC=clang
ditto "$(cd input && pwd -P)" build-mac/depot
file build-mac/boot
lldb -- build-mac/boot "$PWD/build-mac/depot/HouseParty.exe" "$PWD/build-mac/depot"
```

In LLDB, `breakpoint set --name F_160808690`, `run`, then `bt`. A hit proves
transfer into translated Unity code. Continue and record the first unresolved
call or fault before choosing a renderer or adding modules. For an untethered
strict run use `RT_STRICT=1 build-mac/boot "$PWD/build-mac/depot/HouseParty.exe"
"$PWD/build-mac/depot"`; stderr goes to `~/Library/Logs/house-party-recomp.log`
when it is not a terminal. The eventual packaging target is `make app BUILD=build-mac`
(`build-mac/HouseParty.app`, bundle ID `com.mars-crater.house-of-mac`).

### Shade: story content and optional DLC

The base depot alone has an empty story selector. With the licensed Steam
account signed in, these commands downloaded the official stories and the
separate Explicit Content Add-On, respectively:

```sh
/Applications/Steam.app/Contents/MacOS/steam_osx -console +download_depot 611790 611799 3792763159313354363
/Applications/Steam.app/Contents/MacOS/steam_osx -console +download_depot 611790 944540 1737372676988932567
```

After Steam's `logs/console_log.txt` reports completion, stage the files into
the scratch depot from the Shade build directory:

```sh
content="$HOME/Library/Application Support/Steam/Steam.AppBundle/Steam/Contents/MacOS/steamapps/content/app_611790"
for depot in 611799 944540; do
    rsync -r --ignore-existing "$content/depot_$depot/" build-mac/depot/
done
make -j3 app GAME_EXE=build-mac/depot/HouseParty.exe BUILD=build-mac CC=clang PYTHON=.venv/bin/python
open -n "$PWD/build-mac/HouseParty.app"
```

On Shade all 11 DLC files (1,248,948,520 bytes) matched Steam's copies by
SHA-256. `sysalloc-late.ppm` shows the rendered menu and `player-sysalloc.log`
records `Set Rich Presence: Playing Original Story`. Neither proves that the
DLC activates in gameplay. A later selection run (`original.log`) stopped in
`IKSolverFullBody.GetNode`; `GameMain` and player movement remain unverified.

### Public content inventory and regression checks (2026-12-01)

[App 611790 public branch metadata](https://api.steamcmd.net/v1/info/611790)
lists these Windows x64 depots. The names come from each DLC app's Steam
metadata. On Shade, native `ISteamApps::BIsSubscribedApp` returned true for
the base app and Explicit Content only. `BIsDlcInstalled(944540)` returned
false even with all 11 files present in the scratch depot: `download_depot`
does not install the Windows game in the Mac client's library.

| Depot | Content | Public manifest | Account / scratch depot |
|---|---|---|---|
| 611791 | House Party 1.5.2.14289 | 2121367616345410477 | Base game, 257 payload files |
| 611799 | Official stories and languages | 3792763159313354363 | Included, 555 files |
| 944540 | Explicit Content Add-On | 1737372676988932567 | Owned, 11 files |
| 1524910 | Detective Liz Katz in a Gritty Kitty Murder Mystery | 5852547333911730846 | Not subscribed |
| 1648810 | Doja Cat | 1426540514662524461 | Not subscribed |
| 2229630 | Halloween Holiday Pack | 5168707690587428021 | Not subscribed |
| 2229631 | Winter Holiday Pack | 8160269019673577839 | Not subscribed |
| 2363800 | Business and Pleasure Style Pack | 8578340142620792028 | Not subscribed |
| 2783130 | Valentine's Day Holiday Pack | 7537161770716929069 | Not subscribed |
| 3487780 | Supporter Pack | 9001128852420731654 | Not subscribed |
| 4055790 | Nocturnal Temptations | 543942588377942295 | Not subscribed |

The four installed stories are **Original Story**, **A Vickie Vixen
Valentine**, **Combat Training**, and **Date Night With Brittney**. File
presence does not verify scene loading, dialogue, animation, or DLC activation.

From the Shade build directory, with `content` set as above:

```sh
.venv/bin/python tests/steam_content.py
.venv/bin/python tests/content.py 611791 ../original/depot_611791 build-mac/depot
.venv/bin/python tests/content.py 611799 "$content/depot_611799" build-mac/depot
.venv/bin/python tests/content.py 944540 "$content/depot_944540" build-mac/depot
.venv/bin/python tests/menu_smoke.py build-mac/HouseParty.app
.venv/bin/python tests/menu_smoke.py --select-story build-mac/HouseParty.app
```

The content checks verify pinned tree hashes (both filenames and bytes)
and every corresponding file in the merged depot. The menu smoke test runs
the packaged executable without arguments, checks signing and architecture,
sends a click, and requires fresh Unity, Steam, input, presentation, menu,
and frame evidence. It leaves the logs and PPM in a new `house-party-smoke-*`
directory beside the app. It does not assert that a story is playable.
For a story-selection failure in `IKSolverFullBody.GetNode`, the probe at
`0x165ebdc92` records the chain and node indices and applicable bounds before
the original exception. Regenerate `gen_gameassembly` after changing probes.

Shade passed the three depot checks: **823 files, 7,730,080,259 bytes**.
The menu smoke passed with artifacts in `build-mac/house-party-smoke-klh7eqg2/`.
In a subsequent run `ik-content-menu.ppm` and `ik-content-late.ppm` showed
the transition to a rendered character model and gender selector; several
button labels were not visible. The `--select-story` check requires Original
Story rich presence and a different frame; inspect `selected.ppm` to verify
its contents. Its passing would not establish gameplay or visible DLC
activation. The project Steam bridge checks the native subscription and all
11 expected Explicit Content files before reporting that depot installed.

The recovered `char-confirm-late.ppm` shows the next checkpoint: the first-time
Original Story options (“Show Tutorials”, “Censor Nudity”, “Legacy Intimacy”).
`tests/menu_smoke.py --confirm-character build-mac/HouseParty.app` extends the
menu check to the options handler and a newly presented frame for a profile
that still shows those options. `GameMenu.StartGame` is also the callback for
character confirmation, so its first invocation alone is not evidence that
the gameplay scene loaded.

On a first-time profile, `tests/menu_smoke.py --start-game build-mac/HouseParty.app`
continues after the options handler reports visible. It waits for the actual
`SceneManager.Internal_SceneLoaded` callback with path `Assets/Scenes/GameMain.unity`
before requesting `before-escape.ppm` and `after-escape.ppm`. Inspect the frames
for an identifiable pause menu or other input response: animated frames can
differ even when no key is pressed.

On Shade, the pinned framework's `VirtualFree(MEM_DECOMMIT)` erased bytes
outside the requested 4 KiB guest page: byte 4096 changed when decommitting
`[0,4096)`. `tools/guest-decommit.patch` limits page replacement to full host
pages and zeroes only the requested portion of a partial page. The following
probe passed against the app's rebuilt `kernel32.o` and failed against the
unmodified framework object on the same Mac:

```sh
clang -arch arm64 -Wl,-dead_strip -Ivendor/Recomp-Framework/runtime \
  tests/decommit.c build-mac/fw/kernel32.o -o build-mac/decommit-test
build-mac/decommit-test
```

### Menu labels and character previews

The blank button labels in `level2` reference Unity's `LegacyRuntime` font
(path ID 10102 in `unity default resources`). It requests Arial and has no
embedded font data. The port exposes macOS's four Arial faces in the guest
`C:\Windows\Fonts` directory without replacing depot assets. The captured
`system-fonts-menu.ppm` shows New Game, Settings, DLC Status and Customize.

The earlier `customize-arrows.log` ends in an uncaught `OperationCanceledException`
from `ClothProcess.Init`. The pinned GameAssembly has a local FH4 catch for
the cancellation type; its continuation reloads `this` and finishes the
method. The translation now follows that continuation at its seven direct
cancellation sites. On Shade, `cloth-arrows.log` records four handled
cancellations and later presentations; `cloth-arrows-right.ppm` shows the
customizer and `cloth-arrows-end.ppm` the story character selector.

`player-options-start.log` confirms `Loaded Story: Original Story` and
`scene=GameMain`; the final screenshot in that run still showed “Finalizing
scene.” In a subsequent untimed Finder launch on Shade, the player reported
that the loading screen cleared. The same process (PID 183) was still running
8m57s after launch, with Original Story and `scene=GameMain` in `Player.log`.
That elapsed time includes the menus; the finalization duration was not measured.
A visible response to gameplay input has not been verified. Timed
test harnesses terminate their own process: use `open -n build-mac/HouseParty.app`
for a manual session with no automatic shutdown.

### Rendering performance on Shade

The app's default Vulkan driver (Lavapipe) renders on the CPU. `RT_FPS=1`
logs frame rates and frame times over five-second intervals. On Shade, the
menu selected a 1440×936 swapchain even with an 800×450 launch request.
At Potato quality, settled main-menu intervals measured 3.5–3.7 FPS with
FSR off and 6.7–6.9 FPS with the game's **50% FSR resolution scaling**.
The output resolution stayed the same; the 3D image is softer. Use the
graphics settings to change it back. Logs: `perf-base.log`, `perf-fsr.log`
and `player-perf-fsr.log` in the Shade workspace. These are menu figures.

For comparison with a smaller output surface, the display shim supports
`HOUSEPARTY_LOW_MODES=1`: add 800- and 960-wide modes at the panel aspect
ratio where the resulting height is at least 480. Unity stores the selected
resolution as a list index, so enabling this can change the selected size.
To test and see the actual swapchain and timing:

```sh
HOUSEPARTY_LOW_MODES=1 RT_FPS=1 build-mac/HouseParty.app/Contents/MacOS/HouseParty
```

### M3 hardware-rendering control

On Shade, the native Vulkan cube rendered 120 frames via Metal on the Apple
M3 and exited 0 in 2.57 s (including startup). This checks the hardware
driver independently of House Party, DXGI and D3D11; it is not game FPS.

```sh
VK_DRIVER_FILES=/opt/homebrew/opt/molten-vk/etc/vulkan/icd.d/MoltenVK_icd.json \
  /opt/homebrew/opt/vulkan-tools/cube/vkcube.app/Contents/MacOS/vkcube --c 120
```

Evidence: `build-mac/m3-probe/m3-cube-120.log` and `mvk-info.txt` in the
Shade workspace. MoltenVK reports `geometryShader=false`. The isolated
alternative under test is `Gcenx/DXVK-macOS` commit
`8f1e28deed3ad30802f7e1bdff428ec14e6e7817`: its D3D11 device setup only
requests geometry shaders if the adapter reports them. Its distribution
omits DXGI, so build **both DLLs from the same revision** for this probe.
The first matched pair (Debian Bookworm MinGW GCC, legacy MSVCRT) translated
and linked on Shade, but DXGI initialization called missing legacy CRT imports
including `_initterm`, `calloc`, `malloc`, and `__iob_func`, then faulted
before adapter enumeration. See `build-mac/m3-probe/probe.log`. This run
did not test the fork's actual device creation on the M3.

The matched pair rebuilt with LLVM-MinGW `20261117` (UCRT, add
`#include <algorithm>` to `src/util/config/config.cpp` for libc++) **did**
create a D3D11 feature-level 11_0 device: `build-mac/m3-ucrt-probe/probe.log`
records `vkCreateDevice(Apple M3, vendor 0x106b, api 1.1.357) -> 0` and
`[boot] entry returned 0`. The PE inputs under `build/gpu-probe/pe-ucrt`
are SHA-256 `a5d87bc877bb4f2de434c7ba817b3949db121e9f8c906b7e780d74ed2d1768f7`
(DXGI) and `eef08f7973df4b69380233d66f64cda9d101e1bbef03eee60459016136247df9`
(D3D11). Unity reported `Renderer: Apple M3` but initially aborted on a
Vulkan procedure lookup after destroying a temporary instance. Applying
`tools/vulkan-instance-lifetime.patch` to the isolated runtime's `vulkan.c`
keeps lookup from using that destroyed handle. The resulting signed arm64
test app (UUID `CFF0D364-AE99-3ED2-BA84-C41BCB219792`) rendered the disclaimer
at 1280×896 and about 60 FPS once warm. Screenshot and logs:
`build-mac/m3-ucrt-probe/house-party-smoke-yyumwdn0/`. The timed click
missed the disclaimer in this run; that FPS does not describe the 3D menu.

Launch the **experimental** app on Shade from the workspace with:

```sh
VK_DRIVER_FILES=/opt/homebrew/opt/molten-vk/etc/vulkan/icd.d/MoltenVK_icd.json \
  RT_FPS=1 build-mac/m3-ucrt-probe/HouseParty.app/Contents/MacOS/HouseParty
```
