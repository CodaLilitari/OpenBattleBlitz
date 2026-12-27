"""Check data-free setup, or pass --source for a full private installation."""
import argparse
import hashlib
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
from zipfile import ZipFile, ZIP_DEFLATED
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from run_replays import pack_identity

OBR = "da260f406fb6b1e1a832f85270c7d0f534c19f525501ee8859ff2b2d1dedd4d0"
PICTURE = "78ebfe2f768172c94e8e13d1fa18a02bc3933790ed505ad7b3a8d9aeceace1b8"
SOUND = "2dace8355f14f12bd97912311e071aa36cfdfb9f18c80b7b294aa08e8a1213f9"
MUSIC = {(8, m) for m in (49, 50, 51, 52, 53, 55, 56)}


def check(condition, label):
    if not condition:
        raise AssertionError(label)


def verify_recipe(path):
    data = path.read_bytes()
    check(hashlib.sha256(data).hexdigest() == OBR, "recipe fingerprint")
    check(data[:8] == b"OBBHD1\r\n", "header")
    i = 8
    ids = []
    for _ in range(135):
        c, m, n, source, master, length = struct.unpack_from("<HHI20s20sI", data, i)
        i += 52
        body = data[i:i+length]
        check(n > 0 and len(body) == length and source != master, "bad record")
        if (c, m) in MUSIC:
            check(length == 48, "only the dither parameters belong in a music record")
        else:
            check(len(zlib.decompress(body)) == n*2, "wrong correction count")
        i += length
        ids.append((c, m))
    check(set(ids) >= MUSIC and ids == sorted(set(ids)) and i == len(data), "unexpected records")


