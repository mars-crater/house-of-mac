"""Load the single copied save through the Load Game picker."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

from menu_smoke import frame_written, text, version


def run(app, save, profile=False, quit_test=False):
    if subprocess.run(["pgrep", "-x", "HouseParty"], stdout=subprocess.DEVNULL).returncode == 0:
        raise SystemExit("A game instance is using the player and runtime logs")
    out = Path(tempfile.mkdtemp(prefix="load-save-", dir=app.parent))
    print(f"Evidence: {out}", flush=True)
    saves = out / "data/c/Saves"
    saves.mkdir(parents=True)
    shutil.copy2(save, saves / save.name)
    runtime = Path.home() / "Library/Logs/house-party-recomp.log"
    player = app.parent / "depot/Eek/House Party/Player.log"
    originals = {path: version(path) for path in (runtime, player)}
    before, after = out / "loaded.ppm", out / "escape.ppm"
    script = (f"0:wait-file={out}/Disclaimer,7000:click,0:wait-file={out}/MainMenu,"
              f"25000:click=19x54,3000:click=24x50,115000:click,0:wait-file={out}/GameMain,70000:shot={before},"
              f"{35000 if profile else 5000}:esc,5000:shot={after}")
    env = dict(os.environ, HOUSEPARTY_DATA_DIR=str(out / "data"), HOUSEPARTY_TRACE_SCENES="1",
               HOUSEPARTY_BENCHMARK_PREFS="1", RT_INPUT_SCRIPT=script)
    if quit_test:
        env["RT_INPUT_SCRIPT"] += f",0:wait-file={out}/quit,0:close"
    if profile:
        env.update(RT_FPS="1", RT_LOGTIME="1")
    with (out / "launcher.log").open("w") as stream:
        proc = subprocess.Popen([app / "Contents/MacOS/HouseParty"], env=env,
                                stdout=stream, stderr=subprocess.STDOUT)
        try:
            deadline = time.monotonic() + 480
            while time.monotonic() < deadline and proc.poll() is None:
                rt = text(runtime) if version(runtime) != originals[runtime] else ""
                unity = text(player) if version(player) != originals[player] else ""
                for scene in ("Disclaimer", "MainMenu", "GameMain"):
                    if f"[scene] loaded Assets/Scenes/{scene}.unity " in rt:
                        (out / scene).touch(exist_ok=True)
                if (f"loading file: {save.stem}".casefold() in unity.casefold()
                        and (out / "GameMain").exists() and f" -> {after}\n" in rt
                        and frame_written(before) and frame_written(after)):
                    print("PASS: save selected, GameMain loaded and frames presented after Escape")
                    if profile:
                        interval = rt.split(f" -> {before}\n", 1)[-1].split("[input] esc", 1)[0]
                        samples = [line for line in interval.splitlines() if "[fps]" in line]
                        # The first five-second interval can include screenshot readback.
                        print("Post-load frame timing (first interval discarded):")
                        print("\n".join(samples[1:]) or "No complete timing intervals")
                    if quit_test:
                        (out / "quit").touch()
                        status = proc.wait(timeout=60)
                        if status != 0:
                            raise SystemExit(f"Crash on quit: exit={status}")
                        print("PASS: game window closed and process exited with status 0")
                    return
                time.sleep(1)
            raise SystemExit(f"Load did not reach both post-load frames; exit={proc.poll()}")
        finally:
            if proc.poll() is None:
                proc.terminate()
                proc.wait()
            for path, old in originals.items():
                if path.exists() and version(path) != old:
                    shutil.copy2(path, out)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path)
    parser.add_argument("save", type=Path)
    parser.add_argument("--profile", action="store_true",
                        help="record an extra 30 seconds of post-load frame timing before Escape")
    parser.add_argument("--quit", action="store_true", help="require clean window-close shutdown after load")
    args = parser.parse_args()
    run(args.app.resolve(), args.save.resolve(strict=True), args.profile, args.quit)
