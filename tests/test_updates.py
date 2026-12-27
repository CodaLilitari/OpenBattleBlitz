"""Build ephemeral signed fixtures in a temporary directory. No release key or network."""
import argparse
import hashlib
import importlib.util
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]

def module(name):
    spec = importlib.util.spec_from_file_location(name, ROOT / "tools" / (name + ".py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def make_fixtures(base):
    package = module("package")
    feed = module("make_feed")
    for kind, suffix in (("win64", ".exe"), ("linux-x64", "")):
        folder = base / ("OpenBattleBlitz-" + kind)
        folder.mkdir()
        (folder / "recipes").mkdir()
        exe = "OpenBattleBlitz" + suffix
        (folder / exe).write_bytes(bytes(range(256))*80 + b"test player")
        (folder / "recipes/hd-v1.obr").write_bytes(b"test recipe\n" * 800)
        (folder / "ignored").write_bytes(b"must stay in archive")
        package.archive(folder, [exe, "recipes/hd-v1.obr", "ignored"], kind)
    apk = base / "OpenBattleBlitz-android.apk"
    apk.write_bytes(bytes(range(128))*10)
    doc = feed.unsigned(base, "2.10.1")
    lines = doc.decode("ascii").splitlines()
    assert len(lines) == 5 and lines[:2] == ["OBB-UPDATE-1", "version 2.10.1"]
    assert lines[4] == "android 1280 " + hashlib.sha256(apk.read_bytes()).hexdigest()
    for bad in ["", "0.02.0", "0.3.0.", "v1.1.1", "9.8.-1", "1.2.3-alpha", "10.0.1\n", "1.1000.0"]:
        try:
            feed.unsigned(base, bad)
        except ValueError:
            continue
        raise AssertionError(bad)
    def run(*args, data=None):
        return subprocess.run(["openssl", *args], input=data, check=True, capture_output=True, timeout=40).stdout
    key = base / "test.key"
    run("genpkey", "-algorithm", "RSA", "-pkeyopt", "rsa_keygen_bits:3072", "-out", str(key))
    der = run("pkey", "-in", str(key), "-pubout", "-outform", "DER")
    (base / "key.der").write_bytes(der)
    def sign(body):
        sig = run("dgst", "-sha256", "-sign", str(key), data=body)
        return body + b"signature " + sig.hex().encode("ascii") + b"\n"
    (base / "good").write_bytes(sign(doc))
    (base / "bad").write_bytes(sign(doc).replace(b"2.10.1", b"9.10.1"))
    (base / "old").write_bytes(sign(feed.unsigned(base, "0.0.1")))
    (base / "huge").write_bytes(sign(doc.replace(b"android 1280", b"android 9999999999999")))
    (base / "extra").write_bytes(sign(doc+b"unknown 0\n"))
    (base / "invalid").write_bytes(sign(doc.replace(b"2.10.1", b"../../..")))
    key.unlink()
    print("Release manifest fixtures passed")


def main():
    args = argparse.ArgumentParser()
    args.add_argument("--fixture", type=Path)
    args.add_argument("--runner", type=Path)
    opts = args.parse_args()
    with TemporaryDirectory() as tmp:
        base = opts.fixture or Path(tmp)
        if opts.fixture:
            base.mkdir()
        make_fixtures(base)
        if opts.runner:
            subprocess.run([str(opts.runner.resolve()), str(base)], timeout=45, check=True)


if __name__ == "__main__":
    main()
