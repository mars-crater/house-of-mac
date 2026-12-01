"""Compare the public House Party DLC catalog with the signed-in Mac Steam client."""
import ctypes
import json
import os
from pathlib import Path
from urllib.request import urlopen


def main():
    app = "611790"
    with urlopen(f"https://api.steamcmd.net/v1/info/{app}", timeout=15) as response:
        info = json.load(response)["data"][app]
    catalog = set(info["extended"]["listofdlc"].split(","))
    depots = {entry["dlcappid"]: entry for entry in info["depots"].values()
              if isinstance(entry, dict) and "dlcappid" in entry and "public" in entry.get("manifests", {})}
    if catalog != depots.keys():
        raise SystemExit("Public DLC list and public depot manifests differ; review the catalog")

    os.environ.update(SteamAppId=app, SteamGameId=app)
    steam = Path.home() / "Library/Application Support/Steam/Steam.AppBundle/Steam/Contents/MacOS"
    library = ctypes.CDLL(str(steam / "Frameworks/Steam Helper.app/Contents/MacOS/libsteam_api.dylib"))
    library.SteamAPI_InitSafe.restype = ctypes.c_bool
    if not library.SteamAPI_InitSafe():
        raise SystemExit("Steam client unavailable; entitlement unknown")
    try:
        getter = getattr(library, "SteamAPI_SteamApps_v009", None) or library.SteamAPI_SteamApps_v008
        getter.restype = ctypes.c_void_p
        apps = getter()
        if not apps:
            raise SystemExit("Steam apps interface unavailable; entitlement unknown")
        owns = library.SteamAPI_ISteamApps_BIsSubscribedApp
        installed = library.SteamAPI_ISteamApps_BIsDlcInstalled
        for fn in (owns, installed):
            fn.argtypes = [ctypes.c_void_p, ctypes.c_uint32]
            fn.restype = ctypes.c_bool
        print("DLC\tmanifest\towned\tinstalled in native Steam library")
        for key in sorted(catalog, key=int):
            manifest = depots[key]["manifests"]["public"]["gid"]
            print(f"{key}\t{manifest}\t{owns(apps, int(key))}\t{installed(apps, int(key))}")
    finally:
        library.SteamAPI_Shutdown()


if __name__ == "__main__":
    main()
