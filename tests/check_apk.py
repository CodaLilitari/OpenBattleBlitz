"""Check the final signed APK (including its contents, native load segments and certificate)."""
from pathlib import Path
import argparse
import hashlib
import os
import re
import struct
import subprocess
import zipfile

ROOT = Path(__file__).resolve().parents[1]
LIBS = {"arm64-v8a": 183, "x86_64": 62}
CERT = "e97440096b71ecc4bd6e5ca51b4fc5553b7fbde16c7176750b2c32ced7e13a2d"

def check(ok, message):
    if not ok:
        raise ValueError(message)


def inspect(apk, release):
    build = Path(os.environ["ANDROID_HOME"]) / "build-tools" / os.environ.get("BUILD_TOOLS", "34.0.0")
    def run(tool, *args):
        return subprocess.run([build / tool, *args, apk], text=True, check=True,
                              stdout=subprocess.PIPE, timeout=50).stdout
    info = run("apksigner", "verify", "--verbose", "--print-certs")
    cert = re.search(r"Signer #1 certificate SHA-256 digest: ([0-9a-f]+)", info)[1]
    check(not release or cert == CERT, "wrong APK signer")
    check(release or cert != CERT, "release certificate used for debug build")
    check("Verified using v2 scheme (APK Signature Scheme v2): true" in info and "Number of signers: 1" in info,
          "must be APK v2 signed by one certificate")
    run("zipalign", "-c", "4")
    info = run("aapt", "dump", "badging")
    version = re.search(r'playerVersion\[\]="([0-9]+\.[0-9]+\.[0-9]+)"',
                        (ROOT/"src/platform/version.hpp").read_text(encoding="ascii"))[1]
    major,minor,patch = map(int,version.split("."))
    code = major*1000000+minor*1000+patch
    check(f"versionCode='{code}'" in info and f"versionName='{version}'" in info,"APK version mismatch")
    check("name='io.github.codalilitari.openbattleblitz'" in info and "sdkVersion:'26'" in info and
          "targetSdkVersion:'34'" in info and "application-debuggable" not in info,
          "package, platform or debuggable mismatch")
    check("launchable-activity: name='io.github.codalilitari.openbattleblitz.BattleActivity'" in info,
          "missing launcher")
    check(set(re.findall(r"uses-permission: name='([^']+)'", info)) ==
          {"android.permission.INTERNET","android.permission.REQUEST_INSTALL_PACKAGES"}, "unexpected permissions")
    with zipfile.ZipFile(apk) as z:
        names = z.namelist()
        required = {"AndroidManifest.xml", "resources.arsc", "classes.dex", "res/drawable/icon.xml",
                    "assets/recipes/hd-v1.obr", "assets/update.der", "assets/LICENSE", "assets/NOTICE",
                    "assets/LICENSE-ADDENDUM.md", *(f"lib/{abi}/libblitz.so" for abi in LIBS)}
        check(len(names)==len(set(names)), "duplicate APK paths")
        actual = {n for n in names if not re.fullmatch(r"META-INF/[A-Za-z0-9_.-]+\.(?:RSA|SF|MF)", n)}
        check(actual==required, "APK file list changed: " + repr(actual ^ required))
        for name in ["recipes/hd-v1.obr","LICENSE","NOTICE","LICENSE-ADDENDUM.md"]:
            expected=(ROOT/name).read_bytes()
            if name != "recipes/hd-v1.obr":
                expected=expected.replace(b"\r\n",b"\n")
            check(z.read("assets/"+name)==expected, name+" mismatch")
        check(hashlib.sha256(z.read("assets/update.der")).hexdigest()==
              "2bb5f08b1d4034df920975d1037a3c26b5646b85aef7130a17d5e5639459698b","update key mismatch")
        for abi,machine in LIBS.items():
            name=f"lib/{abi}/libblitz.so"
            check(z.getinfo(name).compress_type==zipfile.ZIP_DEFLATED,"compressed native library expected")
            elf=z.read(name)
            check(elf[:6]==b"\x7fELF\x02\x01" and struct.unpack_from("<H",elf,18)[0]==machine,abi)
            off=struct.unpack_from("<Q",elf,32)[0]
            stride,count=struct.unpack_from("<HH",elf,54)
            loads=[off+i*stride for i in range(count) if struct.unpack_from("<I",elf,off+i*stride)[0]==1]
            check(loads and all(struct.unpack_from("<Q",elf,h+48)[0]>=16384 for h in loads),abi+" page size")
            methods=re.findall(rb"Java_io_github_codalilitari_openbattleblitz_RuntimeBridge_(\w+)\x00",elf)
            check(set(methods)==set(b"installed install open close focus input step draw setupInk touchInk panel mix updateText automatic".split()),
                  abi+" JNI method list")
    print(info.splitlines()[0])
    print("APK verified, both ABIs, 16 KB alignment, signer SHA-256",cert)

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("apk",type=Path)
    parser.add_argument("--release",action="store_true")
    args=parser.parse_args()
    inspect(args.apk,args.release)
