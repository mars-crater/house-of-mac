# House Party on Apple silicon

This unofficial port recompiles the Windows x64 edition of *House Party*
into an arm64 Mac app. It has loaded Original Story saves and run gameplay on
an Apple M3 without Wine or Rosetta. It targets **House Party 1.5.2.14289**
(Steam app **611790**, Unity **2022.3.62f2**). The translations and fixes are
tied to that build; a newer Steam download is not a drop-in replacement.

**Performance status:** On the Apple M3, the current setup falls short of
the 70 FPS average target while walking at 1920×1080, even on the Potato
preset with 50% FSR scaling. The setup is being revised to improve both
average FPS and frame-time consistency during gameplay.

**Ownership and game files.** The maintainer does not own *House Party*.
The game and its content belong to Eek! Games and their respective rights
holders. This repository does not distribute the game's copyrighted files:
no game executables, Unity assets, stories, DLC, or prebuilt game bundle.
You need your own licensed [Steam copy of House Party](https://store.steampowered.com/app/611790/House_Party/).

## License

The original porting code, scripts, and documentation are open source under
the [MIT License](LICENSE). Anyone, including Eek! Games, can use, modify,
and distribute them commercially without asking permission. MIT requires
keeping the copyright and license notice with copies or substantial portions.

**For the House Party team:** If Eek! Games wants to use the maintainer's
original work without even that notice requirement, just
[send a request](https://github.com/mars-crater/house-of-mac/issues/new).
Upon request, the maintainer grants Eek! Games permission to use, copy,
modify, sublicense, and distribute that work for any purpose. No separate
approval, fee, credit, or publication of changes is required. The work is
provided as is, without warranty.

That additional permission covers only rights the maintainer controls.
Third-party components retain their own licenses and notices. Neither grant
licenses the game, its assets or DLC, or code generated from its binaries.

## What powers the port

| Project | Role |
|---|---|
| [Recomp-Framework (pinned revision)](https://github.com/NightSightProductions/Recomp-Framework/tree/80ab744ff1fbd67ff40676b4f6e212c41ff88e32) | Translates Windows x64 machine code into C and provides the Windows runtime APIs. Apple Clang compiles the result for arm64. |
| [DXVK-macOS (pinned revision)](https://github.com/Gcenx/DXVK-macOS/tree/8f1e28deed3ad30802f7e1bdff428ec14e6e7817) | This fork of [DXVK](https://github.com/doitsujin/dxvk) translates the game's Direct3D 11 calls to Vulkan. The port builds and translates a matching pair of DXGI and D3D11 DLLs. |
| [Vulkan-Loader](https://github.com/KhronosGroup/Vulkan-Loader) and [MoltenVK](https://github.com/KhronosGroup/MoltenVK) | The loader selects MoltenVK, which translates Vulkan to Metal on the Mac GPU. |
| [Capstone](https://github.com/capstone-engine/capstone), [LIEF](https://github.com/lief-project/LIEF), [UnityPy](https://github.com/K0lb3/UnityPy) | Disassemble x86-64 code, read Windows binaries, and inspect Unity assets, respectively. |
| [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw), [LLVM/Clang](https://github.com/llvm/llvm-project), [uv](https://github.com/astral-sh/uv) | Build Windows DLLs, compile the native app, and provision the Python translation environment. [Vulkan-Tools](https://github.com/KhronosGroup/Vulkan-Tools) was used to check the driver separately. |

The framework also references [dxbc-spirv](https://github.com/doitsujin/dxbc-spirv),
[SPIRV-Cross](https://github.com/KhronosGroup/SPIRV-Cross),
[FFmpeg](https://github.com/FFmpeg/FFmpeg), and
[Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers). They are
upstream dependencies, not four extra apps you need to install.

## Build and play from a fresh checkout

### 1. Prepare the Mac

Use an Apple silicon Mac with macOS 26 or newer, Xcode Command Line Tools
(`xcode-select --install`), native Homebrew, and the Steam desktop client.
The commands below assume a fresh checkout and the standard arm64 Homebrew
prefix (`/opt/homebrew`). Run shell commands from the repository root.

```sh
git clone https://github.com/mars-crater/house-of-mac.git
cd house-of-mac
git submodule update --init vendor/Recomp-Framework
brew install uv vulkan-loader molten-vk meson ninja glslang
uv venv --python 3.11 .venv
uv pip install --python .venv/bin/python capstone==5.0.6 lief==0.16.6 UnityPy==1.25.4
```

### 2. Install the tested Windows game data through Steam

Sign in to the Mac Steam client with the account that owns the game. In
Terminal run `open 'steam://open/console'`, then enter these commands **in
the Steam console**. Wait for Steam to print the download directory for
each depot. The last number on each line pins the tested manifest.

```text
download_depot 611790 611791 2121367616345410477
download_depot 611790 611799 3792763159313354363
```

The first is the base game; the second supplies the official stories and
languages (without it the story selector is empty). The test install also
included the optional Explicit Content Add-On. If you own it and want to
include it, enter `download_depot 611790 944540 1737372676988932567`.
Steam downloads these Windows files without installing a playable Mac app.

Back in Terminal, set `content` to the **parent** of the `depot_611791`
directory Steam printed. Create a separate working copy next to the future
app so the original downloads stay intact:

```sh
content="/absolute/path/from/Steam/steamapps/content/app_611790"
ln -s "$content/depot_611791" input
mkdir -p build-mac/depot
for id in 611791 611799; do
  rsync -r --ignore-existing "$content/depot_$id/" build-mac/depot/
  .venv/bin/python tests/content.py "$id" "$content/depot_$id" build-mac/depot || break
done
```

Both checks should pass (257 base files and 555 story files) before you
continue. For the optional add-on, repeat the `rsync` and check with
`id=944540` (11 files).

### 3. Build the matching graphics DLLs

The DXVK-macOS release omits DXGI. Build **both** x64 DLLs from the pinned
source, with this repository's Apple unified-memory patch. Install the
**UCRT** [LLVM-MinGW toolchain](https://github.com/mstorsjo/llvm-mingw/releases)
for your build host (tested version `20261117`) and put its `bin` directory
first on `PATH`. The fork's `build-win64.txt` resolves the
`x86_64-w64-mingw32-*` tools from there. A legacy MSVCRT build failed at
startup. The DLLs can also be cross-built on Linux and copied to the same
`build/dxvk/apple/x64/` directory on the Mac.

```sh
mkdir -p build/dxvk/apple/x64
src=build/dxvk/apple/source
git clone https://github.com/Gcenx/DXVK-macOS.git "$src"
git -C "$src" checkout --detach 8f1e28deed3ad30802f7e1bdff428ec14e6e7817
git -C "$src" submodule update --init --recursive
git -C "$src" apply "$PWD/tools/dxvk-apple-unified-memory.patch"
# The pinned config.cpp uses the standard algorithms without including their header.
sed -i.bak '1i\
#include <algorithm>
' "$src/src/util/config/config.cpp"
out=build/dxvk/apple/obj
meson setup "$out" "$src" --cross-file "$src/build-win64.txt" --buildtype release \
  -Denable_dxgi=true -Denable_d3d11=true -Denable_d3d9=false -Denable_d3d10=false
meson compile -C "$out"
cp "$out/src/dxgi/dxgi.dll" "$out/src/d3d11/d3d11.dll" build/dxvk/apple/x64/
```

### 4. Translate, package, and launch

```sh
make gen gen-unityplayer gen-baselib gen-gameassembly gen-vuplexwebviewwindows \
  gen-dxgi gen-d3d11 PYTHON=.venv/bin/python
make -j2 app BUILD=build-mac GAME_EXE=build-mac/depot/HouseParty.exe \
  CC=clang PYTHON=.venv/bin/python
codesign --verify --deep --strict build-mac/HouseParty.app
open "$PWD/build-mac/HouseParty.app"
```

Keep the `.app` beside `depot/`; the Finder launcher looks for the game data
there. For an Applications or Dock shortcut, point it to that built app.
Keep Steam signed in for the Steam bridge. Start **Original Story**, or use
**Load Game** if you already have saves. The port's save folder is
`~/Library/Application Support/house-party-recomp/c/Saves/`; the runtime log
is `~/Library/Logs/house-party-recomp.log`.

Once built, **just open the app to play**. After editing native port code,
rerun the packaging command; add `APP_FILE=HousePartyTest` to try a separate
bundle without replacing the working one. Regenerate the relevant translations
if you change translator code or inputs.

## Display and performance

The Finder app requests **1920×1080** and shows an FPS counter in the upper
left. Press **Control–Command–F** or use the **View** menu to toggle fullscreen.
Unity stores its resolution choice as an index into the available display modes.
If the picture changes size after loading a save, check the resolution again in
Settings. To see what the game actually used, run this after loading:

```sh
grep 'vkCreateSwapchainKHR(' "$HOME/Library/Logs/house-party-recomp.log" | tail -1
```

Output resolution and render scale are separate: with 50% FSR scaling, the
3D scene is rendered at a lower resolution and upscaled for display. As a
reference point, two stationary Original Story tests on an Apple M3 averaged
41–43 FPS at 1080p output on Potato with 50% FSR, VSync off, and no frame cap.
These are stationary measurements; frame rates while walking vary.

## Troubleshooting and verification

| Symptom | What to check |
|---|---|
| The app cannot find the game | Keep `HouseParty.app` and `depot/` in the same folder. Check that `depot/HouseParty.exe` exists there. A Finder alias can point to the app without moving it. |
| The story selector is empty | Stage the official stories depot (`611799`) as described in step 2 and rerun its content check. The base depot alone does not include Original Story. |
| Load Game closes before the save list appears | Quit any running copy and open the exact bundle built in step 4. The current source includes a fix for a Unity font rasterizer crash when drawing the list. |

For more detail, the port writes `~/Library/Logs/house-party-recomp.log`;
Unity writes `build-mac/depot/Eek/House Party/Player.log` when using the layout
above. If reporting a problem, include the macOS version, Mac chip, the step
that failed, and the relevant log lines. Remove personal paths before sharing.

To check a build on your own Mac, quit the game, then run the menu smoke test
from the repository root:

```sh
.venv/bin/python tests/menu_smoke.py build-mac/HouseParty.app
```

To test loading and quitting, substitute a path to one of **your own** `.save`
files below. The test copies it to a temporary save folder and uses separate
preferences. It prints the directory containing its logs and screenshots.

```sh
.venv/bin/python tests/load_save.py --quit build-mac/HouseParty.app \
  "/path/to/your/save.save"
```
