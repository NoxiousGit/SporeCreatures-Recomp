"""Build a signed Android APK with the shared Windows tool cache. No device access."""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from zipfile import ZIP_STORED, ZipFile

ROOT = Path(__file__).resolve().parents[1]
ANDROID = ROOT / "android"
BUILD = ROOT / "build"
NAME = "org.sporecreatures.recomp"
JNI = "Java_org_sporecreatures_recomp_MainActivity_run"
def run(*args, capture=False):
    task = subprocess.run([str(a) for a in args], cwd=ROOT, check=True,
                          stdout=subprocess.PIPE if capture else None)
    return task.stdout.decode("utf-8", "replace") if capture else None


def package(tmp):
    sdk = Path(os.environ['SPORE_BUILDER_BUILD_TOOLS'])
    jdk = Path(os.environ['SPORE_BUILDER_JAVA']).parent
    platform = Path(os.environ['SPORE_BUILDER_ANDROID_JAR'])
    ndk = Path(os.environ['SPORE_BUILDER_NDK'])/'toolchains/llvm/prebuilt/windows-x86_64/bin'
    java, javac = jdk / "java.exe", jdk / "javac.exe"
    aapt, align = sdk / "aapt2.exe", sdk / "zipalign.exe"
    signer = sdk / "lib/apksigner.jar"
    profile = ANDROID / "ipa.properties"
    fields = dict(line.split("=", 1) for line in profile.read_text(encoding="ascii").splitlines())
    if fields["sha256"] != json.loads((ROOT / "recipe.json").read_bytes())["ipa"]:
        raise ValueError("IPA profile differs from the project manifest")
    classes, dex = tmp / "classes", tmp / "dex"
    classes.mkdir()
    dex.mkdir()
    compile_java = [javac, "--release", "11", "-encoding", "UTF-8", "-Xlint:all", "-Werror"]
    run(*compile_java, "-classpath", platform, "-d", classes, *sorted(ANDROID.glob("*.java")))
    run(java, "-cp", sdk / "lib/d8.jar", "com.android.tools.r8.D8", "--lib", platform,
        "--min-api", "26", "--output", dex, *sorted(classes.rglob("*.class")))
    abi = "arm64-v8a"
    library = BUILD / "libspore.so"
    elf = run(ndk / "llvm-readelf.exe", "-h", "-l", "--dyn-syms", "--wide", library, capture=True)
    machine = "AArch64"
    if (machine not in elf or not re.search(r"GLOBAL +DEFAULT +\d+ +" + JNI + r"\b", elf)
            or not re.search(r"Type: +DYN", elf)):
        raise ValueError(f"Expected an {abi} shared library exporting {JNI}")
    loads = [line.split()[-1] for line in elf.splitlines() if line.strip().startswith("LOAD ")]
    if not loads or any(int(alignment, 0) < 16384 for alignment in loads):
        raise ValueError("Native library missing 16 KiB LOAD alignment")
    base, raw, aligned, apk = [tmp / (n + ".apk") for n in ("base", "raw", "aligned", "signed")]
    members = {"classes.dex": dex / "classes.dex", "assets/ipa.properties": profile,
               f"lib/{abi}/libspore.so": library}
    icon = tmp / "res/mipmap-nodpi/spore.png"
    icon.parent.mkdir(parents=True)
    sys.path.insert(0,os.environ["SPORE_BUILDER_PILLOW"])
    from PIL import Image
    from io import BytesIO
    with ZipFile(ROOT/'input.ipa') as ipa:
        art = Image.open(BytesIO(ipa.read('iTunesArtwork')))
        if art.size != (512,512): raise ValueError('Unexpected icon')
        art.save(icon)
    run(aapt, "compile", "--dir", tmp / "res", "-o", tmp / "resources.zip")
    run(aapt, "link", "-I", platform, "--manifest", ANDROID / "AndroidManifest.xml", "-o", base, tmp / "resources.zip")
    import shutil
    from zipfile import ZipInfo
    shutil.copyfile(base,raw)
    with ZipFile(raw,'a',compression=ZIP_STORED) as archive:
        for name,path in members.items():
            archive.writestr(ZipInfo(name),path.read_bytes())
    run(align, "-P", "16", "-f", "4", raw, aligned)
    key = Path(os.environ['SPORE_BUILDER_KEYSTORE'])
    password = key.with_name('password.txt')
    run(java, "--enable-native-access=ALL-UNNAMED", "-jar", signer, "sign",
        "--ks", key, "--ks-key-alias", "portable",
        "--ks-pass", f"file:{password}", "--v1-signing-enabled", "false",
        "--v4-signing-enabled", "false", "--out", apk, aligned)
    run(java, "--enable-native-access=ALL-UNNAMED", "-jar", signer,
        "verify", "--verbose", "--print-certs", apk)
    run(align, "-c", "-P", "16", "4", apk)
    info = run(aapt, "dump", "badging", apk, capture=True)
    if (f"package: name='{NAME}'" not in info or f"native-code: '{abi}'" not in info
            or f"launchable-activity: name='{NAME}.MainActivity'" not in info or "uses-permission:" in info):
        raise ValueError(info)
    with ZipFile(apk) as archive:
        if sorted(archive.namelist()) != sorted(["AndroidManifest.xml", "resources.arsc", "res/mipmap-nodpi-v4/spore.png", *members]):
            raise ValueError("Unexpected APK contents")
        for name, path in members.items():
            if archive.getinfo(name).compress_type != ZIP_STORED or archive.read(name) != path.read_bytes():
                raise ValueError("Changed package entry " + name)
    os.replace(apk, BUILD/'SporeCreatures-Android.apk')

with tempfile.TemporaryDirectory(dir=BUILD,prefix='apk-') as directory:
    package(Path(directory))
