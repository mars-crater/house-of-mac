# House Party — Apple silicon startup experiment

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
