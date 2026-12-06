"""Run the portable scheduler test and the three Blackfin simulator tests."""
from pathlib import Path
import argparse
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
args=argparse.ArgumentParser()
args.add_argument("--open-field",required=True,type=Path)
of=args.parse_args().open_field.resolve()
sdk=of/"open-xy/local/toolchain/bin"
with tempfile.TemporaryDirectory() as tmp:
    out=Path(tmp)
    def run(cmd):
        subprocess.run(cmd,cwd=root,check=True)
    run(["c++","-std=c++11","-O2","-Wall","-Wextra","-Werror","tests/core.cpp","-o",out/"core"])
    run([out/"core"])
    groups={"pages":["src/art.cpp","src/playback.cpp","art.s"],"audio":[],"reader":[]}
    for name,extra in groups.items():
        binary=out/(name+".bfin")
        run([sdk/"bfin-elf-g++","-msim","-O2","-std=gnu++0x","-DHOST_TEST","-DOP1F_HOST",
             "-fno-exceptions","-fno-rtti","-I"+str(of/"module"),"tests/"+name+".cpp",*extra,"-o",binary])
        run([sdk/"bfin-elf-run",binary])