def test(binary, tmp, original):
    calls = 0
    local_bin = tmp / "tools" / binary.name
    local_bin.parent.mkdir()
    shutil.copy2(binary, local_bin)
    recipe = binary.parent / "recipes/hd-v1.obr"
    verify_recipe(recipe)
    root = tmp / "Play \u00e9 \u2605"
    marker = root / "active.txt"

    def call(*args, fail=False, contains=""):
        nonlocal calls
        calls += 1
        result = subprocess.run([local_bin, *args], cwd=tmp, timeout=90, capture_output=True)
        text = (result.stdout + result.stderr).decode("utf-8", "replace")
        check((result.returncode in (1, 2) if fail else result.returncode == 0) and contains in text,
              f"exit {result.returncode} {args}: {text!r}")

    def install(source, *options, **kwargs):
        call("install", source, root, *options, **kwargs)

    def current():
        version, game, textures, sounds, pic, snd = marker.read_text("ascii").split()
        check(version == "OBB-INSTALL-1", "format version")
        return root/game, root/textures, root/sounds, pic+snd

    call(fail=True, contains="Usage")
    call("check", root, fail=True)
    install(tmp / "missing.zip", "--hd", fail=True)
    install(tmp, "--bad-option", fail=True, contains="Usage")
    invalid = tmp / "partial.zip"
    with ZipFile(invalid, "w", compression=ZIP_DEFLATED) as z:
        z.writestr("wrapped/game.dcr", b"incomplete")
        z.writestr("unrelated.exe", b"ignored")
    install(invalid, "--hd", fail=True)
    call("digits", invalid, tmp/"digits", fail=True)
    check(not (tmp/"digits").exists(), "incomplete data produced textures")
    with ZipFile(invalid, "a") as z:
        z.writestr("duplicate/GAME.DCR", b"ambiguous")
    install(invalid, "--hd", fail=True, contains="duplicate")
    # The archived English movie also shipped as battleblitz.dcr. Never
    # silently choose one of two movies, including across folder boundaries.
    with ZipFile(invalid, "w") as z:
        z.writestr("web/BattleBlitz.DCR", b"one")
        z.writestr("desktop/game.dcr", b"another")
    install(invalid, "--original", fail=True, contains="duplicate game file game.dcr")
    ambiguous = tmp / "mixed"
    ambiguous.mkdir()
    (ambiguous / "battleblitz.dcr").write_bytes(b"one")
    (ambiguous / "GAME.DCR").write_bytes(b"another")
    install(ambiguous, "--original", fail=True, contains="duplicate game file game.dcr")
    check(not root.exists(), "invalid source created output")
    root.mkdir()
    marker.write_bytes(b"OBB-INSTALL-1 ../outside - - 0 0\n")
    call("check", root, fail=True, contains="Invalid installation record")
    marker.write_bytes(b"not a game record")
    if not original:
        print(f"Data-free recipe and setup checks passed ({calls} commands).")
        return

    # First installation defaults to both packs, while existing choices win on repair.
    recipe_copy = local_bin.parent / "recipes/hd-v1.obr"
    recipe_copy.parent.mkdir()
    shutil.copy2(recipe, recipe_copy)
    fresh = tmp / "fresh"
    call("install", original, fresh, contains="20 textures and 135 sounds")
    call("install", original, fresh, "--original", contains="0 textures and 0 sounds")
    call("install", original, fresh, contains="0 textures and 0 sounds")
    call("install", original, fresh, "--original", "--picture", fail=True, contains="Usage")
    recipe_copy.unlink()
    recipe_copy.parent.rmdir()

    # Refuse to replace somebody else's settings, even on a successful decode.
    install(original, "--original", fail=True, contains="unrelated")
    check(marker.read_bytes() == b"not a game record" and list(root.iterdir()) == [marker], "marker clobbered")
    marker.unlink()
    install(original, "--original", contains="0 textures and 0 sounds")
    game, _, _, toggles = current()
    check(toggles == "00" and len(list(root.iterdir())) == 2, "explicit original mode")
    check(len(list(game.iterdir())) == 13 and (game/"game.dcr").is_file(), "unexpected extracted set")
    first = marker.read_bytes()
    install(game, "--sound", fail=True, contains="hd-v1.obr")
    check(first == marker.read_bytes() and len(list(root.iterdir())) == 2, "missing recipe rollback")
    sidecar = local_bin.parent / "recipes/hd-v1.obr"
    sidecar.parent.mkdir()
    sidecar.write_bytes(recipe.read_bytes()[:-1])
    install(game, "--hd", fail=True, contains="Wrong HD sound recipe")
    check(first == marker.read_bytes() and len(list(root.iterdir())) == 2, "corrupt recipe rollback")
    call("check", root)
    shutil.copy2(recipe, sidecar)

    # A repack with a different layout must still work. Ignore all unrelated
    # files and flatten only the thirteen known names in the reference list.
    source = tmp / "nested data \u00e5.zip"
    def repack(alter, web=False):
        with ZipFile(source, "w", compression=ZIP_DEFLATED) as z:
            for path in game.iterdir():
                data = path.read_bytes()
                if alter and path.name == "char_shared.cct":
                    data = data[:-1]+bytes([data[-1]^1])
                name = "BattleBlitz.DCR" if web and path.name == "game.dcr" else path.name.upper()
                z.writestr("data/"+name, data)
            z.writestr("ignored/other.exe", b"not part of the game")
            z.writestr("extra/char_unknown.cct", b"unrelated cast")
    repack(True)
    install(source, "--hd", fail=True, contains="char_shared.cct")
    check(first == marker.read_bytes(), "different original changed settings")
    repack(False)
    install(source, "--hd", contains="20 textures and 135 sounds")
    second = marker.read_bytes()
    same, textures, sounds, toggles = current()
    check(same == game and toggles == "11" and len(list(game.iterdir())) == 13, "wrong game path")
    check(pack_identity(textures, "textures") == {"count": 20, "sha256": PICTURE}, "picture mismatch")
    check(pack_identity(sounds, "sounds") == {"count": 135, "sha256": SOUND}, "sound mismatch")
    repack(False, web=True)
    install(source, "--hd", contains="20 textures and 135 sounds")
    web = tmp / "web"
    shutil.copytree(game, web)
    movie = web / "BattleBlitz.DCR"
    (web / "game.dcr").rename(movie)
    install(movie, "--hd", contains="20 textures and 135 sounds")
    check(current() == (game, textures, sounds, "11"), "web alias duplicated installation")
    check(movie.read_bytes() == (game / "game.dcr").read_bytes(), "source changed")
    movie.write_bytes(movie.read_bytes()[:-1])
    install(web, "--hd", fail=True, contains="Different original: game.dcr")
    check(current() == (game, textures, sounds, "11"), "changed web movie selected")
    source.unlink()
    call("check", root, contains="20 textures and 135 sounds")
    sidecar.unlink()
    install(game/"game.dcr", "--picture", contains="20 textures and 0 sounds")
    install(game, "--sound", contains="0 textures and 135 sounds")
    install(game/"game.dcr", "--hd")
    check(second == marker.read_bytes() and len(list(root.iterdir())) == 4, "cached packs duplicated")
    install(invalid, "--hd", fail=True)
    check(second == marker.read_bytes(), "invalid source replaced active version")
    wav = sounds/"8-1.wav"
    wav.write_bytes(wav.read_bytes()[:-1])
    call("check", root, fail=True, contains="Sound pack differs")
    install(game, "--hd", fail=True)
    check(second == marker.read_bytes(), "failed repair changed the active selection")
    shutil.copy2(recipe, sidecar)
    install(game, "--hd")
    same, pictures, repaired, _ = current()
    check(same == game and pictures == textures and repaired != sounds, "repair should replace one pack")
    check(pack_identity(repaired, "sounds")["sha256"] == SOUND, "repaired audio differs")
    call("check", root)
    call("install", game/"game.dcr", game/"nested", fail=True, contains="outside")
    call("digits", game, tmp/"bad-scale", "5", fail=True)
    for scale in (2, 3, 4):
        dest = tmp/f"digits {scale}"
        call("digits", game, dest, str(scale))
        check(pack_identity(dest, "textures")["count"] == 20, "missing scoreboard digits")
        for member in range(1, 11):
            raw = (dest/f"3-{member}.png").read_bytes()
            check(struct.unpack(">2I5B", raw[16:29]) == (8*scale, 17*scale, 8, 6, 0, 0, 0), "scale")
        digit = dest / "3-1.png"
        digit.write_bytes(b"hand painted")
        call("digits", game, dest, fail=True)
        check(digit.read_bytes() == b"hand painted", "digit exporter overwrote file")
    (game/"game.dcr").unlink()
    call("check", root, fail=True, contains="game.dcr")
    install(game, "--hd", fail=True)
    print(f"Private installation checks passed ({calls} commands, 13 originals, 20 textures, 135 sounds).")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tool", type=Path)
    parser.add_argument("--source", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="obb-setup-") as folder:
        scratch = Path(folder).resolve()
        check(not any((p/".git").exists() for p in scratch.parents), "Set TMPDIR outside Git")
        test(args.tool.resolve(strict=True), scratch, args.source.resolve(strict=True) if args.source else None)
