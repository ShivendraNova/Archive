import io
import struct
import subprocess
import sys
import tempfile
from pathlib import Path
import pycdlib

app = Path(sys.argv[1]).resolve()
engine = app / "archive-engine.exe"

def run(*args, ok=True):
    proc = subprocess.run([engine,*args], capture_output=True, stdin=subprocess.DEVNULL, timeout=40)
    assert (proc.returncode == 0) == ok, (args, proc.stderr[-300:])
    return proc.stdout

with tempfile.TemporaryDirectory() as t:
    root = Path(t)
    payload = bytes(range(256))*128
    sample = root / "TEST.BIN"
    sample.write_bytes(payload)
    for fmt in ("zip","7z","tar","gz","bz2","xz","iso","nb0","pack"):
        path = root / ("TEST.BIN."+fmt)
        if fmt == "iso":
            iso = pycdlib.PyCdlib()
            iso.new()
            iso.add_fp(io.BytesIO(payload),len(payload),iso_path="/TEST.BIN;1")
            iso.write(str(path))
            iso.close()
        elif fmt == "nb0":
            path.write_bytes(struct.pack("<5I48s",1,0,len(payload),0,0,b"TEST.BIN")+payload)
        elif fmt == "pack":
            path.write_bytes(struct.pack("<4sII56sII",b"PACK",12,64,b"TEST.BIN",76,len(payload))+payload)
        else:
            run("a","--",path,sample)
        assert b"Path = " in run("l","-slt","-ba","--",path)
        run("t","--",path)
        out=root/fmt
        run("x","-spd","-aos",f"-o{out}","--",path)
        assert [p.read_bytes() for p in out.rglob("*") if p.is_file()] == [payload],fmt
        print(fmt,"matched")
    for name,offset in [(b"../bad",0),(b"test",999999)]:
        broken=root/"broken.nb0"
        broken.write_bytes(struct.pack("<5I48s",1,offset,1,0,0,name)+b"x")
        run("x",f"-o{root}/reject","--",broken,ok=False)
        assert not (root/"reject").exists()
    print("Invalid paths and offsets rejected")
