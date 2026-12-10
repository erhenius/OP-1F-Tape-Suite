"""Build the tape-suite pack and verify it against the pinned shipping binaries."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parent
ap = argparse.ArgumentParser()
ap.add_argument("--open-field", required=True, type=Path)
ap.add_argument("--eight", required=True, type=Path, help="released 8 tracks.pack")
ap.add_argument("--out", required=True, type=Path)
args = ap.parse_args()
of, eight, out = (p.resolve() for p in (args.open_field, args.eight, args.out))
os.chdir(root)
sys.path.insert(0, str(of / "tools"))
import pack_build as pb

def pinned(path, digest):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError(f"{path.name} differs from the verified release")
    return data

base = pinned(of / "builder/base.pack", "5e8851b2b432553494755ea3b1792dcdc52c9172522e347f8b926525bc364b55")
tracks = pinned(eight, "09ffae6d29aa08ddf309c57b04085062d6fbe11cf0f08b64cbc7d9e7cd8c52d7")
profile = json.loads((of / "profiles/op1f-1.7.3-n2.json").read_text())
pb.use_profile(profile)
recipe = pb.read_recipe(str(root / "recipe.json"))
cc = pb.toolchain("bfin-elf-g++")
assembler = pb.toolchain("bfin-elf-as")
with tempfile.TemporaryDirectory() as work:
    build = Path(work)
    generated = build / "card.s"
    subprocess.run([sys.executable,"-I","tools/pack_build.py","card","--recipe",str(root/"recipe.json"),"--out",str(generated)], cwd=of, check=True)
    objects = []
    for src in recipe["sources"]:
        source = generated if src == "card.s" else root / src
        obj = build / (source.name + ".o")
        if source.suffix == ".cpp":
            command = [cc,"-O2","-std=gnu++0x","-ffreestanding","-fno-exceptions","-fno-rtti","-fno-jump-tables","-fno-threadsafe-statics","-fno-asynchronous-unwind-tables","-fno-unwind-tables","-Wall","-Werror","-I"+str(of/"module"),"-c"]
        else:
            command = [assembler]
        subprocess.run(command+[str(source),"-o",str(obj)],check=True)
        objects.append(str(obj))
    data, summary = pb.build3(recipe,pb.os_id(profile["stock_sha256"]),work,objects=objects)
    # Loader order is lexical for feature packs. Only shipped pack images supply imports.
    packset = [tracks,base,data]
    room = pb.profile_window(profile, "pack_room")
    places = pb.places_of(packset,room)
    parsed = [pb.parse(p) for p in packset]
    names = pb.offered_names(parsed,places)
    f, body = parsed[-1]
    # Keep the suite binary independently resolvable against the shipping base.
    # Eight Tracks supplies the named pack dependency and the patched range reader.
    base_only = pb.offered_names([parsed[1]], [places[1]])
    non_base = [n for n, _ in f["lists"]["imports"] if n not in base_only]
    if non_base: raise ValueError(f"Tape Suite imports non-base symbols: {non_base}")
    if ("8 tracks",2,True) not in f["lists"]["works"]:
        raise ValueError("Tape Suite must require 8 tracks interface 2")
    missing = [n for n,required in f["lists"]["imports"] if required and n not in names]
    if missing: raise ValueError(f"Unresolved pack imports: {missing}")
    reference = pb.image(f,body,places[-1],names.get)
    strong,_ = pb.wanted_names(objects)
    _, linked = pb.link3(objects,places[-1],str(build/"n2"),strong,addresses={n:names[n] for n in strong},keep=False,room=room)
    if reference != linked+b'\0'*(-len(linked)%4): raise ValueError("N2 relocation mismatch")
    out.parent.mkdir(parents=True,exist_ok=True)
    out.write_bytes(data)
    subprocess.run([sys.executable,"-I","tools/pack_build.py","check","--pack",str(out)],cwd=of,check=True)
    print(summary,hashlib.sha256(data).hexdigest())
