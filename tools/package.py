"""Assemble bytecode player packages from an explicit distribution list.

Usage: python3 tools/package.py BUILD_DIR NEW_OUTPUT_DIR
Never pass a static player, original archive or generated pack.
"""
import argparse
import gzip
import hashlib
from pathlib import Path
import shutil
import tarfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
FILES = (
    "README.md", "LICENSE", "LICENSE-ADDENDUM.md", "NOTICE", ".recomp.json",
    "docs/versus.md", "docs/editions.md",
    "docs/screenshots/versus-menu.png",
    "docs/screenshots/versus-roster.png", "docs/screenshots/versus-powers.png",
    "docs/screenshots/versus-crossover.png", "docs/screenshots/android-versus.png",
    "docs/screenshots/versus-slade.png", "docs/screenshots/versus-red-x.png",
    "docs/setup.md", "docs/verification.md", "docs/enhancements.md",
    "docs/screenshots/setup.png", "docs/screenshots/title.png", "docs/screenshots/selection.png",
    "docs/screenshots/robin-vs-jinx.png", "docs/screenshots/robin-vs-jinx-hd.png",
    "docs/screenshots/raven-summon.png", "docs/screenshots/quick-settings.png",
    "docs/android.md", "docs/updates.md", "docs/screenshots/android-setup.png",
    "tests/replays.json", "tests/reference/LICENSE.txt",
    "tools/make_hd_digits.py", "tools/run_replays.py", "tools/verify_replay.py",
    "tools/inspect_edition.py",
)
BINARIES = ("OpenBattleBlitz", "bb_setup", "bb_headless", "bb_recomp", "bb_relay")
RECIPE = "recipes/hd-v1.obr"
RECIPE_SHA256 = "da260f406fb6b1e1a832f85270c7d0f534c19f525501ee8859ff2b2d1dedd4d0"


def digest(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()


def stage(build, output, system):
    win = system == "win64"
    files = {name: ROOT / name for name in FILES}
    if win:
        files["Setup-and-Play.cmd"] = ROOT / "Setup-and-Play.cmd"
    for name in BINARIES:
        binary = name + (".exe" if win else "")
        files[binary] = build / binary
    files[RECIPE] = build / RECIPE
    for key, path in files.items():
        if path.is_symlink() or not path.is_file() or path.stat().st_size == 0:
            raise ValueError(f"Missing or linked distribution file: {key}")
    if digest(files[RECIPE]) != RECIPE_SHA256:
        raise ValueError("Different HD recipe")
    folder = output / ("OpenBattleBlitz-" + system)
    folder.mkdir()
    for name, source in files.items():
        target = folder / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)
        target.chmod(0o755 if name in BINARIES else 0o644)
    sums = "".join(f"{digest(folder / key)}  {key}\n" for key in sorted(files))
    (folder / "SHA256SUMS.txt").write_bytes(sums.encode("utf8"))
    return folder, sorted([*files.keys(), "SHA256SUMS.txt"])


def archive(folder, names, system):
    # Stable member order, times and ownership. Verify the finished archive
    # against the files that were actually selected for distribution.
    members = [(folder / name, f"{folder.name}/{name}") for name in names]
    if system == "win64":
        target = folder.with_suffix(".zip")
        with zipfile.ZipFile(target, "x") as stream:
            for path, key in members:
                info = zipfile.ZipInfo(key)
                info.create_system = 0
                info.external_attr = 0x20
                stream.writestr(info, path.read_bytes(), compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
        with zipfile.ZipFile(target) as stream:
            if stream.namelist() != [key for _, key in members] or any(
                    stream.read(key) != path.read_bytes() for path, key in members):
                raise ValueError("ZIP verification failed")
    else:
        target = folder.with_suffix(".tar.gz")
        with target.open("xb") as file, gzip.GzipFile(filename="", mode="wb", fileobj=file, mtime=0) as gz:
            with tarfile.open(mode="w", fileobj=gz) as stream:
                for path, key in members:
                    info = tarfile.TarInfo(key)
                    info.mode = 0o755 if path.name in BINARIES else 0o644
                    info.size = path.stat().st_size
                    with path.open("rb") as data:
                        stream.addfile(info, data)
        with tarfile.open(target) as stream:
            if stream.getnames() != [key for _, key in members] or any(
                    stream.extractfile(key).read() != path.read_bytes() for path, key in members):
                raise ValueError("tar verification failed")
    return target


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--system", choices=("linux-x64", "win64", "both"), default="both")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    systems = ("win64", "linux-x64") if args.system == "both" else (args.system,)
    lines = []
    for system in systems:
        folder, names = stage(args.build, args.output, system)
        result = archive(folder, names, system)
        lines.append(f"{digest(result)}  {result.name}\n")
        print(f"Verified {len(names)} files in {result.name}")
    (args.output / "SHA256SUMS.txt").write_bytes("".join(lines).encode("ascii"))


if __name__ == "__main__":
    main()
