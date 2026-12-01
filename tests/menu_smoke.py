"""Launch the packaged arm64 port without arguments; test the disclaimer-to-menu path."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time


def version(path):
    try:
        info = path.stat()
        return info.st_ino, info.st_mtime_ns
    except FileNotFoundError:
        return None


def text(path):
    return path.read_text(errors="replace") if path.exists() else ""


def frame_written(path):
    if not path.exists():
        return False
    with path.open("rb") as stream:
        if stream.readline() != b"P6\n":
            return False
        width, height = map(int, stream.readline().split())
        if stream.readline().strip() != b"255":
            return False
        pixels = stream.read()
    return (width > 0 and height > 0 and len(pixels) == width * height * 3
            and pixels.count(pixels[:3]) != width * height)


def run(app, select_story, confirm_character, start_game):
    exe = app / "Contents/MacOS/HouseParty"
    subprocess.run(["codesign", "--verify", "--strict", app], check=True)
    if subprocess.check_output(["lipo", "-archs", exe], text=True).strip() != "arm64":
        raise SystemExit("Expected a thin arm64 executable")
    if subprocess.run(["pgrep", "-x", "HouseParty"], stdout=subprocess.DEVNULL).returncode == 0:
        raise SystemExit("A game instance is using the shared player and runtime logs")
    depot = app.parent / "depot"
    runtime = Path.home() / "Library/Logs/house-party-recomp.log"
    player = depot / "Eek/House Party/Player.log"
    initial = {p: version(p) for p in (runtime, player)}
    out = Path(tempfile.mkdtemp(prefix="house-party-smoke-", dir=app.parent))
    print(f"Evidence: {out}", flush=True)
    frame = out / "menu.ppm"
    selected = out / "selected.ppm"
    options = out / "options.ppm"
    script = f"35000:click,40000:shot={frame}"
    if select_story:
        script += f",5000:click=19x43,30000:shot={selected}"
    if confirm_character:
        # Confirm in the character selector opens the first-time options.
        script += f",4000:click=28x69,18000:shot={options}"
    ready = out / "options-ready"
    loaded = out / "game-loaded"
    before = out / "before-escape.ppm"
    after = out / "after-escape.ppm"
    if start_game:
        script += (f",0:wait-file={ready},2000:click=12x69,0:wait-file={loaded},"
                   f"8000:shot={before},6000:esc,6000:shot={after}")
    env = dict(os.environ, RT_INPUT_SCRIPT=script, HOUSEPARTY_TRACE_SCENES="1")
    with (out / "launcher.log").open("wb") as stream:
        proc = subprocess.Popen([exe], stdout=stream, stderr=stream, env=env)
        try:
            checks = {"startup": False}
            deadline = time.monotonic() + (365 if start_game else 175 if confirm_character else 140)
            while time.monotonic() < deadline and proc.poll() is None:
                rt, unity = [text(p) if version(p) != initial[p] else "" for p in (runtime, player)]
                checks = {
                    "scratch depot": f"[boot] game folder {depot}\n" in rt,
                    "Unity entry": "entered UnityMain2" in rt,
                    "managed runtime": "entered il2cpp_init" in rt,
                    "presentation": "[vulkan] present #10 -> 0" in rt,
                    "Steam online": "Logged into Steam successfully" in unity,
                    "input": "<RI> Input initialized." in unity and "[input] click" in rt,
                    "menu": "Set Rich Presence: In Main Menu" in unity,
                    "frame": f" -> {frame}\n" in rt and frame_written(frame),
                }
                if select_story:
                    checks["character selector"] = "[menu] GameMenu.ToggleCharacterSelect" in rt
                    checks["original story selected"] = "Set Rich Presence: Playing Original Story" in unity
                    checks["new selection frame"] = (
                        checks["frame"] and f" -> {selected}\n" in rt and frame_written(selected)
                        and frame.read_bytes() != selected.read_bytes()
                    )
                if confirm_character:
                    checks["character confirmation"] = "[menu] GameMenu.StartGame" in rt
                    checks["first-time options"] = "[menu] GameMenu.TogglePreSessionOptions visible=1" in rt
                    checks["options frame captured"] = (
                        checks["new selection frame"] and f" -> {options}\n" in rt and frame_written(options)
                        and selected.read_bytes() != options.read_bytes()
                    )
                if start_game:
                    if checks["first-time options"] and not ready.exists():
                        ready.touch()
                    checks["gameplay scene"] = "[scene] loaded Assets/Scenes/GameMain.unity " in rt
                    if checks["gameplay scene"] and not loaded.exists():
                        loaded.touch()
                    checks["before Escape"] = f" -> {before}\n" in rt and frame_written(before)
                    checks["after Escape"] = f" -> {after}\n" in rt and frame_written(after)
                if all(checks.values()):
                    print("PASS:", ", ".join(checks))
                    return
                time.sleep(1)
            missing = [k for k, v in checks.items() if not v]
            raise SystemExit(f"FAIL: exit={proc.poll()}, missing {', '.join(missing)}")
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(10)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
            for path in initial:
                if path.exists() and version(path) != initial[path]:
                    shutil.copy2(path, out)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path)
    parser.add_argument("--select-story", action="store_true", help="also click the story and capture the resulting frame")
    parser.add_argument("--confirm-character", action="store_true",
                        help="also confirm the default character and capture the next screen")
    parser.add_argument("--start-game", action="store_true",
                        help="start from first-time options and capture GameMain before and after Escape")
    args = parser.parse_args()
    run(args.app.resolve(), args.select_story or args.confirm_character or args.start_game,
        args.confirm_character or args.start_game, args.start_game)
