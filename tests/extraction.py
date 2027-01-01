"""Exercise staged extraction against the packaged Windows engine and 7-Zip."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import zipfile


def run(command, **kwargs):
    result = subprocess.run(command, capture_output=True, text=True, **kwargs)
    if result.returncode:
        raise AssertionError(f"{command[0]} failed: {result.stderr[-500:]}")
    return result


def main():
    app = Path(sys.argv[1]).resolve()
    engine = app / "archive-engine.exe"
    with tempfile.TemporaryDirectory(prefix="archive-qa-") as temp:
        root = Path(temp)
        archive = root / "sample.zip"
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_STORED) as output:
            output.writestr("folder/sample.txt", "Complete archive data")
        destination = root / "complete"
        destination.mkdir()
        run([engine, "x", "-aos", f"-o{destination}", "--", archive])
        assert (destination / "folder" / "sample.txt").read_text() == "Complete archive data"
        assert not list(root.glob(".archive-work-*"))

        source = root / "protected.txt"
        source.write_text("Encrypted archive data")
        for kind, options in (
            ("7z", ["-mhe=on"]),
            ("zip", ["-mem=AES256"]),
        ):
            protected = root / f"protected.{kind}"
            run([app / "7z.exe", "a", f"-t{kind}", *options,
                 "-pTest-Only-123", protected, source])
            secret_destination = root / f"protected-{kind}"
            secret_destination.mkdir()
            env = dict(os.environ, ARCHIVE_PASSWORD_CHANNEL="1")
            wrong = subprocess.run(
                [engine, "x", f"-o{secret_destination}", "--", protected],
                input=b"wrong\n", capture_output=True, env=env,
            )
            assert wrong.returncode != 0
            assert not list(secret_destination.iterdir())
            listed = run([engine, "l", "-slt", "-ba", "--", protected],
                         input="Test-Only-123\n", env=env)
            assert "protected.txt" in listed.stdout
            run([engine, "t", "--", protected],
                input="Test-Only-123\n", env=env)
            run([engine, "x", f"-o{secret_destination}", "--", protected],
                input="Test-Only-123\n", env=env)
            assert (secret_destination / "protected.txt").read_text() == "Encrypted archive data"
            assert not list(root.glob(".archive-work-*"))

        rar = Path(__file__).parent / "fixtures" / "protected.rar"
        rar_destination = root / "protected-rar"
        rar_destination.mkdir()
        env = dict(os.environ, ARCHIVE_PASSWORD_CHANNEL="1")
        wrong = subprocess.run(
            [engine, "x", f"-o{rar_destination}", "--", rar],
            input=b"wrong\n", capture_output=True, env=env,
        )
        assert wrong.returncode != 0
        assert not list(rar_destination.iterdir())
        listed = run([engine, "l", "-slt", "-ba", "--", rar],
                     input="Test-Only-123\n", env=env)
        assert "Path = rar-secret.txt" in listed.stdout
        run([engine, "x", f"-o{rar_destination}", "--", rar],
            input="Test-Only-123\n", env=env)
        assert (rar_destination / "rar-secret.txt").read_text() == "RAR password extraction test"
        assert not list(root.glob(".archive-work-*"))

        occupied = root / "occupied"
        occupied.mkdir()
        (occupied / "existing.txt").write_text("Keep this file")
        rejected = subprocess.run(
            [engine, "x", f"-o{occupied}", "--", archive], capture_output=True, text=True
        )
        assert rejected.returncode != 0
        assert (occupied / "existing.txt").read_text() == "Keep this file"

        damaged = root / "damaged.zip"
        damaged.write_bytes(b"Invalid archive")
        failed = root / "failed"
        failed.mkdir()
        result = subprocess.run(
            [engine, "x", f"-o{failed}", "--", damaged], capture_output=True, text=True
        )
        assert result.returncode != 0
        assert not list(failed.iterdir())
        assert not list(root.glob(".archive-work-*"))

        large = root / "large.zip"
        with zipfile.ZipFile(large, "w", zipfile.ZIP_STORED, allowZip64=True) as output:
            with output.open("large.bin", "w", force_zip64=True) as item:
                block = bytes(1024 * 1024)
                for _ in range(256):
                    item.write(block)
        cancelled = root / "cancelled"
        cancelled.mkdir()
        child = subprocess.Popen(
            [engine, "x", f"-o{cancelled}", "--", large],
            stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
        )
        deadline = time.monotonic() + 20
        saw_partial = False
        while time.monotonic() < deadline and child.poll() is None:
            for stage in root.glob(".archive-work-*"):
                if (stage / "large.bin").exists():
                    saw_partial = True
                    break
            if saw_partial:
                break
            time.sleep(0.01)
        if not saw_partial:
            child.kill()
            child.wait()
            raise AssertionError("Extraction completed before a partial file could be observed")
        child.stdin.write(b"\x03")
        child.stdin.flush()
        child.stdin.close()
        code = child.wait(timeout=20)
        assert code == 254, code
        assert not list(cancelled.iterdir())
        assert not list(root.glob(".archive-work-*"))
        print("Extraction success, password-protected 7z/ZIP/RAR, failure, occupied destination and mid-file cancellation passed.")


if __name__ == "__main__":
    if os.name != "nt":
        raise SystemExit("Windows is required for this packaged engine test")
    main()
