"""Generate deterministic archive fixtures. Opaque payloads are not OEM firmware."""
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zipfile

engine = Path(sys.argv[1]).resolve() / "archive-engine.exe"


def check(*args, success=True):
    result = subprocess.run([engine, *args], capture_output=True,
                            stdin=subprocess.DEVNULL, timeout=30)
    if (result.returncode == 0) != success:
        raise RuntimeError((args, result.returncode, result.stderr[-250:]))
    return result.stdout


def hashes(root):
    return {f.relative_to(root).as_posix(): hashlib.sha256(f.read_bytes()).hexdigest()
            for f in root.rglob("*") if f.is_file()}


def exercise(root):
    entries = {"images/boot.img": bytes(range(256)) * 1200,
               "other/boot.img": b"Different partition",
               "empty.bin": b""}
    for suffix in ("ofp", "ops"):
        name = "synthetic." + suffix
        data = b"INVALID TEST DATA ONLY\n" + hashlib.shake_256(name.encode()).digest(8192)
        sample = root / name
        sample.write_bytes(data)
        entries["opaque/" + name] = data
        destination = root / ("reject-" + suffix)
        destination.mkdir()
        for op in ("l", "t"):
            check(op, "--", sample, success=False)
        check("x", "-o" + str(destination), "--", sample, success=False)
        assert not list(destination.iterdir()) and not list(root.glob(".archive-work-*"))
        print(suffix, "invalid input rejected; no partial output")
    for kind in ("zip", "nb0", "pack"):
        archive = root / ("fixture." + kind)
        if kind == "zip":
            with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
                for name, data in entries.items():
                    z.writestr(name, data)
        else:
            payload = bytearray()
            index = bytearray()
            for name, data in entries.items():
                if kind == "nb0":
                    index += struct.pack("<4I48s", len(payload), len(data), 0, 0, name.encode())
                else:
                    index += struct.pack("<56sII", name.encode(), 12 + len(payload), len(data))
                payload += data
            if kind == "nb0":
                archive.write_bytes(struct.pack("<I", len(entries)) + index + payload)
            else:
                archive.write_bytes(struct.pack("<4sII", b"PACK", 12 + len(payload), len(index)) + payload + index)
        listing = check("l", "-slt", "-ba", "--", archive).decode().replace("\\", "/")
        assert all("Path = " + name in listing for name in entries)
        check("t", "--", archive)
        for mode, selected in (("all", []), ("one", ["other/boot.img"]), ("folder", ["images"])):
            out = root / (kind + "-" + mode)
            check("x", "-spd", "-aos", "-o" + str(out), "--", archive, *selected)
            expected = {n: hashlib.sha256(v).hexdigest() for n, v in entries.items()
                        if not selected or n in selected or n.startswith(selected[0] + "/")}
            assert hashes(out) == expected, (kind, mode, hashes(out))
        print(kind, "listing, read, full, single and folder extraction matched SHA-256")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        exercise(Path(folder))
