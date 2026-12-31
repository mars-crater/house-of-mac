"""Read-only inspection of Steam depot 611791, manifest 2121367616345410477."""
import hashlib
import struct
import sys
from collections import Counter
from pathlib import Path

import lief
import UnityPy

root = Path(sys.argv[1])
files = sorted(p for p in root.rglob("*") if p.is_file())
size = sum(p.stat().st_size for p in files)
print(f"{len(files)} files, {size} bytes")
if size != 6233459705:
    sys.exit("Total differs from the manifest's uncompressed size")

# Fingerprint both paths and contents for comparison with the pinned depot.
tree = hashlib.sha256()
for path in files:
    with path.open("rb") as stream:
        digest = hashlib.file_digest(stream, "sha256").digest()
    tree.update(path.relative_to(root).as_posix().encode() + b"\0" + digest)
print("Tree SHA-256:", tree.hexdigest())
if tree.hexdigest() != "ad2bc1d7cfe38952bd07cad1589dda7793c41da47684c92c2205a6a082091081":
    sys.exit("File paths or contents differ from the expected fingerprint for depot 611791")

data = root / "HouseParty_Data"
settings = UnityPy.load(str(data / "globalgamemanagers"))
build = next(o for o in settings.objects if o.type.name == "BuildSettings")
print("Unity:", build.assets_file.unity_version)
config = build.read_typetree()
print("Graphics APIs:", config["m_GraphicsAPIs"], "Scenes:", config["scenes"])
builtins = UnityPy.load(str(data / "Resources/unity_builtin_extra"))
print("Built-in shader platforms:", Counter(
    tuple(o.read_typetree()["platforms"]) for o in builtins.objects if o.type.name == "Shader"
))
with (data / "il2cpp_data/Metadata/global-metadata.dat").open("rb") as stream:
    magic, version = struct.unpack("<II", stream.read(8))
print(f"IL2CPP metadata: magic={magic:#x}, version={version}")

for name in ("HouseParty.exe", "UnityPlayer.dll", "GameAssembly.dll", "baselib.dll"):
    pe = lief.PE.parse(str(root / name))
    print(name, hex(pe.optional_header.sizeof_image), [imp.name for imp in pe.imports])
    if pe.has_exports:
        print("Startup exports:", [(e.name, hex(e.address)) for e in pe.get_export().entries
                                   if e.name in ("il2cpp_init", "UnityMain", "UnityMain2")])
