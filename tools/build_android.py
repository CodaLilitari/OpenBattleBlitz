"""Build the standalone Android player with an installed SDK, NDK and JDK.

No Gradle, source game data or remote repositories are used. The default
release candidate remains unsigned for offline signing. --smoke creates an
ephemeral test key and signs both test APKs with it.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile
import zipfile

from make_feed import ROOT, version

APP = ROOT/"android"
SDK = Path(os.environ.get("ANDROID_HOME", os.environ.get("ANDROID_SDK_ROOT", "/opt/android-sdk")))
TOOLS = SDK / "build-tools" / os.environ.get("BUILD_TOOLS","34.0.0")
JAR = SDK/"platforms/android-34/android.jar"
ABIS = ("arm64-v8a","x86_64")


def run(*args, timeout=120):
    subprocess.run(list(map(str,args)), cwd=ROOT, check=True, timeout=timeout)


def apk(stage, out, name, test=False):
    classes=stage/(name+"-classes")
    dex=stage/(name+"-dex")
    classes.mkdir()
    dex.mkdir()
    raw=stage/(name+".apk")
    number=version()
    major,minor,patch=map(int,number.split("."))
    build=major*1000000+minor*1000+patch
    manifest=APP/("test/AndroidManifest.xml" if test else "AndroidManifest.xml")
    link=[TOOLS/"aapt2","link","-I",JAR,"--manifest",manifest,
          "--version-name",number,"--version-code",build,"-o",raw]
    extra=[]
    if not test:
        res=stage/"resources.zip"
        run(TOOLS/"aapt2","compile","--dir",APP/"res","-o",res)
        assets=stage/"assets"
        (assets/"recipes").mkdir(parents=True)
        for item in ("recipes/hd-v1.obr","LICENSE","NOTICE","LICENSE-ADDENDUM.md"):
            content=(ROOT/item).read_bytes()
            if item != "recipes/hd-v1.obr":
                content=content.replace(b"\r\n",b"\n")
            (assets/item).write_bytes(content)
        key=(ROOT/"src/platform/update_key.hpp").read_text(encoding="ascii")
        (assets/"update.der").write_bytes(bytes.fromhex("".join(re.findall('"([a-f0-9]+)"',key))))
        link.extend(["-A",assets,res])
    else:
        extra=["--classpath",stage/"player-classes"]
    run(*link)
    source=APP/("test" if test else "java")
    cp=str(JAR)+(os.pathsep+str(extra[1]) if test else "")
    run("javac","--release","8","-encoding","UTF-8","-classpath",cp,"-d",classes,*sorted(source.glob("*.java")))
    run(TOOLS/"d8","--release","--min-api","26","--lib",JAR,*extra,"--output",dex,*sorted(classes.rglob("*.class")))
    with zipfile.ZipFile(raw,"a",compression=zipfile.ZIP_DEFLATED,compresslevel=9) as z:
        def add(path,key):
            z.writestr(zipfile.ZipInfo(key),path.read_bytes(),compress_type=zipfile.ZIP_DEFLATED,compresslevel=9)
        add(dex/"classes.dex","classes.dex")
        if not test:
            for abi in ABIS:
                add(out/"ndk/lib"/abi/"libblitz.so",f"lib/{abi}/libblitz.so")
    aligned=stage/(name+"-aligned.apk")
    run(TOOLS/"zipalign","4",raw,aligned)
    return aligned


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out",type=Path,help="A build directory outside the checkout")
    parser.add_argument("--smoke",action="store_true",help="Sign with an ephemeral debug key for instrumentation")
    parser.add_argument("--jobs",type=int,default=2)
    args=parser.parse_args()
    out=args.out.resolve()
    if out==ROOT or ROOT in out.parents or args.jobs<1:
        parser.error("Use an external build path and a positive job count")
    out.mkdir(parents=True,exist_ok=True)
    if not JAR.is_file() or not (TOOLS/"d8").is_file():
        parser.error("Install platform android-34 and build-tools 34.0.0 in ANDROID_HOME")
    for abi in ABIS:
        run("make","-f","android/native.mk","-j"+str(args.jobs),
            "OUT="+str(out/"ndk"),"ABI="+abi,"ANDROID_HOME="+str(SDK),"native",timeout=1800)
    with tempfile.TemporaryDirectory(prefix="apk-",dir=out) as temp:
        stage=Path(temp)
        base=apk(stage,out,"player")
        if args.smoke:
            smoke=apk(stage,out,"smoke",True)
            key=stage/"temporary.p12"
            run("keytool","-genkeypair","-alias","test","-keyalg","RSA","-keysize","2048","-validity","2",
                "-dname","CN=Temporary Android Test","-keystore",key,"-storepass","android","-storetype","PKCS12")
            for source,name in [(base,"player-debug.apk"),(smoke,"smoke.apk")]:
                run(TOOLS/"apksigner","sign","--ks",key,"--ks-pass","pass:android","--v4-signing-enabled","false",
                    "--out",out/name,source)
            run("python3","-B",ROOT/"tests/check_apk.py",out/"player-debug.apk")
        else:
            target=out/"OpenBattleBlitz-android-unsigned.apk"
            base.replace(target)
            print("Unsigned player for offline signing:",target)


if __name__=="__main__":
    main()
